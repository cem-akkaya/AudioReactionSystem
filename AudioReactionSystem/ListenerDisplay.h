// Audio Reaction System
// Cem Akkaya | https://www.cemakkaya.com

#pragma once

#include <memory>

class FListenerDisplay
{
public:
    explicit FListenerDisplay(bool bInEnabled);
    ~FListenerDisplay();

    FListenerDisplay(const FListenerDisplay&) = delete;
    FListenerDisplay& operator=(const FListenerDisplay&) = delete;

    void OnTriggered(const char* Reason, double RepeatSeconds);
    void OnMatch(float Score, double DelaySeconds);
    void OnLevel(float RmsPercent, float PeakPercent);
    void Tick();

private:
    struct FImpl;
    std::unique_ptr<FImpl> Implementation;
};
