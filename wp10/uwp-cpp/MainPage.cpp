#include "pch.h"
#include "AppSettings.h"
#include "BitmapUtil.h"
#include "MainPage.h"
#include "NdsIconHelper.h"
#include "StartPage.h"
#if __has_include("MainPage.g.cpp")
#include "MainPage.g.cpp"
#endif

using namespace winrt;
using namespace winrt::Windows::ApplicationModel::DataTransfer;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::Storage::AccessCache;
using namespace winrt::Windows::UI;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
using namespace winrt::Windows::UI::Xaml::Input;
using namespace winrt::Windows::UI::Xaml::Media;
using namespace winrt::Windows::UI::Xaml::Media::Imaging;
using namespace winrt::Windows::UI::Xaml::Navigation;

namespace winrt::MelonDsUwpCpp::implementation
{
    namespace
    {
        hstring GetRomKey(hstring const& fileName)
        {
            std::wstring s(fileName.c_str());
            size_t slash = s.find_last_of(L"\\/");
            if (slash != std::wstring::npos)
                s = s.substr(slash + 1);
            size_t dot = s.find_last_of(L'.');
            if (dot != std::wstring::npos)
                s = s.substr(0, dot);
            if (s.size() > 200)
                s.resize(200);
            return hstring(s);
        }

        int32_t ParseIntTag(winrt::Windows::Foundation::IInspectable const& sender, int32_t fallback)
        {
            auto element = sender.try_as<FrameworkElement>();
            if (!element)
                return fallback;
            try { return std::stoi(std::wstring(unbox_value_or<hstring>(element.Tag(), L"").c_str())); }
            catch (...) { return fallback; }
        }
    }

    MainPage::MainPage()
        : m_bitmap(ScreenWidth, ScreenHeight),
          m_frame(static_cast<size_t>(ScreenWidth) * ScreenHeight, 0)
    {
        InitializeComponent();
        m_perfWindowStart = std::chrono::steady_clock::now();
        Screen().Source(m_bitmap);
        m_audio = std::make_shared<AudioBackend>(AudioPlayer());
        Unloaded({ this, &MainPage::MainPage_Unloaded });
    }

    MainPage::~MainPage()
    {
        StopEmulation();
        mel_gpu_shutdown();
        mel_shutdown();
    }

    void MainPage::OnNavigatedTo(NavigationEventArgs const& e)
    {
        hstring token = unbox_value_or<hstring>(e.Parameter(), L"");
        if (token.empty())
            return;
        StatusText().Text(L"Loading ROM...");
        LoadRomAsync(token);
    }

    fire_and_forget MainPage::LoadRomAsync(hstring const& token)
    {
        auto lifetime = get_strong();
        try
        {
            StorageFile source = co_await StorageApplicationPermissions::FutureAccessList().GetFileAsync(token);
            if (!source)
            {
                StatusText().Text(L"ROM is no longer available. Choose it again from Games.");
                co_return;
            }

            StorageFile copy = co_await source.CopyAsync(
                ApplicationData::Current().LocalFolder(), L"game.nds", NameCollisionOption::ReplaceExisting);
            if (m_navigatingAway)
                co_return;

            StopEmulation();
            hstring romKey = GetRomKey(source.Name());
            mel_set_save_name(winrt::to_string(romKey).c_str());
            int result = mel_boot_rom(winrt::to_string(copy.Path()).c_str());
            if (result != 0)
            {
                StatusText().Text(hstring(L"Failed to load ROM (code " + std::to_wstring(result) + L")"));
                co_return;
            }
            if (m_navigatingAway)
            {
                mel_shutdown();
                co_return;
            }

            ReleaseAllInput();
            m_currentRomKey = romKey;
            ApplyKeypadVisibility(AppSettings::GetBool(
                (std::wstring(AppSettings::RomKeypadPrefix) + romKey.c_str()).c_str(),
                AppSettings::GetBool(AppSettings::ShowKeypadDefaultKey, true)));
            ApplyFrameskip(AppSettings::GetInt(
                (std::wstring(AppSettings::RomFrameskipPrefix) + romKey.c_str()).c_str(),
                AppSettings::FrameskipDynamic));

            auto icon = co_await ExtractNdsIconAsync(copy);
            if (m_navigatingAway)
            {
                mel_shutdown();
                co_return;
            }
            if (icon)
            {
                RomIconImage().Source(icon);
                RomIconBorder().Visibility(Visibility::Visible);
            }
            else
            {
                RomIconBorder().Visibility(Visibility::Collapsed);
            }

            InitRenderPresenter();
            ApplyPerfOverlayVisibility(AppSettings::GetBool(AppSettings::PerfOverlayKey, true));
            m_perfWindowStart = std::chrono::steady_clock::now();
            m_perfCpuMsAccum = 0.0;
            m_perfGpuMsAccum = 0.0;
            m_perfFrames = 0;
            m_perfDrawn = 0;
            StartAudio();
            StatusText().Text(source.Name());
            m_running = true;
            m_renderingToken = CompositionTarget::Rendering({ this, &MainPage::OnRendering });
        }
        catch (...)
        {
            StatusText().Text(L"Boot failed. Check the emulator log.");
        }
    }

