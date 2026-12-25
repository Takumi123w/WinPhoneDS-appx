#pragma once

#include "pch.h"
#include <windows.storage.streams.h>

// Raw byte access to a WinRT IBuffer (the interface is not part of the C++/WinRT projection).
struct __declspec(uuid("905a0fef-bc53-11df-8c49-001e4fc686da")) IBufferByteAccess : ::IUnknown
{
    virtual HRESULT __stdcall Buffer(uint8_t** value) = 0;
};

// Writes raw BGRA pixels into a XAML WriteableBitmap without any managed code.
inline void CopyToWriteableBitmap(
    winrt::Windows::UI::Xaml::Media::Imaging::WriteableBitmap const& bitmap,
    void const* pixels,
    size_t byteCount)
{
    if (!bitmap || !pixels || byteCount == 0)
        return;

    auto buffer = bitmap.PixelBuffer();
    if (buffer.Capacity() < byteCount)
        return;

    winrt::com_ptr<IBufferByteAccess> byteAccess;
    winrt::check_hresult(winrt::get_abi(buffer)->QueryInterface(IID_PPV_ARGS(byteAccess.put())));
    uint8_t* dst = nullptr;
    winrt::check_hresult(byteAccess->Buffer(&dst));
    std::memcpy(dst, pixels, byteCount);
    bitmap.Invalidate();
}

// Writes a byte buffer into a WinRT IBuffer used by MediaStreamSample / AudioFrame.
inline void CopyToBuffer(
    winrt::Windows::Storage::Streams::IBuffer const& buffer,
    void const* pixels,
    size_t byteCount)
{
    if (!buffer || !pixels || byteCount == 0)
        return;

    winrt::com_ptr<IBufferByteAccess> byteAccess;
    winrt::check_hresult(winrt::get_abi(buffer)->QueryInterface(IID_PPV_ARGS(byteAccess.put())));
    uint8_t* dst = nullptr;
    winrt::check_hresult(byteAccess->Buffer(&dst));
    std::memcpy(dst, pixels, byteCount);
    buffer.Length(static_cast<uint32_t>(byteCount));
}
