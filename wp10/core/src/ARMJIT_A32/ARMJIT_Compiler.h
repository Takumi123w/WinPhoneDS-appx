/*
    Minimal ARM32 (AArch32) JIT backend for the Windows 10 Mobile port.

    This first increment is a call-threaded recompiler: blocks are native ARM code
    that call the existing melonDS interpreter handlers for each guest instruction.
    It establishes the code cache / block dispatch / executable memory path with
    exact interpreter semantics. Later increments can replace individual calls with
    directly emitted ALU/memory instructions.
*/

#ifndef ARMJIT_A32_COMPILER_H
#define ARMJIT_A32_COMPILER_H

#if defined(JIT_ENABLED) && (defined(_M_ARM) || defined(__arm__))

#include "../ARM.h"
#include "../ARMJIT_Internal.h"
#include "../ARMJIT_Global.h"
#include "../JitBlock.h"

#include <deque>

namespace melonDS
{

class ARMJIT;

// One guest instruction, passed to A32_ExecOne by generated code.
struct A32Instr
{
    u32 Instr;
    u32 Addr;
    u16 CodeCycles;
    u16 Kind;
    u32 NextInstr;
    u8 Thumb;
    u8 Cond;
};

extern "C" void A32_ExecOne(ARM* cpu, const A32Instr* info);

class Compiler
{
public:
    explicit Compiler(melonDS::NDS& nds);
    ~Compiler();

    void Reset();
    bool CanCompile(bool thumb, u16 kind) { return true; }

    JitBlockEntry CompileBlock(ARM* cpu, bool thumb, FetchedInstr instrs[], int instrsCount, bool hasMemInstr);

    JitBlockEntry AddEntryOffset(u32 offset) const
    {
        return (JitBlockEntry)((u8*)CodeMemBase + offset);
    }
    u32 SubEntryOffset(JitBlockEntry entry) const
    {
        return (u32)((u8*)entry - (u8*)CodeMemBase);
    }

    bool IsJITFault(const u8* pc) const { return false; }
    u8* RewriteMemAccess(u8* pc) { return pc; }
    void SwapCodeRegion() {}

    melonDS::NDS& NDS;
    void* CodeMemBase = nullptr;
    u8* CodeWriteBase = nullptr;
    u8* CodeWritePtr = nullptr;
    u8* CodeEnd = nullptr;
    std::deque<A32Instr> Infos;
};

}

#endif
#endif
