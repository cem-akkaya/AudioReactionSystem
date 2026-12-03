// Audio Reaction System
// Cem Akkaya | https://www.cemakkaya.com

#pragma once

#include <vector>
#include <string>

class FAudioSample
{
public:
    FAudioSample(int InSampleRate, std::vector<float> InSamples);

    int GetSampleRate() const;
    const std::vector<float>& GetSamples() const;
    void SaveWav(const std::string& Path) const;
    static FAudioSample LoadWav(const std::string& Path);

private:
    int SampleRate;
    std::vector<float> Samples;
};
