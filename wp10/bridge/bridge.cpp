// C API used by the Windows Phone app (C# P/Invoke) to run melonDS.
// Uses the core's built-in FreeBIOS and generated firmware, so no Nintendo files are needed.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include "NDS.h"
#include "Args.h"
#include "NDSCart.h"
#include "GPU.h"
#include "GPU3D_Soft.h"

using namespace melonDS;

namespace
{
unsigned long long g_frames = 0;

// Logs how many pixels of the current front buffer are white, black or other colours,
// to tell a blank/white emulator output apart from a display problem.
void LogPixelStats(unsigned long long frame)
{
    if (!g_nds) return;
    int front = g_nds->GPU.FrontBuffer;
    for (int screen = 0; screen < 2; screen++)
    {
        auto& fb = g_nds->GPU.Framebuffer[front][screen];
        if (!fb)
        {
            Platform::Log(Platform::Warn, "frame %llu screen %d: framebuffer is null", frame, screen);
            continue;
        }
        unsigned white = 0, black = 0, other = 0;
        u32 sample = 0;
        for (int i = 0; i < 256 * 192; i++)
        {
            u32 px = fb[i];
            if (i == 0) sample = px;
            if (px == 0xFFFFFFFF) white++;
            else if ((px & 0x00FFFFFF) == 0) black++;
            else other++;
        }
        Platform::Log(Platform::Info, "frame %llu screen %d: white=%u black=%u other=%u first=%08X front=%d",
            frame, screen, white, black, other, sample, front);
    }
}
}

namespace
{
std::unique_ptr<NDS> g_nds;
}

extern "C"
{

__declspec(dllexport) void mel_shutdown();

__declspec(dllexport) int mel_boot_rom(const char* romPath)
{
    g_nds.reset();
    g_frames = 0;
    Platform::Log(Platform::Info, "boot: rom=%s", romPath ? romPath : "(null)");

    FILE* f = nullptr;
    if (!romPath || fopen_s(&f, romPath, "rb") != 0 || !f)
    {
        Platform::Log(Platform::Error, "boot: cannot open ROM file");
        return 1;
    }

    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (len <= 0)
    {
        fclose(f);
        Platform::Log(Platform::Error, "boot: ROM file empty (len=%ld)", len);
        return 2;
    }
    Platform::Log(Platform::Info, "boot: ROM size %ld bytes", len);

    auto data = std::make_unique<u8[]>(static_cast<size_t>(len));
    size_t got = fread(data.get(), 1, static_cast<size_t>(len), f);
    fclose(f);
    if (got != static_cast<size_t>(len))
    {
        Platform::Log(Platform::Error, "boot: short read %zu of %ld", got, len);
        return 2;
    }

    NDSArgs args {
        .JIT = std::nullopt, // no JIT in this build (interpreter only)
    };
    g_nds = std::make_unique<NDS>(std::move(args), nullptr);
    g_nds->GPU.SetRenderer3D(std::make_unique<SoftRenderer>());
    Platform::Log(Platform::Info, "boot: core created (interpreter, software renderer, FreeBIOS)");

    auto cart = NDSCart::ParseROM(std::move(data), static_cast<u32>(len), nullptr, std::nullopt);
    if (!cart)
    {
        Platform::Log(Platform::Error, "boot: ParseROM failed (not a valid NDS ROM?)");
        g_nds.reset();
        return 3;
    }
    Platform::Log(Platform::Info, "boot: cartridge parsed");
    g_nds->NDSCartSlot.SetCart(std::move(cart));
    g_nds->Reset();
    g_nds->Start();
    Platform::Log(Platform::Info, "boot: emulator started");
    return 0;
}

__declspec(dllexport) void mel_run_frame()
{
    if (!g_nds) return;
    g_nds->RunFrame();
    ++g_frames;
    if (g_frames == 1 || g_frames % 600 == 0)
    {
        Platform::Log(Platform::Info, "frame %llu done", g_frames);
        LogPixelStats(g_frames);
    }
}

// Copies both screens: dst must hold 256*384 u32 pixels (top screen first, then bottom).
// Pixels are 0xFFRRGGBB in memory order BGRA, matching a Bgra8 WriteableBitmap.
__declspec(dllexport) void mel_copy_frame(uint32_t* dst)
{
    const size_t screenPixels = 256 * 192;
    if (!g_nds)
    {
        memset(dst, 0, screenPixels * 2 * sizeof(uint32_t));
        return;
    }
    int front = g_nds->GPU.FrontBuffer;
    auto& top = g_nds->GPU.Framebuffer[front][0];
    auto& bottom = g_nds->GPU.Framebuffer[front][1];
    if (top) memcpy(dst, top.get(), screenPixels * sizeof(uint32_t));
    else memset(dst, 0, screenPixels * sizeof(uint32_t));
    if (bottom) memcpy(dst + screenPixels, bottom.get(), screenPixels * sizeof(uint32_t));
    else memset(dst + screenPixels, 0, screenPixels * sizeof(uint32_t));
}

__declspec(dllexport) void mel_shutdown()
{
    if (g_nds) Platform::Log(Platform::Info, "shutdown after %llu frames", g_frames);
    g_nds.reset();
}

} // extern "C"
