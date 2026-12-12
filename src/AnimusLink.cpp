#include "AnimusLink.h"

// Pulls in <Windows.h>; keep it confined to this file.
#include "Animus_API.h"

namespace OE::AnimusLink
{
    namespace
    {
        constexpr const char* kOwner   = "OEncounters";
        constexpr float       kSeconds = 60.0f;

        AnimusAPI::IVAnimus3* g_api  = nullptr;
        AnimusAPI::IVAnimus5* g_api5 = nullptr;
    }

    void Init()
    {
        g_api  = AnimusAPI::GetAPI3();
        g_api5 = AnimusAPI::GetAPI5();
        logger::info("Animus: {}{}.", g_api ? "found" : "not found",
                     g_api && !g_api5 ? " (too old to hold back blackouts)" : "");
    }

    bool  IsPresent() { return g_api != nullptr; }
    bool  IsDrunk() { return g_api && g_api->IsInAcuteStatus("alcohol"); }
    float DrunkPercent() { return g_api ? g_api->GetAcutePercent("alcohol") : 0.0f; }

    void NotifyUse(const char* a_category, float a_amount)
    {
        if (g_api) {
            g_api->NotifyUse(a_category, a_amount);
        }
    }

    bool NotifyOffscreenSex(const std::vector<RE::Actor*>& a_actors, RE::Actor* a_victim)
    {
        if (!g_api5) {
            return false;
        }
        g_api5->NotifyOffscreenSex(a_actors.data(), static_cast<std::uint32_t>(a_actors.size()), a_victim);
        return true;
    }

    bool IsBlackoutActive() { return g_api5 && g_api5->IsBlackoutActive(); }

    bool BlockBlackout()
    {
        return !g_api5 || g_api5->BlockBlackout(RE::PlayerCharacter::GetSingleton(), kOwner, kSeconds);
    }

    void ReleaseBlackout()
    {
        if (g_api5) {
            g_api5->ReleaseBlackout(RE::PlayerCharacter::GetSingleton(), kOwner);
        }
    }
}
