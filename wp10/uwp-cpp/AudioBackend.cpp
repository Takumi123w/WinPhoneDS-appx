#include "pch.h"

namespace
{
    // AudioGraph implements IClosable; Close is not projected directly in C++/CX.
    void CloseGraph(Windows::Media::Audio::AudioGraph^ graph)
    {
        if (graph)
            safe_cast<Windows::Foundation::IClosable^>(graph)->Close();
    }
}

#include "BitmapUtil.h"
#include "AudioBackend.h"

using namespace concurrency;
using namespace Platform;
using namespace Windows::Foundation;
using namespace Windows::Foundation::Metadata;
using namespace Windows::Media;
using namespace Windows::Media::Audio;
using namespace Windows::Media::Core;
using namespace Windows::Media::MediaProperties;
using namespace Windows::Media::Render;
using namespace Windows::Storage::Streams;
using namespace Windows::UI::Xaml::Controls;

// ABI interface exposed by AudioFrame's IMemoryBufferReference.
MIDL_INTERFACE("5B0D3235-4DBA-4D44-865E-8F1D0E4FD04D")
IMemoryBufferByteAccess : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetBuffer(uint8_t** value, uint32_t* capacity) = 0;
};

namespace MelonDsUwpCpp
{
    namespace
    {
        constexpr int AudioChunkFrames = 1024;
        constexpr int AudioSilenceFrames = 512;
        constexpr int64_t TicksPerSecond = 10000000; // TimeSpan counts 100 ns ticks.

        int SanitizeRate(int rate)
        {
            return (rate == 22050 || rate == 32768 || rate == 44100 || rate == 48000) ? rate : 48000;
        }
    }

    AudioBackend::AudioBackend(MediaElement^ player)
        : m_player(player)
    {
    }

    AudioBackend::~AudioBackend()
    {
        Stop();
    }

    int32_t AudioBackend::QueuedFrames() const noexcept
    {
        return mel_get_audio_size();
    }

    void AudioBackend::Start(AudioSettings const& settings)
    {
        Stop();
        if (!settings.enabled)
            return;

        mel_set_audio_quality(SanitizeRate(settings.sampleRate), settings.interpolation);
        int32_t rate = mel_get_audio_sample_rate();
        m_sampleRate = rate > 0 ? static_cast<uint32_t>(rate) : 48000u;
        m_sync = settings.sync;
        m_latencyMs = (std::max)(settings.latencyMs, 20);
        m_syncMaxFrames = static_cast<int32_t>(m_sampleRate * (std::max)(m_latencyMs, 20) / 1000);
        m_timestamp = TimeSpan{ 0 };
        m_lastL = 0;
        m_lastR = 0;
        m_sessionId++;
        uint32_t sessionId = m_sessionId;

        // AudioGraph was introduced in Windows 10 1607. Windows 10 Mobile 10586 only
        // has MediaStreamSource, so silently fall back there.
        bool graphAvailable = ApiInformation::IsTypePresent(ref new String(L"Windows.Media.Audio.AudioGraph"));
        if (settings.graphMode && graphAvailable)
            StartGraphAsync(sessionId, settings);
        else
            StartMediaStreamSource(settings);
    }

    void AudioBackend::StartMediaStreamSource(AudioSettings const&)
    {
        try
        {
            auto encoding = AudioEncodingProperties::CreatePcm(m_sampleRate, 2, 16);
            auto descriptor = ref new AudioStreamDescriptor(encoding);
            auto source = ref new MediaStreamSource(descriptor);
            int32_t bufferMs = m_sync ? m_latencyMs : (std::max)(m_latencyMs, 60);
            TimeSpan buffer{ static_cast<int64_t>(bufferMs) * 10000 };
            source->BufferTime = buffer;
            source->CanSeek = false;

            m_startingToken = source->Starting += ref new TypedEventHandler<MediaStreamSource^, MediaStreamSourceStartingEventArgs^>(
                [this](MediaStreamSource^ s, MediaStreamSourceStartingEventArgs^ a) { AudioSource_Starting(s, a); });
            m_sampleToken = source->SampleRequested += ref new TypedEventHandler<MediaStreamSource^, MediaStreamSourceSampleRequestedEventArgs^>(
                [this](MediaStreamSource^ s, MediaStreamSourceSampleRequestedEventArgs^ a) { AudioSource_SampleRequested(s, a); });

            m_audioSource = source;
            m_active = true;
            m_player->SetMediaStreamSource(source);
            m_player->Play();
        }
        catch (...)
        {
            // Audio is optional; keep emulation running if the pipeline fails.
            Stop();
        }
    }

