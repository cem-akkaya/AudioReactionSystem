// Audio Reaction System
// Cem Akkaya | https://www.cemakkaya.com

#include "AudioLevelMeter.h"
#include "AudioSampleRecorder.h"
#include "AudioTriggerDetector.h"
#include "ListenerDisplay.h"
#include "SignalOutputObserver.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace
{
    constexpr int SampleRate = 16000;
    constexpr const char* ReferencePath = "samples/Sample.wav";

    template <size_t BufferSize>
    size_t ReadSamples(std::array<int16_t, BufferSize>& Buffer)
    {
        std::cin.read(reinterpret_cast<char*>(Buffer.data()), Buffer.size() * sizeof(int16_t));
        const std::streamsize ByteCount = std::cin.gcount();
        if (ByteCount % sizeof(int16_t) != 0 || std::cin.bad())
        {
            throw std::runtime_error("Audio input failed or ended with an incomplete sample.");
        }
        return static_cast<size_t>(ByteCount) / sizeof(int16_t);
    }

    std::vector<float> ToFloatSamples(const int16_t* InSamples, size_t InSampleCount)
    {
        std::vector<float> Samples(InSampleCount);
        for (size_t Index = 0; Index < InSampleCount; ++Index)
        {
            Samples[Index] = static_cast<float>(InSamples[Index]) / 32768.0f;
        }
        return Samples;
    }

    double ParseNumber(const char* Text)
    {
        const std::string Value(Text);
        size_t ParsedCount = 0;
        const double Number = std::stod(Value, &ParsedCount);
        if (ParsedCount != Value.size() || !std::isfinite(Number))
        {
            throw std::invalid_argument("Expected a finite number.");
        }
        return Number;
    }

    FAudioTriggerSettings MakeSettings(int argc, char* argv[], int ThresholdArgument)
    {
        FAudioTriggerSettings Settings;
        Settings.BlockSize = 4096;
        if (ThresholdArgument < argc)
        {
            Settings.MatchThreshold = static_cast<float>(ParseNumber(argv[ThresholdArgument]));
            if (Settings.MatchThreshold <= 0.0f || Settings.MatchThreshold > 1.0f)
            {
                throw std::invalid_argument("Match threshold must be greater than zero and at most one.");
            }
        }
        return Settings;
    }

    struct FListenerTimingSettings
    {
        double RepeatSeconds = 29.0;
        double MatchDelaySeconds = 2.0;
    };

    FListenerTimingSettings MakeTimingSettings(int argc, char* argv[], int FirstArgument)
    {
        FListenerTimingSettings Settings;
        if (FirstArgument < argc)
        {
            Settings.RepeatSeconds = ParseNumber(argv[FirstArgument]);
        }
        if (FirstArgument + 1 < argc)
        {
            Settings.MatchDelaySeconds = ParseNumber(argv[FirstArgument + 1]);
        }
        if (Settings.RepeatSeconds <= 0.0 || Settings.RepeatSeconds > 86400.0 || Settings.MatchDelaySeconds <= 0.0 || Settings.MatchDelaySeconds > 86400.0)
        {
            throw std::invalid_argument("Listener timing values must be greater than zero and at most one day.");
        }
        return Settings;
    }

    class FListenerCycle
    {
    public:
        using FClock = std::chrono::steady_clock;

        FListenerCycle(const FListenerTimingSettings& InSettings, std::function<void(const char*)> InOnTriggered, std::function<void(float)> InOnMatchAccepted)
            : Settings(InSettings), OnTriggered(std::move(InOnTriggered)), OnMatchAccepted(std::move(InOnMatchAccepted))
        {
        }

        void Start()
        {
            OnTriggered("startup");
            NextTriggerAt = FClock::now() + MakeDuration(Settings.RepeatSeconds);
        }

        void OnMatch(const FAudioTriggerEvent& Event)
        {
            if (bWaitingForMatchDelay)
            {
                return;
            }
            if (FClock::now() >= NextTriggerAt)
            {
                Tick();
                return;
            }

            bWaitingForMatchDelay = true;
            NextTriggerAt = FClock::now() + MakeDuration(Settings.MatchDelaySeconds);
            std::cout << std::fixed << std::setprecision(3)
                << "MATCH at " << static_cast<double>(Event.StartSample) / SampleRate
                << "s, score " << Event.MatchScore
                << "; next trigger in " << Settings.MatchDelaySeconds << "s" << std::endl;
            OnMatchAccepted(Event.MatchScore);
        }

        void Tick()
        {
            if (FClock::now() < NextTriggerAt)
            {
                return;
            }

            OnTriggered(bWaitingForMatchDelay ? "match" : "timer");
            bWaitingForMatchDelay = false;
            NextTriggerAt = FClock::now() + MakeDuration(Settings.RepeatSeconds);
        }

    private:
        static FClock::duration MakeDuration(double Seconds)
        {
            return std::chrono::duration_cast<FClock::duration>(std::chrono::duration<double>(Seconds));
        }

        FListenerTimingSettings Settings;
        std::function<void(const char*)> OnTriggered;
        std::function<void(float)> OnMatchAccepted;
        FClock::time_point NextTriggerAt;
        bool bWaitingForMatchDelay = false;
    };

    void PrintLevel(const FAudioLevelReading& Reading)
    {
        std::cout << std::fixed << std::setprecision(1)
            << "RMS " << Reading.RmsPercent << "%  Peak " << Reading.PeakPercent << "%" << std::endl;
    }

    void RunLevels()
    {
        FAudioLevelMeter Meter(SampleRate / 2, PrintLevel);
        std::cerr << "Reading 16 kHz mono 16-bit PCM from stdin. Press Ctrl+C to stop." << std::endl;
        std::array<int16_t, 1024> Buffer{};
        while (const size_t Count = ReadSamples(Buffer))
        {
            Meter.AddSamples(Buffer.data(), Count);
        }
        Meter.Flush();
    }

    void RunListener(const FAudioSample& Reference, const FAudioTriggerSettings& Settings, const FListenerTimingSettings& Timing, bool bShowDisplay, const int16_t* InitialSamples = nullptr, size_t InitialCount = 0)
    {
        if (Reference.GetSampleRate() != SampleRate)
        {
            throw std::invalid_argument("Reference sample must be 16 kHz mono audio.");
        }
        FSignalOutputObserver OutputObserver;
        FListenerDisplay Display(bShowDisplay);
        const auto OnTrigger = [&OutputObserver, &Display, &Timing](const char* Reason)
        {
            std::cout << "TRIGGER " << Reason << std::endl;
            OutputObserver.OnTriggered();
            Display.OnTriggered(Reason, Timing.RepeatSeconds);
        };
        const auto OnMatchAccepted = [&OutputObserver, &Display, &Timing](float Score)
        {
            OutputObserver.OnTriggered();
            Display.OnMatch(Score, Timing.MatchDelaySeconds);
        };
        FListenerCycle Cycle(Timing, OnTrigger, OnMatchAccepted);
        FAudioTriggerDetector Detector(Reference, Settings, [&Cycle](const FAudioTriggerEvent& Event) { Cycle.OnMatch(Event); });
        FAudioLevelMeter Meter(SampleRate / 5, [&Display](const FAudioLevelReading& Reading)
        {
            PrintLevel(Reading);
            Display.OnLevel(Reading.RmsPercent, Reading.PeakPercent);
        });
        Cycle.Start();
        Display.Tick();
        if (InitialCount > 0)
        {
            Meter.AddSamples(InitialSamples, InitialCount);
            const std::vector<float> Samples = ToFloatSamples(InitialSamples, InitialCount);
            Detector.AddSamples(Samples.data(), Samples.size(), SampleRate);
            Cycle.Tick();
            Display.Tick();
        }
        std::cerr << "Listening for matches against " << ReferencePath << std::endl;
        std::array<int16_t, 512> Buffer{};
        while (const size_t Count = ReadSamples(Buffer))
        {
            Cycle.Tick();
            Meter.AddSamples(Buffer.data(), Count);
            const std::vector<float> Samples = ToFloatSamples(Buffer.data(), Count);
            Detector.AddSamples(Samples.data(), Samples.size(), SampleRate);
            Cycle.Tick();
            Display.Tick();
        }
        Meter.Flush();
        Detector.Flush();
        Cycle.Tick();
    }

    void RunRecording(size_t TargetSampleCount, const FAudioTriggerSettings& Settings, const FListenerTimingSettings& Timing)
    {
        FAudioSampleRecorder Recorder(SampleRate, TargetSampleCount);
        std::cerr << "Recording " << static_cast<double>(TargetSampleCount) / SampleRate << " seconds of reference audio." << std::endl;
        std::array<int16_t, 1024> Buffer{};
        size_t RecordedSampleCount = 0;
        while (!Recorder.IsComplete())
        {
            const size_t Count = ReadSamples(Buffer);
            if (Count == 0)
            {
                throw std::runtime_error("Audio input ended before the reference recording was complete.");
            }
            const std::vector<float> Samples = ToFloatSamples(Buffer.data(), Count);
            const size_t RecordingCount = std::min(Count, TargetSampleCount - RecordedSampleCount);
            Recorder.AddSamples(Samples.data(), RecordingCount);
            RecordedSampleCount += RecordingCount;
            if (Recorder.IsComplete())
            {
                const FAudioSample Reference = Recorder.FinishRecording();
                std::filesystem::create_directories("samples");
                Reference.SaveWav(ReferencePath);
                std::cerr << "Reference saved to " << ReferencePath << std::endl;
                RunListener(
                    Reference,
                    Settings,
                    Timing,
                    false,
                    Buffer.data() + RecordingCount,
                    Count - RecordingCount);
                return;
            }
        }
    }

    void PrintUsage()
    {
        std::cerr << "Usage: AudioLevelMonitor [levels]\n"
            << "       AudioLevelMonitor signal\n"
            << "       AudioLevelMonitor record <seconds> [threshold] [repeat_seconds] [match_delay_seconds]\n"
            << "       AudioLevelMonitor listen [--display] [threshold] [repeat_seconds] [match_delay_seconds]\n"
            << "Input: 16 kHz mono 16-bit PCM on stdin. Reference: " << ReferencePath << std::endl;
    }
}

