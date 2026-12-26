#include "pch.h"
#include "AppSettings.h"
#include "SettingsPage.xaml.h"
#include "SettingsPage.g.hpp"
#include "StartPage.xaml.h"

using namespace Platform;
using namespace Windows::UI;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using namespace Windows::UI::Xaml::Media;
using namespace Windows::UI::Xaml::Navigation;

namespace MelonDsUwpCpp
{
    namespace
    {
        SolidColorBrush^ AccentBrush()
        {
            return ref new SolidColorBrush(ColorHelper::FromArgb(255, 0, 171, 169));
        }
        SolidColorBrush^ InactiveBrush()
        {
            return ref new SolidColorBrush(ColorHelper::FromArgb(255, 38, 38, 38));
        }
        SolidColorBrush^ BlackBrush()
        {
            return ref new SolidColorBrush(Colors::Black);
        }
        SolidColorBrush^ WhiteBrush()
        {
            return ref new SolidColorBrush(Colors::White);
        }
        String^ TagText(Object^ sender, String^ fallback)
        {
            auto element = dynamic_cast<FrameworkElement^>(sender);
            if (!element)
                return fallback;
            String^ tag = dynamic_cast<String^>(element->Tag);
            return tag ? tag : fallback;
        }
    }

    SettingsPage::SettingsPage()
    {
        InitializeComponent();
    }

    void SettingsPage::OnNavigatedTo(NavigationEventArgs^)
    {
        m_isLoading = true;
        DefaultKeypadSwitch->IsOn = AppSettings::GetBool(AppSettings::ShowKeypadDefaultKey, true);
        AudioEnabledSwitch->IsOn = AppSettings::GetBool(AppSettings::AudioEnabledKey, true);
        ApplyAudioModeUI(AppSettings::GetString(AppSettings::AudioModeKey, ref new String(AppSettings::AudioModeMss)));
        ApplyAudioSyncUI(AppSettings::GetBool(AppSettings::AudioSyncKey, true));
        ApplyAudioLatencyUI(AppSettings::GetInt(AppSettings::AudioLatencyMsKey, AppSettings::DefaultAudioLatencyMs));
        ApplyAudioSampleRateUI(AppSettings::GetInt(AppSettings::AudioSampleRateKey, AppSettings::DefaultAudioSampleRate));
        ApplyAudioInterpUI(AppSettings::GetInt(AppSettings::AudioInterpKey, AppSettings::DefaultAudioInterp));
        ApplyRenderModeUI(AppSettings::GetString(AppSettings::RenderModeKey, ref new String(AppSettings::RenderModeCpuGpu)));
        m_isLoading = false;
    }

    void SettingsPage::SetOptionState(Border^ border, Button^ button, bool active)
    {
        border->Background = active ? AccentBrush() : InactiveBrush();
        button->Foreground = active ? BlackBrush() : WhiteBrush();
    }

    void SettingsPage::ApplyAudioModeUI(String^ mode)
    {
        bool useGraph = ToWide(mode) == AppSettings::AudioModeGraph;
        MssOptionBorder->Background = useGraph ? InactiveBrush() : AccentBrush();
        AudioModeMssButton->Foreground = useGraph ? WhiteBrush() : BlackBrush();
        GraphOptionBorder->Background = useGraph ? AccentBrush() : InactiveBrush();
        AudioModeGraphButton->Foreground = useGraph ? BlackBrush() : WhiteBrush();
    }

    void SettingsPage::ApplyAudioSyncUI(bool syncEnabled)
    {
        SetOptionState(AudioSyncOnBorder, AudioSyncOnButton, syncEnabled);
        SetOptionState(AudioSyncOffBorder, AudioSyncOffButton, !syncEnabled);
    }

    void SettingsPage::ApplyAudioLatencyUI(int32_t latencyMs)
    {
        SetOptionState(Latency20Border, Latency20Button, latencyMs == 20);
        SetOptionState(Latency50Border, Latency50Button, latencyMs == 50);
        SetOptionState(Latency100Border, Latency100Button, latencyMs == 100);
        SetOptionState(Latency200Border, Latency200Button, latencyMs == 200);
    }

    void SettingsPage::ApplyAudioSampleRateUI(int32_t sampleRate)
    {
        SetOptionState(Rate22Border, Rate22Button, sampleRate == 22050);
        SetOptionState(Rate32Border, Rate32Button, sampleRate == 32768);
        SetOptionState(Rate48Border, Rate48Button, sampleRate == 48000);
    }