    void AudioBackend::StartGraphAsync(uint32_t sessionId, AudioSettings)
    {
        auto self = shared_from_this();
        auto settings = ref new AudioGraphSettings(AudioRenderCategory::GameEffects);
        if (!m_sync || m_latencyMs <= 50)
        {
            settings->QuantumSizeSelectionMode = QuantumSizeSelectionMode::LowestLatency;
        }
        else if (m_latencyMs <= 100)
        {
            settings->QuantumSizeSelectionMode = QuantumSizeSelectionMode::SystemDefault;
        }
        else
        {
            settings->QuantumSizeSelectionMode = QuantumSizeSelectionMode::ClosestToDesired;
            settings->DesiredSamplesPerQuantum = static_cast<uint32_t>(m_sampleRate * m_latencyMs / 1000);
        }

        create_task(AudioGraph::CreateAsync(settings), task_continuation_context::use_current())
            .then([self, sessionId](CreateAudioGraphResult^ createResult) -> task<void>
        {
            if (sessionId != self->m_sessionId)
            {
                if (createResult->Status == AudioGraphCreationStatus::Success && createResult->Graph)
                    CloseGraph(createResult->Graph);
                return task_from_result();
            }
            if (createResult->Status != AudioGraphCreationStatus::Success)
                return task_from_result();

            AudioGraph^ graph = createResult->Graph;
            return create_task(graph->CreateDeviceOutputNodeAsync(), task_continuation_context::use_current())
                .then([self, sessionId, graph](CreateAudioDeviceOutputNodeResult^ outputResult)
            {
                if (sessionId != self->m_sessionId)
                {
                    CloseGraph(graph);
                    return;
                }
                if (outputResult->Status != AudioDeviceNodeCreationStatus::Success)
                {
                    CloseGraph(graph);
                    return;
                }

                auto nodeEncoding = AudioEncodingProperties::CreatePcm(self->m_sampleRate, 2, 32);
                nodeEncoding->Subtype = ref new String(L"float");
                AudioFrameInputNode^ inputNode = graph->CreateFrameInputNode(nodeEncoding);
                inputNode->AddOutgoingConnection(outputResult->DeviceOutputNode);

                self->m_audioGraph = graph;
                self->m_inputNode = inputNode;
                self->m_active = true;
                self->m_graphToken = graph->QuantumStarted += ref new TypedEventHandler<AudioGraph^, Object^>(
                    [self](AudioGraph^ s, Object^ a) { self->AudioGraph_QuantumStarted(s, a); });
                graph->Start();
            }, task_continuation_context::use_current());
        }, task_continuation_context::use_current()).then([self, sessionId](task<void> t)
        {
            try
            {
                t.get();
            }
            catch (...)
            {
                if (sessionId == self->m_sessionId)
                    self->Stop();
            }
        }, task_continuation_context::use_current());
    }

    void AudioBackend::TrimAudioBacklogForNonSync()
    {
        if (m_sync || m_syncMaxFrames <= 0)
            return;
        int32_t maxQueued = (std::max)(m_syncMaxFrames * 3, AudioChunkFrames * 4);
        std::vector<int16_t> discard(static_cast<size_t>(AudioChunkFrames) * 2);
        for (int i = 0; i < 4; i++)
        {
            int32_t queued = mel_get_audio_size();
            if (queued <= maxQueued)
                break;
            int32_t toDrop = (std::min)(queued - maxQueued, AudioChunkFrames);
            if (mel_read_audio(discard.data(), toDrop) <= 0)
                break;
        }
    }

    void AudioBackend::AudioSource_Starting(MediaStreamSource^, MediaStreamSourceStartingEventArgs^ args)
    {
        args->Request->SetActualStartPosition(m_timestamp);
    }

