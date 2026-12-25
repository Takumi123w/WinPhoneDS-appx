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

    // Manages the UWP audio pipeline in C++/CX, pulling PCM directly from the
    // statically linked melonDS core via mel_read_audio (no C# / P/Invoke).
    class AudioBackend : public std::enable_shared_from_this<AudioBackend>
    {
    public:
        explicit AudioBackend(Windows::UI::Xaml::Controls::MediaElement^ player);
        ~AudioBackend();

        void Start(AudioSettings const& settings);
        void Stop();
        bool Active() const noexcept { return m_active.load(); }
        uint32_t SampleRate() const noexcept { return m_sampleRate.load(); }
        int32_t QueuedFrames() const noexcept;

    private:
        void StartGraphAsync(uint32_t sessionId, AudioSettings settings);
        void StartMediaStreamSource(AudioSettings const& settings);
        void TrimAudioBacklogForNonSync();

        void AudioSource_Starting(Windows::Media::Core::MediaStreamSource^ sender,
                                  Windows::Media::Core::MediaStreamSourceStartingEventArgs^ args);
        void AudioSource_SampleRequested(Windows::Media::Core::MediaStreamSource^ sender,
                                         Windows::Media::Core::MediaStreamSourceSampleRequestedEventArgs^ args);
        void AudioGraph_QuantumStarted(Windows::Media::Audio::AudioGraph^ sender, Platform::Object^ args);

        Windows::UI::Xaml::Controls::MediaElement^ m_player;
        Windows::Media::Core::MediaStreamSource^ m_audioSource = nullptr;
        Windows::Media::Audio::AudioGraph^ m_audioGraph = nullptr;
        Windows::Media::Audio::AudioFrameInputNode^ m_inputNode = nullptr;
        Windows::Foundation::EventRegistrationToken m_graphToken{};
        Windows::Foundation::EventRegistrationToken m_startingToken{};
        Windows::Foundation::EventRegistrationToken m_sampleToken{};

        std::atomic<bool> m_active{ false };
        std::atomic<uint32_t> m_sampleRate{ 48000 };
        bool m_sync = true;
        int32_t m_syncMaxFrames = 0;
        int32_t m_latencyMs = 50;
        uint32_t m_sessionId = 0;
        Windows::Foundation::TimeSpan m_timestamp{ 0 };
        int16_t m_lastL = 0;
        int16_t m_lastR = 0;
        std::vector<int16_t> m_graphSamples;
    };
}
