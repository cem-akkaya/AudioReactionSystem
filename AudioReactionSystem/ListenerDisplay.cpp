// Audio Reaction System
// Cem Akkaya | https://www.cemakkaya.com

#include "ListenerDisplay.h"

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>

#ifdef AUDIO_REACTION_WITH_SDL
#include <SDL.h>
#include <SDL_ttf.h>
#endif

struct FListenerDisplay::FImpl
{
#ifdef AUDIO_REACTION_WITH_SDL
    using FClock = std::chrono::steady_clock;

    SDL_Window* Window = nullptr;
    SDL_Renderer* Renderer = nullptr;
    TTF_Font* LargeFont = nullptr;
    TTF_Font* SmallFont = nullptr;
    FClock::time_point CycleStartedAt = FClock::now();
    FClock::time_point NextRenderAt = FClock::now();
    FClock::time_point HighlightUntil{};
    double CycleSeconds = 29.0;
    float RmsPercent = 0.0f;
    float PeakPercent = 0.0f;
    float LastMatchScore = 0.0f;
    bool bHasMatch = false;
    bool bWaitingForMatchTrigger = false;
    bool bVideoInitialized = false;
    bool bFontInitialized = false;
    std::string LastTrigger = "STARTUP";

    ~FImpl()
    {
        if (SmallFont)
        {
            TTF_CloseFont(SmallFont);
        }
        if (LargeFont)
        {
            TTF_CloseFont(LargeFont);
        }
        if (Renderer)
        {
            SDL_DestroyRenderer(Renderer);
        }
        if (Window)
        {
            SDL_DestroyWindow(Window);
        }
        if (bFontInitialized)
        {
            TTF_Quit();
        }
        if (bVideoInitialized)
        {
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
        }
    }

    void DrawText(const std::string& Text, TTF_Font* Font, int X, int Y, SDL_Color Color, bool bCentered)
    {
        SDL_Surface* Surface = TTF_RenderUTF8_Blended(Font, Text.c_str(), Color);
        if (!Surface)
        {
            return;
        }
        SDL_Texture* Texture = SDL_CreateTextureFromSurface(Renderer, Surface);
        if (Texture)
        {
            const SDL_Rect Destination{bCentered ? X - Surface->w / 2 : X, Y, Surface->w, Surface->h};
            SDL_RenderCopy(Renderer, Texture, nullptr, &Destination);
            SDL_DestroyTexture(Texture);
        }
        SDL_FreeSurface(Surface);
    }

    void Render(FClock::time_point Now)
    {
        int Width = 480;
        int Height = 320;
        SDL_GetRendererOutputSize(Renderer, &Width, &Height);
        const int Margin = std::max(20, Width / 12);
        const int BarY = Height / 2 - 12;
        const SDL_Rect Track{Margin, BarY, Width - Margin * 2, 26};
        const double Elapsed = std::chrono::duration<double>(Now - CycleStartedAt).count();
        const double Progress = std::clamp(Elapsed / CycleSeconds, 0.0, 1.0);
        const double Remaining = std::max(0.0, CycleSeconds - Elapsed);
        const bool bHighlighted = Now < HighlightUntil;
        const SDL_Color White{235, 239, 244, 255};
        const SDL_Color Muted{137, 150, 165, 255};
        const SDL_Color Accent = bHighlighted ? SDL_Color{88, 220, 145, 255} : SDL_Color{72, 179, 231, 255};

        SDL_SetRenderDrawColor(Renderer, 5, 9, 14, 255);
        SDL_RenderClear(Renderer);
        DrawText("AUDIO REACTION SYSTEM", SmallFont, Width / 2, 20, Muted, true);
        DrawText(bWaitingForMatchTrigger ? "MATCH DETECTED" : "LISTENING", LargeFont, Width / 2, BarY - 70, Accent, true);

        SDL_SetRenderDrawColor(Renderer, 29, 39, 49, 255);
        SDL_RenderFillRect(Renderer, &Track);
        SDL_Rect Fill{Track.x, Track.y, static_cast<int>(Track.w * Progress), Track.h};
        SDL_SetRenderDrawColor(Renderer, Accent.r, Accent.g, Accent.b, 255);
        SDL_RenderFillRect(Renderer, &Fill);

        std::ostringstream Timer;
        Timer << std::fixed << std::setprecision(1) << Remaining << "s to next trigger";
        DrawText(Timer.str(), SmallFont, Width / 2, BarY + 40, White, true);

        std::ostringstream Levels;
        Levels << std::fixed << std::setprecision(1) << "RMS " << RmsPercent << "%    PEAK " << PeakPercent << "%";
        DrawText(Levels.str(), SmallFont, Margin, Height - 73, White, false);

        std::ostringstream Event;
        Event << "LAST TRIGGER  " << LastTrigger;
        if (bHasMatch)
        {
            Event << "    MATCH " << std::fixed << std::setprecision(2) << LastMatchScore;
        }
        DrawText(Event.str(), SmallFont, Margin, Height - 39, Muted, false);
        SDL_RenderPresent(Renderer);
    }
#endif
};

