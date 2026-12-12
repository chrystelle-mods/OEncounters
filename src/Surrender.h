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

    void OnPlayerSceneStart();
    void OnPlayerSceneEnd();
    void Failed();  // OESurrender found no scene and has already let the player up
}
