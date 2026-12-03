// Audio Reaction System
// Cem Akkaya | https://www.cemakkaya.com

#pragma once

#include "AudioSample.h"

#include <cstddef>
#include <vector>

class FAudioSampleRecorder
{
public:
    FAudioSampleRecorder(int InSampleRate, size_t InTargetSampleCount);

    void AddSamples(const float* InSamples, size_t InSampleCount);
    bool IsComplete() const;
    FAudioSample FinishRecording();

private:
    int SampleRate;
    size_t TargetSampleCount;
    std::vector<float> Samples;
};
