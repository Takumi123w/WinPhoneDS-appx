using System;
using System.IO;
using System.Runtime.InteropServices.WindowsRuntime;
using System.Threading.Tasks;
using Windows.Storage;
using Windows.UI.Xaml.Media.Imaging;

namespace winphoneds
{
    /// <summary>
    /// Extracts the 32x32 4bpp tiled icon from a Nintendo DS (.nds) ROM banner.
    /// </summary>
    public static class NdsIconHelper
    {
        private const int BannerOffsetPointer = 0x68;
        private const int BannerIconOffset = 0x20;
        private const int IconTileBytes = 512;
        private const int PaletteBytes = 32;
        private const int IconSize = 32;

        public static async Task<WriteableBitmap> ExtractIconAsync(StorageFile file)
        {
            if (file == null) return null;
            try
            {
                using (var stream = await file.OpenStreamForReadAsync())
                {
                    if (stream.Length < BannerOffsetPointer + 4) return null;
                    stream.Seek(BannerOffsetPointer, SeekOrigin.Begin);

                    byte[] offsetBuf = new byte[4];
                    if (!await ReadExactAsync(stream, offsetBuf, 4)) return null;
                    uint bannerOffset = BitConverter.ToUInt32(offsetBuf, 0);
                    if (bannerOffset == 0) return null;

                    long iconPos = (long)bannerOffset + BannerIconOffset;
                    if (iconPos + IconTileBytes + PaletteBytes > stream.Length) return null;

                    stream.Seek(iconPos, SeekOrigin.Begin);
                    byte[] iconData = new byte[IconTileBytes];
                    byte[] palData = new byte[PaletteBytes];
                    if (!await ReadExactAsync(stream, iconData, IconTileBytes)) return null;
                    if (!await ReadExactAsync(stream, palData, PaletteBytes)) return null;

                    byte[] bgra = DecodeIconBgra(iconData, palData);
                    var bmp = new WriteableBitmap(IconSize, IconSize);
                    using (var pxStream = bmp.PixelBuffer.AsStream())
                    {
                        pxStream.Write(bgra, 0, bgra.Length);
                    }
                    bmp.Invalidate();
                    return bmp;
                }
            }
            catch (Exception)
            {
                return null;
            }
        }

        private static async Task<bool> ReadExactAsync(Stream stream, byte[] buffer, int count)
        {
            int total = 0;
            while (total < count)
            {
                int read = await stream.ReadAsync(buffer, total, count - total);
                if (read <= 0) return false;
                total += read;
            }
            return true;
        }

        private static byte[] DecodeIconBgra(byte[] iconData, byte[] palData)
        {
            byte[] palR = new byte[16];
            byte[] palG = new byte[16];
            byte[] palB = new byte[16];
            byte[] palA = new byte[16];

            for (int i = 0; i < 16; i++)
            {
                ushort color = (ushort)(palData[i * 2] | (palData[i * 2 + 1] << 8));
                palR[i] = (byte)(((color & 0x1F) * 255) / 31);
                palG[i] = (byte)((((color >> 5) & 0x1F) * 255) / 31);
                palB[i] = (byte)((((color >> 10) & 0x1F) * 255) / 31);
                palA[i] = i == 0 ? (byte)0 : (byte)255;
            }

            byte[] bgra = new byte[IconSize * IconSize * 4];
            int src = 0;
            for (int ty = 0; ty < 4; ty++)
            {
                for (int tx = 0; tx < 4; tx++)
                {
                    for (int py = 0; py < 8; py++)
                    {
                        int y = ty * 8 + py;
                        for (int px = 0; px < 8; px += 2)
                        {
                            byte b = iconData[src++];
                            int idx0 = b & 0x0F;
                            int idx1 = (b >> 4) & 0x0F;

                            int x0 = tx * 8 + px;
                            int dst0 = (y * IconSize + x0) * 4;
                            bgra[dst0] = palB[idx0];
                            bgra[dst0 + 1] = palG[idx0];
                            bgra[dst0 + 2] = palR[idx0];
                            bgra[dst0 + 3] = palA[idx0];

                            int x1 = x0 + 1;
                            int dst1 = (y * IconSize + x1) * 4;
                            bgra[dst1] = palB[idx1];
                            bgra[dst1 + 1] = palG[idx1];
                            bgra[dst1 + 2] = palR[idx1];
                            bgra[dst1 + 3] = palA[idx1];
                        }
                    }
                }
            }
            return bgra;
        }
    }
}
