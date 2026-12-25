#include "pch.h"
#include "AppSettings.h"
#include "SettingsPage.h"
#include "StartPage.h"
#if __has_include("SettingsPage.g.cpp")
#include "SettingsPage.g.cpp"
#endif

using namespace winrt;
using namespace winrt::Windows::UI;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
using namespace winrt::Windows::UI::Xaml::Media;
using namespace winrt::Windows::UI::Xaml::Navigation;

namespace winrt::MelonDsUwpCpp::implementation
{
    namespace
    {
        SolidColorBrush AccentBrush()
        {
            return SolidColorBrush(ColorHelper::FromArgb(255, 0, 171, 169));
        }
        SolidColorBrush InactiveBrush()
        {
            return SolidColorBrush(ColorHelper::FromArgb(255, 38, 38, 38));
        }
        SolidColorBrush BlackBrush()
        {
            return SolidColorBrush(Colors::Black());
        }
        SolidColorBrush WhiteBrush()
        {
            return SolidColorBrush(Colors::White());
        }
        hstring TagText(winrt::Windows::Foundation::IInspectable const& sender, hstring const& fallback)
        {
            auto element = sender.try_as<FrameworkElement>();
            if (!element)
                return fallback;
            return unbox_value_or<hstring>(element.Tag(), fallback);
        }
    }

    SettingsPage::SettingsPage()
    {
        InitializeComponent();
    }

    void SettingsPage::OnNavigatedTo(NavigationEventArgs const&)
    {
        m_isLoading = true;
        DefaultKeypadSwitch().IsOn(AppSettings::GetBool(AppSettings::ShowKeypadDefaultKey, true));
        AudioEnabledSwitch().IsOn(AppSettings::GetBool(AppSettings::AudioEnabledKey, true));
        ApplyAudioModeUI(AppSettings::GetString(AppSettings::AudioModeKey, AppSettings::AudioModeMss));
        ApplyAudioSyncUI(AppSettings::GetBool(AppSettings::AudioSyncKey, true));
        ApplyAudioLatencyUI(AppSettings::GetInt(AppSettings::AudioLatencyMsKey, AppSettings::DefaultAudioLatencyMs));
        ApplyAudioSampleRateUI(AppSettings::GetInt(AppSettings::AudioSampleRateKey, AppSettings::DefaultAudioSampleRate));
        ApplyAudioInterpUI(AppSettings::GetInt(AppSettings::AudioInterpKey, AppSettings::DefaultAudioInterp));
        ApplyRenderModeUI(AppSettings::GetString(AppSettings::RenderModeKey, AppSettings::RenderModeCpuGpu));
        m_isLoading = false;
    }

    void SettingsPage::SetOptionState(Border const& border, Button const& button, bool active)
    {
        border.Background(active ? AccentBrush() : InactiveBrush());
        button.Foreground(active ? BlackBrush() : WhiteBrush());
    }

    void SettingsPage::ApplyAudioModeUI(hstring const& mode)
    {
        bool useGraph = mode == AppSettings::AudioModeGraph;
        MssOptionBorder().Background(useGraph ? InactiveBrush() : AccentBrush());
        AudioModeMssButton().Foreground(useGraph ? WhiteBrush() : BlackBrush());
        GraphOptionBorder().Background(useGraph ? AccentBrush() : InactiveBrush());
        AudioModeGraphButton().Foreground(useGraph ? BlackBrush() : WhiteBrush());
    }

    void SettingsPage::ApplyAudioSyncUI(bool syncEnabled)
    {
        SetOptionState(AudioSyncOnBorder(), AudioSyncOnButton(), syncEnabled);
        SetOptionState(AudioSyncOffBorder(), AudioSyncOffButton(), !syncEnabled);
    }

    void SettingsPage::ApplyAudioLatencyUI(int32_t latencyMs)
    {
        SetOptionState(Latency20Border(), Latency20Button(), latencyMs == 20);
        SetOptionState(Latency50Border(), Latency50Button(), latencyMs == 50);
        SetOptionState(Latency100Border(), Latency100Button(), latencyMs == 100);
        SetOptionState(Latency200Border(), Latency200Button(), latencyMs == 200);
    }

    void SettingsPage::ApplyAudioSampleRateUI(int32_t sampleRate)
    {
        SetOptionState(Rate22Border(), Rate22Button(), sampleRate == 22050);
        SetOptionState(Rate32Border(), Rate32Button(), sampleRate == 32768);
        SetOptionState(Rate48Border(), Rate48Button(), sampleRate == 48000);
    }

    void SettingsPage::ApplyAudioInterpUI(int32_t interp)
    {
        SetOptionState(Interp0Border(), Interp0Button(), interp == 0);
        SetOptionState(Interp1Border(), Interp1Button(), interp == 1);
        SetOptionState(Interp2Border(), Interp2Button(), interp == 2);
        SetOptionState(Interp3Border(), Interp3Button(), interp == 3);
    }

