#pragma once

#include "pch.h"
#include "MainPage.g.h"
#include "AppSettings.h"
#include "AudioBackend.h"

namespace MelonDsUwpCpp
{
    public ref class MainPage sealed
    {
    public:
        MainPage();
        virtual ~MainPage();

        void OnNavigatedTo(Windows::UI::Xaml::Navigation::NavigationEventArgs^ e) override;

    private:
        void MainPage_Unloaded(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);

        void GamesButton_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);
        void LogButton_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);
        void CloseLogButton_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);
        void CopyLogButton_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);

        void PerfOverlayToggleItem_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);
        void KeypadToggleItem_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);
        void FrameskipItem_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);
        void AudioModeItem_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);

        void ScreenHost_SizeChanged(Platform::Object^ sender, Windows::UI::Xaml::SizeChangedEventArgs^ e);
        void Key_PointerPressed(Platform::Object^ sender, Windows::UI::Xaml::Input::PointerRoutedEventArgs^ e);
        void Key_PointerReleased(Platform::Object^ sender, Windows::UI::Xaml::Input::PointerRoutedEventArgs^ e);
        void Screen_PointerPressed(Platform::Object^ sender, Windows::UI::Xaml::Input::PointerRoutedEventArgs^ e);
        void Screen_PointerMoved(Platform::Object^ sender, Windows::UI::Xaml::Input::PointerRoutedEventArgs^ e);
        void Screen_PointerReleased(Platform::Object^ sender, Windows::UI::Xaml::Input::PointerRoutedEventArgs^ e);

        void LoadRomAsync(Platform::String^ token);
        void ShowLogAsync();
        void CopyLogAsync();

        void OnRendering(Platform::Object^ sender, Platform::Object^ args);
        void PresentCpuFrame();
        void InitRenderPresenter();
        void SwitchToCpuPresenter();
        void UpdateGpuScreenSize();
        void ReleaseAllInput();
        void StopEmulation();
        void StartAudio();
        void ApplyPerfOverlayVisibility(bool visible);
        void ApplyKeypadVisibility(bool visible);
        void ApplyFrameskip(int32_t value);
        void ApplyAudioModeChecks(Platform::String^ mode);

        void SetKeyFromTag(Platform::Object^ sender, int pressed);
        void SetTouch(Windows::UI::Xaml::Input::PointerRoutedEventArgs^ e, int pressed);

        Windows::UI::Xaml::Media::Imaging::WriteableBitmap^ m_bitmap;
        std::vector<uint32_t> m_frame;
        std::shared_ptr<AudioBackend> m_audio;
        Windows::Foundation::EventRegistrationToken m_renderingToken{};

        bool m_initialized = false;
        bool m_running = false;
        bool m_navigatingAway = false;
        bool m_gpuPresenterActive = false;
        bool m_perfOverlayEnabled = true;
        Platform::String^ m_currentRomKey;

        int32_t m_frameskip = AppSettings::FrameskipDynamic;
        int32_t m_dynamicSkip = 0;
        int32_t m_frameCounter = 0;
        std::chrono::steady_clock::time_point m_frameStart;
        std::chrono::steady_clock::time_point m_perfStart;
        std::chrono::steady_clock::time_point m_perfWindowStart;
        double m_perfCpuMsAccum = 0.0;
        double m_perfGpuMsAccum = 0.0;
        int32_t m_perfFrames = 0;
        int32_t m_perfDrawn = 0;
    };
}
