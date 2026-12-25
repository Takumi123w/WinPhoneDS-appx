#pragma once

#include "pch.h"

// Global preferences backed by ApplicationData::LocalSettings.
// Shared by MainPage and SettingsPage so both stay in sync.
namespace AppSettings
{
    constexpr wchar_t const* RenderModeKey = L"app_render_mode";
    constexpr wchar_t const* PerfOverlayKey = L"app_perf_overlay";
    constexpr wchar_t const* ShowKeypadDefaultKey = L"app_show_keypad_default";
    constexpr wchar_t const* AudioEnabledKey = L"app_audio_enabled";
    constexpr wchar_t const* AudioModeKey = L"app_audio_mode";
    constexpr wchar_t const* AudioSyncKey = L"app_audio_sync";
    constexpr wchar_t const* AudioLatencyMsKey = L"app_audio_latency_ms";
    constexpr wchar_t const* AudioSampleRateKey = L"app_audio_sample_rate";
    constexpr wchar_t const* AudioInterpKey = L"app_audio_interpolation";
    constexpr wchar_t const* RecentRomsKey = L"RecentROMs";

    constexpr wchar_t const* RenderModeCpu = L"cpu";
    constexpr wchar_t const* RenderModeCpuGpu = L"cpu_gpu";
    constexpr wchar_t const* RenderModeAngle = L"angle";
    constexpr wchar_t const* AudioModeMss = L"mss";
    constexpr wchar_t const* AudioModeGraph = L"audiograph";

    constexpr wchar_t const* RomKeypadPrefix = L"rom_keypad_";
    constexpr wchar_t const* RomFrameskipPrefix = L"rom_frameskip_";

    constexpr int FrameskipDynamic = -1;
    constexpr int MaxDynamicSkip = 4;
    constexpr int DefaultAudioLatencyMs = 50;
    constexpr int DefaultAudioSampleRate = 48000;
    constexpr int DefaultAudioInterp = 0;

    bool GetBool(wchar_t const* key, bool defaultValue);
    void SetBool(wchar_t const* key, bool value);
    int32_t GetInt(wchar_t const* key, int32_t defaultValue);
    void SetInt(wchar_t const* key, int32_t value);
    winrt::hstring GetString(wchar_t const* key, winrt::hstring const& defaultValue);
    void SetString(wchar_t const* key, winrt::hstring const& value);
}
