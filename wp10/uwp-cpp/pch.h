#pragma once

// C++/CX precompiled header.
#include <collection.h>
#include <ppltasks.h>
#include <robuffer.h>
#include <wrl.h>
#include <windows.h>

// Direct C++ link against the melonDS core bridge (no C#, no P/Invoke).
#include "../bridge/BridgeApi.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

// Converts a Platform::String to UTF-8.
inline std::string ToUtf8(Platform::String^ s)
{
    if (!s)
        return std::string();
    std::wstring w(s->Data());
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1)
        return std::string();
    std::string out(static_cast<size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &out[0], n, nullptr, nullptr);
    return out;
}

// Converts a std::wstring to a Platform::String.
inline Platform::String^ ToPlatform(std::wstring const& w)
{
    return ref new Platform::String(w.c_str());
}

// Platform::String to std::wstring (empty for null).
inline std::wstring ToWide(Platform::String^ s)
{
    return s ? std::wstring(s->Data()) : std::wstring();
}

// The XAML compiler's generated XamlTypeInfo.g.cpp refers to the page types, so they
// must be visible from the precompiled header.
#include "App.xaml.h"
#include "StartPage.xaml.h"
#include "MainPage.xaml.h"
#include "SettingsPage.xaml.h"
