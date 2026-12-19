// Growable buffer of 32-bit ARM instruction words, written in little-endian order.
using System.Collections.Generic;

namespace WinPhoneDS.Jit
{
    internal sealed class CodeBuffer
    {
        private readonly List<byte> bytes = new List<byte>();

        public int Length => bytes.Count;

        public void Emit32(uint word)
        {
            bytes.Add((byte)(word & 0xFF));
            bytes.Add((byte)((word >> 8) & 0xFF));
            bytes.Add((byte)((word >> 16) & 0xFF));
            bytes.Add((byte)((word >> 24) & 0xFF));
        }

        public byte[] ToArray()
        {
            return bytes.ToArray();
        }
    }
}
