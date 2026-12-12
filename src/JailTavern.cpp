#include "JailTavern.h"

#include "AnimusLink.h"
#include "Config.h"
#include "DrunkApproach.h"
#include "OStimBridge.h"
#include "Script.h"
#include "Strings.h"
#include "Surrender.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <random>
#include <vector>

namespace
{
    using OE::Config;

    constexpr RE::FormID  kLocTypeInn      = 0x01CB87;   // Skyrim.esm
    constexpr RE::FormID  kLocTypeJail     = 0x01CD59;   // Skyrim.esm
    constexpr RE::FormID  kCidhnaMine      = 0x018C91;   // Skyrim.esm CidhnaMineLocation
    constexpr RE::FormID  kFollowerFaction = 0x05C84E;   // Skyrim.esm CurrentFollowerFaction
    constexpr RE::FormID  kFadeHoldImod    = 0x0F756E;   // Skyrim.esm FadeToBlackHoldImod
    constexpr RE::FormID  kFadeBackImod    = 0x0F756F;   // Skyrim.esm FadeToBlackBackImod
    constexpr float       kNoteDelay       = 1.5f;       // notification after the fade back

    constexpr float kJailWaitLimit  = 120.0f;   // real seconds to reach the jail cell after GoToPrison
    constexpr float kSettleSec      = 1.0f;     // after arrival + controls back (WakeUpInJail's get-up)
    constexpr float kTavernWaitLimit = 30.0f;
    constexpr float kWakeGraceSec   = 1.5f;
    constexpr float kRunTimeout     = 30.0f;    // OEScene.RunEncounter never called back
    constexpr float kGuardRange     = 4096.0f;
    constexpr float kTavernRange    = 3072.0f;

    enum class Kind
    {
        kJail,
        kTavern
    };

    struct Pending
    {
        bool       active     = false;
        RE::FormID ref        = 0;   // jail: the crime faction; tavern: the rented bed
        RE::FormID npc        = 0;   // tavern: the visitor, already placed at the bed
        bool       aggressive = false;
        bool       animate    = false;
        float      since      = 0.0f;
        float      readyAt    = -1.0f;
    };

    struct Run
    {
        bool                    active     = false;
        Kind                    kind       = Kind::kJail;
        bool                    aggressive = false;
        float                   since      = 0.0f;
        std::vector<RE::FormID> partners;
    };

    float   g_clock = 0.0f;
    Pending g_jail;
    Pending g_tavern;
    Run     g_run;
    // Screen held black from the trigger (arrest / end of sleep) until the encounter is under way.
    bool        g_black  = false;
    std::string g_note;
    float       g_noteAt = 0.0f;

    std::mt19937& Rng()
    {
        static std::mt19937 rng{ std::random_device{}() };
        return rng;
    }
    int  RandI(int a_min, int a_max) { return std::uniform_int_distribution<int>(a_min, a_max)(Rng()); }
    bool Chance(int a_pct) { return a_pct > 0 && RandI(1, 100) <= a_pct; }

    bool ResolveAggressive(int a_eventType)
    {
        return a_eventType == 2 ? RandI(0, 1) == 1 : a_eventType == 1;
    }

