// C API used by the Windows Phone app (C# P/Invoke) to run melonDS.
// Uses the core's built-in FreeBIOS and generated firmware, so no Nintendo files are needed.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include "NDS.h"
#include "Args.h"
#include "NDSCart.h"
#include "GPU.h"
#include "GPU3D_Soft.h"
#ifdef OGLRENDERER_ENABLED
#include "GPU3D_OpenGL.h"
#endif
#include "SPU.h"
#include "BridgeState.h"
#include "D3D11Presenter.h"
#include "AnglePresenter.h"
#ifdef JIT_ENABLED
#include "ARMJIT_Global.h"
#endif

using namespace melonDS;

namespace BridgeState
{
std::string SaveName = "game";
}

namespace
{
std::unique_ptr<NDS> g_nds;
std::mutex g_audioMutex;
D3D11Presenter g_gpuPresenter;
AnglePresenter g_anglePresenter;
int g_renderMode = 1; // 0=CPU, 1=CPU+GPU (D3D11), 2=GPU (ANGLE)
bool g_glRendererActive = false;
unsigned long long g_frames = 0;
int g_audioSampleRate = 48000;
int g_audioInterpolation = 0; // 0=None, 1=Linear, 2=Cosine, 3=Cubic, 4=SNESGaussian

int SanitizeSampleRate(int rate)
{
    if (rate == 22050 || rate == 32768 || rate == 44100 || rate == 48000)
        return rate;
    return 48000;
}

AudioInterpolation SanitizeInterpolation(int interp)
{
    switch (interp)
    {
    case 1: return AudioInterpolation::Linear;
    case 2: return AudioInterpolation::Cosine;
    case 3: return AudioInterpolation::Cubic;
    case 4: return AudioInterpolation::SNESGaussian;
    default: return AudioInterpolation::None;
    }
}

// melonDS key bits are active-low: 0xFFF means every key is released.
// Standard mapping: 0=A 1=B 2=Select 3=Start 4=Right 5=Left 6=Up 7=Down 8=R 9=L.
u32 g_keyMask = 0xFFF;

// WP10M always requests JIT at boot. If the OS refuses executable memory, the
// probe in mel_boot_rom falls back to the interpreter for safety.
bool g_jitEnabled = true;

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


extern "C"
{

__declspec(dllexport) void mel_shutdown();

// Set the base name of the save file for the ROM about to be booted. Keeps saves
// of different games separate; invalid filename characters become underscores.
__declspec(dllexport) void mel_set_save_name(const char* name)
{
    std::string n = name ? name : "game";
    for (char& c : n)
    {
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
            c == '"' || c == '<' || c == '>' || c == '|')
            c = '_';
    }
    if (n.empty()) n = "game";
    if (n.size() > 64) n.resize(64);
    BridgeState::SaveName = std::move(n);
}

__declspec(dllexport) int mel_boot_rom(const char* romPath)
{
    {
        std::lock_guard<std::mutex> lock(g_audioMutex);
        g_nds.reset();
    }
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

    if (len > 0x40000000)
    {
        fclose(f);
        Platform::Log(Platform::Error, "boot: ROM too large (%ld bytes)", len);
        return 2;
    }

    auto data = std::make_unique<u8[]>(static_cast<size_t>(len));
    size_t got = fread(data.get(), 1, static_cast<u32>(len), f);
    fclose(f);
    if (got != static_cast<u32>(len))
    {
        Platform::Log(Platform::Error, "boot: short read %zu of %ld", got, len);
        return 2;
    }

    // Load this game's save data, if any, so the cart starts from the last session.
    std::unique_ptr<u8[]> sram;
    u32 sramLen = 0;
    std::string savPath = Platform::GetLocalFilePath(BridgeState::SaveName + ".sav");
    FILE* sf = nullptr;
    if (fopen_s(&sf, savPath.c_str(), "rb") == 0 && sf)
    {
        if (fseek(sf, 0, SEEK_END) == 0)
        {
            long sl = ftell(sf);
            if (sl > 0 && sl <= 0x400000)
            {
                fseek(sf, 0, SEEK_SET);
                sram = std::make_unique<u8[]>(static_cast<size_t>(sl));
                sramLen = static_cast<u32>(fread(sram.get(), 1, static_cast<size_t>(sl), sf));
                Platform::Log(Platform::Info, "boot: loaded %u bytes of save data", sramLen);
            }
        }
        fclose(sf);
    }

    NDSCart::NDSCartArgs cartargs;
    cartargs.SRAM = std::move(sram);
    cartargs.SRAMLength = sramLen;

    NDSArgs args {
        .Interpolation = SanitizeInterpolation(g_audioInterpolation),
        .OutputSampleRate = static_cast<double>(g_audioSampleRate),
    };
#ifdef JIT_ENABLED
    // Always use JIT, but verify the AppContainer granted an executable mapping.
    // If it didn't, fall back to the interpreter rather than crashing on a
    // null code pointer.
    void* probe = ARMJIT_Global::AllocateCodeMem();
    if (probe)
    {
        ARMJIT_Global::FreeCodeMem(probe);
        g_jitEnabled = true;
        if (args.JIT)
            args.JIT->FastMemory = false;
        Platform::Log(Platform::Info, "boot: JIT enabled (A32 backend)");
    }
    else
    {
        g_jitEnabled = false;
        args.JIT = std::nullopt;
        Platform::Log(Platform::Error, "boot: JIT unavailable (no executable memory); using interpreter");
    }
#else
    g_jitEnabled = false;
    args.JIT = std::nullopt;
    Platform::Log(Platform::Error, "boot: this DLL has no JIT backend compiled in");
#endif
    auto nds = std::make_unique<NDS>(std::move(args), nullptr);
    g_glRendererActive = false;
    SoftRenderer* softPtr = nullptr;

#ifdef OGLRENDERER_ENABLED
    if (g_renderMode == 2 && g_anglePresenter.IsInitialized() && g_anglePresenter.MakeCurrent())
    {
        auto glRenderer = GLRenderer::New();
        if (glRenderer)
        {
            glRenderer->SetScaleFactor(1);
            glRenderer->SetBetterPolygons(false);
            nds->GPU.SetRenderer3D(std::move(glRenderer));
            g_glRendererActive = true;
            Platform::Log(Platform::Info, "boot: ANGLE GLRenderer enabled (GLES %d.%d)",
                g_anglePresenter.GlesMajor(), g_anglePresenter.GlesMinor());
        }
        else
        {
            Platform::Log(Platform::Warn, "boot: GLRenderer::New() failed on ANGLE; falling back to SoftRenderer");
        }
    }
#endif

    if (!g_glRendererActive)
    {
        auto renderer = std::make_unique<SoftRenderer>();
        softPtr = renderer.get();
        nds->GPU.SetRenderer3D(std::move(renderer));
    }

    {
        std::lock_guard<std::mutex> lock(g_audioMutex);
        g_nds = std::move(nds);
    }
    Platform::Log(Platform::Info, "boot: core created (%s renderer, FreeBIOS, %s)",
        g_glRendererActive ? "ANGLE OpenGL" : "software",
        g_jitEnabled ? "JIT requested" : "interpreter");

    // Match the Android frontend's boot order: reset the console before inserting
    // the cartridge, then set up direct boot and start.
    g_nds->Reset();
    if (softPtr)
    {
        // Run the 3D software rasterizer on a dedicated worker thread so it overlaps
        // with ARM9/ARM7/2D emulation on multi-core Windows 10 Mobile devices.
        softPtr->SetThreaded(true, g_nds->GPU);
        Platform::Log(Platform::Info, "boot: threaded 3D software renderer enabled");
    }

    auto cart = NDSCart::ParseROM(std::move(data), static_cast<u32>(len), nullptr, std::move(cartargs));
    if (!cart)
    {
        Platform::Log(Platform::Error, "boot: ParseROM failed (not a valid NDS ROM?)");
        std::lock_guard<std::mutex> lock(g_audioMutex);
        g_nds.reset();
        return 3;
    }
    Platform::Log(Platform::Info, "boot: cartridge parsed");
    g_nds->NDSCartSlot.SetCart(std::move(cart));

    // FreeBIOS cannot boot the generated firmware ("NDS::NeedsDirectBoot()" returns
    // true for this configuration). Without direct boot the ARM9/ARM7 never jump to
    // the game entry points, the displays stay powered off, and the white framebuffer
    // left by GPU::Reset() is shown forever. The Android frontend does the same in
    // MelonInstance::start(), so do it here before Start().
    if (g_nds->NeedsDirectBoot())
    {
        Platform::Log(Platform::Info, "boot: setting up direct boot (FreeBIOS cannot boot firmware)");
        g_nds->SetupDirectBoot("");
    }

    // Reset() restores the default key state; reapply whatever the on-screen
    // controls are currently holding down.
    g_nds->SetKeyMask(g_keyMask);

    g_nds->Start();
    Platform::Log(Platform::Info, "boot: emulator started");
    return 0;
}

__declspec(dllexport) void mel_run_frame()
{
    if (!g_nds) return;
#ifdef OGLRENDERER_ENABLED
    if (g_glRendererActive && g_anglePresenter.IsInitialized())
        g_anglePresenter.MakeCurrent();
#endif
    g_nds->RunFrame();
    ++g_frames;
    if (g_frames == 1 || g_frames % 600 == 0)
    {
        Platform::Log(Platform::Info, "frame %llu done", g_frames);
        LogPixelStats(g_frames);
    }
}

// Copies both screens: dst must hold 256*384 u32 pixels (top screen first, then bottom).
// The soft renderer stores 0xAARRGGBB, i.e. BGRA bytes in memory, which is exactly
// the layout of a Bgra8 WriteableBitmap, so a straight memcpy is correct.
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

__declspec(dllexport) void mel_set_render_mode(int mode)
{
    if (mode < 0 || mode > 2) mode = 1;
    g_renderMode = mode;
    Platform::Log(Platform::Info, "gpu: render mode set to %d", g_renderMode);
}

// Writes one line from the app into the native melonDS log.
__declspec(dllexport) void mel_log_app(const char* msg)
{
    Platform::Log(Platform::Error, "app: %s", msg ? msg : "");
}

__declspec(dllexport) int mel_gpu_init(void* swapChainPanel)
{
    IUnknown* panel = static_cast<IUnknown*>(swapChainPanel);
    if (g_renderMode == 2)
    {
        g_gpuPresenter.Shutdown();
        bool ok = g_anglePresenter.Init(panel);
        Platform::Log(ok ? Platform::Info : Platform::Warn,
            "gpu: ANGLE presenter init %s", ok ? "succeeded" : "failed");
        if (ok)
        {
#ifdef OGLRENDERER_ENABLED
            // ANGLE was explicitly selected, so the 3D renderer must be OpenGL too.
            // Upgrade an already-booted core to GLRenderer; failure is an error.
            if (g_nds && !g_glRendererActive)
            {
                bool upgraded = false;
                if (g_anglePresenter.MakeCurrent())
                {
                    auto glRenderer = GLRenderer::New();
                    if (glRenderer)
                    {
                        glRenderer->SetScaleFactor(1);
                        glRenderer->SetBetterPolygons(false);
                        g_nds->GPU.SetRenderer3D(std::move(glRenderer));
                        g_glRendererActive = true;
                        upgraded = true;
                        Platform::Log(Platform::Info, "gpu: switched active core to ANGLE GLRenderer");
                    }
                }
                if (!upgraded)
                {
                    Platform::Log(Platform::Error, "gpu: ANGLE selected but GLRenderer could not start");
                    g_anglePresenter.Shutdown();
                    return 0;
                }
            }
#endif
            return 1;
        }
        // ANGLE was explicitly selected: do not silently fall back to D3D11 or CPU.
        Platform::Log(Platform::Error, "gpu: ANGLE selected but presenter failed to start");
        return 0;
    }

    g_anglePresenter.Shutdown();
    bool ok = g_gpuPresenter.Init(panel);
    Platform::Log(ok ? Platform::Info : Platform::Warn,
        "gpu: Direct3D 11 presenter init %s", ok ? "succeeded" : "failed");
    return ok ? 1 : 0;
}

__declspec(dllexport) void mel_gpu_set_size(float widthDip, float heightDip)
{
    if (g_anglePresenter.IsInitialized())
        g_anglePresenter.SetPanelSize(widthDip, heightDip);
    g_gpuPresenter.SetPanelSize(widthDip, heightDip);
}

__declspec(dllexport) int mel_gpu_present()
{
    if (g_anglePresenter.IsInitialized())
    {
        if (!g_nds)
            return g_anglePresenter.PresentCpuFrame(nullptr, nullptr) ? 1 : 0;

        int front = g_nds->GPU.FrontBuffer;
#ifdef OGLRENDERER_ENABLED
        if (g_glRendererActive)
        {
            if (!g_anglePresenter.MakeCurrent())
                return 0;
            glActiveTexture(GL_TEXTURE0);
            g_nds->GPU.GetRenderer3D().BindOutputTexture(front);
            return g_anglePresenter.PresentBoundTexture(false, true) ? 1 : 0;
        }
#endif
        auto& top = g_nds->GPU.Framebuffer[front][0];
        auto& bottom = g_nds->GPU.Framebuffer[front][1];
        return g_anglePresenter.PresentCpuFrame(top.get(), bottom.get()) ? 1 : 0;
    }

    if (!g_gpuPresenter.IsInitialized())
        return 0;
    if (!g_nds)
        return g_gpuPresenter.Present(nullptr, nullptr) ? 1 : 0;

    int front = g_nds->GPU.FrontBuffer;
    auto& top = g_nds->GPU.Framebuffer[front][0];
    auto& bottom = g_nds->GPU.Framebuffer[front][1];
    return g_gpuPresenter.Present(top.get(), bottom.get()) ? 1 : 0;
}

__declspec(dllexport) void mel_gpu_shutdown()
{
#ifdef OGLRENDERER_ENABLED
    if (g_nds && g_glRendererActive)
    {
        auto renderer = std::make_unique<SoftRenderer>();
        SoftRenderer* softPtr = renderer.get();
        g_nds->GPU.SetRenderer3D(std::move(renderer));
        softPtr->SetThreaded(true, g_nds->GPU);
        g_glRendererActive = false;
    }
#endif
    g_anglePresenter.Shutdown();
    g_gpuPresenter.Shutdown();
}

__declspec(dllexport) void mel_shutdown()
{
    std::lock_guard<std::mutex> lock(g_audioMutex);
    if (g_nds) Platform::Log(Platform::Info, "shutdown after %llu frames", g_frames);
    g_glRendererActive = false;
    g_nds.reset();
}

// Configure output sample rate (22050, 32768, 44100, 48000) and SPU interpolation (0..4).
__declspec(dllexport) void mel_set_audio_quality(int sampleRate, int interpolation)
{
    std::lock_guard<std::mutex> lock(g_audioMutex);
    g_audioSampleRate = SanitizeSampleRate(sampleRate);
    g_audioInterpolation = (interpolation >= 0 && interpolation <= 4) ? interpolation : 0;
    if (g_nds)
    {
        g_nds->SPU.SetOutputSampleRate(static_cast<double>(g_audioSampleRate));
        g_nds->SPU.SetInterpolation(SanitizeInterpolation(g_audioInterpolation));
    }
}

// Output sample rate configured in NDSArgs (default 48000 Hz stereo 16-bit PCM).
__declspec(dllexport) int mel_get_audio_sample_rate()
{
    std::lock_guard<std::mutex> lock(g_audioMutex);
    return g_audioSampleRate;
}

// Number of stereo frames currently waiting in the SPU output buffer.
__declspec(dllexport) int mel_get_audio_size()
{
    std::lock_guard<std::mutex> lock(g_audioMutex);
    return g_nds ? g_nds->SPU.GetOutputSize() : 0;
}

// Reads up to maxSamples interleaved stereo 16-bit frames (2 * maxSamples int16 values).
// Returns the number of stereo frames actually written to dst.
__declspec(dllexport) int mel_read_audio(int16_t* dst, int maxSamples)
{
    if (!dst || maxSamples <= 0) return 0;
    std::lock_guard<std::mutex> lock(g_audioMutex);
    if (!g_nds) return 0;
    return g_nds->SPU.ReadOutput(dst, maxSamples);
}

// Press/release a DS button. key uses the same indices as the Android frontend.
__declspec(dllexport) void mel_set_key(int key, int pressed)
{
    if (key < 0 || key > 11) return;
    if (pressed) g_keyMask &= ~(1u << key);
    else g_keyMask |= (1u << key);
    Platform::Log(Platform::Debug, "key %d %s -> mask %03X", key, pressed ? "down" : "up", g_keyMask);
    if (g_nds) g_nds->SetKeyMask(g_keyMask);
}

// Touch the bottom screen at DS coordinates (x: 0..255, y: 0..191).
__declspec(dllexport) void mel_set_touch(int x, int y, int pressed)
{
    if (!g_nds) return;
    if (!pressed)
    {
        g_nds->ReleaseScreen();
        return;
    }
    if (x < 0) x = 0;
    if (x > 255) x = 255;
    if (y < 0) y = 0;
    if (y > 191) y = 191;
    g_nds->TouchScreen(static_cast<u16>(x), static_cast<u16>(y));
}

} // extern "C"