    void SettingsPage::ApplyRenderModeUI(hstring const& mode)
    {
        bool isCpu = mode == AppSettings::RenderModeCpu;
        bool isAngle = mode == AppSettings::RenderModeAngle;
        bool isD3D11 = !isCpu && !isAngle;
        SetOptionState(RenderCpuBorder(), RenderCpuButton(), isCpu);
        SetOptionState(RenderCpuGpuBorder(), RenderCpuGpuButton(), isD3D11);
        SetOptionState(RenderAngleBorder(), RenderAngleButton(), isAngle);
    }

    void SettingsPage::BackButton_Click(winrt::Windows::Foundation::IInspectable const&, RoutedEventArgs const&)
    {
        if (Frame().CanGoBack())
            Frame().GoBack();
        else
            Frame().Navigate(xaml_typename<MelonDsUwpCpp::StartPage>());
    }

    void SettingsPage::DefaultKeypadSwitch_Toggled(winrt::Windows::Foundation::IInspectable const&, RoutedEventArgs const&)
    {
        if (!m_isLoading)
            AppSettings::SetBool(AppSettings::ShowKeypadDefaultKey, DefaultKeypadSwitch().IsOn());
    }

    void SettingsPage::AudioEnabledSwitch_Toggled(winrt::Windows::Foundation::IInspectable const&, RoutedEventArgs const&)
    {
        if (!m_isLoading)
            AppSettings::SetBool(AppSettings::AudioEnabledKey, AudioEnabledSwitch().IsOn());
    }

    void SettingsPage::AudioModeButton_Click(winrt::Windows::Foundation::IInspectable const& sender, RoutedEventArgs const&)
    {
        hstring mode = TagText(sender, AppSettings::AudioModeMss);
        if (mode != AppSettings::AudioModeGraph)
            mode = AppSettings::AudioModeMss;
        AppSettings::SetString(AppSettings::AudioModeKey, mode);
        ApplyAudioModeUI(mode);
    }

    void SettingsPage::AudioSyncButton_Click(winrt::Windows::Foundation::IInspectable const& sender, RoutedEventArgs const&)
    {
        bool syncEnabled = TagText(sender, L"sync") != L"nonsync";
        AppSettings::SetBool(AppSettings::AudioSyncKey, syncEnabled);
        ApplyAudioSyncUI(syncEnabled);
    }

    void SettingsPage::AudioLatencyButton_Click(winrt::Windows::Foundation::IInspectable const& sender, RoutedEventArgs const&)
    {
        int32_t ms = AppSettings::DefaultAudioLatencyMs;
        try { ms = std::stoi(std::wstring(TagText(sender, L"50").c_str())); }
        catch (...) {}
        if (ms < 20 || ms > 200)
            ms = AppSettings::DefaultAudioLatencyMs;
        AppSettings::SetInt(AppSettings::AudioLatencyMsKey, ms);
        ApplyAudioLatencyUI(ms);
    }

    void SettingsPage::AudioSampleRateButton_Click(winrt::Windows::Foundation::IInspectable const& sender, RoutedEventArgs const&)
    {
        int32_t rate = AppSettings::DefaultAudioSampleRate;
        try { rate = std::stoi(std::wstring(TagText(sender, L"48000").c_str())); }
        catch (...) {}
        if (rate != 22050 && rate != 32768 && rate != 48000)
            rate = AppSettings::DefaultAudioSampleRate;
        AppSettings::SetInt(AppSettings::AudioSampleRateKey, rate);
        ApplyAudioSampleRateUI(rate);
    }

    void SettingsPage::AudioInterpButton_Click(winrt::Windows::Foundation::IInspectable const& sender, RoutedEventArgs const&)
    {
        int32_t interp = AppSettings::DefaultAudioInterp;
        try { interp = std::stoi(std::wstring(TagText(sender, L"0").c_str())); }
        catch (...) {}
        if (interp < 0 || interp > 3)
            interp = AppSettings::DefaultAudioInterp;
        AppSettings::SetInt(AppSettings::AudioInterpKey, interp);
        ApplyAudioInterpUI(interp);
    }

    void SettingsPage::RenderModeButton_Click(winrt::Windows::Foundation::IInspectable const& sender, RoutedEventArgs const&)
    {
        hstring mode = TagText(sender, AppSettings::RenderModeCpuGpu);
        if (mode != AppSettings::RenderModeCpu && mode != AppSettings::RenderModeAngle)
            mode = AppSettings::RenderModeCpuGpu;
        AppSettings::SetString(AppSettings::RenderModeKey, mode);
        ApplyRenderModeUI(mode);
    }
}