int main(int argc, char* argv[])
{
    if (argc > 1)
    {
        const std::string Mode(argv[1]);
        const bool bDisplay = Mode == "listen" && argc > 2 && std::string(argv[2]) == "--display";
        if ((Mode == "levels" && argc != 2) || (Mode == "signal" && argc != 2) || (Mode == "listen" && argc > (bDisplay ? 6 : 5)) || (Mode == "record" && (argc < 3 || argc > 6)) || (Mode != "levels" && Mode != "signal" && Mode != "listen" && Mode != "record"))
        {
            PrintUsage();
            return 2;
        }
    }

    try
    {
#ifdef _WIN32
        _setmode(_fileno(stdin), _O_BINARY);
#endif
        if (argc == 1 || std::string(argv[1]) == "levels")
        {
            RunLevels();
        }
        else if (std::string(argv[1]) == "signal")
        {
            FSignalOutputObserver OutputObserver;
            if (!OutputObserver.OnTriggered())
            {
                return 1;
            }
            std::cout << "SIGNAL sent" << std::endl;
        }
        else if (std::string(argv[1]) == "listen")
        {
            const bool bDisplay = argc > 2 && std::string(argv[2]) == "--display";
            const int ThresholdArgument = bDisplay ? 3 : 2;
            RunListener(
                FAudioSample::LoadWav(ReferencePath),
                MakeSettings(argc, argv, ThresholdArgument),
                MakeTimingSettings(argc, argv, ThresholdArgument + 1),
                bDisplay);
        }
        else
        {
            const double Seconds = ParseNumber(argv[2]);
            const double SampleCount = Seconds * SampleRate;
            if (SampleCount < 32 || SampleCount > (std::numeric_limits<uint32_t>::max() - 36) / 2)
            {
                throw std::invalid_argument("Recording duration is outside the supported WAV length.");
            }
            RunRecording(static_cast<size_t>(std::llround(SampleCount)), MakeSettings(argc, argv, 3), MakeTimingSettings(argc, argv, 4));
        }
        return 0;
    }
    catch (const std::exception& Error)
    {
        std::cerr << Error.what() << std::endl;
        return 1;
    }
}
