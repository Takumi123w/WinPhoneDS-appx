#include "pch.h"
#include "AppSettings.h"
#include "BitmapUtil.h"
#include "MainPage.xaml.h"
#include "NdsIconHelper.h"
#include "StartPage.xaml.h"

using namespace concurrency;
using namespace Platform;
using namespace Windows::ApplicationModel::DataTransfer;
using namespace Windows::Foundation;
using namespace Windows::Storage;
using namespace Windows::Storage::AccessCache;
using namespace Windows::UI;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using namespace Windows::UI::Xaml::Input;
using namespace Windows::UI::Xaml::Media;
using namespace Windows::UI::Xaml::Media::Imaging;
using namespace Windows::UI::Xaml::Navigation;

namespace MelonDsUwpCpp
{
    namespace
    {
        constexpr int ScreenWidth = 256;
        constexpr int ScreenHeight = 384;
        constexpr double TargetFrameMs = 1000.0 / 60.0;

        String^ GetRomKey(String^ fileName)
        {
            std::wstring s = ToWide(fileName);
            size_t slash = s.find_last_of(L"\\/");
            if (slash != std::wstring::npos)
                s = s.substr(slash + 1);
            size_t dot = s.find_last_of(L'.');
            if (dot != std::wstring::npos)
                s = s.substr(0, dot);
            if (s.size() > 200)
                s.resize(200);
            return ToPlatform(s);
        }

        int32_t ParseIntTag(Object^ sender, int32_t fallback)
        {
            auto element = dynamic_cast<FrameworkElement^>(sender);
            if (!element)
                return fallback;
            auto tag = dynamic_cast<String^>(element->Tag);
            if (!tag)
                return fallback;
            try { return std::stoi(ToWide(tag)); }
            catch (...) { return fallback; }
        }

        void CaptureElement(UIElement^ element, PointerRoutedEventArgs^ e, bool capture)
        {
            if (!element)
                return;
            try
            {
                if (capture)
                    element->CapturePointer(e->Pointer);
                else
                    element->ReleasePointerCapture(e->Pointer);
            }
            catch (...)
            {
                // Capturing is best-effort; key state is already updated.
            }
        }
    }

    MainPage::MainPage()
        : m_frame(static_cast<size_t>(ScreenWidth) * ScreenHeight, 0)
    {
        InitializeComponent();
        m_bitmap = ref new WriteableBitmap(ScreenWidth, ScreenHeight);
        m_perfWindowStart = std::chrono::steady_clock::now();
        Screen->Source = m_bitmap;
        m_audio = std::make_shared<AudioBackend>(AudioPlayer);
        Unloaded += ref new RoutedEventHandler(this, &MainPage::MainPage_Unloaded);
    }

    MainPage::~MainPage()
    {
        StopEmulation();
        mel_gpu_shutdown();
        mel_shutdown();
    }

    void MainPage::OnNavigatedTo(NavigationEventArgs^ e)
    {
        String^ token = dynamic_cast<String^>(e->Parameter);
        if (!token || token->Length() == 0)
            return;
        StatusText->Text = ref new String(L"Loading ROM...");
        LoadRomAsync(token);
    }