    void AudioBackend::AudioSource_SampleRequested(MediaStreamSource^, MediaStreamSourceSampleRequestedEventArgs^ args)
    {
        if (!m_active)
        {
            args->Request->Sample = nullptr;
            return;
        }

        try
        {
            TrimAudioBacklogForNonSync();

            const int targetFrames = AudioChunkFrames;
            std::vector<int16_t> shorts(static_cast<size_t>(targetFrames) * 2, 0);
            int readFrames = mel_read_audio(shorts.data(), targetFrames);
            int frames = targetFrames;

            if (readFrames > 0)
            {
                m_lastL = shorts[(readFrames - 1) * 2];
                m_lastR = shorts[(readFrames - 1) * 2 + 1];
                for (int i = readFrames; i < targetFrames; i++)
                {
                    m_lastL = static_cast<int16_t>((m_lastL * 15) >> 4);
                    m_lastR = static_cast<int16_t>((m_lastR * 15) >> 4);
                    shorts[i * 2] = m_lastL;
                    shorts[i * 2 + 1] = m_lastR;
                }
            }
            else if (m_sync)
            {
                frames = AudioSilenceFrames;
            }
            else
            {
                for (int i = 0; i < targetFrames; i++)
                {
                    m_lastL = static_cast<int16_t>((m_lastL * 15) >> 4);
                    m_lastR = static_cast<int16_t>((m_lastR * 15) >> 4);
                    shorts[i * 2] = m_lastL;
                    shorts[i * 2 + 1] = m_lastR;
                }
            }

            uint32_t byteCount = static_cast<uint32_t>(frames) * 4;
            auto buffer = ref new Buffer(byteCount);
            CopyToBuffer(buffer, shorts.data(), byteCount);
            auto sample = MediaStreamSample::CreateFromBuffer(buffer, m_timestamp);
            TimeSpan duration{ static_cast<int64_t>(frames) * TicksPerSecond / static_cast<int64_t>(m_sampleRate.load()) };
            sample->Duration = duration;
            m_timestamp = TimeSpan{ m_timestamp.Duration + duration.Duration };
            args->Request->Sample = sample;
        }
        catch (...)
        {
            args->Request->Sample = nullptr;
        }
    }

    void AudioBackend::AudioGraph_QuantumStarted(AudioGraph^ sender, Object^)
    {
        if (!m_active || !m_inputNode)
            return;

        try
        {
            TrimAudioBacklogForNonSync();

            uint32_t frames = sender->SamplesPerQuantum;
            if (frames == 0)
                frames = AudioSilenceFrames;
            size_t totalSamples = static_cast<size_t>(frames) * 2;
            if (m_graphSamples.size() < totalSamples)
                m_graphSamples.resize(totalSamples);

            int readFrames = mel_read_audio(m_graphSamples.data(), static_cast<int>(frames));
            size_t readSamples = readFrames > 0 ? static_cast<size_t>(readFrames) * 2 : 0;
            if (readFrames > 0)
            {
                m_lastL = m_graphSamples[(readFrames - 1) * 2];
                m_lastR = m_graphSamples[(readFrames - 1) * 2 + 1];
            }

            AudioFrame^ audioFrame = ref new AudioFrame(static_cast<uint32_t>(totalSamples * sizeof(float)));
            // The locked buffer and its reference must stay alive until the samples are written.
            auto audioBuffer = audioFrame->LockBuffer(AudioBufferAccessMode::Write);
            auto memRef = audioBuffer->CreateReference();
            Microsoft::WRL::ComPtr<IMemoryBufferByteAccess> byteAccess;
            reinterpret_cast<IUnknown*>(memRef)->QueryInterface(IID_PPV_ARGS(&byteAccess));
            uint8_t* raw = nullptr;
            uint32_t capacity = 0;
            byteAccess->GetBuffer(&raw, &capacity);
            auto out = reinterpret_cast<float*>(raw);
            size_t maxFloats = capacity / sizeof(float);
            size_t count = (std::min)(totalSamples, maxFloats);

            if (!m_sync && readSamples < count)
            {
                for (size_t i = 0; i < readSamples; i++)
                    out[i] = m_graphSamples[i] / 32768.0f;
                for (size_t i = readSamples; i + 1 < count; i += 2)
                {
                    m_lastL = static_cast<int16_t>((m_lastL * 15) >> 4);
                    m_lastR = static_cast<int16_t>((m_lastR * 15) >> 4);
                    out[i] = m_lastL / 32768.0f;
                    out[i + 1] = m_lastR / 32768.0f;
                }
            }
            else
            {
                for (size_t i = 0; i < count; i++)
                    out[i] = i < readSamples ? m_graphSamples[i] / 32768.0f : 0.0f;
            }

            m_inputNode->AddFrame(audioFrame);
        }
        catch (...)
        {
            // Ignore transient errors inside the real-time audio callback.
        }
    }

    void AudioBackend::Stop()
    {
        m_active = false;
        m_sessionId++;

        if (m_audioGraph)
        {
            try
            {
                m_audioGraph->QuantumStarted -= m_graphToken;
                m_audioGraph->Stop();
                CloseGraph(m_audioGraph);
            }
            catch (...) {}
            m_audioGraph = nullptr;
        }
        m_inputNode = nullptr;

        if (m_audioSource)
        {
            try
            {
                m_audioSource->Starting -= m_startingToken;
                m_audioSource->SampleRequested -= m_sampleToken;
            }
            catch (...) {}
            m_audioSource = nullptr;
        }
        try
        {
            m_player->Stop();
            m_player->Source = nullptr;
        }
        catch (...) {}
    }
}
