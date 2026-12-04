// Audio Reaction System
// Cem Akkaya | https://www.cemakkaya.com

#include "../AudioReactionSystem/AudioSampleRecorder.h"
#include "../AudioReactionSystem/AudioTriggerDetector.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace
{
    std::vector<float> MakeSplash(size_t SampleCount)
    {
        std::vector<float> Samples(SampleCount);
        uint32_t RandomState = 0x12345678;
        for (size_t Index = 0; Index < SampleCount; ++Index)
        {
            RandomState = RandomState * 1664525u + 1013904223u;
            const float Noise = static_cast<float>((RandomState >> 8) & 0xFFFF) / 32768.0f - 1.0f;
            const float Envelope = static_cast<float>(std::exp(-5.0 * Index / SampleCount));
            Samples[Index] = Noise * Envelope;
        }
        return Samples;
    }

    void AddSplash(std::vector<float>& Stream, const std::vector<float>& Splash, size_t Start, float Gain)
    {
        for (size_t Index = 0; Index < Splash.size(); ++Index)
        {
            Stream[Start + Index] += Splash[Index] * Gain;
        }
    }

    std::vector<float> MakeSteppedCue(size_t SampleRate, size_t SampleCount)
    {
        constexpr double Pi = 3.14159265358979323846;
        constexpr std::array<double, 6> Frequencies{420.0, 1500.0, 700.0, 2200.0, 1100.0, 3000.0};
        std::vector<float> Samples(SampleCount);
        double Phase = 0.0;
        for (size_t Index = 0; Index < SampleCount; ++Index)
        {
            const size_t Step = (Index / (SampleRate / 4)) % Frequencies.size();
            Phase += 2.0 * Pi * Frequencies[Step] / SampleRate;
            Samples[Index] = 0.25f * static_cast<float>(std::sin(Phase));
        }
        return Samples;
    }
}

