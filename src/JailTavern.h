#pragma once

// Jail: after the engine sends the player to a real jail, nearby guards of that hold join them once the
// arrival settles (and any blackout has finished). Tavern: on waking in a rented inn bed, one eligible NPC
// visits. OEScene (Papyrus) starts the OStim scene. Main thread only.
namespace OE::JailTavern
{
    void InstallHook();  // GoToPrison, kPostLoad
    void InstallSink();  // sleep events, kDataLoaded
    void OnLoad();
    void Tick(float a_delta);
    bool IsBusy();

    // OEScene.RunEncounter calls back: the scene started, or no scene fit and nothing happens.
    void Resolve(bool a_sceneStarted);
}