    bool PlayerReady(RE::PlayerCharacter* a_player)
    {
        if (!a_player || a_player->IsDead() || a_player->IsInCombat() || a_player->IsOnMount()) {
            return false;
        }
        auto* ui = RE::UI::GetSingleton();
        if (!ui || ui->GameIsPaused() || ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) ||
            ui->IsMenuOpen(RE::SleepWaitMenu::MENU_NAME)) {
            return false;
        }
        if (OE::OStimBridge::IsPlayerSceneRunning() || OE::DrunkApproach::IsBusy() || OE::Surrender::IsBusy() ||
            OE::AnimusLink::IsBlackoutActive()) {
            return false;
        }
        auto* cm = RE::ControlMap::GetSingleton();
        return !cm || cm->IsMovementControlsEnabled();
    }

    bool InJail(RE::PlayerCharacter* a_player)
    {
        auto* kw = RE::TESForm::LookupByID<RE::BGSKeyword>(kLocTypeJail);
        for (auto* loc = a_player ? a_player->GetCurrentLocation() : nullptr; loc && kw; loc = loc->parentLoc) {
            if (loc->HasKeyword(kw)) {
                return true;
            }
        }
        return false;
    }

    bool BasicNpc(RE::Actor* a_npc, RE::PlayerCharacter* a_player)
    {
        if (!a_npc || a_npc == a_player || a_npc->IsDead() || a_npc->IsDisabled() || !a_npc->Is3DLoaded()) {
            return false;
        }
        if (!a_npc->HasKeywordString("ActorTypeNPC") || a_npc->HasKeywordString("ActorTypeCreature") ||
            a_npc->IsChild() || a_npc->IsInCombat() || a_npc->IsOnMount()) {
            return false;
        }
        auto* race = a_npc->GetRace();
        return race && race->data.flags.all(RE::RACE_DATA::Flag::kPlayable);
    }

    bool IsFemale(RE::Actor* a_actor)
    {
        auto* base = a_actor ? a_actor->GetActorBase() : nullptr;
        return base && base->GetSex() == RE::SEX::kFemale;
    }

    // Relationship rank toward the player, on the condition-function scale (-4 archnemesis .. 4 lover).
    int RelationshipRank(RE::Actor* a_npc, RE::PlayerCharacter* a_player)
    {
        using L    = RE::BGSRelationship::RELATIONSHIP_LEVEL;
        auto* rel  = RE::BGSRelationship::GetRelationship(a_npc->GetActorBase(), a_player->GetActorBase());
        if (!rel) {
            return 0;
        }
        switch (rel->level.get()) {
            case L::kLover:       return 4;
            case L::kAlly:        return 3;
            case L::kConfidant:   return 2;
            case L::kFriend:      return 1;
            case L::kAcquaintance: return 0;
            case L::kRival:       return -1;
            case L::kFoe:         return -2;
            case L::kEnemy:       return -3;
            case L::kArchnemesis: return -4;
        }
        return 0;
    }

    template <class F>
    std::vector<RE::Actor*> Nearby(RE::PlayerCharacter* a_player, float a_range, F&& a_pred)
    {
        std::vector<RE::Actor*> out;
        auto* pl = RE::ProcessLists::GetSingleton();
        if (!pl) {
            return out;
        }
        const auto pos = a_player->GetPosition();
        for (auto& handle : pl->highActorHandles) {
            auto actor = handle.get();
            auto* a    = actor.get();
            if (a && BasicNpc(a, a_player) && a->GetPosition().GetDistance(pos) <= a_range && a_pred(a)) {
                out.push_back(a);
            }
        }
        std::sort(out.begin(), out.end(), [&](RE::Actor* x, RE::Actor* y) {
            return x->GetPosition().GetDistance(pos) < y->GetPosition().GetDistance(pos);
        });
        return out;
    }

    void Lift();

    void Begin(Kind a_kind, const std::vector<RE::Actor*>& a_partners, bool a_aggressive, bool a_animate,
               RE::TESObjectREFR* a_bed)
    {
        if (!OE::AnimusLink::BlockBlackout()) {
            Lift();
            return;
        }
        g_run            = Run{};
        g_run.active     = true;
        g_run.kind       = a_kind;
        g_run.aggressive = a_aggressive;
        g_run.since      = g_clock;
        RE::Actor* p[4]{};
        for (std::size_t i = 0; i < a_partners.size() && i < 4; ++i) {
            p[i] = a_partners[i];
            g_run.partners.push_back(a_partners[i]->GetFormID());
        }
        logger::info("Encounters: {} encounter, {} partner(s), aggressive={}, animate={}",
                     a_kind == Kind::kJail ? "jail" : "tavern", a_partners.size(), a_aggressive, a_animate);
        OE::Script::Call("OEScene", "RunEncounter", p[0], p[1], p[2], p[3], a_aggressive, a_animate, a_bed,
                         a_kind == Kind::kJail);
    }

    void HoldBlack()
    {
        g_black = true;
        if (auto* imod = RE::TESForm::LookupByID<RE::TESImageSpaceModifier>(kFadeHoldImod)) {
            RE::ImageSpaceModifierInstanceForm::Trigger(imod, 1.0f, nullptr);
        }
    }

    void FadeBack()
    {
        if (auto* hold = RE::TESForm::LookupByID<RE::TESImageSpaceModifier>(kFadeHoldImod)) {
            RE::ImageSpaceModifierInstanceForm::Stop(hold);
        }
        if (auto* back = RE::TESForm::LookupByID<RE::TESImageSpaceModifier>(kFadeBackImod)) {
            RE::ImageSpaceModifierInstanceForm::Trigger(back, 1.0f, nullptr);
        }
    }

    void Lift()
    {
        if (g_black) {
            FadeBack();
            g_black = false;
        }
    }

    // In front of the player (a_offset radians around them), turned to face them.
    void PlaceNear(RE::Actor* a_npc, RE::PlayerCharacter* a_player, float a_offset = 0.0f)
    {
        const float heading = a_player->GetAngleZ() + a_offset;
        auto        pos     = a_player->GetPosition();
        pos.x += 90.0f * std::sin(heading);
        pos.y += 90.0f * std::cos(heading);
        a_npc->MoveTo(a_player);
        a_npc->SetPosition(pos, true);
        a_npc->SetAngle(RE::NiPoint3{ 0.0f, 0.0f, heading + RE::NI_PI });
    }

    // Arrived and settled (screen held black since the arrest): bring the guards in, then the encounter.
    void TryJail(RE::PlayerCharacter* a_player)
    {
        const auto* cfg     = Config::GetSingleton();
        auto*       faction = RE::TESForm::LookupByID<RE::TESFaction>(g_jail.ref);
        const bool  animate = g_jail.animate;
        const bool  aggr    = g_jail.aggressive;
        g_jail              = Pending{};
        if (!faction || !cfg->JailEncountersActive()) {
            Lift();
            return;
        }
        if (auto* loc = a_player->GetCurrentLocation(); loc && loc->GetFormID() == kCidhnaMine) {
            Lift();
            return;
        }
        auto guards = Nearby(a_player, kGuardRange, [&](RE::Actor* a) {
            return a->IsGuard() && (a->IsInFaction(faction) || a->GetCrimeFaction() == faction) &&
                   a->GetParentCell() == a_player->GetParentCell();
        });
        if (guards.size() > static_cast<std::size_t>(std::clamp(cfg->jailMaxGuards, 1, 4))) {
            guards.resize(static_cast<std::size_t>(std::clamp(cfg->jailMaxGuards, 1, 4)));
        }
        if (guards.empty()) {
            logger::info("Encounters: no guards nearby for the jail encounter.");
            Lift();
            return;
        }
        constexpr float kOffsets[4]{ 0.0f, 0.87f, -0.87f, 1.75f };   // 0, +-50, 100 degrees
        for (std::size_t i = 0; i < guards.size(); ++i) {
            PlaceNear(guards[i], a_player, kOffsets[i]);
        }
        Begin(Kind::kJail, guards, aggr, animate, nullptr);
    }

    // Sleep just ended (the screen is still dark): pick the visitor and place them at the bed now, so they are
    // already there when the player wakes.
    void StartTavern(RE::FormID a_bed)
    {
        const auto* cfg    = Config::GetSingleton();
        auto*       player = RE::PlayerCharacter::GetSingleton();
        if (!player || !cfg->TavernEncountersActive() || !Chance(cfg->tavernChance)) {
            return;
        }
        auto* follower = RE::TESForm::LookupByID<RE::TESFaction>(kFollowerFaction);
        auto  pool     = Nearby(player, kTavernRange, [&](RE::Actor* a) {
            if (a->GetParentCell() != player->GetParentCell() || a->IsPlayerTeammate() ||
                (follower && a->IsInFaction(follower)) || a->IsHostileToActor(player)) {
                return false;
            }
            const bool female = IsFemale(a);
            if ((female && !cfg->tavernAllowFemale) || (!female && !cfg->tavernAllowMale)) {
                return false;
            }
            const int rank = RelationshipRank(a, player);
            return rank < 4 && !(cfg->tavernExcludeFriends && rank >= 1);
        });
        if (pool.empty()) {
            logger::info("Encounters: no eligible tavern NPC.");
            return;
        }
        auto* npc = pool[static_cast<std::size_t>(RandI(0, static_cast<int>(pool.size()) - 1))];
        HoldBlack();
        PlaceNear(npc, player);
        g_tavern            = Pending{};
        g_tavern.active     = true;
        g_tavern.ref        = a_bed;
        g_tavern.npc        = npc->GetFormID();
        g_tavern.aggressive = ResolveAggressive(cfg->tavernEventType);
        g_tavern.animate    = cfg->tavernOutcome == 1;
        g_tavern.since      = g_clock;
        logger::info("Encounters: tavern visitor {:08X} placed at the bed.", npc->GetFormID());
    }

    // Awake and in control (screen still held black): the scene on the bed, or the fade outcome.
    void AdvanceTavern()
    {
        const Pending t = g_tavern;
        g_tavern        = Pending{};
        auto* npc       = RE::TESForm::LookupByID<RE::Actor>(t.npc);
        if (!npc || npc->IsDead()) {
            Lift();
            return;
        }
        if (t.animate) {
            RE::PlayerCharacter::GetSingleton()->StopInteractingQuick(true);   // sleep mods leave the player lying in the bed
        }
        Begin(Kind::kTavern, { npc }, t.aggressive, t.animate,
              t.animate ? RE::TESForm::LookupByID<RE::TESObjectREFR>(t.ref) : nullptr);
    }

    void OnSentToJail(RE::TESFaction* a_faction, bool a_realJail)
    {
        logger::info("Encounters: GoToPrison faction={:08X} realJail={}", a_faction ? a_faction->GetFormID() : 0,
                     a_realJail);
        const auto* cfg = Config::GetSingleton();
        if (!a_faction || !a_realJail || !cfg->JailEncountersActive()) {
            return;
        }
        if (!Chance(cfg->jailChance)) {
            logger::info("Encounters: jail chance roll failed.");
            return;
        }
        g_jail            = Pending{};
        g_jail.active     = true;
        g_jail.ref        = a_faction->GetFormID();
        g_jail.aggressive = ResolveAggressive(cfg->jailEventType);
        g_jail.animate    = cfg->jailOutcome == 1;
        g_jail.since      = g_clock;
        // GoToPrison runs on the script thread; the imod goes on the main thread (still within the arrest fade).
        if (auto* task = SKSE::GetTaskInterface()) {
            task->AddTask([] { HoldBlack(); });
        }
    }

    struct GoToPrisonHook
    {
        static void thunk(RE::PlayerCharacter* a_this, RE::TESFaction* a_faction, bool a_removeInventory,
                          bool a_realJail)
        {
            func(a_this, a_faction, a_removeInventory, a_realJail);
            OnSentToJail(a_faction, a_realJail);
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };

    class SleepSink : public RE::BSTEventSink<RE::TESSleepStopEvent>
    {
    public:
        static SleepSink* GetSingleton()
        {
            static SleepSink singleton;
            return &singleton;
        }
        RE::BSEventNotifyControl ProcessEvent(const RE::TESSleepStopEvent* a_event,
                                              RE::BSTEventSource<RE::TESSleepStopEvent>*) override
        {
            if (!a_event || a_event->interrupted || !Config::GetSingleton()->TavernEncountersActive()) {
                return RE::BSEventNotifyControl::kContinue;
            }
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* inn    = RE::TESForm::LookupByID<RE::BGSKeyword>(kLocTypeInn);
            auto* loc    = player ? player->GetCurrentLocation() : nullptr;
            if (!loc || !inn || !loc->HasKeyword(inn)) {
                return RE::BSEventNotifyControl::kContinue;
            }
            auto  furn = player->GetOccupiedFurniture().get();
            auto* bed  = furn.get();
            auto* own  = bed ? bed->GetOwner() : nullptr;
            logger::info("Encounters: woke in an inn; bed={:08X} owner={:08X}", bed ? bed->GetFormID() : 0,
                         own ? own->GetFormID() : 0);
            if (!bed || own != player->GetActorBase()) {
                return RE::BSEventNotifyControl::kContinue;
            }
            StartTavern(bed->GetFormID());
            return RE::BSEventNotifyControl::kContinue;
        }
    };
}

