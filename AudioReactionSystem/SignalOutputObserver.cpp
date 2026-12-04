// Audio Reaction System
// Cem Akkaya | https://www.cemakkaya.com

#include "SignalOutputObserver.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <thread>
#include <utility>

#ifdef __linux__
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace
{
#ifdef __linux__
    bool WriteReport(int Device, const std::array<uint8_t, 8>& Report)
    {
        for (int Attempt = 0; Attempt < 10; ++Attempt)
        {
            const ssize_t Written = write(Device, Report.data(), Report.size());
            if (Written == static_cast<ssize_t>(Report.size()))
            {
                return true;
            }
            if (Written < 0 && (errno == EINTR || errno == EAGAIN))
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            return false;
        }
        return false;
    }
#endif
}

FSignalOutputObserver::FSignalOutputObserver(std::string InDevicePath)
    : DevicePath(std::move(InDevicePath))
{
}

bool FSignalOutputObserver::OnTriggered()
{
#ifdef __linux__
    const int Device = open(DevicePath.c_str(), O_WRONLY | O_CLOEXEC | O_NONBLOCK);
    if (Device < 0)
    {
        ReportFailure("USB signal is unavailable; check the gadget setup and USB-C data cable.");
        return false;
    }

    // HID usage 0x35 is the physical grave/backtick key to the left of 1.
    const std::array<uint8_t, 8> Pressed{0, 0, 0x35, 0, 0, 0, 0, 0};
    const std::array<uint8_t, 8> Released{};
    const bool bPressed = WriteReport(Device, Pressed);
    if (bPressed)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    const bool bReleased = WriteReport(Device, Released);
    close(Device);

    if (!bPressed || !bReleased)
    {
        ReportFailure("USB signal could not be sent; check the PC connection.");
        return false;
    }
    bHasReportedFailure = false;
    return true;
#else
    ReportFailure("USB signal output requires Linux USB gadget mode.");
    return false;
#endif
}

void FSignalOutputObserver::ReportFailure(const char* InMessage)
{
    if (!bHasReportedFailure)
    {
        std::cerr << InMessage << std::endl;
        bHasReportedFailure = true;
    }
}
