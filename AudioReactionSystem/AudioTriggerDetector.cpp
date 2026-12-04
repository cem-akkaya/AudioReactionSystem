// Audio Reaction System
// Cem Akkaya | https://www.cemakkaya.com

#include "AudioTriggerDetector.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace
{
    constexpr double Pi = 3.14159265358979323846;
}

FAudioTriggerDetector::FAudioTriggerDetector(const FAudioSample& InReference, const FAudioTriggerSettings& InSettings, FOnTriggered InOnTriggered)
    : SampleRate(InReference.GetSampleRate()), ReferenceLength(InReference.GetSamples().size()), TransformLength(1), ReferenceEnergy(0.0), CooldownSamples(0), Settings(InSettings), OnTriggered(std::move(InOnTriggered))
{
    if (SampleRate <= 0 || ReferenceLength < 32 || Settings.BlockSize == 0 || Settings.MatchThreshold <= 0.0f || Settings.MatchThreshold > 1.0f || Settings.MinimumWindowRms < 0.0f || Settings.CooldownSeconds < 0.0f || !OnTriggered)
    {
        throw std::invalid_argument("Invalid audio trigger configuration.");
    }

    const std::vector<float>& ReferenceSamples = InReference.GetSamples();
    double ReferenceMean = 0.0;
    for (const float Sample : ReferenceSamples)
    {
        if (!std::isfinite(Sample))
        {
            throw std::invalid_argument("Reference audio contains a non-finite sample.");
        }

        ReferenceMean += Sample;
    }
    ReferenceMean /= static_cast<double>(ReferenceLength);

    while (TransformLength < ReferenceLength + Settings.BlockSize - 1)
    {
        if (TransformLength > std::numeric_limits<size_t>::max() / 2)
        {
            throw std::invalid_argument("Reference audio is too long.");
        }
        TransformLength *= 2;
    }

    ReferenceSpectrum.assign(TransformLength, 0.0);
    for (size_t Index = 0; Index < ReferenceLength; ++Index)
    {
        const double CenteredSample = static_cast<double>(ReferenceSamples[Index]) - ReferenceMean;
        ReferenceSpectrum[ReferenceLength - Index - 1] = CenteredSample;
        ReferenceEnergy += CenteredSample * CenteredSample;
    }

    if (ReferenceEnergy <= std::numeric_limits<double>::epsilon())
    {
        throw std::invalid_argument("Reference audio has no variation to match.");
    }

    Transform(ReferenceSpectrum, false);
    InitializeSpectralReference(ReferenceSamples);
    CooldownSamples = static_cast<uint64_t>(static_cast<double>(Settings.CooldownSeconds) * SampleRate);
    Reset();
}

void FAudioTriggerDetector::AddSamples(const float* InSamples, size_t InSampleCount, int InSampleRate)
{
    if (InSampleRate != SampleRate)
    {
        throw std::invalid_argument("Live audio and the reference must use the same sample rate.");
    }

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
        if (!std::isfinite(InSamples[Index]))
        {
            throw std::invalid_argument("Live audio contains a non-finite sample.");
        }
    }

    PendingSamples.insert(PendingSamples.end(), InSamples, InSamples + InSampleCount);
    while (PendingSamples.size() >= Settings.BlockSize)
    {
        ProcessBlock(PendingSamples.data(), Settings.BlockSize);
        PendingSamples.erase(PendingSamples.begin(), PendingSamples.begin() + Settings.BlockSize);
    }
    ProcessSpectralSamples(InSamples, InSampleCount);
}

void FAudioTriggerDetector::Flush()
{
    if (!PendingSamples.empty())
    {
        ProcessBlock(PendingSamples.data(), PendingSamples.size());
        PendingSamples.clear();
    }
}

void FAudioTriggerDetector::Reset()
{
    History.assign(ReferenceLength - 1, 0.0f);
    PendingSamples.clear();
    PendingSpectralSamples.clear();
    LiveSpectralFrames.clear();
    LiveSpectralRms.clear();
    ProcessedSamples = 0;
    NextSpectralFrameStart = 0;
    NextAllowedStart = 0;
}