namespace OE::JailTavern
{
    void InstallHook()
    {
        REL::Relocation<std::uintptr_t> vtbl{ RE::PlayerCharacter::VTABLE[0] };
        GoToPrisonHook::func = vtbl.write_vfunc(REL::Module::IsVR() ? 0xBB : 0xB9, GoToPrisonHook::thunk);
    }

    void InstallSink()
    {
        if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
            holder->AddEventSink(SleepSink::GetSingleton());
        }
    }

    void OnLoad()
    {
        auto* cfg = Config::GetSingleton();
        if (!cfg->tavernGenderDefaulted) {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (player && player->GetActorBase()) {
                if (IsFemale(player)) {
                    cfg->tavernAllowFemale = false;
                } else {
                    cfg->tavernAllowMale = false;
                }
                cfg->tavernGenderDefaulted = true;
            }
        }
        Lift();
        g_note.clear();
        g_jail   = Pending{};
        g_tavern = Pending{};
        g_run    = Run{};
    }

    bool IsBusy()
    {
        return g_run.active || g_jail.active || g_tavern.active;
    }

    void Tick(float a_delta)
    {
        g_clock += a_delta;
        if (!g_note.empty() && g_clock >= g_noteAt) {
            RE::SendHUDMessage::ShowHUDMessage(g_note.c_str());
            g_note.clear();
        }
        if (g_run.active && g_clock - g_run.since > kRunTimeout) {
            logger::warn("Encounters: no callback from OEScene.RunEncounter - clearing.");
            g_run = Run{};
            Lift();
            AnimusLink::ReleaseBlackout();
        }
        if (g_run.active) {
            return;
        }
        auto* player = RE::PlayerCharacter::GetSingleton();

        if (g_tavern.active) {
            if (g_clock - g_tavern.since > kTavernWaitLimit) {
                g_tavern = Pending{};
                Lift();
            } else if (!PlayerReady(player)) {
                g_tavern.readyAt = -1.0f;
            } else if (g_tavern.readyAt < 0.0f) {
                g_tavern.readyAt = g_clock + kWakeGraceSec;
            } else if (g_clock >= g_tavern.readyAt) {
                AdvanceTavern();
            }
        }

        if (g_jail.active) {
            if (g_clock - g_jail.since > kJailWaitLimit) {
                logger::info("Encounters: never reached the jail cell - dropped.");
                g_jail = Pending{};
                Lift();
            } else if (!InJail(player) || !PlayerReady(player)) {
                // The faction JAIL marker is the exterior release point, so arrival = a LocTypeJail location.
                g_jail.readyAt = -1.0f;
            } else if (g_jail.readyAt < 0.0f) {
                g_jail.readyAt = g_clock + kSettleSec;
            } else if (g_clock >= g_jail.readyAt) {
                TryJail(player);
            }
        }
    }

    void Resolve(bool a_sceneStarted)
    {
        if (!g_run.active) {
            return;
        }
        const Run run = g_run;
        g_run         = Run{};
        // Lifted here, not on the tick: the per-frame tick is frozen during OStim scenes.
        Lift();
        AnimusLink::ReleaseBlackout();
        if (a_sceneStarted) {
            return;
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        std::vector<RE::Actor*> partners;
        for (auto id : run.partners) {
            if (auto* a = RE::TESForm::LookupByID<RE::Actor>(id)) {
                partners.push_back(a);
            }
        }
        if (!player || partners.empty()) {
            return;
        }

        // OStim never ran, so report it. Animus passes it on to OMania.
        auto everyone = partners;
        everyone.push_back(player);
        RE::Actor* victim = run.aggressive ? player : nullptr;
        if (!AnimusLink::NotifyOffscreenSex(everyone, victim) && Config::GetSingleton()->hasOMania) {
            Script::Call("OMania", "NotifyOffscreenSex", everyone, victim);
        }

        std::string msg;
        if (run.kind == Kind::kJail) {
            const bool many = partners.size() > 1;
            msg = OE::Strings::Get(run.aggressive ? (many ? "$OEncounters_EncJailRoughMany" : "$OEncounters_EncJailRoughOne") :
                                                        (many ? "$OEncounters_EncJailCalmMany" : "$OEncounters_EncJailCalmOne"));
        } else {
            const std::string name = partners.front()->GetDisplayFullName();
            msg = OE::Strings::Format(run.aggressive ? "$OEncounters_EncTavernRough" : "$OEncounters_EncTavernCalm", name);
        }
        g_note   = msg;
        g_noteAt = g_clock + kNoteDelay;
    }
}
