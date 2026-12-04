// Audio Reaction System
// Cem Akkaya | https://www.cemakkaya.com

#pragma once

#include <string>

class FSignalOutputObserver
{
public:
    explicit FSignalOutputObserver(std::string InDevicePath = "/dev/hidg0");

    bool OnTriggered();

private:
    void ReportFailure(const char* InMessage);

    std::string DevicePath;
    bool bHasReportedFailure = false;
};