    void MainPage::OnRendering(winrt::Windows::Foundation::IInspectable const&, winrt::Windows::Foundation::IInspectable const&)
    {
        if (!m_running)
            return;

        if (m_audio && m_audio->Active() && AppSettings::GetBool(AppSettings::AudioSyncKey, true))
        {
            if (m_audio->QueuedFrames() > static_cast<int32_t>(
                    m_audio->SampleRate() * (std::max)(AppSettings::GetInt(AppSettings::AudioLatencyMsKey, 50), 20) / 1000))
                return;
        }

        int32_t activeSkip = (m_frameskip == AppSettings::FrameskipDynamic) ? m_dynamicSkip : m_frameskip;
        bool drawFrame = (m_frameCounter % (activeSkip + 1)) == 0;
        m_frameCounter++;
        m_frameStart = std::chrono::steady_clock::now();
        bool measurePerf = m_perfOverlayEnabled;
        auto cpuStart = std::chrono::steady_clock::now();

        mel_run_frame();
        if (drawFrame && !m_gpuPresenterActive)
            mel_copy_frame(m_frame.data());

        if (measurePerf)
        {
            auto cpuEnd = std::chrono::steady_clock::now();
            m_perfCpuMsAccum += std::chrono::duration<double, std::milli>(cpuEnd - cpuStart).count();
            m_perfFrames++;
        }

        if (drawFrame)
        {
            auto gpuStart = std::chrono::steady_clock::now();
            if (m_gpuPresenterActive)
            {
                if (mel_gpu_present() == 0)
                {
                    SwitchToCpuPresenter();
                    mel_copy_frame(m_frame.data());
                    PresentCpuFrame();
                }
            }
            else
            {
                PresentCpuFrame();
            }

            if (measurePerf)
            {
                auto gpuEnd = std::chrono::steady_clock::now();
                m_perfGpuMsAccum += std::chrono::duration<double, std::milli>(gpuEnd - gpuStart).count();
                m_perfDrawn++;
            }
        }

        if (measurePerf)
        {
            auto now = std::chrono::steady_clock::now();
            double windowSec = std::chrono::duration<double>(now - m_perfWindowStart).count();
            if (windowSec >= 0.5)
            {
                double fps = m_perfFrames / windowSec;
                double avgCpuMs = m_perfFrames > 0 ? m_perfCpuMsAccum / m_perfFrames : 0.0;
                double cpuPct = (std::min)(999.0, (avgCpuMs / TargetFrameMs) * 100.0);
                double avgGpuMs = m_perfDrawn > 0 ? m_perfGpuMsAccum / m_perfDrawn : 0.0;
                double gpuPct = (std::min)(999.0, (avgGpuMs / TargetFrameMs) * 100.0);
                wchar_t const* mode = m_gpuPresenterActive ? L"D3D11/ANGLE" : L"SW";

                wchar_t text[256];
                swprintf_s(text, L"FPS %.0f | FS %d\nCPU %.1fms (%.0f%%)\nGPU %.1fms (%.0f%%) %s",
                           fps, activeSkip, avgCpuMs, cpuPct, avgGpuMs, gpuPct, mode);
                PerfOverlayText().Text(hstring(text));

                m_perfWindowStart = now;
                m_perfFrames = 0;
                m_perfDrawn = 0;
                m_perfCpuMsAccum = 0.0;
                m_perfGpuMsAccum = 0.0;
            }
        }

        if (m_frameskip == AppSettings::FrameskipDynamic)
        {
            double elapsedMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - m_frameStart).count();
            if (elapsedMs > TargetFrameMs * 1.15 && m_dynamicSkip < AppSettings::MaxDynamicSkip)
                m_dynamicSkip++;
            else if (drawFrame && elapsedMs < TargetFrameMs * 0.85 && m_dynamicSkip > 0)
                m_dynamicSkip--;
        }
    }

    void MainPage::PresentCpuFrame()
    {
        CopyToWriteableBitmap(m_bitmap, m_frame.data(), m_frame.size() * sizeof(uint32_t));
    }

    void MainPage::InitRenderPresenter()
    {
        int32_t renderMode = 1; // 0=CPU, 1=CPU+GPU (D3D11), 2=GPU (ANGLE)
        hstring mode = AppSettings::GetString(AppSettings::RenderModeKey, AppSettings::RenderModeCpuGpu);
        if (mode == AppSettings::RenderModeCpu)
            renderMode = 0;
        else if (mode == AppSettings::RenderModeAngle)
            renderMode = 2;

        mel_set_render_mode(renderMode);
        if (renderMode == 0)
        {
            SwitchToCpuPresenter();
            return;
        }

        Screen().Visibility(Visibility::Collapsed);
        GpuScreen().Visibility(Visibility::Visible);
        UpdateGpuScreenSize();

        try
        {
            // Pass the native SwapChainPanel IUnknown directly to C++ presenters.
            void* panel = static_cast<void*>(winrt::get_abi(GpuScreen()));
            m_gpuPresenterActive = mel_gpu_init(panel) != 0;
        }
        catch (...)
        {
            m_gpuPresenterActive = false;
        }

        if (!m_gpuPresenterActive)
            SwitchToCpuPresenter();
        else
            UpdateGpuScreenSize();
    }

    void MainPage::SwitchToCpuPresenter()
    {
        m_gpuPresenterActive = false;
        GpuScreen().Visibility(Visibility::Collapsed);
        Screen().Visibility(Visibility::Visible);
        try { mel_gpu_shutdown(); }
        catch (...) {}
    }

    void MainPage::ScreenHost_SizeChanged(winrt::Windows::Foundation::IInspectable const&, SizeChangedEventArgs const&)
    {
        UpdateGpuScreenSize();
    }

    void MainPage::UpdateGpuScreenSize()
    {
        double availW = ScreenHost().ActualWidth();
        double availH = ScreenHost().ActualHeight();
        if (availW <= 0 || availH <= 0)
            return;

        double scale = (std::min)(availW / ScreenWidth, availH / ScreenHeight);
        double w = (std::max)(1.0, std::floor(ScreenWidth * scale));
        double h = (std::max)(1.0, std::floor(ScreenHeight * scale));
        GpuScreen().Width(w);
        GpuScreen().Height(h);

        if (m_gpuPresenterActive)
            mel_gpu_set_size(static_cast<float>(w), static_cast<float>(h));
    }

    void MainPage::ApplyPerfOverlayVisibility(bool visible)
    {
        m_perfOverlayEnabled = visible;
        PerfOverlay().Visibility(visible ? Visibility::Visible : Visibility::Collapsed);
        PerfOverlayToggleItem().IsChecked(visible);
    }

    void MainPage::PerfOverlayToggleItem_Click(winrt::Windows::Foundation::IInspectable const&, RoutedEventArgs const&)
    {
        bool visible = PerfOverlayToggleItem().IsChecked();
        AppSettings::SetBool(AppSettings::PerfOverlayKey, visible);
        ApplyPerfOverlayVisibility(visible);
    }

    void MainPage::ApplyKeypadVisibility(bool visible)
    {
        KeypadPanel().Visibility(visible ? Visibility::Visible : Visibility::Collapsed);
        KeypadToggleItem().IsChecked(visible);
    }

    void MainPage::KeypadToggleItem_Click(winrt::Windows::Foundation::IInspectable const&, RoutedEventArgs const&)
    {
        bool visible = KeypadToggleItem().IsChecked();
        ApplyKeypadVisibility(visible);
        if (!m_currentRomKey.empty())
            AppSettings::SetBool((std::wstring(AppSettings::RomKeypadPrefix) + m_currentRomKey.c_str()).c_str(),
                                 visible);
    }

    void MainPage::ApplyFrameskip(int32_t value)
    {
        m_frameskip = value;
        m_dynamicSkip = 0;
        m_frameCounter = 0;
        FrameskipDynamicItem().IsChecked(value == AppSettings::FrameskipDynamic);
        Frameskip0Item().IsChecked(value == 0);
        Frameskip1Item().IsChecked(value == 1);
        Frameskip2Item().IsChecked(value == 2);
        Frameskip3Item().IsChecked(value == 3);
        Frameskip4Item().IsChecked(value == 4);
    }

    void MainPage::FrameskipItem_Click(winrt::Windows::Foundation::IInspectable const& sender, RoutedEventArgs const&)
    {
        int32_t value = ParseIntTag(sender, AppSettings::FrameskipDynamic);
        if (value < AppSettings::FrameskipDynamic || value > 4)
            value = AppSettings::FrameskipDynamic;
        ApplyFrameskip(value);
        if (!m_currentRomKey.empty())
            AppSettings::SetInt((std::wstring(AppSettings::RomFrameskipPrefix) + m_currentRomKey.c_str()).c_str(),
                                value);
    }

    void MainPage::ApplyAudioModeChecks(hstring const& mode)
    {
        bool useGraph = (mode == AppSettings::AudioModeGraph);
        AudioModeMssItem().IsChecked(!useGraph);
        AudioModeGraphItem().IsChecked(useGraph);
    }

    void MainPage::AudioModeItem_Click(winrt::Windows::Foundation::IInspectable const& sender, RoutedEventArgs const&)
    {
        auto item = sender.try_as<FrameworkElement>();
        hstring mode = item ? unbox_value_or<hstring>(item.Tag(), AppSettings::AudioModeMss)
                            : AppSettings::AudioModeMss;
        if (mode != AppSettings::AudioModeGraph)
            mode = AppSettings::AudioModeMss;
        AppSettings::SetString(AppSettings::AudioModeKey, mode);
        ApplyAudioModeChecks(mode);
        if (m_running)
        {
            StartAudio();
            StatusText().Text(L"Audio: " + mode);
        }
    }

    void MainPage::StartAudio()
    {
        AudioSettings settings;
        settings.enabled = AppSettings::GetBool(AppSettings::AudioEnabledKey, true);
        settings.graphMode = AppSettings::GetString(AppSettings::AudioModeKey, AppSettings::AudioModeMss)
                             == AppSettings::AudioModeGraph;
        settings.sync = AppSettings::GetBool(AppSettings::AudioSyncKey, true);
        settings.latencyMs = AppSettings::GetInt(AppSettings::AudioLatencyMsKey, AppSettings::DefaultAudioLatencyMs);
        settings.sampleRate = AppSettings::GetInt(AppSettings::AudioSampleRateKey, AppSettings::DefaultAudioSampleRate);
        settings.interpolation = AppSettings::GetInt(AppSettings::AudioInterpKey, AppSettings::DefaultAudioInterp);
        ApplyAudioModeChecks(settings.graphMode ? AppSettings::AudioModeGraph : AppSettings::AudioModeMss);
        m_audio->Start(settings);
    }

    void MainPage::StopEmulation()
    {
        if (m_audio)
            m_audio->Stop();
        if (!m_running)
            return;
        m_running = false;
        CompositionTarget::Rendering(m_renderingToken);
    }

    void MainPage::ReleaseAllInput()
    {
        for (int key = 0; key < 12; key++)
            mel_set_key(key, 0);
        mel_set_touch(0, 0, 0);
    }

    void MainPage::Capture(UIElement const& element, PointerRoutedEventArgs const& e, bool capture)
    {
        if (!element)
            return;
        try
        {
            if (capture)
                element.CapturePointer(e.Pointer());
            else
                element.ReleasePointerCapture(e.Pointer());
        }
        catch (...)
        {
            // Capturing is best-effort; key state is already updated.
        }
    }

    void MainPage::SetKeyFromTag(winrt::Windows::Foundation::IInspectable const& sender, int pressed)
    {
        int key = ParseIntTag(sender, -1);
        if (key < 0 || key > 11)
            return;
        mel_set_key(key, pressed);
    }

    void MainPage::Key_PointerPressed(winrt::Windows::Foundation::IInspectable const& sender, PointerRoutedEventArgs const& e)
    {
        SetKeyFromTag(sender, 1);
        Capture(sender.try_as<UIElement>(), e, true);
    }

    void MainPage::Key_PointerReleased(winrt::Windows::Foundation::IInspectable const& sender, PointerRoutedEventArgs const& e)
    {
        SetKeyFromTag(sender, 0);
        Capture(sender.try_as<UIElement>(), e, false);
    }

    void MainPage::Screen_PointerPressed(winrt::Windows::Foundation::IInspectable const& sender, PointerRoutedEventArgs const& e)
    {
        Capture(sender.try_as<UIElement>(), e, true);
        SetTouch(e, 1);
    }

    void MainPage::Screen_PointerMoved(winrt::Windows::Foundation::IInspectable const& sender, PointerRoutedEventArgs const& e)
    {
        if (!e.Pointer().IsInContact())
            return;
        (void)sender;
        SetTouch(e, 1);
    }

    void MainPage::Screen_PointerReleased(winrt::Windows::Foundation::IInspectable const& sender, PointerRoutedEventArgs const& e)
    {
        Capture(sender.try_as<UIElement>(), e, false);
        mel_set_touch(0, 0, 0);
    }

    void MainPage::SetTouch(PointerRoutedEventArgs const& e, int pressed)
    {
        FrameworkElement target = m_gpuPresenterActive
            ? static_cast<FrameworkElement>(GpuScreen())
            : static_cast<FrameworkElement>(Screen());
        double w = target.ActualWidth();
        double h = target.ActualHeight();
        if (w <= 0 || h <= 0)
            return;

        auto pos = e.GetCurrentPoint(target).Position();
        int x, y;
        if (m_gpuPresenterActive)
        {
            x = static_cast<int>(pos.X * ScreenWidth / w);
            y = static_cast<int>(pos.Y * ScreenHeight / h) - 192;
        }
        else
        {
            double scale = (std::min)(w / ScreenWidth, h / ScreenHeight);
            if (scale <= 0)
                return;
            double offsetX = (w - ScreenWidth * scale) / 2;
            double offsetY = (h - ScreenHeight * scale) / 2;
            x = static_cast<int>((pos.X - offsetX) / scale);
            y = static_cast<int>((pos.Y - offsetY) / scale) - 192;
        }

        if (x >= 0 && x < 256 && y >= 0 && y < 192)
            mel_set_touch(x, y, pressed);
    }

    void MainPage::GamesButton_Click(winrt::Windows::Foundation::IInspectable const&, RoutedEventArgs const&)
    {
        m_navigatingAway = true;
        StopEmulation();
        Frame().BackStack().Clear();
        Frame().Navigate(xaml_typename<MelonDsUwpCpp::StartPage>());
    }

    fire_and_forget MainPage::ShowLogAsync()
    {
        auto lifetime = get_strong();
        try
        {
            auto folder = ApplicationData::Current().LocalFolder();
            auto file = co_await folder.GetFileAsync(L"native.log");
            LogText().Text(co_await FileIO::ReadTextAsync(file));
        }
        catch (...)
        {
            LogText().Text(L"No emulator log yet. Open a ROM first.");
        }
        CopyLogButton().Content(box_value(L"Copy"));
        LogOverlay().Visibility(Visibility::Visible);
    }

    fire_and_forget MainPage::CopyLogAsync()
    {
        auto lifetime = get_strong();
        hstring text;
        try
        {
            auto file = co_await ApplicationData::Current().LocalFolder().GetFileAsync(L"native.log");
            text = co_await FileIO::ReadTextAsync(file);
        }
        catch (...)
        {
            LogText().Text(L"No emulator log yet. Open a ROM first.");
            co_return;
        }

        DataPackage package;
        package.SetText(text);
        Clipboard::SetContent(package);
        CopyLogButton().Content(box_value(L"Copied!"));
        StatusText().Text(hstring(L"Emulator log copied (" + std::to_wstring(text.size()) + L" chars). Paste it in the chat."));
    }

    void MainPage::LogButton_Click(winrt::Windows::Foundation::IInspectable const&, RoutedEventArgs const&)
    {
        ShowLogAsync();
    }

    void MainPage::CloseLogButton_Click(winrt::Windows::Foundation::IInspectable const&, RoutedEventArgs const&)
    {
        LogOverlay().Visibility(Visibility::Collapsed);
    }

    void MainPage::CopyLogButton_Click(winrt::Windows::Foundation::IInspectable const&, RoutedEventArgs const&)
    {
        CopyLogAsync();
    }

    void MainPage::MainPage_Unloaded(winrt::Windows::Foundation::IInspectable const&, RoutedEventArgs const&)
    {
        m_navigatingAway = true;
        StopEmulation();
        mel_gpu_shutdown();
        mel_shutdown();
    }
}