void FAudioTriggerDetector::InitializeSpectralReference(const std::vector<float>& InReferenceSamples)
{
    if (ReferenceLength < SpectralWindowSize || SampleRate < 400)
    {
        return;
    }

    const double MinFrequency = std::min(1000.0, SampleRate * 0.10);
    const double MaxFrequency = std::min(7000.0, SampleRate * 0.45);
    for (size_t Index = 0; Index < SpectralWindowSize; ++Index)
    {
        SpectralWindow[Index] = 0.5 * (1.0 - std::cos(2.0 * Pi * Index / (SpectralWindowSize - 1)));
        SpectralWindowScale += SpectralWindow[Index];
    }
    for (size_t Band = 0; Band < SpectralBandCount; ++Band)
    {
        const double LowFrequency = MinFrequency * std::pow(MaxFrequency / MinFrequency, static_cast<double>(Band) / SpectralBandCount);
        const double HighFrequency = MinFrequency * std::pow(MaxFrequency / MinFrequency, static_cast<double>(Band + 1) / SpectralBandCount);
        SpectralBandStarts[Band] = static_cast<size_t>(std::ceil(LowFrequency * SpectralWindowSize / SampleRate));
        SpectralBandEnds[Band] = std::max(SpectralBandStarts[Band] + 1, static_cast<size_t>(std::ceil(HighFrequency * SpectralWindowSize / SampleRate)));
    }

    std::vector<FSpectralFrame> ReferenceFrames;
    for (size_t Offset = 0; Offset + SpectralWindowSize <= ReferenceLength; Offset += SpectralHopSize)
    {
        double FrameRms = 0.0;
        ReferenceFrames.push_back(MakeSpectralFrame(InReferenceSamples.data() + Offset, FrameRms));
    }

    const size_t EarlySampleCount = std::min(ReferenceLength, static_cast<size_t>(SampleRate * EarlyMatchSeconds));
    const size_t EarlyFrameCount = EarlySampleCount >= SpectralWindowSize ? 1 + (EarlySampleCount - SpectralWindowSize) / SpectralHopSize : 0;
    if (EarlyFrameCount >= 4 && EarlyFrameCount < ReferenceFrames.size())
    {
        std::vector<FSpectralFrame> EarlyFrames(ReferenceFrames.begin(), ReferenceFrames.begin() + EarlyFrameCount);
        EarlyReferenceSpectralEnergy = CenterSpectralFrames(EarlyFrames);
        if (EarlyReferenceSpectralEnergy > std::numeric_limits<double>::epsilon())
        {
            CenteredEarlyReferenceSpectralFrames = std::move(EarlyFrames);
        }
    }

    ReferenceSpectralEnergy = CenterSpectralFrames(ReferenceFrames);
    if (ReferenceSpectralEnergy > std::numeric_limits<double>::epsilon())
    {
        CenteredReferenceSpectralFrames = std::move(ReferenceFrames);
    }
}

double FAudioTriggerDetector::CenterSpectralFrames(std::vector<FSpectralFrame>& Frames)
{
    FSpectralFrame BandMeans{};
    for (const FSpectralFrame& Frame : Frames)
    {
        for (size_t Band = 0; Band < SpectralBandCount; ++Band)
        {
            BandMeans[Band] += Frame[Band];
        }
    }
    for (double& Mean : BandMeans)
    {
        Mean /= Frames.size();
    }

    double Energy = 0.0;
    for (FSpectralFrame& Frame : Frames)
    {
        for (size_t Band = 0; Band < SpectralBandCount; ++Band)
        {
            Frame[Band] -= BandMeans[Band];
            Energy += Frame[Band] * Frame[Band];
        }
    }
    return Energy;
}

FAudioTriggerDetector::FSpectralFrame FAudioTriggerDetector::MakeSpectralFrame(const float* InSamples, double& OutRms) const
{
    std::vector<std::complex<double>> Spectrum(SpectralWindowSize, 0.0);
    double SumOfSquares = 0.0;
    for (size_t Index = 0; Index < SpectralWindowSize; ++Index)
    {
        Spectrum[Index] = static_cast<double>(InSamples[Index]) * SpectralWindow[Index];
        SumOfSquares += static_cast<double>(InSamples[Index]) * InSamples[Index];
    }
    OutRms = std::sqrt(SumOfSquares / SpectralWindowSize);
    Transform(Spectrum, false);

    FSpectralFrame Frame{};
    for (size_t Band = 0; Band < SpectralBandCount; ++Band)
    {
        double Power = 0.0;
        for (size_t Bin = SpectralBandStarts[Band]; Bin < SpectralBandEnds[Band]; ++Bin)
        {
            Power += std::norm(Spectrum[Bin]);
        }
        const double Magnitude = std::sqrt(Power / (SpectralBandEnds[Band] - SpectralBandStarts[Band])) / SpectralWindowScale;
        Frame[Band] = std::log1p(200.0 * Magnitude);
    }
    return Frame;
}

