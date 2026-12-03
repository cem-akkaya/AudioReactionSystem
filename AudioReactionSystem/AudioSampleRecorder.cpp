// Audio Reaction System
// Cem Akkaya | https://www.cemakkaya.com

#include "AudioSampleRecorder.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

FAudioSampleRecorder::FAudioSampleRecorder(int InSampleRate, size_t InTargetSampleCount)
    : SampleRate(InSampleRate), TargetSampleCount(InTargetSampleCount)
{
    if (SampleRate <= 0 || TargetSampleCount == 0)
    {
        throw std::invalid_argument("A recording needs a sample rate and a target length.");
    }

    Samples.reserve(TargetSampleCount);
}

void FAudioSampleRecorder::AddSamples(const float* InSamples, size_t InSampleCount)
{
    if (InSampleCount == 0)
    {
        return;
    }

    if (InSamples == nullptr)
    {
        throw std::invalid_argument("Audio samples cannot be null.");
    }

    const size_t RemainingCount = TargetSampleCount - Samples.size();
    const size_t CopyCount = std::min(RemainingCount, InSampleCount);
    Samples.insert(Samples.end(), InSamples, InSamples + CopyCount);
}

bool FAudioSampleRecorder::IsComplete() const
{
    return Samples.size() == TargetSampleCount;
}

FAudioSample FAudioSampleRecorder::FinishRecording()
{
    if (!IsComplete())
    {
        throw std::logic_error("The reference recording is incomplete.");
    }

    return FAudioSample(SampleRate, std::move(Samples));
}
