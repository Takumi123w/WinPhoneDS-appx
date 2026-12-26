#pragma once

#include "pch.h"
#include "SettingsPage.g.h"

namespace MelonDsUwpCpp
{
    public ref class SettingsPage sealed
    {
    public:
        SettingsPage();
        void OnNavigatedTo(Windows::UI::Xaml::Navigation::NavigationEventArgs^ e) override;

    private:
        void BackButton_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);
        void DefaultKeypadSwitch_Toggled(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);
        void AudioEnabledSwitch_Toggled(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);
        void AudioModeButton_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);
        void AudioSyncButton_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);
        void AudioLatencyButton_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);
        void AudioSampleRateButton_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);
        void AudioInterpButton_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);
        void RenderModeButton_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);

        void ApplyAudioModeUI(Platform::String^ mode);
        void ApplyAudioSyncUI(bool syncEnabled);
        void ApplyAudioLatencyUI(int32_t latencyMs);
        void ApplyAudioSampleRateUI(int32_t sampleRate);
        void ApplyAudioInterpUI(int32_t interp);
        void ApplyRenderModeUI(Platform::String^ mode);
        void SetOptionState(Windows::UI::Xaml::Controls::Border^ border,
                            Windows::UI::Xaml::Controls::Button^ button,
                            bool active);

        bool m_isLoading = false;
    };
}