void FAudioTriggerDetector::ProcessSpectralSamples(const float* InSamples, size_t InSampleCount)
{
    if (CenteredReferenceSpectralFrames.empty())
    {
        return;
    }

    PendingSpectralSamples.insert(PendingSpectralSamples.end(), InSamples, InSamples + InSampleCount);
    while (PendingSpectralSamples.size() >= SpectralWindowSize)
    {
        double FrameRms = 0.0;
        LiveSpectralFrames.push_back(MakeSpectralFrame(PendingSpectralSamples.data(), FrameRms));
        LiveSpectralRms.push_back(FrameRms);
        if (LiveSpectralFrames.size() > CenteredReferenceSpectralFrames.size())
        {
            LiveSpectralFrames.pop_front();
            LiveSpectralRms.pop_front();
        }
        const double EarlyThreshold = std::min(1.0, static_cast<double>(Settings.MatchThreshold) + 0.1);
        TrySpectralMatch(CenteredEarlyReferenceSpectralFrames, EarlyReferenceSpectralEnergy, EarlyThreshold, true);
        TrySpectralMatch(CenteredReferenceSpectralFrames, ReferenceSpectralEnergy, Settings.MatchThreshold, false);
        PendingSpectralSamples.erase(PendingSpectralSamples.begin(), PendingSpectralSamples.begin() + SpectralHopSize);
        NextSpectralFrameStart += SpectralHopSize;
    }
}

void FAudioTriggerDetector::TrySpectralMatch(const std::vector<FSpectralFrame>& InReferenceFrames, double InReferenceEnergy, double InThreshold, bool bEarlyMatch)
{
    if (InReferenceFrames.empty() || LiveSpectralFrames.size() < InReferenceFrames.size())
    {
        return;
    }

    const uint64_t StartSample = NextSpectralFrameStart - (InReferenceFrames.size() - 1) * SpectralHopSize;
    if (StartSample < NextAllowedStart)
    {
        return;
    }

    double MeanSquareRms = 0.0;
    const size_t LiveOffset = LiveSpectralFrames.size() - InReferenceFrames.size();
    for (size_t Index = LiveOffset; Index < LiveSpectralRms.size(); ++Index)
    {
        MeanSquareRms += LiveSpectralRms[Index] * LiveSpectralRms[Index];
    }
    const double WindowRms = std::sqrt(MeanSquareRms / InReferenceFrames.size());
    if (WindowRms < Settings.MinimumWindowRms)
    {
        return;
    }

    const double MatchScore = CalculateSpectralMatchScore(InReferenceFrames, InReferenceEnergy);
    if (MatchScore < InThreshold)
    {
        return;
    }

    const uint64_t MinimumGap = bEarlyMatch ? std::max<uint64_t>(CooldownSamples, ReferenceLength) : CooldownSamples;
    NextAllowedStart = StartSample + MinimumGap + 1;
    OnTriggered(FAudioTriggerEvent{StartSample, static_cast<float>(std::min(1.0, MatchScore))});
}

double FAudioTriggerDetector::CalculateSpectralMatchScore(const std::vector<FSpectralFrame>& InReferenceFrames, double InReferenceEnergy) const
{
    FSpectralFrame BandMeans{};
    const size_t LiveOffset = LiveSpectralFrames.size() - InReferenceFrames.size();
    for (size_t Index = 0; Index < InReferenceFrames.size(); ++Index)
    {
        for (size_t Band = 0; Band < SpectralBandCount; ++Band)
        {
            BandMeans[Band] += LiveSpectralFrames[LiveOffset + Index][Band];
        }
    }
    for (double& Mean : BandMeans)
    {
        Mean /= InReferenceFrames.size();
    }

    double CrossProduct = 0.0;
    double LiveEnergy = 0.0;
    for (size_t Index = 0; Index < InReferenceFrames.size(); ++Index)
    {
        for (size_t Band = 0; Band < SpectralBandCount; ++Band)
        {
            const double CenteredLive = LiveSpectralFrames[LiveOffset + Index][Band] - BandMeans[Band];
            CrossProduct += InReferenceFrames[Index][Band] * CenteredLive;
            LiveEnergy += CenteredLive * CenteredLive;
        }
    }
    if (LiveEnergy <= std::numeric_limits<double>::epsilon())
    {
        return 0.0;
    }
    return CrossProduct / std::sqrt(InReferenceEnergy * LiveEnergy);
}

