#pragma once

#include "pch.h"
#include "SettingsPage.g.h"

namespace winrt::MelonDsUwpCpp::implementation
{
    struct SettingsPage : SettingsPageT<SettingsPage>
    {
        SettingsPage();
        void OnNavigatedTo(winrt::Windows::UI::Xaml::Navigation::NavigationEventArgs const& e);

        void BackButton_Click(winrt::Windows::Foundation::IInspectable const& sender,
                              winrt::Windows::UI::Xaml::RoutedEventArgs const& e);
        void DefaultKeypadSwitch_Toggled(winrt::Windows::Foundation::IInspectable const& sender,
                                         winrt::Windows::UI::Xaml::RoutedEventArgs const& e);
        void AudioEnabledSwitch_Toggled(winrt::Windows::Foundation::IInspectable const& sender,
                                        winrt::Windows::UI::Xaml::RoutedEventArgs const& e);
        void AudioModeButton_Click(winrt::Windows::Foundation::IInspectable const& sender,
                                   winrt::Windows::UI::Xaml::RoutedEventArgs const& e);
        void AudioSyncButton_Click(winrt::Windows::Foundation::IInspectable const& sender,
                                   winrt::Windows::UI::Xaml::RoutedEventArgs const& e);
        void AudioLatencyButton_Click(winrt::Windows::Foundation::IInspectable const& sender,
                                      winrt::Windows::UI::Xaml::RoutedEventArgs const& e);
        void AudioSampleRateButton_Click(winrt::Windows::Foundation::IInspectable const& sender,
                                         winrt::Windows::UI::Xaml::RoutedEventArgs const& e);
        void AudioInterpButton_Click(winrt::Windows::Foundation::IInspectable const& sender,
                                     winrt::Windows::UI::Xaml::RoutedEventArgs const& e);
        void RenderModeButton_Click(winrt::Windows::Foundation::IInspectable const& sender,
                                    winrt::Windows::UI::Xaml::RoutedEventArgs const& e);

    private:
        void ApplyAudioModeUI(winrt::hstring const& mode);
        void ApplyAudioSyncUI(bool syncEnabled);
        void ApplyAudioLatencyUI(int32_t latencyMs);
        void ApplyAudioSampleRateUI(int32_t sampleRate);
        void ApplyAudioInterpUI(int32_t interp);
        void ApplyRenderModeUI(winrt::hstring const& mode);
        void SetOptionState(winrt::Windows::UI::Xaml::Controls::Border const& border,
                            winrt::Windows::UI::Xaml::Controls::Button const& button,
                            bool active);

        bool m_isLoading = false;
    };
}

namespace winrt::MelonDsUwpCpp::factory_implementation
{
    struct SettingsPage : SettingsPageT<SettingsPage, implementation::SettingsPage> {};
}
