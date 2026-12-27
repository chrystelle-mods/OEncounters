#pragma once

#include <vector>

// OStim refuses to start, and ends, a scene with an actor in combat. Calmed actors are out of combat and can neither
// detect nor be detected, from the surrender until shortly after the scene. If someone outside the calm hits a calmed
// NPC anyway, the NPCs are let go so the fight goes on and OStim ends the scene; the player stays calmed.
namespace OE::Calm
{
    void InstallHooks();

    // Actors near the player allied with a_target (an Ally or Friend reaction, which faction members give each other),
    // that neither would attack nor is fighting. Followers excluded.
    std::vector<RE::Actor*> NearbyAllies(RE::Actor* a_target);

    // Main thread only: calms them and stops their fights, and nobody else's.
    void Begin(const std::vector<RE::Actor*>& a_actors);
    void EndSoon();  // shortly after the scene
    void Clear();
    void Tick(float a_delta);
}
