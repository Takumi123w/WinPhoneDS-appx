#pragma once

#include "pch.h"
#include "MainPage.g.h"
#include "AppSettings.h"
#include "AudioBackend.h"

namespace winrt::MelonDsUwpCpp::implementation
{
    struct MainPage : MainPageT<MainPage>
    {
        MainPage();
        ~MainPage();

        void OnNavigatedTo(winrt::Windows::UI::Xaml::Navigation::NavigationEventArgs const& e);
        void MainPage_Unloaded(IInspectable const& sender,
                               winrt::Windows::UI::Xaml::RoutedEventArgs const& e);

        void GamesButton_Click(IInspectable const& sender,
                               winrt::Windows::UI::Xaml::RoutedEventArgs const& e);
        void LogButton_Click(IInspectable const& sender,
                             winrt::Windows::UI::Xaml::RoutedEventArgs const& e);
        void CloseLogButton_Click(IInspectable const& sender,
                                  winrt::Windows::UI::Xaml::RoutedEventArgs const& e);
        void CopyLogButton_Click(IInspectable const& sender,
                                 winrt::Windows::UI::Xaml::RoutedEventArgs const& e);

        void PerfOverlayToggleItem_Click(IInspectable const& sender,
                                         winrt::Windows::UI::Xaml::RoutedEventArgs const& e);
        void KeypadToggleItem_Click(IInspectable const& sender,
                                    winrt::Windows::UI::Xaml::RoutedEventArgs const& e);
        void FrameskipItem_Click(IInspectable const& sender,
                                 winrt::Windows::UI::Xaml::RoutedEventArgs const& e);
        void AudioModeItem_Click(IInspectable const& sender,
                                 winrt::Windows::UI::Xaml::RoutedEventArgs const& e);

        void ScreenHost_SizeChanged(IInspectable const& sender,
                                    winrt::Windows::UI::Xaml::SizeChangedEventArgs const& e);
        void Key_PointerPressed(IInspectable const& sender,
                                winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs const& e);
        void Key_PointerReleased(IInspectable const& sender,
                                 winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs const& e);
        void Screen_PointerPressed(IInspectable const& sender,
                                   winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs const& e);
        void Screen_PointerMoved(IInspectable const& sender,
                                 winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs const& e);
        void Screen_PointerReleased(IInspectable const& sender,
                                    winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs const& e);

    private:
        winrt::fire_and_forget LoadRomAsync(winrt::hstring const& token);
        winrt::fire_and_forget ShowLogAsync();
        winrt::fire_and_forget CopyLogAsync();

        void OnRendering(IInspectable const& sender, IInspectable const& args);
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
        void ApplyAudioModeChecks(winrt::hstring const& mode);

        static void Capture(winrt::Windows::UI::Xaml::UIElement const& element,
                            winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs const& e,
                            bool capture);
        void SetKeyFromTag(IInspectable const& sender, int pressed);
        void SetTouch(winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs const& e, int pressed);

        static constexpr int ScreenWidth = 256;
        static constexpr int ScreenHeight = 384;
        static constexpr double TargetFrameMs = 1000.0 / 60.0;

        winrt::Windows::UI::Xaml::Media::Imaging::WriteableBitmap m_bitmap{ nullptr };
        std::vector<uint32_t> m_frame;
        std::shared_ptr<AudioBackend> m_audio;
        winrt::event_token m_renderingToken{};

        bool m_initialized = false;
        bool m_running = false;
        bool m_navigatingAway = false;
        bool m_gpuPresenterActive = false;
        bool m_perfOverlayEnabled = true;
        winrt::hstring m_currentRomKey;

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

namespace winrt::MelonDsUwpCpp::factory_implementation
{
    struct MainPage : MainPageT<MainPage, implementation::MainPage> {};
}
