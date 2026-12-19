// ARM32 (A32) instruction encodings used by the JIT block prologue, epilogue and helper calls.
// Port of the encodings in wp10/core/src/ARMJIT_A32/ARMJIT_Compiler.cpp.
namespace WinPhoneDS.Jit
{
    internal static class Arm32Encoding
    {
        // push {r4, r5, r6, lr}. Four registers keep sp 8-byte aligned at every helper call.
        public const uint PushR4R5R6Lr = 0xE92D4070;
        // pop {r4, r5, r6, pc}
        public const uint PopR4R5R6Pc = 0xE8BD8070;
        // blx r5
        public const uint BlxR5 = 0xE12FFF35;

        // mov rd, rs
        public static uint MovReg(uint d, uint s)
        {
            return 0xE1A00000u | ((d & 0xF) << 12) | (s & 0xF);
        }
    }
}
