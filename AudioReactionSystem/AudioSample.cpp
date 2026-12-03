// Audio Reaction System
// Cem Akkaya | https://www.cemakkaya.com

#include "AudioSample.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <utility>

namespace
{
    void Write16(std::ostream& Stream, uint16_t Value)
    {
        Stream.put(static_cast<char>(Value & 0xff));
        Stream.put(static_cast<char>((Value >> 8) & 0xff));
    }

    void Write32(std::ostream& Stream, uint32_t Value)
    {
        Write16(Stream, static_cast<uint16_t>(Value & 0xffff));
        Write16(Stream, static_cast<uint16_t>(Value >> 16));
    }

    uint16_t Read16(std::istream& Stream)
    {
        const int Low = Stream.get();
        const int High = Stream.get();
        if (Low == EOF || High == EOF)
        {
            throw std::runtime_error("Incomplete reference WAV file.");
        }
        return static_cast<uint16_t>(Low | (High << 8));
    }

    uint32_t Read32(std::istream& Stream)
    {
        const uint32_t Low = Read16(Stream);
        const uint32_t High = Read16(Stream);
        return Low | (High << 16);
    }

    bool ReadTag(std::istream& Stream, char (&Tag)[4])
    {
        Stream.read(Tag, 4);
        if (Stream.gcount() == 0)
        {
            return false;
        }
        if (Stream.gcount() != 4)
        {
            throw std::runtime_error("Incomplete reference WAV file.");
        }
        return true;
    }

    bool IsTag(const char (&Tag)[4], const char* Expected)
    {
        return std::equal(Tag, Tag + 4, Expected);
    }
}

FAudioSample::FAudioSample(int InSampleRate, std::vector<float> InSamples)
    : SampleRate(InSampleRate), Samples(std::move(InSamples))
{
}

int FAudioSample::GetSampleRate() const
{
    return SampleRate;
}

const std::vector<float>& FAudioSample::GetSamples() const
{
    return Samples;
}

void FAudioSample::SaveWav(const std::string& Path) const
{
    if (SampleRate <= 0 || Samples.empty() || Samples.size() > (std::numeric_limits<uint32_t>::max() - 36) / 2)
    {
        throw std::invalid_argument("Invalid reference sample for a WAV file.");
    }
    for (const float Value : Samples)
    {
        if (!std::isfinite(Value))
        {
            throw std::invalid_argument("Reference audio contains a non-finite sample.");
        }
    }

    const std::string TemporaryPath = Path + ".tmp";
    std::ofstream Stream(TemporaryPath, std::ios::binary | std::ios::trunc);
    if (!Stream)
    {
        throw std::runtime_error("Could not write the reference WAV file.");
    }

    const uint32_t DataBytes = static_cast<uint32_t>(Samples.size() * 2);
    Stream.write("RIFF", 4);
    Write32(Stream, 36 + DataBytes);
    Stream.write("WAVEfmt ", 8);
    Write32(Stream, 16);
    Write16(Stream, 1);
    Write16(Stream, 1);
    Write32(Stream, static_cast<uint32_t>(SampleRate));
    Write32(Stream, static_cast<uint32_t>(SampleRate) * 2);
    Write16(Stream, 2);
    Write16(Stream, 16);
    Stream.write("data", 4);
    Write32(Stream, DataBytes);
    for (const float Value : Samples)
    {
        const float Clamped = std::max(-1.0f, std::min(1.0f, Value));
        const int32_t Pcm = static_cast<int32_t>(std::lround(Clamped * (Clamped < 0.0f ? 32768.0f : 32767.0f)));
        Write16(Stream, static_cast<uint16_t>(static_cast<int16_t>(Pcm)));
    }
    Stream.close();
    if (!Stream)
    {
        throw std::runtime_error("Could not finish writing the reference WAV file.");
    }
    std::filesystem::rename(TemporaryPath, Path);
}

FAudioSample FAudioSample::LoadWav(const std::string& Path)
{
    std::ifstream Stream(Path, std::ios::binary);
    if (!Stream)
    {
        throw std::runtime_error("Reference sample is missing. Record a sample first: " + Path);
    }

    char Tag[4];
    if (!ReadTag(Stream, Tag) || !IsTag(Tag, "RIFF"))
    {
        throw std::runtime_error("Invalid reference WAV file.");
    }
    Read32(Stream);
    if (!ReadTag(Stream, Tag) || !IsTag(Tag, "WAVE"))
    {
        throw std::runtime_error("Invalid reference WAV file.");
    }

    int FileSampleRate = 0;
    bool bHasFormat = false;
    while (ReadTag(Stream, Tag))
    {
        const uint32_t ChunkSize = Read32(Stream);
        if (IsTag(Tag, "fmt "))
        {
            if (ChunkSize < 16 || Read16(Stream) != 1 || Read16(Stream) != 1)
            {
                throw std::runtime_error("Reference WAV must be mono 16-bit PCM.");
            }
            const uint32_t Rate = Read32(Stream);
            const uint32_t ByteRate = Read32(Stream);
            const uint16_t BlockAlign = Read16(Stream);
            const uint16_t BitsPerSample = Read16(Stream);
            if (Rate == 0 || Rate > static_cast<uint32_t>(std::numeric_limits<int>::max()) || ByteRate != Rate * 2 || BlockAlign != 2 || BitsPerSample != 16)
            {
                throw std::runtime_error("Invalid reference WAV format.");
            }
            FileSampleRate = static_cast<int>(Rate);
            bHasFormat = true;
            Stream.seekg(ChunkSize - 16, std::ios::cur);
        }
        else if (IsTag(Tag, "data"))
        {
            if (!bHasFormat || ChunkSize == 0 || ChunkSize % 2 != 0)
            {
                throw std::runtime_error("Invalid reference WAV data.");
            }
            std::vector<float> LoadedSamples(ChunkSize / 2);
            for (float& Value : LoadedSamples)
            {
                Value = static_cast<float>(static_cast<int16_t>(Read16(Stream))) / 32768.0f;
            }
            return FAudioSample(FileSampleRate, std::move(LoadedSamples));
        }
        else
        {
            Stream.seekg(ChunkSize, std::ios::cur);
        }
        if (ChunkSize % 2 != 0)
        {
            Stream.seekg(1, std::ios::cur);
        }
        if (!Stream)
        {
            throw std::runtime_error("Incomplete reference WAV file.");
        }
    }
    throw std::runtime_error("Reference WAV has no audio data.");
}