void FAudioTriggerDetector::ProcessBlock(const float* InSamples, size_t InSampleCount)
{
    std::vector<float> Window;
    Window.reserve(History.size() + InSampleCount);
    Window.insert(Window.end(), History.begin(), History.end());
    Window.insert(Window.end(), InSamples, InSamples + InSampleCount);

    std::vector<std::complex<double>> Spectrum(TransformLength, 0.0);
    for (size_t Index = 0; Index < Window.size(); ++Index)
    {
        Spectrum[Index] = Window[Index];
    }
    Transform(Spectrum, false);
    for (size_t Index = 0; Index < TransformLength; ++Index)
    {
        Spectrum[Index] *= ReferenceSpectrum[Index];
    }
    Transform(Spectrum, true);

    double WindowSum = 0.0;
    double WindowEnergy = 0.0;
    for (size_t Index = 0; Index < ReferenceLength; ++Index)
    {
        WindowSum += Window[Index];
        WindowEnergy += static_cast<double>(Window[Index]) * Window[Index];
    }

    for (size_t Index = 0; Index < InSampleCount; ++Index)
    {
        if (ProcessedSamples + Index + 1 >= ReferenceLength)
        {
            const uint64_t StartSample = ProcessedSamples + Index + 1 - ReferenceLength;
            const double CenteredEnergy = std::max(0.0, WindowEnergy - WindowSum * WindowSum / ReferenceLength);
            const double WindowRms = std::sqrt(CenteredEnergy / ReferenceLength);
            if (StartSample >= NextAllowedStart && WindowRms >= Settings.MinimumWindowRms && CenteredEnergy > 0.0)
            {
                const double MatchScore = Spectrum[ReferenceLength - 1 + Index].real() / std::sqrt(ReferenceEnergy * CenteredEnergy);
                if (MatchScore >= Settings.MatchThreshold)
                {
                    NextAllowedStart = StartSample + CooldownSamples + 1;
                    OnTriggered(FAudioTriggerEvent{StartSample, static_cast<float>(std::min(1.0, MatchScore))});
                }
            }
        }

        if (Index + 1 < InSampleCount)
        {
            const double OldSample = Window[Index];
            const double NewSample = Window[Index + ReferenceLength];
            WindowSum += NewSample - OldSample;
            WindowEnergy += NewSample * NewSample - OldSample * OldSample;
        }
    }

    History.assign(Window.end() - static_cast<ptrdiff_t>(ReferenceLength - 1), Window.end());
    ProcessedSamples += InSampleCount;
}

void FAudioTriggerDetector::Transform(std::vector<std::complex<double>>& Values, bool bInverse)
{
    const size_t Count = Values.size();
    for (size_t Index = 1, Reversed = 0; Index < Count; ++Index)
    {
        size_t Bit = Count >> 1;
        while (Reversed & Bit)
        {
            Reversed ^= Bit;
            Bit >>= 1;
        }
        Reversed ^= Bit;
        if (Index < Reversed)
        {
            std::swap(Values[Index], Values[Reversed]);
        }
    }

    for (size_t Length = 2; Length <= Count; Length *= 2)
    {
        const double Angle = (bInverse ? 2.0 : -2.0) * Pi / Length;
        const std::complex<double> Step(std::cos(Angle), std::sin(Angle));
        for (size_t Start = 0; Start < Count; Start += Length)
        {
            std::complex<double> Rotation(1.0, 0.0);
            for (size_t Index = 0; Index < Length / 2; ++Index)
            {
                const std::complex<double> Even = Values[Start + Index];
                const std::complex<double> Odd = Values[Start + Index + Length / 2] * Rotation;
                Values[Start + Index] = Even + Odd;
                Values[Start + Index + Length / 2] = Even - Odd;
                Rotation *= Step;
            }
        }
        if (Length == Count)
        {
            break;
        }
    }

    if (bInverse)
    {
        for (std::complex<double>& Value : Values)
        {
            Value /= static_cast<double>(Count);
        }
    }
}
