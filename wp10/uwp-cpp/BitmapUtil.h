#pragma once

#include "pch.h"

// Writes raw BGRA pixels into a XAML WriteableBitmap without any managed code.
inline void CopyToWriteableBitmap(
    Windows::UI::Xaml::Media::Imaging::WriteableBitmap^ bitmap,
    void const* pixels,
    size_t byteCount)
{
    if (!bitmap || !pixels || byteCount == 0)
        return;

    auto buffer = bitmap->PixelBuffer;
    if (buffer->Capacity < byteCount)
        return;

    Microsoft::WRL::ComPtr<IBufferByteAccess> byteAccess;
    reinterpret_cast<IUnknown*>(buffer)->QueryInterface(IID_PPV_ARGS(&byteAccess));
    uint8_t* dst = nullptr;
    byteAccess->Buffer(&dst);
    std::memcpy(dst, pixels, byteCount);
    bitmap->Invalidate();
}

// Writes a byte buffer into a WinRT IBuffer used by MediaStreamSample / AudioFrame.
inline void CopyToBuffer(
    Windows::Storage::Streams::IBuffer^ buffer,
    void const* pixels,
    size_t byteCount)
{
    if (!buffer || !pixels || byteCount == 0)
        return;

    Microsoft::WRL::ComPtr<IBufferByteAccess> byteAccess;
    reinterpret_cast<IUnknown*>(buffer)->QueryInterface(IID_PPV_ARGS(&byteAccess));
    uint8_t* dst = nullptr;
    byteAccess->Buffer(&dst);
    std::memcpy(dst, pixels, byteCount);
    buffer->Length = static_cast<uint32_t>(byteCount);
}