FListenerDisplay::FListenerDisplay(bool bInEnabled)
{
    if (!bInEnabled)
    {
        return;
    }
#ifdef AUDIO_REACTION_WITH_SDL
    std::unique_ptr<FImpl> NewImplementation = std::make_unique<FImpl>();
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
    {
        std::cerr << "Listener display unavailable: " << SDL_GetError() << std::endl;
        return;
    }
    NewImplementation->bVideoInitialized = true;
    if (TTF_Init() != 0)
    {
        std::cerr << "Listener display unavailable: " << TTF_GetError() << std::endl;
        return;
    }
    NewImplementation->bFontInitialized = true;
    NewImplementation->Window = SDL_CreateWindow(
        "Audio Reaction System",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        480,
        320,
        SDL_WINDOW_FULLSCREEN_DESKTOP);
    if (!NewImplementation->Window)
    {
        std::cerr << "Listener display unavailable: " << SDL_GetError() << std::endl;
        return;
    }
    NewImplementation->Renderer = SDL_CreateRenderer(NewImplementation->Window, -1, SDL_RENDERER_SOFTWARE);
    NewImplementation->LargeFont = TTF_OpenFont("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 28);
    NewImplementation->SmallFont = TTF_OpenFont("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 16);
    if (!NewImplementation->Renderer || !NewImplementation->LargeFont || !NewImplementation->SmallFont)
    {
        std::cerr << "Listener display unavailable: " << (NewImplementation->Renderer ? TTF_GetError() : SDL_GetError()) << std::endl;
        return;
    }
    Implementation = std::move(NewImplementation);
#else
    std::cerr << "Listener display unavailable: build with SDL2 and SDL2_ttf development packages." << std::endl;
#endif
}

FListenerDisplay::~FListenerDisplay() = default;

void FListenerDisplay::OnTriggered(const char* Reason, double RepeatSeconds)
{
#ifdef AUDIO_REACTION_WITH_SDL
    if (Implementation)
    {
        Implementation->CycleStartedAt = FImpl::FClock::now();
        Implementation->CycleSeconds = RepeatSeconds;
        Implementation->HighlightUntil = Implementation->CycleStartedAt + std::chrono::milliseconds(600);
        Implementation->LastTrigger = Reason;
        Implementation->bWaitingForMatchTrigger = false;
    }
#else
    (void)Reason;
    (void)RepeatSeconds;
#endif
}

void FListenerDisplay::OnMatch(float Score, double DelaySeconds)
{
#ifdef AUDIO_REACTION_WITH_SDL
    if (Implementation)
    {
        Implementation->CycleStartedAt = FImpl::FClock::now();
        Implementation->CycleSeconds = DelaySeconds;
        Implementation->LastMatchScore = Score;
        Implementation->bHasMatch = true;
        Implementation->bWaitingForMatchTrigger = true;
    }
#else
    (void)Score;
    (void)DelaySeconds;
#endif
}

void FListenerDisplay::OnLevel(float RmsPercent, float PeakPercent)
{
#ifdef AUDIO_REACTION_WITH_SDL
    if (Implementation)
    {
        Implementation->RmsPercent = RmsPercent;
        Implementation->PeakPercent = PeakPercent;
    }
#else
    (void)RmsPercent;
    (void)PeakPercent;
#endif
}

void FListenerDisplay::Tick()
{
#ifdef AUDIO_REACTION_WITH_SDL
    if (!Implementation)
    {
        return;
    }
    SDL_Event Event;
    while (SDL_PollEvent(&Event))
    {
        if (Event.type == SDL_QUIT || (Event.type == SDL_KEYDOWN && Event.key.keysym.sym == SDLK_ESCAPE))
        {
            Implementation.reset();
            return;
        }
    }
    const FImpl::FClock::time_point Now = FImpl::FClock::now();
    if (Now >= Implementation->NextRenderAt)
    {
        Implementation->Render(Now);
        Implementation->NextRenderAt = Now + std::chrono::milliseconds(250);
    }
#endif
}