    void MainPage::LoadRomAsync(String^ token)
    {
        MainPage^ self = this;
        create_task(StorageApplicationPermissions::FutureAccessList->GetFileAsync(token),
                    task_continuation_context::use_current())
            .then([self](StorageFile^ source) -> task<void>
        {
            if (!source)
            {
                self->StatusText->Text = ref new String(L"ROM is no longer available. Choose it again from Games.");
                return task_from_result();
            }

            return create_task(source->CopyAsync(ApplicationData::Current->LocalFolder,
                                                 ref new String(L"game.nds"),
                                                 NameCollisionOption::ReplaceExisting),
                               task_continuation_context::use_current())
                .then([self, source](StorageFile^ copy) -> task<void>
            {
                if (self->m_navigatingAway)
                    return task_from_result();

                self->StopEmulation();
                String^ romKey = GetRomKey(source->Name);
                mel_set_save_name(ToUtf8(romKey).c_str());
                int result = mel_boot_rom(ToUtf8(copy->Path).c_str());
                if (result != 0)
                {
                    std::wstring message = L"Failed to load ROM (code " + std::to_wstring(result) + L")";
                    self->StatusText->Text = ToPlatform(message);
                    return task_from_result();
                }
                if (self->m_navigatingAway)
                {
                    mel_shutdown();
                    return task_from_result();
                }

                self->ReleaseAllInput();
                self->m_currentRomKey = romKey;
                self->ApplyKeypadVisibility(AppSettings::GetBool(
                    (std::wstring(AppSettings::RomKeypadPrefix) + ToWide(romKey)).c_str(),
                    AppSettings::GetBool(AppSettings::ShowKeypadDefaultKey, true)));
                self->ApplyFrameskip(AppSettings::GetInt(
                    (std::wstring(AppSettings::RomFrameskipPrefix) + ToWide(romKey)).c_str(),
                    AppSettings::FrameskipDynamic));

                // Start the presenter, audio, and render loop immediately without
                // chaining another PPL continuation onto the icon decode task.
                // (An unobserved exception in a nested PPL continuation triggers
                // Concurrency::_ReportUnobservedException / STATUS_BREAKPOINT 0x80000003.)
                self->InitRenderPresenter();
                self->ApplyPerfOverlayVisibility(AppSettings::GetBool(AppSettings::PerfOverlayKey, true));
                self->m_perfWindowStart = std::chrono::steady_clock::now();
                self->m_perfCpuMsAccum = 0.0;
                self->m_perfGpuMsAccum = 0.0;
                self->m_perfFrames = 0;
                self->m_perfDrawn = 0;
                self->StartAudio();
                self->StatusText->Text = source->Name;
                self->m_running = true;
                self->m_renderingToken = CompositionTarget::Rendering +=
                    ref new EventHandler<Object^>(self, &MainPage::OnRendering);

                // Load the banner icon best-effort; never fail or abort emulation.
                auto dispatcher = self->Dispatcher;
                ExtractNdsIconAsync(copy).then([self, dispatcher](task<WriteableBitmap^> iconTask)
                {
                    WriteableBitmap^ icon = nullptr;
                    try { icon = iconTask.get(); }
                    catch (...) { icon = nullptr; }

                    auto apply = [self, icon]()
                    {
                        if (self->m_navigatingAway)
                            return;
                        if (icon)
                        {
                            self->RomIconImage->Source = icon;
                            self->RomIconBorder->Visibility = Windows::UI::Xaml::Visibility::Visible;
                        }
                        else
                        {
                            self->RomIconBorder->Visibility = Windows::UI::Xaml::Visibility::Collapsed;
                        }
                    };
                    if (dispatcher)
                        dispatcher->RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal,
                                             ref new Windows::UI::Core::DispatchedHandler(apply));
                });

                return task_from_result();
            }, task_continuation_context::use_current());
        }, task_continuation_context::use_current())
            .then([self](task<void> t)
        {
            try
            {
                t.get();
            }
            catch (...)
            {
                self->StatusText->Text = ref new String(L"Boot failed. Check the emulator log.");
            }
        }, task_continuation_context::use_current());
    }

    void MainPage::OnRendering(Object^, Object^)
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
                PerfOverlayText->Text = ref new String(text);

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
        String^ mode = AppSettings::GetString(AppSettings::RenderModeKey, ref new String(AppSettings::RenderModeCpuGpu));
        if (ToWide(mode) == AppSettings::RenderModeCpu)
            renderMode = 0;
        else if (ToWide(mode) == AppSettings::RenderModeAngle)
            renderMode = 2;

        mel_set_render_mode(renderMode);
        if (renderMode == 0)
        {
            SwitchToCpuPresenter();
            return;
        }

        Screen->Visibility = Windows::UI::Xaml::Visibility::Collapsed;
        GpuScreen->Visibility = Windows::UI::Xaml::Visibility::Visible;
        UpdateGpuScreenSize();

        try
        {
            // Pass the native SwapChainPanel IUnknown directly to C++ presenters.
            void* panel = reinterpret_cast<void*>(reinterpret_cast<IUnknown*>(GpuScreen));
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
        GpuScreen->Visibility = Windows::UI::Xaml::Visibility::Collapsed;
        Screen->Visibility = Windows::UI::Xaml::Visibility::Visible;
        try { mel_gpu_shutdown(); }
        catch (...) {}
    }

    void MainPage::ScreenHost_SizeChanged(Object^, SizeChangedEventArgs^)
    {
        UpdateGpuScreenSize();
    }

    void MainPage::UpdateGpuScreenSize()
    {
        double availW = ScreenHost->ActualWidth;
        double availH = ScreenHost->ActualHeight;
        if (availW <= 0 || availH <= 0)
            return;

        double scale = (std::min)(availW / ScreenWidth, availH / ScreenHeight);
        double w = (std::max)(1.0, std::floor(ScreenWidth * scale));
        double h = (std::max)(1.0, std::floor(ScreenHeight * scale));
        GpuScreen->Width = w;
        GpuScreen->Height = h;

        if (m_gpuPresenterActive)
            mel_gpu_set_size(static_cast<float>(w), static_cast<float>(h));
    }

    void MainPage::ApplyPerfOverlayVisibility(bool visible)
    {
        m_perfOverlayEnabled = visible;
        PerfOverlay->Visibility = visible ? Windows::UI::Xaml::Visibility::Visible : Windows::UI::Xaml::Visibility::Collapsed;
        PerfOverlayToggleItem->IsChecked = visible;
    }

    void MainPage::PerfOverlayToggleItem_Click(Object^, RoutedEventArgs^)
    {
        bool visible = PerfOverlayToggleItem->IsChecked;
        AppSettings::SetBool(AppSettings::PerfOverlayKey, visible);
        ApplyPerfOverlayVisibility(visible);
    }

    void MainPage::ApplyKeypadVisibility(bool visible)
    {
        KeypadPanel->Visibility = visible ? Windows::UI::Xaml::Visibility::Visible : Windows::UI::Xaml::Visibility::Collapsed;
        KeypadToggleItem->IsChecked = visible;
    }

    void MainPage::KeypadToggleItem_Click(Object^, RoutedEventArgs^)
    {
        bool visible = KeypadToggleItem->IsChecked;
        ApplyKeypadVisibility(visible);
        if (m_currentRomKey && m_currentRomKey->Length() > 0)
            AppSettings::SetBool((std::wstring(AppSettings::RomKeypadPrefix) + ToWide(m_currentRomKey)).c_str(),
                                 visible);
    }

    void MainPage::ApplyFrameskip(int32_t value)
    {
        m_frameskip = value;
        m_dynamicSkip = 0;
        m_frameCounter = 0;
        FrameskipDynamicItem->IsChecked = value == AppSettings::FrameskipDynamic;
        Frameskip0Item->IsChecked = value == 0;
        Frameskip1Item->IsChecked = value == 1;
        Frameskip2Item->IsChecked = value == 2;
        Frameskip3Item->IsChecked = value == 3;
        Frameskip4Item->IsChecked = value == 4;
    }

    void MainPage::FrameskipItem_Click(Object^ sender, RoutedEventArgs^)
    {
        int32_t value = ParseIntTag(sender, AppSettings::FrameskipDynamic);
        if (value < AppSettings::FrameskipDynamic || value > 4)
            value = AppSettings::FrameskipDynamic;
        ApplyFrameskip(value);
        if (m_currentRomKey && m_currentRomKey->Length() > 0)
            AppSettings::SetInt((std::wstring(AppSettings::RomFrameskipPrefix) + ToWide(m_currentRomKey)).c_str(),
                                value);
    }

    void MainPage::ApplyAudioModeChecks(String^ mode)
    {
        bool useGraph = (ToWide(mode) == AppSettings::AudioModeGraph);
        AudioModeMssItem->IsChecked = !useGraph;
        AudioModeGraphItem->IsChecked = useGraph;
    }

    void MainPage::AudioModeItem_Click(Object^ sender, RoutedEventArgs^)
    {
        auto item = dynamic_cast<FrameworkElement^>(sender);
        String^ tag = item ? dynamic_cast<String^>(item->Tag) : nullptr;
        String^ mode = tag ? tag : ref new String(AppSettings::AudioModeMss);
        if (ToWide(mode) != AppSettings::AudioModeGraph)
            mode = ref new String(AppSettings::AudioModeMss);
        AppSettings::SetString(AppSettings::AudioModeKey, mode);
        ApplyAudioModeChecks(mode);
        if (m_running)
        {
            StartAudio();
            StatusText->Text = ref new String((std::wstring(L"Audio: ") + ToWide(mode)).c_str());
        }
    }

    void MainPage::StartAudio()
    {
        AudioSettings settings;
        settings.enabled = AppSettings::GetBool(AppSettings::AudioEnabledKey, true);
        settings.graphMode = ToWide(AppSettings::GetString(AppSettings::AudioModeKey,
                                                           ref new String(AppSettings::AudioModeMss)))
                             == AppSettings::AudioModeGraph;
        settings.sync = AppSettings::GetBool(AppSettings::AudioSyncKey, true);
        settings.latencyMs = AppSettings::GetInt(AppSettings::AudioLatencyMsKey, AppSettings::DefaultAudioLatencyMs);
        settings.sampleRate = AppSettings::GetInt(AppSettings::AudioSampleRateKey, AppSettings::DefaultAudioSampleRate);
        settings.interpolation = AppSettings::GetInt(AppSettings::AudioInterpKey, AppSettings::DefaultAudioInterp);
        ApplyAudioModeChecks(ref new String(settings.graphMode ? AppSettings::AudioModeGraph : AppSettings::AudioModeMss));
        m_audio->Start(settings);
    }

    void MainPage::StopEmulation()
    {
        if (m_audio)
            m_audio->Stop();
        if (!m_running)
            return;
        m_running = false;
        CompositionTarget::Rendering -= m_renderingToken;
    }

    void MainPage::ReleaseAllInput()
    {
        for (int key = 0; key < 12; key++)
            mel_set_key(key, 0);
        mel_set_touch(0, 0, 0);
    }

    void MainPage::SetKeyFromTag(Object^ sender, int pressed)
    {
        int key = ParseIntTag(sender, -1);
        if (key < 0 || key > 11)
            return;
        mel_set_key(key, pressed);
    }

    void MainPage::Key_PointerPressed(Object^ sender, PointerRoutedEventArgs^ e)
    {
        SetKeyFromTag(sender, 1);
        CaptureElement(dynamic_cast<UIElement^>(sender), e, true);
    }

    void MainPage::Key_PointerReleased(Object^ sender, PointerRoutedEventArgs^ e)
    {
        SetKeyFromTag(sender, 0);
        CaptureElement(dynamic_cast<UIElement^>(sender), e, false);
    }

    void MainPage::Screen_PointerPressed(Object^ sender, PointerRoutedEventArgs^ e)
    {
        CaptureElement(dynamic_cast<UIElement^>(sender), e, true);
        SetTouch(e, 1);
    }

    void MainPage::Screen_PointerMoved(Object^ sender, PointerRoutedEventArgs^ e)
    {
        if (!e->Pointer->IsInContact)
            return;
        (void)sender;
        SetTouch(e, 1);
    }

    void MainPage::Screen_PointerReleased(Object^ sender, PointerRoutedEventArgs^ e)
    {
        CaptureElement(dynamic_cast<UIElement^>(sender), e, false);
        mel_set_touch(0, 0, 0);
    }

    void MainPage::SetTouch(PointerRoutedEventArgs^ e, int pressed)
    {
        FrameworkElement^ target = m_gpuPresenterActive
            ? static_cast<FrameworkElement^>(GpuScreen)
            : static_cast<FrameworkElement^>(Screen);
        double w = target->ActualWidth;
        double h = target->ActualHeight;
        if (w <= 0 || h <= 0)
            return;

        auto pos = e->GetCurrentPoint(target)->Position;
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

    void MainPage::GamesButton_Click(Object^, RoutedEventArgs^)
    {
        m_navigatingAway = true;
        StopEmulation();
        Frame->BackStack->Clear();
        Frame->Navigate(StartPage::typeid);
    }

    void MainPage::ShowLogAsync()
    {
        MainPage^ self = this;
        create_task(ApplicationData::Current->LocalFolder->GetFileAsync(ref new String(L"native.log")),
                    task_continuation_context::use_current())
            .then([self](StorageFile^ file) -> task<String^>
        {
            return create_task(FileIO::ReadTextAsync(file), task_continuation_context::use_current());
        }, task_continuation_context::use_current())
            .then([self](task<String^> t)
        {
            try
            {
                self->LogText->Text = t.get();
            }
            catch (...)
            {
                self->LogText->Text = ref new String(L"No emulator log yet. Open a ROM first.");
            }
            self->CopyLogButton->Content = ref new String(L"Copy");
            self->LogOverlay->Visibility = Windows::UI::Xaml::Visibility::Visible;
        }, task_continuation_context::use_current());
    }

    void MainPage::CopyLogAsync()
    {
        MainPage^ self = this;
        create_task(ApplicationData::Current->LocalFolder->GetFileAsync(ref new String(L"native.log")),
                    task_continuation_context::use_current())
            .then([self](StorageFile^ file) -> task<String^>
        {
            return create_task(FileIO::ReadTextAsync(file), task_continuation_context::use_current());
        }, task_continuation_context::use_current())
            .then([self](task<String^> t)
        {
            String^ text = nullptr;
            try
            {
                text = t.get();
            }
            catch (...)
            {
                self->LogText->Text = ref new String(L"No emulator log yet. Open a ROM first.");
                return;
            }

            DataPackage^ package = ref new DataPackage();
            package->SetText(text);
            Clipboard::SetContent(package);
            self->CopyLogButton->Content = ref new String(L"Copied!");
            std::wstring message = L"Emulator log copied (" + std::to_wstring(text->Length()) +
                                   L" chars). Paste it in the chat.";
            self->StatusText->Text = ToPlatform(message);
        }, task_continuation_context::use_current());
    }

    void MainPage::LogButton_Click(Object^, RoutedEventArgs^)
    {
        ShowLogAsync();
    }

    void MainPage::CloseLogButton_Click(Object^, RoutedEventArgs^)
    {
        LogOverlay->Visibility = Windows::UI::Xaml::Visibility::Collapsed;
    }

    void MainPage::CopyLogButton_Click(Object^, RoutedEventArgs^)
    {
        CopyLogAsync();
    }

    void MainPage::MainPage_Unloaded(Object^, RoutedEventArgs^)
    {
        m_navigatingAway = true;
        StopEmulation();
        mel_gpu_shutdown();
        mel_shutdown();
    }
}
