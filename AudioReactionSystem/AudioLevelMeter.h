// Audio Reaction System
// Cem Akkaya | https://www.cemakkaya.com

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

struct FAudioLevelReading
{
    float RmsPercent = 0.0f;
    float PeakPercent = 0.0f;
    size_t SampleCount = 0;
};

class FAudioLevelMeter
{
public:
    using FOnLevel = std::function<void(const FAudioLevelReading&)>;

    FAudioLevelMeter(size_t InSamplesPerReading, FOnLevel InOnLevel);

    void AddSamples(const int16_t* InSamples, size_t InSampleCount);
    void Flush();
    void Reset();

private:
    void PublishReading();

    size_t SamplesPerReading;
    FOnLevel OnLevel;
    size_t CurrentSampleCount = 0;
    double SumOfSquares = 0.0;
    int32_t PeakMagnitude = 0;
};
