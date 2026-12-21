#include "Surrender.h"

#include "AnimusLink.h"
#include "Calm.h"
#include "Children.h"
#include "Config.h"
#include "Drugged.h"
#include "DrunkApproach.h"
#include "JailTavern.h"
#include "OStimBridge.h"
#include "Script.h"
#include "SkyrimNetLink.h"
#include "StressFear.h"
#include "Strings.h"

#include <random>
#include <utility>

namespace
{
    using OE::Config;

    constexpr const char* kScript       = "OESurrender";
    constexpr float       kRange        = 3000.0f;  // nearest-hostile search
    constexpr float       kStartTimeout = 45.0f;
    constexpr float       kRenewSec     = 20.0f;

    enum class Phase
    {
        kIdle,
        kRequested,
        kInScene
    };

    Phase g_phase = Phase::kIdle;
    float g_time  = 0.0f;
    float g_renew = 0.0f;
    bool  g_drug  = false;
    bool  g_rob   = false;
    RE::FormID g_target = 0;

    bool Chance(int a_pct)
    {
        static std::mt19937 rng{ std::random_device{}() };
        return a_pct > 0 && std::uniform_int_distribution<int>(1, 100)(rng) <= a_pct;
    }

    // ActorTypeNPC without ActorTypeCreature: transformed werewolves and vampire lords carry both.
    bool IsPerson(RE::Actor* a_actor)
    {
        return a_actor->HasKeywordString("ActorTypeNPC") && !a_actor->HasKeywordString("ActorTypeCreature");
    }

    bool Allowed(RE::Actor* a_actor)
    {
        const auto* cfg = Config::GetSingleton();
        if (a_actor->IsDead() || a_actor->IsDisabled() || a_actor->IsChild()) {
            return false;
        }
        if (!IsPerson(a_actor)) {
            return cfg->surrenderCreatures && cfg->hasOCreatures;
        }
        const auto* base = a_actor->GetActorBase();
        return base && base->IsFemale() ? cfg->surrenderFemales : cfg->surrenderMales;
    }

    // The crosshair actor if allowed, else the nearest allowed hostile.
    RE::Actor* Target(RE::PlayerCharacter* a_player)
    {
        if (auto* pick = RE::CrosshairPickData::GetSingleton()) {
            auto  ref   = pick->GetActiveTarget().get();
            auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
            if (actor && actor != a_player && Allowed(actor)) {
                return actor;
            }
        }
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!lists) {
            return nullptr;
        }
        const auto origin = a_player->GetPosition();
        RE::Actor* best   = nullptr;
        float      bestSq = kRange * kRange;
        for (auto& handle : lists->highActorHandles) {
            auto  ptr   = handle.get();
            auto* actor = ptr.get();
            if (!actor || actor == a_player || !actor->IsHostileToActor(a_player) || !Allowed(actor)) {
                continue;
            }
            const float sq = origin.GetSquaredDistance(actor->GetPosition());
            if (sq < bestSq) {
                bestSq = sq;
                best   = actor;
            }
        }
        return best;
    }

    void Finish()
    {
        if (g_phase != Phase::kIdle) {
            OE::AnimusLink::ReleaseBlackout();
        }
        OE::SkyrimNet::ReleaseBusy(std::exchange(g_target, 0));
        g_phase = Phase::kIdle;
        g_drug  = false;
        g_rob   = false;
    }
}

namespace OE::Surrender
{
    bool IsBusy() { return g_phase != Phase::kIdle; }

    void Reset()
    {
        Finish();
        Calm::Clear();
    }

    // A save made mid-surrender keeps the controls disabled and the player down.
    void OnLoad(bool a_wasBusy)
    {
        Reset();
        if (a_wasBusy) {
            Script::Call(kScript, "Release");
        }
    }

    void OnKey()
    {
        const auto* cfg    = Config::GetSingleton();
        auto*       player = RE::PlayerCharacter::GetSingleton();
        if (!player || !cfg->SurrenderActive() || IsBusy() || DrunkApproach::IsBusy() || JailTavern::IsBusy() ||
            OStimBridge::IsPlayerSceneRunning()) {
            return;
        }
        auto* target = Target(player);
        if (!target) {
            return;
        }
        if (player->HasKeywordString("ActorTypeCreature")) {
            RE::SendHUDMessage::ShowHUDMessage(Strings::Get("$OEncounters_SurrenderBeastForm").c_str());
            return;
        }
        if (Children::AwakeNear(player)) {
            Children::Notice();
            return;
        }
        if (!AnimusLink::BlockBlackout()) {
            return;
        }
        g_phase = Phase::kRequested;
        g_time  = 0.0f;
        g_renew = 0.0f;
        g_drug  = IsPerson(target) && Chance(cfg->surrenderDruggedChance);
        g_rob   = IsPerson(target) && Chance(cfg->surrenderRobbedChance);
        logger::info("Surrender to {:08X} (drug {}, rob {}).", target->GetFormID(), g_drug, g_rob);
        g_target = target->GetFormID();
        SkyrimNet::HoldBusy(target);
        Script::Call(kScript, "Run", target);
        SkyrimNet::Surrendered(target);
    }

    void Tick(float a_delta)
    {
        if (g_phase == Phase::kIdle) {
            return;
        }
        g_time += a_delta;
        g_renew += a_delta;
        if (g_renew > kRenewSec) {
            g_renew = 0.0f;
            AnimusLink::BlockBlackout();
        }
        if (g_phase == Phase::kRequested && g_time > kStartTimeout) {
            logger::warn("Surrender: no scene started; letting the player up.");
            Script::Call(kScript, "Release");
            Reset();
        }
    }

    void OnPlayerSceneStart()
    {
        if (g_phase != Phase::kRequested) {
            return;
        }
        g_phase = Phase::kInScene;
        // OStim owns the controls now; leaving ours disabled would hide the SkyUI widgets.
        Script::Call(kScript, "EnableControls");
        if (g_drug) {
            Drugged::Apply();
            SkyrimNet::Note(std::string(RE::PlayerCharacter::GetSingleton()->GetDisplayFullName()) + " had been drugged.");
        }
    }

    void OnPlayerSceneEnd()
    {
        Calm::EndSoon();
        if (g_phase != Phase::kInScene) {
            return;
        }
        if (g_rob) {
            Drugged::RobGold();
            SkyrimNet::Note("Afterwards " + std::string(RE::PlayerCharacter::GetSingleton()->GetDisplayFullName()) +
                            "'s gold was stolen.");
        }
        StressFear::Change(static_cast<float>(Config::GetSingleton()->surrenderStress));
        Script::Call(kScript, "Release");
        Finish();
    }

    void Failed() { Reset(); }
}
