#pragma once

// OStim's thread interface (OStim Adapter answers it too).
namespace OE::OStimBridge
{
    void Init();  // kPostLoad
    bool IsPresent();
    bool IsPlayerSceneRunning();
    void Tick(float a_delta);  // resets NPCs the player's last scene left posed
    // The two actors of the player's scene while it is in a standing hub, else empty.
    std::vector<RE::Actor*> StandingHubActors();
}
