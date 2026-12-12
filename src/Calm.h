#pragma once

#include <vector>

// OStim crashes when a scene starts with, or is interrupted by, an actor in combat. Calmed actors are out of combat
// and can neither detect nor be detected, so the scene is safe. Taken from OSafeThread. Main thread only.
namespace OE::Calm
{
    void InstallHooks();

    // Enemies around the player that are already fighting.
    std::vector<RE::Actor*> NearbyEnemies();

    void Begin(const std::vector<RE::Actor*>& a_sceneActors);  // them and every possible hostile nearby
    void EndSoon();                                            // shortly after the scene
    void Clear();
    void Tick(float a_delta);
}
