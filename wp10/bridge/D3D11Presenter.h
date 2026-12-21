#pragma once

#include <cstdint>
#include <cstring>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <windows.ui.xaml.media.dxinterop.h>
#include <wrl/client.h>

// Lightweight Direct3D 11 presenter for Windows 10 Mobile (SwapChainPanel).
// Keeps emulation + 3D software rasterization on CPU worker threads while
// offloading framebuffer upload, scaling, and composition to the GPU.
class D3D11Presenter
{
public:
    static constexpr UINT Width = 256;
    static constexpr UINT Height = 384;
    static constexpr UINT ScreenHeight = 192;

    bool Init(IUnknown* swapChainPanelUnknown)
    {
        Shutdown();
        if (!swapChainPanelUnknown)
            return false;

        HRESULT hr = swapChainPanelUnknown->QueryInterface(IID_PPV_ARGS(&m_panelNative));
        if (FAILED(hr))
            return false;

        const D3D_FEATURE_LEVEL featureLevels[] = {
            D3D_FEATURE_LEVEL_11_1,
            D3D_FEATURE_LEVEL_11_0,
            D3D_FEATURE_LEVEL_10_1,
            D3D_FEATURE_LEVEL_10_0,
            D3D_FEATURE_LEVEL_9_3
        };
        const UINT createFlags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        D3D_FEATURE_LEVEL createdLevel = D3D_FEATURE_LEVEL_9_3;

        hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createFlags,
            featureLevels, ARRAYSIZE(featureLevels), D3D11_SDK_VERSION,
            &m_device, &createdLevel, &m_context);
        if (FAILED(hr))
        {
            Shutdown();
            return false;
        }

        Microsoft::WRL::ComPtr<IDXGIDevice1> dxgiDevice;
        hr = m_device.As(&dxgiDevice);
        if (FAILED(hr))
        {
            Shutdown();
            return false;
        }
        dxgiDevice->SetMaximumFrameLatency(1);

        Microsoft::WRL::ComPtr<IDXGIAdapter> dxgiAdapter;
        hr = dxgiDevice->GetAdapter(&dxgiAdapter);
        if (FAILED(hr))
        {
            Shutdown();
            return false;
        }

        Microsoft::WRL::ComPtr<IDXGIFactory2> dxgiFactory;
        hr = dxgiAdapter->GetParent(IID_PPV_ARGS(&dxgiFactory));
        if (FAILED(hr))
        {
            Shutdown();
            return false;
        }

        DXGI_SWAP_CHAIN_DESC1 scDesc = {};
        scDesc.Width = Width;
        scDesc.Height = Height;
        scDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        scDesc.Stereo = FALSE;
        scDesc.SampleDesc.Count = 1;
        scDesc.SampleDesc.Quality = 0;
        scDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scDesc.BufferCount = 2;
        scDesc.Scaling = DXGI_SCALING_STRETCH;
        scDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        scDesc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

        hr = dxgiFactory->CreateSwapChainForComposition(m_device.Get(), &scDesc, nullptr, &m_swapChain);
        if (FAILED(hr))
        {
            Shutdown();
            return false;
        }

        hr = m_swapChain->GetBuffer(0, IID_PPV_ARGS(&m_backBuffer));
        if (FAILED(hr))
        {
            Shutdown();
            return false;
        }

        D3D11_TEXTURE2D_DESC texDesc = {};
        texDesc.Width = Width;
        texDesc.Height = Height;
        texDesc.MipLevels = 1;
        texDesc.ArraySize = 1;
        texDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        texDesc.SampleDesc.Count = 1;
        texDesc.SampleDesc.Quality = 0;
        texDesc.Usage = D3D11_USAGE_STAGING;
        texDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

        hr = m_device->CreateTexture2D(&texDesc, nullptr, &m_staging);
        if (FAILED(hr))
        {
            Shutdown();
            return false;
        }

        hr = m_panelNative->SetSwapChain(m_swapChain.Get());
        if (FAILED(hr))
        {
            Shutdown();
            return false;
        }

        m_swapChain.As(&m_swapChain2);
        m_initialized = true;
        ApplyMatrixTransform();
        return true;
    }

    void SetPanelSize(float widthDip, float heightDip)
    {
        if (widthDip <= 0.0f || heightDip <= 0.0f)
            return;
        m_panelWidthDip = widthDip;
        m_panelHeightDip = heightDip;
        ApplyMatrixTransform();
    }

    bool Present(const uint32_t* top, const uint32_t* bottom)
    {
        if (!m_initialized || !m_context || !m_staging || !m_backBuffer || !m_swapChain)
            return false;

        D3D11_MAPPED_SUBRESOURCE mapped = {};
        HRESULT hr = m_context->Map(m_staging.Get(), 0, D3D11_MAP_WRITE, 0, &mapped);
        if (FAILED(hr))
            return false;

        const size_t rowBytes = Width * sizeof(uint32_t);
        uint8_t* dst = static_cast<uint8_t*>(mapped.pData);

        if (mapped.RowPitch == rowBytes)
        {
            if (top) std::memcpy(dst, top, rowBytes * ScreenHeight);
            else std::memset(dst, 0, rowBytes * ScreenHeight);
            uint8_t* dstBottom = dst + rowBytes * ScreenHeight;
            if (bottom) std::memcpy(dstBottom, bottom, rowBytes * ScreenHeight);
            else std::memset(dstBottom, 0, rowBytes * ScreenHeight);
        }
        else
        {
            for (UINT y = 0; y < ScreenHeight; ++y)
            {
                uint8_t* row = dst + static_cast<size_t>(y) * mapped.RowPitch;
                if (top) std::memcpy(row, top + y * Width, rowBytes);
                else std::memset(row, 0, rowBytes);
            }
            for (UINT y = 0; y < ScreenHeight; ++y)
            {
                uint8_t* row = dst + static_cast<size_t>(ScreenHeight + y) * mapped.RowPitch;
                if (bottom) std::memcpy(row, bottom + y * Width, rowBytes);
                else std::memset(row, 0, rowBytes);
            }
        }

        m_context->Unmap(m_staging.Get(), 0);
        m_context->CopyResource(m_backBuffer.Get(), m_staging.Get());
        hr = m_swapChain->Present(0, 0);
        return SUCCEEDED(hr);
    }

    void Shutdown()
    {
        if (m_panelNative)
            m_panelNative->SetSwapChain(nullptr);
        m_staging.Reset();
        m_backBuffer.Reset();
        m_swapChain2.Reset();
        m_swapChain.Reset();
        m_context.Reset();
        m_device.Reset();
        m_panelNative.Reset();
        m_initialized = false;
    }

    bool IsInitialized() const { return m_initialized; }

private:
    void ApplyMatrixTransform()
    {
        if (!m_initialized || !m_swapChain2 || m_panelWidthDip <= 0.0f || m_panelHeightDip <= 0.0f)
            return;

        DXGI_MATRIX_3X2_F scale = {};
        scale._11 = m_panelWidthDip / static_cast<float>(Width);
        scale._22 = m_panelHeightDip / static_cast<float>(Height);
        m_swapChain2->SetMatrixTransform(&scale);
    }

    bool m_initialized = false;
    float m_panelWidthDip = 0.0f;
    float m_panelHeightDip = 0.0f;
    Microsoft::WRL::ComPtr<ISwapChainPanelNative> m_panelNative;
    Microsoft::WRL::ComPtr<ID3D11Device> m_device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_context;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> m_swapChain;
    Microsoft::WRL::ComPtr<IDXGISwapChain2> m_swapChain2;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_backBuffer;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_staging;
};