    void SettingsPage::ApplyAudioInterpUI(int32_t interp)
    {
        SetOptionState(Interp0Border, Interp0Button, interp == 0);
        SetOptionState(Interp1Border, Interp1Button, interp == 1);
        SetOptionState(Interp2Border, Interp2Button, interp == 2);
        SetOptionState(Interp3Border, Interp3Button, interp == 3);
    }

    void SettingsPage::ApplyRenderModeUI(String^ mode)
    {
        bool isCpu = ToWide(mode) == AppSettings::RenderModeCpu;
        bool isAngle = ToWide(mode) == AppSettings::RenderModeAngle;
        bool isD3D11 = !isCpu && !isAngle;
        SetOptionState(RenderCpuBorder, RenderCpuButton, isCpu);
        SetOptionState(RenderCpuGpuBorder, RenderCpuGpuButton, isD3D11);
        SetOptionState(RenderAngleBorder, RenderAngleButton, isAngle);
    }

    void SettingsPage::BackButton_Click(Object^, RoutedEventArgs^)
    {
        if (Frame->CanGoBack)
            Frame->GoBack();
        else
            Frame->Navigate(StartPage::typeid);
    }

    void SettingsPage::DefaultKeypadSwitch_Toggled(Object^, RoutedEventArgs^)
    {
        if (!m_isLoading)
            AppSettings::SetBool(AppSettings::ShowKeypadDefaultKey, DefaultKeypadSwitch->IsOn);
    }

    void SettingsPage::AudioEnabledSwitch_Toggled(Object^, RoutedEventArgs^)
    {
        if (!m_isLoading)
            AppSettings::SetBool(AppSettings::AudioEnabledKey, AudioEnabledSwitch->IsOn);
    }

    void SettingsPage::AudioModeButton_Click(Object^ sender, RoutedEventArgs^)
    {
        String^ mode = TagText(sender, ref new String(AppSettings::AudioModeMss));
        if (ToWide(mode) != AppSettings::AudioModeGraph)
            mode = ref new String(AppSettings::AudioModeMss);
        AppSettings::SetString(AppSettings::AudioModeKey, mode);
        ApplyAudioModeUI(mode);
    }

    void SettingsPage::AudioSyncButton_Click(Object^ sender, RoutedEventArgs^)
    {
        bool syncEnabled = ToWide(TagText(sender, ref new String(L"sync"))) != L"nonsync";
        AppSettings::SetBool(AppSettings::AudioSyncKey, syncEnabled);
        ApplyAudioSyncUI(syncEnabled);
    }

    void SettingsPage::AudioLatencyButton_Click(Object^ sender, RoutedEventArgs^)
    {
        int32_t ms = AppSettings::DefaultAudioLatencyMs;
        try { ms = std::stoi(ToWide(TagText(sender, ref new String(L"50")))); }
        catch (...) {}
        if (ms < 20 || ms > 200)
            ms = AppSettings::DefaultAudioLatencyMs;
        AppSettings::SetInt(AppSettings::AudioLatencyMsKey, ms);
        ApplyAudioLatencyUI(ms);
    }

    void SettingsPage::AudioSampleRateButton_Click(Object^ sender, RoutedEventArgs^)
    {
        int32_t rate = AppSettings::DefaultAudioSampleRate;
        try { rate = std::stoi(ToWide(TagText(sender, ref new String(L"48000")))); }
        catch (...) {}
        if (rate != 22050 && rate != 32768 && rate != 48000)
            rate = AppSettings::DefaultAudioSampleRate;
        AppSettings::SetInt(AppSettings::AudioSampleRateKey, rate);
        ApplyAudioSampleRateUI(rate);
    }

    void SettingsPage::AudioInterpButton_Click(Object^ sender, RoutedEventArgs^)
    {
        int32_t interp = AppSettings::DefaultAudioInterp;
        try { interp = std::stoi(ToWide(TagText(sender, ref new String(L"0")))); }
        catch (...) {}
        if (interp < 0 || interp > 3)
            interp = AppSettings::DefaultAudioInterp;
        AppSettings::SetInt(AppSettings::AudioInterpKey, interp);
        ApplyAudioInterpUI(interp);
    }

    void SettingsPage::RenderModeButton_Click(Object^ sender, RoutedEventArgs^)
    {
        String^ mode = TagText(sender, ref new String(AppSettings::RenderModeCpuGpu));
        if (ToWide(mode) != AppSettings::RenderModeCpu && ToWide(mode) != AppSettings::RenderModeAngle)
            mode = ref new String(AppSettings::RenderModeCpuGpu);
        AppSettings::SetString(AppSettings::RenderModeKey, mode);
        ApplyRenderModeUI(mode);
    }
}
