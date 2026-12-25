#pragma once

#include "pch.h"

namespace MelonDsUwpCpp
{
    struct AudioSettings
    {
        bool enabled = true;
        bool graphMode = false;
        bool sync = true;
        int32_t latencyMs = 50;
        int32_t sampleRate = 48000;
        int32_t interpolation = 0;
    };

    // Manages the UWP audio pipeline in C++/WinRT, pulling PCM directly from the
    // statically linked melonDS core via mel_read_audio (no C# / P/Invoke).
    class AudioBackend : public std::enable_shared_from_this<AudioBackend>
    {
    public:
        explicit AudioBackend(winrt::Windows::UI::Xaml::Controls::MediaElement const& player);
        ~AudioBackend();

        void Start(AudioSettings const& settings);
        void Stop();
        bool Active() const noexcept { return m_active.load(); }
        uint32_t SampleRate() const noexcept { return m_sampleRate; }
        int32_t QueuedFrames() const noexcept;

    private:
        winrt::fire_and_forget StartGraphAsync(uint32_t sessionId, AudioSettings settings);
        void StartMediaStreamSource(AudioSettings const& settings);
        void TrimAudioBacklogForNonSync();

        void AudioSource_Starting(
            winrt::Windows::Media::Core::MediaStreamSource const& sender,
            winrt::Windows::Media::Core::MediaStreamSourceStartingEventArgs const& args);
        void AudioSource_SampleRequested(
            winrt::Windows::Media::Core::MediaStreamSource const& sender,
            winrt::Windows::Media::Core::MediaStreamSourceSampleRequestedEventArgs const& args);
        void AudioGraph_QuantumStarted(
            winrt::Windows::Media::Audio::AudioGraph const& sender,
            winrt::Windows::Foundation::IInspectable const& args);

        winrt::Windows::UI::Xaml::Controls::MediaElement m_player;
        winrt::Windows::Media::Core::MediaStreamSource m_audioSource{ nullptr };
        winrt::Windows::Media::Audio::AudioGraph m_audioGraph{ nullptr };
        winrt::Windows::Media::Audio::AudioFrameInputNode m_inputNode{ nullptr };
        winrt::event_token m_graphToken{};
        winrt::event_token m_startingToken{};
        winrt::event_token m_sampleToken{};

        std::atomic<bool> m_active{ false };
        std::atomic<uint32_t> m_sampleRate{ 48000 };
        bool m_sync = true;
        int32_t m_syncMaxFrames = 0;
        int32_t m_latencyMs = 50;
        uint32_t m_sessionId = 0;
        winrt::Windows::Foundation::TimeSpan m_timestamp{ 0 };
        int16_t m_lastL = 0;
        int16_t m_lastR = 0;
        std::vector<int16_t> m_graphSamples;
    };
}
