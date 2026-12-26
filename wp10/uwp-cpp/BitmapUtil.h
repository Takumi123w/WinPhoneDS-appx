#pragma once

#include "pch.h"

// Raw byte access to a C++/CX IBuffer^ (same IID as the Windows SDK's robuffer.h interface).
MIDL_INTERFACE("905a0fef-bc53-11df-8c49-001e4fc686da")
IBufferByteAccessCx : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Buffer(uint8_t** value) = 0;
};

// Returns the writable data pointer behind an IBuffer, or nullptr on failure.
inline uint8_t* BufferData(Windows::Storage::Streams::IBuffer^ buffer)
{
    if (!buffer)
        return nullptr;

    IBufferByteAccessCx* access = nullptr;
    IUnknown* unk = reinterpret_cast<IUnknown*>(buffer);
    if (FAILED(unk->QueryInterface(__uuidof(IBufferByteAccessCx), reinterpret_cast<void**>(&access))) || !access)
        return nullptr;

    uint8_t* data = nullptr;
    access->Buffer(&data);
    access->Release();
    return data;
}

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

    uint8_t* dst = BufferData(buffer);
    if (!dst)
        return;
    std::memcpy(dst, pixels, byteCount);
    bitmap->Invalidate();
}

// Writes a byte buffer into a C++/CX IBuffer^ used by MediaStreamSample / AudioFrame.
inline void CopyToBuffer(
    Windows::Storage::Streams::IBuffer^ buffer,
    void const* pixels,
    size_t byteCount)
{
    if (!buffer || !pixels || byteCount == 0)
        return;

    uint8_t* dst = BufferData(buffer);
    if (!dst)
        return;
    std::memcpy(dst, pixels, byteCount);
    buffer->Length = static_cast<uint32_t>(byteCount);
}
