/*
    ARM32 call-threaded JIT backend. See ARMJIT_Compiler.h.
*/

#include "ARMJIT_Compiler.h"

#if defined(JIT_ENABLED) && (defined(_M_ARM) || defined(__arm__))

#include "../ARMInterpreter.h"
#include "../ARM_InstrInfo.h"
#include "../NDS.h"
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#endif

namespace melonDS
{

// Execute one guest instruction using the exact same interpreter handler the
// normal interpreter uses. R[15], CurInstr, CodeCycles and NextInstr are set up
// to match ARM.cpp's Execute() stage (R[15] = Addr + 4 for Thumb, Addr + 8 for ARM).
// Returns 1 to continue executing the block, or 0 to exit early (branch/mode switch).
extern "C" int A32_ExecOne(ARM* cpu, const A32Instr* info)
{
    static u32 s_traceCount = 0;
    const bool traceOn = s_traceCount < 240;
    if (traceOn)
    {
        ++s_traceCount;
        Platform::Log(Platform::Info, "TRACE #%u addr=%08X instr=%08X thumb=%u kind=%u cond=%u cycles=%d next=%08X",
            s_traceCount, info->Addr, info->Instr, info->Thumb, info->Kind, info->Cond,
            info->CodeCycles, info->NextInstr);
    }

    const u32 expectedPC = info->Addr + (info->Thumb ? 4 : 8);
    cpu->R[15] = expectedPC;
    cpu->CurInstr = info->Instr;
    cpu->CodeCycles = info->CodeCycles;
    cpu->NextInstr[0] = info->NextInstr;

    if (info->Thumb)
    {
        InterpretTHUMB[info->Kind](cpu);
    }
    else if (info->Kind == ARMInstrInfo::ak_BLX_IMM)
    {
        ARMInterpreter::A_BLX_IMM(cpu);
    }
    else if (info->Cond == 0xF)
    {
        cpu->AddCycles_C();
    }
    else if (info->Cond == 0xE || cpu->CheckCondition(info->Cond))
    {
        InterpretARM[info->Kind](cpu);
    }
    else
    {
        cpu->AddCycles_C();
    }

    if (traceOn)
        Platform::Log(Platform::Info, "  -> pc=%08X cpsr=%08X stop=%08X R0=%08X R1=%08X R14=%08X",
            cpu->R[15], cpu->CPSR, cpu->StopExecution, cpu->R[0], cpu->R[1], cpu->R[14]);

    const bool nowThumb = (cpu->CPSR & 0x20) != 0;
    bool cont = cpu->R[15] == expectedPC && nowThumb == (info->Thumb != 0) && !cpu->StopExecution;
    if (traceOn)
        Platform::Log(Platform::Info, "  <= cont=%d expectedPC=%08X", cont ? 1 : 0, expectedPC);
    return cont ? 1 : 0;
}

namespace
{
u32 g_blocksCompiled = 0;
u32 g_directOps = 0;
u32 g_helperOps = 0;

// Windows on ARM32 (including Windows 10 Mobile) is Thumb-2 ONLY.
// Emitting legacy A32 encodings or calling an even-aligned address crashes.
void Emit16(u8*& ptr, u16 half)
{
    std::memcpy(ptr, &half, 2);
    ptr += 2;
}
void EmitThumb32(u8*& ptr, u16 hw1, u16 hw2)
{
    Emit16(ptr, hw1);
    Emit16(ptr, hw2);
}

// Thumb-2 MOVW Rd, #imm16 (Encoding T3)
void EmitMovW(u8*& ptr, u32 reg, u16 imm16)
{
    const u16 imm4 = (imm16 >> 12) & 0xF;
    const u16 i = (imm16 >> 11) & 0x1;
    const u16 imm3 = (imm16 >> 8) & 0x7;
    const u16 imm8 = imm16 & 0xFF;
    const u16 hw1 = static_cast<u16>(0xF240 | (i << 10) | imm4);
    const u16 hw2 = static_cast<u16>((imm3 << 12) | ((reg & 0xF) << 8) | imm8);
    EmitThumb32(ptr, hw1, hw2);
}

// Thumb-2 MOVT Rd, #imm16 (Encoding T1)
void EmitMovT(u8*& ptr, u32 reg, u16 imm16)
{
    const u16 imm4 = (imm16 >> 12) & 0xF;
    const u16 i = (imm16 >> 11) & 0x1;
    const u16 imm3 = (imm16 >> 8) & 0x7;
    const u16 imm8 = imm16 & 0xFF;
    const u16 hw1 = static_cast<u16>(0xF2C0 | (i << 10) | imm4);
    const u16 hw2 = static_cast<u16>((imm3 << 12) | ((reg & 0xF) << 8) | imm8);
    EmitThumb32(ptr, hw1, hw2);
}

void EmitLoadPtr(u8*& ptr, u32 reg, u32 addr)
{
    EmitMovW(ptr, reg, static_cast<u16>(addr & 0xFFFF));
    EmitMovT(ptr, reg, static_cast<u16>(addr >> 16));
}

// Thumb-16 PUSH {r4, r5, r6, lr} (16 bytes -> preserves 8-byte AAPCS stack alignment)
constexpr u16 THUMB_PUSH_R4R5R6LR = 0xB570;
// Thumb-16 POP {r4, r5, r6, pc}
constexpr u16 THUMB_POP_R4R5R6PC = 0xBD70;
// Thumb-16 MOV r0, r4
constexpr u16 THUMB_MOV_R0_R4 = 0x4620;
// Thumb-16 BLX r5
constexpr u16 THUMB_BLX_R5 = 0x47A8;
// Thumb-16 ADD r2, r1 (r2 = r2 + r1)
constexpr u16 THUMB_ADD_R2_R1 = 0x440A;
// Thumb-16 ALU ops on (r0, r1) -> r0
constexpr u16 THUMB_AND_R0_R1 = 0x4008;
constexpr u16 THUMB_EOR_R0_R1 = 0x4048;
constexpr u16 THUMB_ORR_R0_R1 = 0x4308;
constexpr u16 THUMB_BIC_R0_R1 = 0x4388;
constexpr u16 THUMB_ADD_R0_R1 = 0x4408;

// Thumb-2 LDR.W Rt, [Rn, #imm12] (Encoding T3)
void EmitLdrImm(u8*& ptr, u32 rt, u32 rn, u32 off)
{
    EmitThumb32(ptr, static_cast<u16>(0xF8D0 | (rn & 0xF)),
                     static_cast<u16>(((rt & 0xF) << 12) | (off & 0xFFF)));
}
// Thumb-2 STR.W Rt, [Rn, #imm12] (Encoding T3)
void EmitStrImm(u8*& ptr, u32 rt, u32 rn, u32 off)
{
    EmitThumb32(ptr, static_cast<u16>(0xF8C0 | (rn & 0xF)),
                     static_cast<u16>(((rt & 0xF) << 12) | (off & 0xFFF)));
}

void EmitLoadImm32(u8*& ptr, u32 reg, u32 val)
{
    if (val <= 0xFF && reg < 8)
    {
        // Thumb-16 MOVS Rd, #imm8
        Emit16(ptr, static_cast<u16>(0x2000 | ((reg & 0x7) << 8) | val));
    }
    else
    {
        EmitLoadPtr(ptr, reg, val);
    }
}

// Compute ARM field offsets for the current target ABI (32-bit vptr != 64-bit).
constexpr u32 ARM_R_OFF = static_cast<u32>(offsetof(ARM, R));
constexpr u32 ARM_CYCLES_OFF = static_cast<u32>(offsetof(ARM, Cycles));
constexpr u32 ARM_CODECYCLES_OFF = static_cast<u32>(offsetof(ARM, CodeCycles));

// Flush accumulated guest cycles into cpu->Cycles.
void EmitFlushCycles(u8*& ptr, u32& pendingCycles)
{
    if (pendingCycles == 0)
        return;

    EmitLdrImm(ptr, 2, 4, ARM_CYCLES_OFF);
    if (pendingCycles <= 0xFF)
    {
        // Thumb-16 ADDS r2, #imm8
        Emit16(ptr, static_cast<u16>(0x3200 | pendingCycles));
    }
    else
    {
        EmitLoadImm32(ptr, 1, pendingCycles);
        Emit16(ptr, THUMB_ADD_R2_R1);
    }
    EmitStrImm(ptr, 2, 4, ARM_CYCLES_OFF);
    pendingCycles = 0;
}

// cpu->R[15] = pc, so ARM.cpp or a following helper sees the right prefetch state.
void EmitSetPC(u8*& ptr, u32 pc)
{
    EmitLoadPtr(ptr, 2, pc);
    EmitStrImm(ptr, 2, 4, ARM_R_OFF + 15 * 4);
}

inline u32 RotR32(u32 v, u32 n)
{
    n &= 31;
    return n ? ((v >> n) | (v << (32 - n))) : v;
}

// Emit unconditional ARM data-processing instructions directly in Thumb-2.
// Handles AND/EOR/SUB/RSB/ADD/ORR/MOV/BIC/MVN with S=0, no PC operands,
// and either an immediate operand or an unshifted register operand.
bool TryEmitDirectDP(u8*& ptr, u32 instr)
{
    if ((instr & 0x0E000000) != 0) return false;      // not data-processing
    if (((instr >> 28) & 0xF) != 0xE) return false;   // only unconditional (AL)
    if ((instr >> 20) & 1) return false;              // S=1 touches flags

    const u32 opcode = (instr >> 21) & 0xF;
    const bool immediate = (instr & 0x02000000) != 0;
    const u32 rn = (instr >> 16) & 0xF;
    const u32 rd = (instr >> 12) & 0xF;
    if (rd == 15) return false;                       // PC destination needs JumpTo

    // Only pure ALU ops without carry-in or flag-only outputs.
    switch (opcode)
    {
    case 0:  // AND
    case 1:  // EOR
    case 2:  // SUB
    case 3:  // RSB
    case 4:  // ADD
    case 12: // ORR
    case 13: // MOV
    case 14: // BIC
    case 15: // MVN
        break;
    default:
        return false;
    }

    const bool usesRn = (opcode != 13 && opcode != 15);
    if (usesRn && rn == 15) return false;

    if (immediate)
    {
        const u32 imm8 = instr & 0xFF;
        const u32 rot = ((instr >> 8) & 0xF) * 2;
        const u32 imm32 = RotR32(imm8, rot);

        if (opcode == 13) // MOV Rd, #imm
        {
            EmitLoadImm32(ptr, 0, imm32);
        }
        else if (opcode == 15) // MVN Rd, #imm
        {
            EmitLoadImm32(ptr, 0, ~imm32);
        }
        else
        {
            EmitLdrImm(ptr, 0, 4, ARM_R_OFF + rn * 4);
            EmitLoadImm32(ptr, 1, imm32);
            switch (opcode)
            {
            case 0:  Emit16(ptr, THUMB_AND_R0_R1); break;
            case 1:  Emit16(ptr, THUMB_EOR_R0_R1); break;
            case 2:  EmitThumb32(ptr, 0xEBA0, 0x0001); break; // SUB.W r0, r0, r1
            case 3:  EmitThumb32(ptr, 0xEBC0, 0x0001); break; // RSB.W r0, r0, r1
            case 4:  Emit16(ptr, THUMB_ADD_R0_R1); break;
            case 12: Emit16(ptr, THUMB_ORR_R0_R1); break;
            case 14: Emit16(ptr, THUMB_BIC_R0_R1); break;
            }
        }
    }
    else
    {
        // Unshifted register form only (shift imm == 0, shift type == 0, bit4 == 0).
        if ((instr & 0x00000FF0) != 0) return false;
        const u32 rm = instr & 0xF;
        if (rm == 15) return false;

        if (opcode == 13) // MOV Rd, Rm
        {
            EmitLdrImm(ptr, 0, 4, ARM_R_OFF + rm * 4);
        }
        else if (opcode == 15) // MVN Rd, Rm
        {
            EmitLdrImm(ptr, 0, 4, ARM_R_OFF + rm * 4);
            Emit16(ptr, 0x43C0); // MVNS r0, r0
        }
        else
        {
            EmitLdrImm(ptr, 0, 4, ARM_R_OFF + rn * 4);
            EmitLdrImm(ptr, 1, 4, ARM_R_OFF + rm * 4);
            switch (opcode)
            {
            case 0:  Emit16(ptr, THUMB_AND_R0_R1); break;
            case 1:  Emit16(ptr, THUMB_EOR_R0_R1); break;
            case 2:  EmitThumb32(ptr, 0xEBA0, 0x0001); break; // SUB.W r0, r0, r1
            case 3:  EmitThumb32(ptr, 0xEBC0, 0x0001); break; // RSB.W r0, r0, r1
            case 4:  Emit16(ptr, THUMB_ADD_R0_R1); break;
            case 12: Emit16(ptr, THUMB_ORR_R0_R1); break;
            case 14: Emit16(ptr, THUMB_BIC_R0_R1); break;
            }
        }
    }

    EmitStrImm(ptr, 0, 4, ARM_R_OFF + rd * 4);
    return true;
}
}

Compiler::Compiler(melonDS::NDS& nds) : NDS(nds)
{
    CodeMemBase = ARMJIT_Global::AllocateCodeMem();
    if (CodeMemBase)
    {
        CodeWritePtr = static_cast<u8*>(CodeMemBase);
        CodeEnd = CodeWritePtr + ARMJIT_Global::CodeMemorySliceSize;
    }
    else
    {
        CodeWritePtr = nullptr;
        CodeEnd = nullptr;
        printf("ARMJIT A32: no executable code memory; JIT disabled\n");
    }
}

Compiler::~Compiler()
{
    if (CodeMemBase)
        ARMJIT_Global::FreeCodeMem(CodeMemBase);
}

void Compiler::Reset()
{
    CodeWritePtr = static_cast<u8*>(CodeMemBase);
    Infos.clear();
}

JitBlockEntry Compiler::CompileBlock(ARM* cpu, bool thumb, FetchedInstr instrs[], int instrsCount, bool hasMemInstr)
{
    (void)cpu;
    (void)hasMemInstr;
    if (!CodeWritePtr || instrsCount <= 0)
        return nullptr;

    // Worst case per guest instruction: direct DP (~26 bytes) + flushed cycles/PC.
    const size_t needed = static_cast<size_t>(instrsCount) * 48 + 64;
    if (static_cast<size_t>(CodeEnd - CodeWritePtr) < needed)
        return nullptr;

    u8* codeStart = CodeWritePtr;
    u8* code = codeStart;
    // Set bit 0 for Thumb-2 interworking on Windows ARM32.
    JitBlockEntry entry = reinterpret_cast<JitBlockEntry>(reinterpret_cast<uintptr_t>(codeStart) | 1u);
    // r4 = cpu, r5 = A32_ExecOne; push 4 regs (16 bytes) for 8-byte stack alignment.
    Emit16(code, THUMB_PUSH_R4R5R6LR);
    EmitLoadPtr(code, 4, reinterpret_cast<u32>(cpu));
    EmitLoadPtr(code, 5, reinterpret_cast<u32>(&A32_ExecOne));

    u32 pendingCycles = 0;
    bool lastWasDirect = false;
    u32 lastDirectNextPC = 0;

    // std::deque keeps element addresses stable across pushes, so pointers
    // baked into compiled blocks stay valid.
    for (int i = 0; i < instrsCount; i++)
    {
        A32Instr info;
        info.Instr = instrs[i].Instr;
        info.Addr = instrs[i].Addr;
        info.CodeCycles = instrs[i].CodeCycles;
        info.Kind = instrs[i].Info.Kind;
        info.NextInstr = (i + 1 < instrsCount) ? instrs[i + 1].Instr : instrs[i].Instr;
        info.Thumb = thumb ? 1 : 0;
        info.Cond = static_cast<u8>(instrs[i].Cond());
        Infos.push_back(info);
        A32Instr* infoPtr = &Infos.back();

        const u32 instr = info.Instr;
        bool directNop = !thumb && info.Cond == 0xE && info.Kind == ARMInstrInfo::ak_Nop;
        bool directDP = !thumb && TryEmitDirectDP(code, instr);

        if (directDP || directNop)
        {
            ++g_directOps;
            pendingCycles += info.CodeCycles;
            lastWasDirect = true;
            lastDirectNextPC = info.Addr + 8; // ARM next prefetched R[15]
        }
        else
        {
            EmitFlushCycles(code, pendingCycles);
            lastWasDirect = false;
            ++g_helperOps;
            Emit16(code, THUMB_MOV_R0_R4); // r0 = cpu
            EmitLoadPtr(code, 1, reinterpret_cast<u32>(infoPtr));
            Emit16(code, THUMB_BLX_R5);
            // If A32_ExecOne returned 0 (branch, exception, or mode switch), exit block now.
            Emit16(code, 0x2800); // cmp r0, #0
            Emit16(code, 0xD100); // bne +0 (skip pop, PC = addr+4)
            Emit16(code, THUMB_POP_R4R5R6PC);
        }
    }
    EmitFlushCycles(code, pendingCycles);
    if (lastWasDirect)
        EmitSetPC(code, lastDirectNextPC);
    Emit16(code, THUMB_POP_R4R5R6PC);
#ifdef _WIN32
    FlushInstructionCache(GetCurrentProcess(), codeStart, static_cast<SIZE_T>(code - codeStart));
#endif
    CodeWritePtr = code;
    ++g_blocksCompiled;
    if (g_blocksCompiled == 1 || g_blocksCompiled == 10 || g_blocksCompiled == 50 || g_blocksCompiled % 100 == 0)
        Platform::Log(Platform::Info, "A32 JIT (Thumb-2): %u blocks, %u direct ops, %u helper ops (last=%08X thumb=%d len=%d)",
            g_blocksCompiled, g_directOps, g_helperOps, instrs[0].Addr, thumb ? 1 : 0, instrsCount);
    return entry;
}

// ARM_Dispatch / ARM_Ret / ARM_RestoreContext are declared in ARMJIT.h and
// implemented in assembly by the x64/A64 backends. For the call-threaded A32
// backend the block returns normally, so dispatch is a plain call.
extern "C" void ARM_Dispatch(melonDS::ARM* cpu, JitBlockEntry entry)
{
    (void)cpu;
    entry();
}

// Referenced by ARMJIT_Memory's VEH fault handler. UWP disables fast memory and
// never installs that handler, so this should never be reached.
extern "C" void ARM_RestoreContext(u64* registers)
{
    (void)registers;
    std::abort();
}

}

#endif // defined(JIT_ENABLED) && (defined(_M_ARM) || defined(__arm__))
