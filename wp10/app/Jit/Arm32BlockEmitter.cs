// Emits the prologue, helper-call sequence and epilogue of one JIT block.
// Port of CompileBlock() in wp10/core/src/ARMJIT_A32/ARMJIT_Compiler.cpp.
// Helper addresses must be raw unmanaged addresses (see the note in Arm32Encoding.cs).
namespace WinPhoneDS.Jit
{
    internal static class Arm32BlockEmitter
    {
        // movw rd, #imm16
        public static uint Movw(uint reg, uint imm16)
        {
            return 0xE3000000u | ((imm16 & 0xF000) << 4) | ((reg & 0xF) << 12) | (imm16 & 0x0FFF);
        }

        // movt rd, #imm16
        public static uint Movt(uint reg, uint imm16)
        {
            return 0xE3400000u | ((imm16 & 0xF000) << 4) | ((reg & 0xF) << 12) | (imm16 & 0x0FFF);
        }

        // blx rm
        public static uint BlxReg(uint reg)
        {
            return 0xE12FFF30u | (reg & 0xF);
        }

        // Loads a 32-bit address into a register with movw + movt.
        public static void LoadPtr(CodeBuffer cb, uint reg, uint addr)
        {
            cb.Emit32(Movw(reg, addr & 0xFFFF));
            cb.Emit32(Movt(reg, addr >> 16));
        }

        // Emits: push {r4,r5,r6,lr}; r4 = cpu; r5 = helper; then one helper call per guest
        // instruction (r0 = cpu, r1 = info, blx r5); then pop {r4,r5,r6,pc}.
        // infoAddrs are the unmanaged addresses of each instruction's info record.
        public static byte[] EmitBlock(uint cpuAddr, uint helperAddr, uint[] infoAddrs)
        {
            var cb = new CodeBuffer();
            cb.Emit32(Arm32Encoding.PushR4R5R6Lr);
            LoadPtr(cb, 4, cpuAddr);
            LoadPtr(cb, 5, helperAddr);
            for (int i = 0; i < infoAddrs.Length; i++)
            {
                cb.Emit32(Arm32Encoding.MovReg(0, 4)); // r0 = cpu
                LoadPtr(cb, 1, infoAddrs[i]);          // r1 = info
                cb.Emit32(Arm32Encoding.BlxR5);
            }
            cb.Emit32(Arm32Encoding.PopR4R5R6Pc);
            return cb.ToArray();
        }
    }
}
