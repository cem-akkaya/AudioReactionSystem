// Audio Reaction System
// Cem Akkaya | https://www.cemakkaya.com

#pragma once

#include "AudioSample.h"

#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <vector>

struct FAudioTriggerSettings
{
    float MatchThreshold = 0.75f;
    float MinimumWindowRms = 0.01f;
    float CooldownSeconds = 1.0f;
    size_t BlockSize = 1024;
};

struct FAudioTriggerEvent
{
    uint64_t StartSample = 0;
    float MatchScore = 0.0f;
};

class FAudioTriggerDetector
{
public:
    using FOnTriggered = std::function<void(const FAudioTriggerEvent&)>;

    FAudioTriggerDetector(const FAudioSample& InReference, const FAudioTriggerSettings& InSettings, FOnTriggered InOnTriggered);

    void AddSamples(const float* InSamples, size_t InSampleCount, int InSampleRate);
    void Flush();
    void Reset();

private:
    static constexpr size_t SpectralWindowSize = 1024;
    static constexpr size_t SpectralHopSize = 256;
    static constexpr size_t SpectralBandCount = 24;
    static constexpr double EarlyMatchSeconds = 0.75;
    using FSpectralFrame = std::array<double, SpectralBandCount>;

    static void Transform(std::vector<std::complex<double>>& Values, bool bInverse);
    static double CenterSpectralFrames(std::vector<FSpectralFrame>& Frames);
    void ProcessBlock(const float* InSamples, size_t InSampleCount);
    void InitializeSpectralReference(const std::vector<float>& InReferenceSamples);
    FSpectralFrame MakeSpectralFrame(const float* InSamples, double& OutRms) const;
    void ProcessSpectralSamples(const float* InSamples, size_t InSampleCount);
    void TrySpectralMatch(const std::vector<FSpectralFrame>& InReferenceFrames, double InReferenceEnergy, double InThreshold, bool bEarlyMatch);
    double CalculateSpectralMatchScore(const std::vector<FSpectralFrame>& InReferenceFrames, double InReferenceEnergy) const;

    int SampleRate;
    size_t ReferenceLength;
    size_t TransformLength;
    double ReferenceEnergy;
    uint64_t CooldownSamples;
    uint64_t ProcessedSamples = 0;
    uint64_t NextAllowedStart = 0;
    FAudioTriggerSettings Settings;
    FOnTriggered OnTriggered;
    std::vector<std::complex<double>> ReferenceSpectrum;
    std::vector<float> History;
    std::vector<float> PendingSamples;
    std::array<double, SpectralWindowSize> SpectralWindow{};
    std::array<size_t, SpectralBandCount> SpectralBandStarts{};
    std::array<size_t, SpectralBandCount> SpectralBandEnds{};
    double SpectralWindowScale = 0.0;
    double ReferenceSpectralEnergy = 0.0;
    double EarlyReferenceSpectralEnergy = 0.0;
    uint64_t NextSpectralFrameStart = 0;
    std::vector<FSpectralFrame> CenteredReferenceSpectralFrames;
    std::vector<FSpectralFrame> CenteredEarlyReferenceSpectralFrames;
    std::deque<FSpectralFrame> LiveSpectralFrames;
    std::deque<double> LiveSpectralRms;
    std::vector<float> PendingSpectralSamples;
};
