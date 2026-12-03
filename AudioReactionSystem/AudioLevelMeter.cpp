// Audio Reaction System
// Cem Akkaya | https://www.cemakkaya.com

#include "AudioLevelMeter.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

FAudioLevelMeter::FAudioLevelMeter(size_t InSamplesPerReading, FOnLevel InOnLevel)
    : SamplesPerReading(InSamplesPerReading), OnLevel(std::move(InOnLevel))
{
    if (SamplesPerReading == 0 || !OnLevel)
    {
        throw std::invalid_argument("An audio level meter needs a reading interval and callback.");
    }
}

void FAudioLevelMeter::AddSamples(const int16_t* InSamples, size_t InSampleCount)
{
    if (InSampleCount == 0)
    {
        return;
    }

    if (InSamples == nullptr)
    {
        throw std::invalid_argument("Audio samples cannot be null.");
    }

    for (size_t Index = 0; Index < InSampleCount; ++Index)
    {
        const int32_t Magnitude = std::abs(static_cast<int32_t>(InSamples[Index]));
        SumOfSquares += static_cast<double>(Magnitude) * Magnitude;
        PeakMagnitude = std::max(PeakMagnitude, Magnitude);
        ++CurrentSampleCount;

        if (CurrentSampleCount == SamplesPerReading)
        {
            PublishReading();
        }
    }
}

void FAudioLevelMeter::Flush()
{
    if (CurrentSampleCount > 0)
    {
        PublishReading();
    }
}

void FAudioLevelMeter::Reset()
{
    CurrentSampleCount = 0;
    SumOfSquares = 0.0;
    PeakMagnitude = 0;
}

void FAudioLevelMeter::PublishReading()
{
    const float RmsPercent = static_cast<float>(std::sqrt(SumOfSquares / CurrentSampleCount) * 100.0 / 32768.0);
    const float PeakPercent = static_cast<float>(PeakMagnitude * 100.0 / 32768.0);
    const FAudioLevelReading Reading{RmsPercent, PeakPercent, CurrentSampleCount};
    Reset();
    OnLevel(Reading);
}
