#include "pch.h"
#include "BitmapUtil.h"
#include "NdsIconHelper.h"

using namespace concurrency;
using namespace Platform;
using namespace Windows::Storage;
using namespace Windows::Storage::Streams;
using namespace Windows::UI::Xaml::Media::Imaging;

namespace
{
    constexpr uint32_t BannerOffsetPointer = 0x68;
    constexpr uint32_t BannerIconOffset = 0x20;
    constexpr size_t IconTileBytes = 512;
    constexpr size_t PaletteBytes = 32;
    constexpr int IconSize = 32;

    std::vector<uint8_t> DecodeIconBgra(uint8_t const* iconData, uint8_t const* palData)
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

// Reads only the 4-byte banner offset and 544-byte icon/palette (not the whole ROM).
task<WriteableBitmap^> ExtractNdsIconAsync(StorageFile^ file)
{
    if (!file)
        return task_from_result<WriteableBitmap^>(nullptr);

    return create_task(file->OpenReadAsync()).then([](IRandomAccessStreamWithContentType^ stream) -> task<std::vector<uint8_t>>
    {
        if (!stream || stream->Size < BannerOffsetPointer + 4)
            return task_from_result(std::vector<uint8_t>());

        uint64_t fileSize = stream->Size;
        stream->Seek(BannerOffsetPointer);
        auto headerReader = ref new DataReader(stream);
        headerReader->ByteOrder = ByteOrder::LittleEndian;

        return create_task(headerReader->LoadAsync(4)).then([stream, headerReader, fileSize](uint32_t loaded) -> task<std::vector<uint8_t>>
        {
            if (loaded < 4)
            {
                headerReader->DetachStream();
                return task_from_result(std::vector<uint8_t>());
            }

            uint32_t bannerOffset = headerReader->ReadUInt32();
            headerReader->DetachStream();

            const uint32_t needed = static_cast<uint32_t>(IconTileBytes + PaletteBytes);
            uint64_t iconPos = static_cast<uint64_t>(bannerOffset) + BannerIconOffset;
            if (bannerOffset == 0 || iconPos + needed > fileSize)
                return task_from_result(std::vector<uint8_t>());

            stream->Seek(iconPos);
            auto iconReader = ref new DataReader(stream);
            return create_task(iconReader->LoadAsync(needed)).then([iconReader, needed](uint32_t got) -> std::vector<uint8_t>
            {
                if (got < needed)
                {
                    iconReader->DetachStream();
                    return std::vector<uint8_t>();
                }
                std::vector<uint8_t> raw(needed);
                iconReader->ReadBytes(ArrayReference<uint8_t>(raw.data(), needed));
                iconReader->DetachStream();
                return DecodeIconBgra(raw.data(), raw.data() + IconTileBytes);
            });
        });
    }).then([](task<std::vector<uint8_t>> t) -> WriteableBitmap^
    {
        // WriteableBitmap is a XAML object, so it is created on the UI thread.
        try
        {
            std::vector<uint8_t> bgra = t.get();
            if (bgra.empty())
                return nullptr;
            WriteableBitmap^ bitmap = ref new WriteableBitmap(IconSize, IconSize);
            CopyToWriteableBitmap(bitmap, bgra.data(), bgra.size());
            return bitmap;
        }
        catch (...)
        {
            return nullptr;
        }
    }, task_continuation_context::use_current());
}
