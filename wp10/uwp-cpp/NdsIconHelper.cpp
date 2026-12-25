#include "pch.h"
#include "BitmapUtil.h"
#include "NdsIconHelper.h"

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::Storage::Streams;
using namespace winrt::Windows::UI::Xaml::Media::Imaging;

namespace
{
    constexpr uint64_t BannerOffsetPointer = 0x68;
    constexpr uint64_t BannerIconOffset = 0x20;
    constexpr size_t IconTileBytes = 512;
    constexpr size_t PaletteBytes = 32;
    constexpr int IconSize = 32;

    std::vector<uint8_t> DecodeIconBgra(std::vector<uint8_t> const& iconData,
                                        std::vector<uint8_t> const& palData)
    {
        uint8_t palR[16], palG[16], palB[16], palA[16];
        for (int i = 0; i < 16; i++)
        {
            uint16_t color = static_cast<uint16_t>(palData[i * 2] | (palData[i * 2 + 1] << 8));
            palR[i] = static_cast<uint8_t>(((color & 0x1F) * 255) / 31);
            palG[i] = static_cast<uint8_t>((((color >> 5) & 0x1F) * 255) / 31);
            palB[i] = static_cast<uint8_t>((((color >> 10) & 0x1F) * 255) / 31);
            palA[i] = (i == 0) ? 0 : 255;
        }

        std::vector<uint8_t> bgra(IconSize * IconSize * 4, 0);
        size_t src = 0;
        for (int ty = 0; ty < 4; ty++)
        {
            for (int tx = 0; tx < 4; tx++)
            {
                for (int py = 0; py < 8; py++)
                {
                    int y = ty * 8 + py;
                    for (int px = 0; px < 8; px += 2)
                    {
                        uint8_t b = iconData[src++];
                        int idx0 = b & 0x0F;
                        int idx1 = (b >> 4) & 0x0F;
                        int x0 = tx * 8 + px;

                        size_t dst0 = (static_cast<size_t>(y) * IconSize + x0) * 4;
                        bgra[dst0 + 0] = palB[idx0];
                        bgra[dst0 + 1] = palG[idx0];
                        bgra[dst0 + 2] = palR[idx0];
                        bgra[dst0 + 3] = palA[idx0];

                        size_t dst1 = dst0 + 4;
                        bgra[dst1 + 0] = palB[idx1];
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

IAsyncOperation<WriteableBitmap> ExtractNdsIconAsync(StorageFile const& file)
{
    if (!file)
        co_return nullptr;

    try
    {
        auto stream = co_await file.OpenReadAsync();
        if (stream.Size() < static_cast<int64_t>(BannerOffsetPointer + 4))
            co_return nullptr;

        stream.Seek(BannerOffsetPointer);
        DataReader offsetReader(stream);
        co_await offsetReader.LoadAsync(4);
        uint32_t bannerOffset = offsetReader.ReadUInt32();
        offsetReader.DetachStream();
        if (bannerOffset == 0)
            co_return nullptr;

        uint64_t iconPos = static_cast<uint64_t>(bannerOffset) + BannerIconOffset;
        if (iconPos + IconTileBytes + PaletteBytes > static_cast<uint64_t>(stream.Size()))
            co_return nullptr;

        stream.Seek(iconPos);
        DataReader iconReader(stream);
        co_await iconReader.LoadAsync(static_cast<uint32_t>(IconTileBytes + PaletteBytes));
        std::vector<uint8_t> iconData(IconTileBytes);
        std::vector<uint8_t> palData(PaletteBytes);
        iconReader.ReadBytes(winrt::array_view<uint8_t>(iconData));
        iconReader.ReadBytes(winrt::array_view<uint8_t>(palData));

        auto bgra = DecodeIconBgra(iconData, palData);
        WriteableBitmap bitmap(IconSize, IconSize);
        CopyToWriteableBitmap(bitmap, bgra.data(), bgra.size());
        co_return bitmap;
    }
    catch (...)
    {
        co_return nullptr;
    }
}
