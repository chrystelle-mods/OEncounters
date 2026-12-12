#pragma once

// Animus (soft dependency): drunkenness and blackouts. Main thread only.
namespace OE::AnimusLink
{
    void Init();  // kPostLoad
    bool IsPresent();

    bool  IsDrunk();
    float DrunkPercent();  // over the drunk threshold: 0 = just drunk, 100 = twice that
    void  NotifyUse(const char* a_category, float a_amount);

    bool NotifyOffscreenSex(const std::vector<RE::Actor*>& a_actors, RE::Actor* a_victim);  // false: no Animus

    bool IsBlackoutActive();
    bool BlockBlackout();  // false: a blackout is already under way, so cancel. Renew within a minute.
    void ReleaseBlackout();
}