int main()
{
    constexpr int SampleRate = 8000;
    const std::vector<float> Splash = MakeSplash(256);

    FAudioSampleRecorder Recorder(SampleRate, Splash.size());
    Recorder.AddSamples(Splash.data(), 91);
    assert(!Recorder.IsComplete());
    Recorder.AddSamples(Splash.data() + 91, Splash.size() - 91);
    assert(Recorder.IsComplete());
    const FAudioSample Reference = Recorder.FinishRecording();

    std::vector<float> Stream(4096);
    uint32_t RandomState = 0xCAFEBABE;
    for (float& Sample : Stream)
    {
        RandomState = RandomState * 1664525u + 1013904223u;
        Sample = (static_cast<float>((RandomState >> 8) & 0xFFFF) / 32768.0f - 1.0f) * 0.025f;
    }
    AddSplash(Stream, Splash, 950, 0.6f);
    AddSplash(Stream, Splash, 1450, 0.6f);
    AddSplash(Stream, Splash, 3000, 0.35f);

    FAudioTriggerSettings Settings;
    Settings.MatchThreshold = 0.85f;
    Settings.MinimumWindowRms = 0.01f;
    Settings.CooldownSeconds = 0.1f;
    Settings.BlockSize = 128;

    std::vector<FAudioTriggerEvent> Events;
    FAudioTriggerDetector Detector(Reference, Settings, [&Events](const FAudioTriggerEvent& Event) { Events.push_back(Event); });
    for (size_t Offset = 0; Offset < Stream.size(); Offset += 73)
    {
        const size_t Count = std::min<size_t>(73, Stream.size() - Offset);
        Detector.AddSamples(Stream.data() + Offset, Count, SampleRate);
    }
    Detector.Flush();

    assert(Events.size() == 2);
    assert(Events[0].StartSample >= 948 && Events[0].StartSample <= 952);
    assert(Events[1].StartSample >= 2998 && Events[1].StartSample <= 3002);
    assert(Events[0].MatchScore > 0.85f);
    assert(Events[1].MatchScore > 0.85f);

    bool bRejectedWrongRate = false;
    try
    {
        Detector.AddSamples(Stream.data(), 1, SampleRate / 2);
    }
    catch (const std::invalid_argument&)
    {
        bRejectedWrongRate = true;
    }
    assert(bRejectedWrongRate);

    Detector.Reset();
    Events.clear();
    std::vector<float> Silence(512, 0.0f);
    Detector.AddSamples(Silence.data(), Silence.size(), SampleRate);
    Detector.Flush();
    assert(Events.empty());

    const std::vector<float> LongSplash = MakeSplash(8192);
    std::vector<float> Smoothed(LongSplash.size(), 0.0f);
    for (size_t Index = 0; Index < LongSplash.size(); ++Index)
    {
        for (size_t Tap = 0; Tap < 7 && Tap <= Index; ++Tap)
        {
            Smoothed[Index] += LongSplash[Index - Tap] / 7.0f;
        }
    }

    std::vector<float> Background(4 * 16000);
    RandomState = 0xDEADBEEF;
    for (float& Sample : Background)
    {
        RandomState = RandomState * 1664525u + 1013904223u;
        Sample = (static_cast<float>((RandomState >> 8) & 0xFFFF) / 32768.0f - 1.0f) * 0.04f;
    }
    std::vector<float> Mixed = Background;
    const size_t MixedStart = 16000 + 137;
    for (size_t Index = 0; Index < LongSplash.size(); ++Index)
    {
        float ChangedSample = Smoothed[Index];
        if (Index >= 160)
        {
            ChangedSample += 0.4f * Smoothed[Index - 160];
        }
        if (Index >= 570)
        {
            ChangedSample += 0.2f * Smoothed[Index - 570];
        }
        Mixed[MixedStart + Index] += 0.8f * ChangedSample;
    }

    FAudioTriggerSettings SpectralSettings;
    SpectralSettings.MatchThreshold = 0.5f;
    SpectralSettings.BlockSize = 4096;
    SpectralSettings.CooldownSeconds = 2.0f;
    std::vector<FAudioTriggerEvent> SpectralEvents;
    FAudioTriggerDetector SpectralDetector(FAudioSample(16000, LongSplash), SpectralSettings, [&SpectralEvents](const FAudioTriggerEvent& Event) { SpectralEvents.push_back(Event); });
    for (size_t Offset = 0; Offset < Mixed.size(); Offset += 511)
    {
        const size_t Count = std::min<size_t>(511, Mixed.size() - Offset);
        SpectralDetector.AddSamples(Mixed.data() + Offset, Count, 16000);
    }
    SpectralDetector.Flush();
    assert(SpectralEvents.size() == 1);
    assert(SpectralEvents[0].StartSample >= MixedStart - 1024 && SpectralEvents[0].StartSample <= MixedStart + 1024);

    SpectralEvents.clear();
    SpectralDetector.Reset();
    SpectralDetector.AddSamples(Background.data(), Background.size(), 16000);
    SpectralDetector.Flush();
    assert(SpectralEvents.empty());

    const std::vector<float> EarlyCue = MakeSteppedCue(16000, 3 * 16000);
    std::vector<float> EarlyStream(6 * 16000);
    RandomState = 0xA1B2C3D4;
    for (float& Sample : EarlyStream)
    {
        RandomState = RandomState * 1664525u + 1013904223u;
        Sample = (static_cast<float>((RandomState >> 8) & 0xFFFF) / 32768.0f - 1.0f) * 0.01f;
    }
    const size_t EarlyCueStart = 2 * 16000 + 137;
    AddSplash(EarlyStream, Splash, 8000, 0.6f);
    AddSplash(EarlyStream, EarlyCue, EarlyCueStart, 0.8f);

    FAudioTriggerSettings EarlySettings;
    EarlySettings.MatchThreshold = 0.75f;
    EarlySettings.BlockSize = 4096;
    std::vector<FAudioTriggerEvent> EarlyEvents;
    FAudioTriggerDetector EarlyDetector(FAudioSample(16000, EarlyCue), EarlySettings, [&EarlyEvents](const FAudioTriggerEvent& Event) { EarlyEvents.push_back(Event); });
    size_t DetectionSample = 0;
    for (size_t Offset = 0; Offset < EarlyStream.size(); Offset += 511)
    {
        const size_t Count = std::min<size_t>(511, EarlyStream.size() - Offset);
        EarlyDetector.AddSamples(EarlyStream.data() + Offset, Count, 16000);
        if (DetectionSample == 0 && !EarlyEvents.empty())
        {
            DetectionSample = Offset + Count;
        }
    }
    EarlyDetector.Flush();
    assert(EarlyEvents.size() == 1);
    assert(EarlyEvents[0].StartSample >= EarlyCueStart - 1024 && EarlyEvents[0].StartSample <= EarlyCueStart + 1024);
    assert(DetectionSample >= EarlyCueStart + 16000 && DetectionSample < EarlyCueStart + 2 * 16000);
}
