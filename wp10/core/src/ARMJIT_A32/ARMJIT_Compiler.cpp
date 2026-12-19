/*
    ARM32 call-threaded JIT backend. See ARMJIT_Compiler.h.
*/

#include "ARMJIT_Compiler.h"
#include "../Platform.h"

#if defined(_WIN32)
#include <windows.h>
#endif

#if defined(JIT_ENABLED) && (defined(_M_ARM) || defined(__arm__))

#include "../ARMInterpreter.h"
#include "../ARM_InstrInfo.h"
#include "../NDS.h"
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace melonDS
{

// Execute one guest instruction using the exact same interpreter handler the
// normal interpreter uses. R[15], CurInstr, CodeCycles and NextInstr are set up
// exactly like ARM.cpp's prefetch stage.
extern "C" void A32_ExecOne(ARM* cpu, const A32Instr* info)
{
    // Temporary diagnostics: log the first instructions the JIT helper runs.
    static u32 traceCount = 0;
    if (traceCount < 300)
    {
        traceCount++;
        Platform::Log(Platform::Info, "A32 trace #%u: addr=%08X instr=%08X thumb=%u kind=%u cond=%u",
            traceCount, info->Addr, info->Instr, (unsigned)info->Thumb, (unsigned)info->Kind, (unsigned)info->Cond);
    }
    // While an instruction runs, R[15] is its address + 8 (ARM) or + 4 (Thumb), the
    // value ARMv5::Execute and ARMv4::Execute leave in R[15] after their prefetch.
    cpu->R[15] = info->Addr + (info->Thumb ? 4 : 8);
    cpu->CurInstr = info->Instr;
    cpu->CodeCycles = info->CodeCycles;
    cpu->NextInstr[0] = info->NextInstr;

    if (info->Thumb)
    {
        InterpretTHUMB[info->Kind](cpu);
    }
    else if (info->Cond == 0xE || cpu->CheckCondition(info->Cond))
    {
        InterpretARM[info->Kind](cpu);
    }
    else if (cpu->Num == 0 && (info->Instr & 0xFE000000) == 0xFA000000)
    {
        // ARMv5-only BLX immediate (cond field 0xF), handled the same way as ARMv5::Execute.
        ARMInterpreter::A_BLX_IMM(cpu);
    }
    else
    {
        cpu->AddCycles_C();
    }
}

namespace
{
u32 g_blocksCompiled = 0;
u32 g_directOps = 0;
u32 g_helperOps = 0;

constexpr u32 MOVW(u32 reg, u32 imm16)
{
    return 0xE3000000 | ((imm16 & 0xF000) << 4) | ((reg & 0xF) << 12) | (imm16 & 0x0FFF);
}
constexpr u32 MOVT(u32 reg, u32 imm16)
{
    return 0xE3400000 | ((imm16 & 0xF000) << 4) | ((reg & 0xF) << 12) | (imm16 & 0x0FFF);
}
constexpr u32 BLX_REG(u32 reg)
{
    return 0xE12FFF30 | (reg & 0xF);
}
// Four registers keep sp 8-byte aligned at every helper call, as the ABI requires.
constexpr u32 PUSH_R4R5R6LR()
{
    return 0xE92D4070; // push {r4, r5, r6, lr}
}
constexpr u32 POP_R4R5R6PC()
{
    return 0xE8BD8070; // pop {r4, r5, r6, pc}
}
constexpr u32 MOV_REG(u32 d, u32 s)
{
    return 0xE1A00000 | ((d & 0xF) << 12) | (s & 0xF);
}
constexpr u32 LDR_IMM(u32 t, u32 n, u32 off)
{
    return 0xE5900000 | ((n & 0xF) << 16) | ((t & 0xF) << 12) | (off & 0xFFF);
}
constexpr u32 STR_IMM(u32 t, u32 n, u32 off)
{
    return 0xE5800000 | ((n & 0xF) << 16) | ((t & 0xF) << 12) | (off & 0xFFF);
}
constexpr u32 ADD_REG(u32 d, u32 n, u32 m)
{
    return 0xE0800000 | ((n & 0xF) << 16) | ((d & 0xF) << 12) | (m & 0xF);
}
constexpr u32 BLX_R5()
{
    return 0xE12FFF35;
}

// Compute ARM field offsets for the current target ABI (32-bit vptr != 64-bit).
constexpr u32 ARM_R_OFF = static_cast<u32>(offsetof(ARM, R));
constexpr u32 ARM_CYCLES_OFF = static_cast<u32>(offsetof(ARM, Cycles));
constexpr u32 ARM_CODECYCLES_OFF = static_cast<u32>(offsetof(ARM, CodeCycles));

// Direct ops emit ALU work without going through the interpreter. They stay off until
// they are verified on a device (see TryEmitDirectDP).
constexpr bool kEnableDirectOps = false;

void Emit16(u8*& ptr, u16 half)
{
    std::memcpy(ptr, &half, 2);
    ptr += 2;
}
void Emit32(u8*& ptr, u32 word)
{
    std::memcpy(ptr, &word, 4);
    ptr += 4;
}

#if defined(_WIN32)
// Windows on ARM32 (Windows RT / Windows 10 Mobile) is strictly Thumb-2 only;
// entering classic A32 state (even PC, bit 0 == 0) faults immediately.
constexpr u16 T2_PUSH_R4R5R6LR() { return 0xB570; }
constexpr u16 T2_POP_R4R5R6PC() { return 0xBD70; }
constexpr u16 T2_MOV_REG(u32 d, u32 s)
{
    return static_cast<u16>(0x4600 | ((d & 8) << 4) | ((s & 0xF) << 3) | (d & 7));
}
constexpr u16 T2_BLX_REG(u32 reg)
{
    return static_cast<u16>(0x4780 | ((reg & 0xF) << 3));
}
void EmitT2MovImm(u8*& ptr, bool isTop, u32 reg, u32 imm16)
{
    u32 imm4 = (imm16 >> 12) & 0xF;
    u32 i    = (imm16 >> 11) & 0x1;
    u32 imm3 = (imm16 >> 8)  & 0x7;
    u32 imm8 =  imm16        & 0xFF;
    u16 base = isTop ? 0xF2C0 : 0xF240;
    u16 hw1 = static_cast<u16>(base | (i << 10) | imm4);
    u16 hw2 = static_cast<u16>((imm3 << 12) | ((reg & 0xF) << 8) | imm8);
    Emit16(ptr, hw1);
    Emit16(ptr, hw2);
}
void EmitLoadPtr(u8*& ptr, u32 reg, u32 addr)
{
    EmitT2MovImm(ptr, false, reg, addr & 0xFFFF);
    EmitT2MovImm(ptr, true,  reg, addr >> 16);
}
#else
void EmitLoadPtr(u8*& ptr, u32 reg, u32 addr)
{
    Emit32(ptr, MOVW(reg, addr & 0xFFFF));
    Emit32(ptr, MOVT(reg, addr >> 16));
}
#endif

// cpu->Cycles += cpu->CodeCycles (r4 holds the ARM pointer).
void EmitAddCycles(u8*& ptr)
{
    Emit32(ptr, LDR_IMM(1, 4, ARM_CODECYCLES_OFF));
    Emit32(ptr, LDR_IMM(2, 4, ARM_CYCLES_OFF));
    Emit32(ptr, ADD_REG(2, 2, 1));
    Emit32(ptr, STR_IMM(2, 4, ARM_CYCLES_OFF));
}

// cpu->R[15] = pc, so a following helper sees the right prefetch state.
void EmitSetPC(u8*& ptr, u32 pc)
{
    EmitLoadPtr(ptr, 2, pc);
    Emit32(ptr, STR_IMM(2, 4, ARM_R_OFF + 15 * 4));
}

// Emit an ARM data-processing instruction with operands in guest RAM directly.
// ARM guest instructions use the same encoding as host ARM instructions, so the
// opcode/immediate/shift fields can be reused; only Rn/Rd/Rm are rebound to host
// registers r0/r1. Instructions that touch flags, PC, or register-specified
// shifts are left to the interpreter helper.
bool TryEmitDirectDP(u8*& ptr, u32 instr, u32 addr)
{
    if ((instr & 0x0E000000) != 0) return false;      // not data-processing
    if (instr & 0x10) return false;                   // register-specified shift
    if (((instr >> 28) & 0xF) != 0xE) return false;   // only unconditional
    if ((instr >> 20) & 1) return false;              // S bit -> flags unsupported

    u32 opcode = (instr >> 21) & 0xF;
    if (opcode >= 5 && opcode <= 7) return false;     // ADC/SBC/RSC read the carry flag, which is not synced
    if (opcode >= 8 && opcode <= 11) return false;    // TST/TEQ/CMP/CMN always set flags

    u32 rn = (instr >> 16) & 0xF;
    u32 rd = (instr >> 12) & 0xF;
    if (rn == 15 || rd == 15) return false;           // PC operands need JumpTo
    bool immediate = (instr & 0x02000000) != 0;
    u32 rm = instr & 0xF;
    if (!immediate && rm == 15) return false;
    if (!immediate && ((instr >> 4) & 0xFF) == 0x06) return false; // RRX reads the carry flag

    Emit32(ptr, LDR_IMM(0, 4, ARM_R_OFF + rn * 4));   // r0 = guest Rn
    u32 op2 = instr & 0x00000FFF;
    if (!immediate)
    {
        Emit32(ptr, LDR_IMM(1, 4, ARM_R_OFF + rm * 4)); // r1 = guest Rm
        op2 = (op2 & ~0xF) | 1;                          // rebind Rm to host r1
    }

    // cond=AL, keep opcode/S and the whole operand2 encoding, Rn=Rd=host r0.
    Emit32(ptr, 0xE0000000 | (instr & 0x03F00000) | op2);
    Emit32(ptr, STR_IMM(0, 4, ARM_R_OFF + rd * 4));
    EmitAddCycles(ptr);
    EmitSetPC(ptr, addr + 8);
    return true;
}
}

Compiler::Compiler(melonDS::NDS& nds) : NDS(nds)
{
    CodeMemBase = ARMJIT_Global::AllocateCodeMem();
    if (CodeMemBase)
    {
        CodeWriteBase = static_cast<u8*>(ARMJIT_Global::CodeWriteAlias(CodeMemBase));
        if (!CodeWriteBase)
        {
            ARMJIT_Global::FreeCodeMem(CodeMemBase);
            CodeMemBase = nullptr;
        }
    }
    if (CodeMemBase)
    {
        CodeWritePtr = CodeWriteBase;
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
    CodeWritePtr = CodeWriteBase;
    Infos.clear();
}

JitBlockEntry Compiler::CompileBlock(ARM* cpu, bool thumb, FetchedInstr instrs[], int instrsCount, bool hasMemInstr)
{
    (void)cpu;
    (void)hasMemInstr;
    if (!CodeWritePtr || instrsCount <= 0)
        return nullptr;

    // Worst case per guest instruction: a helper call (mov + two movt/movw +
    // blx) or the longest direct sequence (MOV + cycles + PC). Reserve generously.
    const size_t needed = static_cast<size_t>(instrsCount) * 10 * 4 + 32;
    if (static_cast<size_t>(CodeEnd - CodeWritePtr) < needed)
        return nullptr;

    u8* code = CodeWritePtr;
    u8* const blockWrite = code;
    u8* const entryBase = static_cast<u8*>(CodeMemBase) + (code - CodeWriteBase);
#if defined(_WIN32)
    // Set bit 0 for Thumb-2 state on Windows ARM32.
    JitBlockEntry entry = reinterpret_cast<JitBlockEntry>(reinterpret_cast<uintptr_t>(entryBase) | 1u);
    // r4 = cpu, r5 = A32_ExecOne; blx clobbers lr, so save it for the block.
    Emit16(code, T2_PUSH_R4R5R6LR());
#else
    // Code is written through the writable alias; the entry point is the same
    // offset inside the executable view.
    JitBlockEntry entry = reinterpret_cast<JitBlockEntry>(entryBase);
    // r4 = cpu, r5 = A32_ExecOne; blx clobbers lr, so save it for the block.
    Emit32(code, PUSH_R4R5R6LR());
#endif
    EmitLoadPtr(code, 4, reinterpret_cast<u32>(cpu));
    EmitLoadPtr(code, 5, reinterpret_cast<u32>(&A32_ExecOne));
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
        bool directNop = kEnableDirectOps && !thumb && info.Cond == 0xE && info.Kind == ARMInstrInfo::ak_Nop;
        bool directDP = kEnableDirectOps && !thumb && TryEmitDirectDP(code, instr, info.Addr);

        if (directDP)
        {
            ++g_directOps; // emitted by TryEmitDirectDP
        }
        else if (directNop)
        {
            ++g_directOps;
            EmitAddCycles(code);
            EmitSetPC(code, info.Addr + 8);
        }
        else
        {
            ++g_helperOps;
#if defined(_WIN32)
            Emit16(code, T2_MOV_REG(0, 4)); // r0 = cpu
            EmitLoadPtr(code, 1, reinterpret_cast<u32>(infoPtr));
            Emit16(code, T2_BLX_REG(5));
#else
            Emit32(code, MOV_REG(0, 4)); // r0 = cpu
            EmitLoadPtr(code, 1, reinterpret_cast<u32>(infoPtr));
            Emit32(code, BLX_R5());
#endif
        }
    }
#if defined(_WIN32)
    Emit16(code, T2_POP_R4R5R6PC());
#else
    Emit32(code, POP_R4R5R6PC());
#endif
    CodeWritePtr = code;
    // The CPU fetches instructions through its instruction cache, which does not see
    // writes made through the data side. Flush the block so the new code is executed.
#if defined(_WIN32)
    FlushInstructionCache(GetCurrentProcess(), entryBase, static_cast<SIZE_T>(code - blockWrite));
#endif
    ++g_blocksCompiled;
    if (g_blocksCompiled == 1 || g_blocksCompiled % 100 == 0)
        Platform::Log(Platform::Info, "A32 JIT: %u blocks, %u direct ops, %u helper ops (entry=%p helper=%p)",
            g_blocksCompiled, g_directOps, g_helperOps, (void*)entry, (void*)&A32_ExecOne);
    return entry;
}

// ARM_Dispatch / ARM_Ret / ARM_RestoreContext are declared in ARMJIT.h and
// implemented in assembly by the x64/A64 backends. For the call-threaded A32
// backend the block returns normally, so dispatch is a plain call.
extern "C" void ARM_Dispatch(melonDS::ARM* cpu, JitBlockEntry entry)
{
    (void)cpu;
    static u32 dispatchCount = 0;
    if (dispatchCount < 3)
    {
        ++dispatchCount;
        const u8* raw = reinterpret_cast<const u8*>(reinterpret_cast<uintptr_t>(entry) & ~1u);
        Platform::Log(Platform::Info, "A32 dispatch #%u: entry=%p bytes=%02X %02X %02X %02X %02X %02X %02X %02X",
            dispatchCount, (void*)entry,
            raw[0], raw[1], raw[2], raw[3], raw[4], raw[5], raw[6], raw[7]);
    }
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

#endif // JIT_ENABLED && (_M_ARM || __arm__)
