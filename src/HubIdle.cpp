#include "HubIdle.h"

#include "DrunkApproach.h"
#include "OStimBridge.h"
#include "Script.h"

#include <atomic>
#include <string_view>

namespace
{
    constexpr const char* kPlugin = "BakaMotionData.esp";
    constexpr float       kDelay  = 0.1f;  // after OStim's own event, so the graph does not get both in one frame

    struct Pair
    {
        std::string_view kind;
        bool             rough;
        const char*      woman;
        const char*      man;
    };

    // Looping pairs that line up from one spot, as OStim's own standing idle does.
    constexpr Pair kPairs[] = {
        { "surrender", true, "Babo_Captured_A1", "Babo_Captured_A2" },
        { "drunk", true, "Babo_Drunk_S01_A01", "Babo_Drunk_S01_A02" },
        { "jail", true, "Babo_Investigation_S02_A01", "Babo_Investigation_S02_A02" },
        { "tavern", true, "Babo_ChokeHug_S01_A01", "Babo_ChokeHug_S01_A02" },
        { "admirer", true, "Babo_Struggle_S01_A01", "Babo_Struggle_S01_A02" },
        { "drunk", false, "BaboKissLoveS01_A1", "BaboKissLoveS01_A2" },
        { "jail", false, "Babo_FlirtFace_A01", "Babo_FlirtFace_A02" },
        { "tavern", false, "BaboKissLoveS02_A1", "BaboKissLoveS02_A2" },
        { "admirer", false, "Babo_FlirtFace_A01", "Babo_FlirtFace_A02" },
        { "seduction", false, "BaboKissLoveS01_A1", "BaboKissLoveS01_A2" },
        { "spouse", false, "BaboKissLoveS02_A1", "BaboKissLoveS02_A2" },
    };

    bool              g_installed = false;
    const Pair*       g_pair      = nullptr;   // main thread
    float             g_wait      = -1.0f;     // main thread
    std::atomic<bool> g_sent{ false };

    bool IsFemale(RE::Actor* a_actor)
    {
        auto* base = a_actor ? a_actor->GetActorBase() : nullptr;
        return base && base->GetSex() == RE::SEX::kFemale;
    }

    bool IsPerson(RE::Actor* a_actor)
    {
        return a_actor && a_actor->HasKeywordString("ActorTypeNPC") && !a_actor->HasKeywordString("ActorTypeCreature");
    }

    std::string KindOf(const std::string& a_metadata)
    {
        if (a_metadata == "OEncountersDrunk") {
            return OE::DrunkApproach::SceneKind();
        }
        return a_metadata == "OEncountersSurrender" ? "surrender" :
               a_metadata == "OEncountersJail"      ? "jail" :
               a_metadata == "OEncountersTavern"    ? "tavern" :
                                                      "";
    }

    void Play()
    {
        const auto actors = OE::OStimBridge::StandingHubActors();
        if (actors.size() != 2 || !IsPerson(actors[0]) || !IsPerson(actors[1]) || IsFemale(actors[0]) == IsFemale(actors[1])) {
            return;
        }
        auto* woman = IsFemale(actors[0]) ? actors[0] : actors[1];
        auto* man   = woman == actors[0] ? actors[1] : actors[0];
        if (!woman->NotifyAnimationGraph(g_pair->woman)) {
            logger::warn("Hub idle: {} was not accepted.", g_pair->woman);
        } else if (!man->NotifyAnimationGraph(g_pair->man)) {
            logger::warn("Hub idle: {} was not accepted.", g_pair->man);
        }
    }
}

namespace OE::HubIdle
{
    void Detect()
    {
        auto* dh    = RE::TESDataHandler::GetSingleton();
        g_installed = dh && (dh->LookupLoadedLightModByName(kPlugin) || dh->LookupLoadedModByName(kPlugin));
        logger::info("Hub idles: Baka Motion Data Pack {}.", g_installed ? "found" : "not found");
    }

    void SceneStarting(const std::string& a_kind, const std::string& a_intent, const std::vector<RE::Actor*>& a_main)
    {
        if (!g_installed) {
            return;
        }
        const bool rough     = a_intent == "aggressive";
        const bool womanLeads = !a_main.empty() && IsFemale(a_main.front());
        Script::OnMain([metadata = a_kind, rough, womanLeads] {
            g_pair = nullptr;
            g_wait = -1.0f;
            if (metadata.empty() || (rough && womanLeads)) {  // the rough pairs cast the woman as the victim
                return;
            }
            const auto kind = KindOf(metadata);
            for (const auto& pair : kPairs) {
                if (pair.kind == kind && pair.rough == rough) {
                    g_pair = &pair;
                    return;
                }
            }
        });
    }

    void OnSceneAnimation() { g_sent = true; }

    void Tick(float a_delta)
    {
        if (g_sent.exchange(false)) {
            g_wait = g_pair ? kDelay : -1.0f;
        }
        if (g_wait < 0.0f || (g_wait -= a_delta) > 0.0f) {
            return;
        }
        g_wait = -1.0f;
        if (g_pair) {
            Play();
        }
    }

    void Clear()
    {
        g_pair = nullptr;
        g_wait = -1.0f;
        g_sent = false;
    }
}
