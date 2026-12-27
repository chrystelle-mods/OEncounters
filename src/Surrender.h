#pragma once

// The surrender key: give in to the targeted or nearest enemy. OESurrender (Papyrus) picks the scene.
// Main thread only.
namespace OE::Surrender
{
    void OnKey();
    void Tick(float a_delta);
    bool IsBusy();
    void Reset();
    void OnLoad(bool a_wasBusy);

    void OnPlayerSceneStart(const std::vector<RE::Actor*>& a_actors);
    void OnPlayerSceneEnd(bool a_swapping);  // a_swapping: OStim is restarting it with other actors
    void Failed();  // OESurrender found no scene and has already let the player up
}
