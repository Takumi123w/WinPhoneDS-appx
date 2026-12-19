// Writes the native A32Instr record (wp10/core/src/ARMJIT_A32/ARMJIT_Compiler.h) into
// unmanaged memory. Layout: Instr@0 u32, Addr@4 u32, CodeCycles@8 u16, Kind@10 u16,
// NextInstr@12 u32, Thumb@16 u8, Cond@17 u8; total size 20 bytes.
using System;
using System.Runtime.InteropServices;

namespace WinPhoneDS.Jit
{
    internal struct A32InstrFields
    {
        public uint Instr;
        public uint Addr;
        public ushort CodeCycles;
        public ushort Kind;
        public uint NextInstr;
        public byte Thumb;
        public byte Cond;
    }

    internal static class A32InstrRecord
    {
        public const int Size = 20;

        public static void Write(IntPtr dst, A32InstrFields f)
        {
            Marshal.WriteInt32(dst, 0, unchecked((int)f.Instr));
            Marshal.WriteInt32(dst, 4, unchecked((int)f.Addr));
            Marshal.WriteInt16(dst, 8, unchecked((short)f.CodeCycles));
            Marshal.WriteInt16(dst, 10, unchecked((short)f.Kind));
            Marshal.WriteInt32(dst, 12, unchecked((int)f.NextInstr));
            Marshal.WriteByte(dst, 16, f.Thumb);
            Marshal.WriteByte(dst, 17, f.Cond);
        }
    }

    // Signature of A32_ExecOne(ARM* cpu, const A32Instr* info), called from generated code.
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    internal delegate void A32ExecOneDelegate(IntPtr cpu, IntPtr info);
}
