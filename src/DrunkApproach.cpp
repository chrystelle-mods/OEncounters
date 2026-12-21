#include "DrunkApproach.h"

#include "AnimusLink.h"
#include "Children.h"
#include "Config.h"
#include "Courtship.h"
#include "Drugged.h"
#include "Forms.h"
#include "JailTavern.h"
#include "OStimBridge.h"
#include "Script.h"
#include "SkyrimNetLink.h"
#include "Strings.h"
#include "Surrender.h"
#include "UI.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <random>
#include <unordered_map>
#include <unordered_set>

namespace
{
    using OE::Config;

    constexpr const char* kPlugin       = OE::Forms::kPlugin;
    constexpr const char* kBakaPlugin   = "BakaMotionData.esp";
    constexpr const char* kUtilScript   = "OEDrunkUtil";
    constexpr RE::FormID  kAlcoholicList = 0x072EA2;   // Skyrim.esm AlcoholicDrinksList

    constexpr float kScanInterval     = 1.0f;
    constexpr float kRange            = 768.0f;
    constexpr float kFirstCheckMin    = 1.0f;
    constexpr float kFirstCheckMax    = 5.0f;
    constexpr float kCheckMin         = 20.0f;
    constexpr float kCheckMax         = 60.0f;
    constexpr float kApproachTimeout  = 45.0f;    // not greeted by then -> give up
    constexpr float kAfterTalkGrace   = 1.0f;     // dialogue closed with no outcome -> end after this
    constexpr float kLeadInDelay      = 0.5f;     // after the dialogue menu closes
    constexpr float kVeryDrunkPercent = 30.0f;    // alcohol acute % for "very drunk" (assaults)
    constexpr float kAnchorSettleSec  = 1.2f;     // OEDrunkUtil.Anchor runs before the pair animation starts
    constexpr float kLeadInHoldSec    = 5.0f;     // the one lead-in animation plays this long
    constexpr float kRollRevealSec    = 4.2f;     // the d20 result shows this long into the lead-in
    constexpr float kNoAnimHoldSec    = 6.0f;     // roll-only (no Baka pack): prompt -> result -> scene
    constexpr float kBreakFreeSec     = 1.5f;     // result on screen before the release
    constexpr float kSceneStartTimeout = 20.0f;
    constexpr float kRenewBlockSec    = 20.0f;    // a blackout block lasts 60
    constexpr float kSNArriveRange    = 220.0f;   // a SkyrimNet approacher close enough to talk
    constexpr float kInterested       = 40.0f;    // Animus interest, 0-100, to want more than a drink
    constexpr float kCapable          = 35.0f;    // honesty at or under this: capable of an assault
    constexpr float kFollowUpMin      = 4.0f;     // after a drink, before someone else steps in
    constexpr float kFollowUpMax      = 10.0f;
    constexpr float kFollowUpLimit    = 30.0f;
    constexpr float kSNLeaveRange     = 1200.0f;  // the player walked off

    enum class Phase
    {
        kIdle,
        kApproaching,      // alias filled, NPC walking up to force-greet
        kTalking,          // dialogue menu open with the approacher
        kAfterTalk,        // dialogue closed, waiting for a fragment outcome
        kPendingLeadIn,    // a fragment chose sex/assault/force; waits for the menu to close
        kLeadIn,           // actors locked, transition animation + roll
        kBreakFree,        // roll succeeded; releasing
        kSceneRequested,   // OStim scene asked for
        kInScene,
        kSNWalking,        // SkyrimNet: the NPC chose to come over and is walking up
        kSNTalking,        // SkyrimNet: arrived; the conversation decides the outcome
    };

    enum class Mode
    {
        kConsent = 0,   // NPC + player, consensual
        kAssault = 1,   // NPC aggressor, player victim
        kForce   = 2,   // player aggressor
    };

    struct State
    {
        Phase        phase       = Phase::kIdle;
        Mode         mode        = Mode::kConsent;
        OE::DrunkApproach::Kind kind = OE::DrunkApproach::Kind::kDrunk;
        RE::FormID   npc         = 0;
        float        phaseStart  = 0.0f;
        bool         aliasSet    = false;
        bool         npcLocked   = false;
        bool         playerLocked = false;
        bool         baka        = false;
        bool         anchored    = false;
        bool         facing      = false;   // face-to-face pair (the kiss): separate markers, NPC turned 180
        bool         blocked     = false;   // holding blackouts back
        float        blockedAt   = 0.0f;
        bool         animSent    = false;
        float        animAt      = 0.0f;
        const char*  animPlayer  = nullptr;
        const char*  animNpc     = nullptr;
        float        leadInEnd   = 0.0f;
        bool         rollPending = false;
        float        rollAt      = 0.0f;
        int          rollTarget  = 0;
        bool         hintShown   = false;
        bool         sn          = false;   // started by the NPC's own SkyrimNet action
        OE::DrunkApproach::Want want = OE::DrunkApproach::Want::kSex;
        bool         snPackage   = false;   // SkyrimNet's TalkToPlayer package is on the NPC
        bool         outcome     = false;   // a drink was shared or a scene chosen
        std::chrono::steady_clock::time_point chosenAt;  // when it was
    };

    State                                    g_st;
    float                                    g_followUpAt  = 0.0f;  // someone else may step in then; 0 = nobody
    RE::FormID                               g_followUpNot = 0;
    float                                    g_clock      = 0.0f;
    float                                    g_scanAccum  = 0.0f;
    float                                    g_lastEnd    = -1000.0f;
    int                                      g_lastLevel  = 0;
    bool                                     g_unlockOnLoad = false;
    std::unordered_map<RE::FormID, float>    g_nextCheck;
    std::unordered_set<RE::FormID>           g_offenders;
    std::unordered_set<RE::FormID>           g_frozen;      // NPCs to unfreeze once they are loaded again
    std::array<RE::FormID, 2>                g_anchors{};

    // Read by SkyrimNet's action checks on its worker threads; written on the main thread.
    std::atomic<RE::FormID>                  g_snTalking{ 0 };
    std::atomic<int>                         g_snTalkingKind{ 0 };

    std::mt19937& Rng()
    {
        static std::mt19937 rng{ std::random_device{}() };
        return rng;
    }

    float RandF(float a_min, float a_max) { return std::uniform_real_distribution<float>(a_min, a_max)(Rng()); }
    int   RandI(int a_min, int a_max) { return std::uniform_int_distribution<int>(a_min, a_max)(Rng()); }
    bool  Chance(int a_pct) { return a_pct > 0 && RandI(1, 100) <= a_pct; }

    RE::Actor* NpcRef()
    {
        return g_st.npc ? RE::TESForm::LookupByID<RE::Actor>(g_st.npc) : nullptr;
    }

    void SetGlobal(RE::FormID a_local, float a_value)
    {
        auto* dh = RE::TESDataHandler::GetSingleton();
        if (auto* g = dh ? dh->LookupForm<RE::TESGlobal>(a_local, kPlugin) : nullptr; g && g->value != a_value) {
            g->value = a_value;
        }
    }

    void Debug(const std::string& a_msg)
    {
        logger::info("Drunk: {}", a_msg);
        if (Config::GetSingleton()->drunkDebugNotifications) {
            RE::SendHUDMessage::ShowHUDMessage(OE::Strings::Format("$OEncounters_DrunkDebug", a_msg).c_str());
        }
    }

    bool DialogueOpen()
    {
        auto* ui = RE::UI::GetSingleton();
        return ui && ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME);
    }

    RE::Actor* DialogueSpeaker()
    {
        auto* mtm = RE::MenuTopicManager::GetSingleton();
        if (!mtm) {
            return nullptr;
        }
        auto ref = mtm->speaker.get();
        return ref ? ref->As<RE::Actor>() : nullptr;
    }

    // --- HUD: the vanilla tutorial-hint box + quest-update banner (what OStim's toast/banner wrap) ---
    void ShowHint(const std::string& a_text, bool a_show)
    {
        auto* ui   = RE::UI::GetSingleton();
        auto  view = ui ? ui->GetMovieView(RE::HUDMenu::MENU_NAME) : nullptr;
        if (!view) {
            return;
        }
        RE::GFxValue args[2];
        args[0].SetString(a_text.c_str());
        args[1].SetBoolean(a_show);
        view->Invoke("_root.HUDMovieBaseInstance.ShowTutorialHintText", nullptr, args, 2);
        g_st.hintShown = a_show;
    }

    void HideHint()
    {
        if (g_st.hintShown) {
            ShowHint("", false);
        }
    }

    void ShowBanner(const std::string& a_text)
    {
        auto* ui   = RE::UI::GetSingleton();
        auto  view = ui ? ui->GetMovieView(RE::HUDMenu::MENU_NAME) : nullptr;
        if (!view) {
            return;
        }
        RE::GFxValue arg;
        arg.SetString(a_text.c_str());
        view->Invoke("_root.HUDMovieBaseInstance.QuestUpdateBaseInstance.ShowNotification", nullptr, &arg, 1);
    }

    // OEDrunkUtil (mod-folder Papyrus): alias fill/clear and NPC restraint have no CommonLib equivalent.
    void CallUtil(const char* a_fn, RE::Actor* a_actor, bool a_on) { OE::Script::Call(kUtilScript, a_fn, a_actor, a_on); }

    void CallUtil2(const char* a_fn, RE::Actor* a_first, RE::Actor* a_second)
    {
        OE::Script::Call(kUtilScript, a_fn, a_first, a_second);
    }

    // Freezing only holds while the NPC is loaded, and so does undoing it.
    void Unfreeze(RE::Actor* a_npc)
    {
        if (a_npc && a_npc->Is3DLoaded()) {
            CallUtil("Lock", a_npc, false);
        } else if (a_npc) {
            g_frozen.insert(a_npc->GetFormID());
        }
    }

    void UnfreezeWaiting()
    {
        std::erase_if(g_frozen, [](RE::FormID a_id) {
            auto* npc = RE::TESForm::LookupByID<RE::Actor>(a_id);
            if (npc && !npc->Is3DLoaded()) {
                return false;
            }
            if (npc) {
                CallUtil("Lock", npc, false);
            }
            return true;
        });
    }

    // Hold blackouts back while the encounter runs. False: one is already under way.
    bool HoldBlackout()
    {
        g_st.blocked   = OE::AnimusLink::BlockBlackout();
        g_st.blockedAt = g_clock;
        return g_st.blocked;
    }

    bool Anim(RE::Actor* a_actor, const char* a_event)
    {
        return a_actor && a_actor->NotifyAnimationGraph(a_event);
    }

    bool BakaLoaded()
    {
        auto* dh = RE::TESDataHandler::GetSingleton();
        return dh && (dh->LookupLoadedLightModByName(kBakaPlugin) || dh->LookupLoadedModByName(kBakaPlugin));
    }

    void LockPlayer(bool a_on)
    {
        using UEFlag = RE::ControlMap::UEFlag;
        static constexpr auto kFlags = static_cast<UEFlag>(
            static_cast<std::uint32_t>(UEFlag::kMovement) | static_cast<std::uint32_t>(UEFlag::kFighting) |
            static_cast<std::uint32_t>(UEFlag::kSneaking) | static_cast<std::uint32_t>(UEFlag::kActivate));
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (auto* cm = RE::ControlMap::GetSingleton()) {
            cm->ToggleControls(kFlags, !a_on, true);
        }
        if (player) {
            player->SetAIDriven(a_on);
        }
        g_st.playerLocked = a_on;
    }

    int DrunkLevel()
    {
        if (!Config::GetSingleton()->DrunkApproachesActive() || !OE::AnimusLink::IsDrunk()) {
            return 0;
        }
        return OE::AnimusLink::DrunkPercent() >= kVeryDrunkPercent ? 2 : 1;
    }

    void SyncGlobals()
    {
        const auto* cfg   = Config::GetSingleton();
        const int   level = DrunkLevel();
        SetGlobal(OE::Forms::DrunkEnabled, cfg->DrunkApproachesActive() ? 1.0f : 0.0f);
        SetGlobal(OE::Forms::DrunkAssault, (cfg->DrunkApproachesActive() && cfg->drunkAllowAssault) ? 1.0f : 0.0f);
        SetGlobal(OE::Forms::DrunkLevel, static_cast<float>(level));
        if (level == 0 && g_lastLevel > 0) {
            g_offenders.clear();   // sobered up: repeat offenders may approach again next time
        }
        g_lastLevel = level;
    }

    bool PlayerAvailable(RE::PlayerCharacter* a_player, bool a_inDialogue = false)
    {
        if (!a_player || a_player->IsDead() || a_player->IsInCombat() || a_player->IsOnMount() ||
            a_player->IsInWater()) {
            return false;
        }
        if (OE::OStimBridge::IsPlayerSceneRunning() || (DialogueOpen() && !a_inDialogue) || OE::AnimusLink::IsBlackoutActive() ||
            OE::Surrender::IsBusy() || OE::JailTavern::IsBusy()) {
            return false;
        }
        if (DialogueOpen()) {
            return true;
        }
        auto* cm = RE::ControlMap::GetSingleton();
        return !cm || cm->IsMovementControlsEnabled();
    }

    bool Basic(RE::Actor* a_npc, RE::PlayerCharacter* a_player)
    {
        if (!a_npc || a_npc == a_player || a_npc->IsDead() || a_npc->IsDisabled() || !a_npc->Is3DLoaded()) {
            return false;
        }
        if (!a_npc->HasKeywordString("ActorTypeNPC") || a_npc->HasKeywordString("ActorTypeCreature") ||
            a_npc->IsChild()) {
            return false;
        }
        auto* race = a_npc->GetRace();
        if (!race || !race->data.flags.all(RE::RACE_DATA::Flag::kPlayable) || race->IsChildRace()) {
            return false;
        }
        if (a_npc->IsInCombat() || a_npc->IsHostileToActor(a_player) || a_npc->IsOnMount()) {
            return false;
        }
        return a_npc->GetParentCell() == a_player->GetParentCell() &&
               a_npc->GetPosition().GetDistance(a_player->GetPosition()) <= kRange;
    }

    bool Eligible(RE::Actor* a_npc, RE::PlayerCharacter* a_player)
    {
        if (!Basic(a_npc, a_player)) {
            return false;
        }
        const auto* cfg  = Config::GetSingleton();
        auto*       base = a_npc->GetActorBase();
        const bool  female = base && base->GetSex() == RE::SEX::kFemale;
        if ((female && !cfg->drunkAllowFemale) || (!female && !cfg->drunkAllowMale)) {
            return false;
        }
        if (!cfg->drunkAllowFollowers && a_npc->IsPlayerTeammate()) {
            return false;
        }
        return !(cfg->drunkNoRepeatOffenders && g_offenders.contains(a_npc->GetFormID()));
    }

    std::vector<RE::Actor*> Candidates(RE::PlayerCharacter* a_player)
    {
        std::vector<RE::Actor*> out;
        auto* pl = RE::ProcessLists::GetSingleton();
        if (!pl) {
            return out;
        }
        for (auto& handle : pl->highActorHandles) {
            auto actor = handle.get();
            if (actor && Eligible(actor.get(), a_player)) {
                out.push_back(actor.get());
            }
        }
        return out;
    }

    void SetPhase(Phase a_phase)
    {
        g_st.phase      = a_phase;
        g_st.phaseStart = g_clock;
        if (a_phase != Phase::kIdle) {
            OE::SkyrimNet::HoldBusy(NpcRef());
        }
    }

    void ReleaseAnchor(RE::Actor* a_npc)
    {
        if (g_st.anchored) {
            CallUtil2("Release", RE::PlayerCharacter::GetSingleton(), a_npc);
            g_st.anchored = false;
        }
    }

    void End(const char* a_why)
    {
        auto* npc = NpcRef();
        ReleaseAnchor(npc);
        if (g_st.npcLocked) {
            Unfreeze(npc);
        }
        if (g_st.playerLocked) {
            LockPlayer(false);
        }
        if (g_st.blocked) {
            OE::AnimusLink::ReleaseBlackout();
        }
        HideHint();
        if (g_st.aliasSet) {
            CallUtil("SetApproacher", npc, false);
        } else if (npc) {
            npc->EvaluatePackage();
        }
        if (g_st.snPackage) {
            OE::Script::Call("OESkyrimNet", "Approach", npc, false);
        }
        if (g_st.sn && g_st.kind == OE::DrunkApproach::Kind::kDrunk) {
            OE::SkyrimNet::ApproachEnded(npc, g_st.outcome);
        }
        OE::SkyrimNet::ReleaseBusy(g_st.npc);
        g_snTalking = 0;
        SetGlobal(OE::Forms::DrunkApproachType, 0.0f);
        Debug(std::format("approach ended ({})", a_why));
        g_st      = State{};
        g_lastEnd = g_clock;
    }

    void StartApproach(RE::Actor* a_npc, int a_type)
    {
        g_st          = State{};
        g_st.npc      = a_npc->GetFormID();
        g_st.aliasSet = true;
        SetGlobal(OE::Forms::DrunkApproachType, static_cast<float>(a_type));
        CallUtil("SetApproacher", a_npc, true);
        SetPhase(Phase::kApproaching);
        static constexpr const char* kTypes[] = { "share a drink", "ask for sex", "assault" };
        Debug(std::format("{} approaches to {}", a_npc->GetDisplayFullName(), kTypes[std::clamp(a_type, 0, 2)]));
    }

    // Each NPC nearby gets a roll every now and then; the one who steps forward, or null.
    template <class F>
    RE::Actor* StepsForward(RE::PlayerCharacter* a_player, F&& a_free)
    {
        const auto* cfg = Config::GetSingleton();
        if (!cfg->DrunkApproachesActive() || g_lastLevel == 0 || !PlayerAvailable(a_player) ||
            g_clock - g_lastEnd < static_cast<float>(cfg->drunkApproachTimeout)) {
            g_nextCheck.clear();
            return nullptr;
        }
        std::unordered_map<RE::FormID, float> next;
        RE::Actor*                            chosen = nullptr;
        for (auto* npc : Candidates(a_player)) {
            if (!a_free(npc)) {
                continue;
            }
            const auto id = npc->GetFormID();
            auto       it = g_nextCheck.find(id);
            float      due = it != g_nextCheck.end() ? it->second : g_clock + RandF(kFirstCheckMin, kFirstCheckMax);
            if (!chosen && g_clock >= due) {
                due = g_clock + RandF(kCheckMin, kCheckMax);
                if (Chance(cfg->drunkApproachChance)) {
                    chosen = npc;
                }
            }
            next[id] = due;
        }
        g_nextCheck = std::move(next);
        return chosen;
    }

    // A setting's chance, up to doubled by how drunk the player is.
    bool RaisedChance(int a_pct)
    {
        const float raise = 1.0f + std::clamp(OE::AnimusLink::DrunkPercent() / 100.0f, 0.0f, 1.0f);
        return Chance(std::min(static_cast<int>(static_cast<float>(a_pct) * raise), 100));
    }

    bool Interested(RE::Actor* a_npc)
    {
        return OE::AnimusLink::Interest(a_npc, RE::PlayerCharacter::GetSingleton()) >= kInterested;
    }

    // Their personality decides who could assault the player, the settings how often one of them does.
    bool Capable(RE::Actor* a_npc) { return Interested(a_npc) && OE::AnimusLink::Honesty(a_npc) <= kCapable; }

    OE::DrunkApproach::Want ChooseWant(RE::Actor* a_npc, bool a_afterDrink)
    {
        using Want      = OE::DrunkApproach::Want;
        const auto* cfg = Config::GetSingleton();
        if (!OE::Children::AwakeNear(RE::PlayerCharacter::GetSingleton())) {
            if (g_lastLevel >= 2 && cfg->drunkAllowAssault && Capable(a_npc) && RaisedChance(cfg->drunkAssaultChance)) {
                return Want::kAssault;
            }
            if (Interested(a_npc) && RaisedChance(cfg->drunkAskSexChance)) {
                return Want::kSex;
            }
        }
        return !a_afterDrink || Chance(cfg->drunkApproachChance) ? Want::kDrink : Want::kNothing;
    }

    void ScanWithSkyrimNet(RE::PlayerCharacter* a_player)
    {
        const auto free = [](RE::Actor* a_npc) {
            return OE::Courtship::FreeToCome(a_npc) && OE::SkyrimNet::ApproachReady(a_npc->GetFormID());
        };
        using Kind = OE::DrunkApproach::Kind;
        if (g_followUpAt > 0.0f) {
            if (g_lastLevel == 0 || g_clock > g_followUpAt + kFollowUpLimit) {
                g_followUpAt = 0.0f;
            } else if (g_clock >= g_followUpAt && Config::GetSingleton()->DrunkApproachesActive() && PlayerAvailable(a_player)) {
                g_followUpAt    = 0.0f;
                auto candidates = Candidates(a_player);
                std::erase_if(candidates, [&](RE::Actor* a) { return a->GetFormID() == g_followUpNot || !free(a); });
                if (!candidates.empty()) {
                    auto* npc = candidates[static_cast<std::size_t>(RandI(0, static_cast<int>(candidates.size()) - 1))];
                    OE::DrunkApproach::SNVisit(npc, Kind::kDrunk, ChooseWant(npc, true));
                }
            }
            return;
        }
        if (auto* npc = StepsForward(a_player, free)) {
            OE::DrunkApproach::SNVisit(npc, Kind::kDrunk, ChooseWant(npc, false));
        }
    }

    void Scan(RE::PlayerCharacter* a_player)
    {
        const auto* cfg    = Config::GetSingleton();
        const int   level  = g_lastLevel;
        auto*       chosen = StepsForward(a_player, [](RE::Actor*) { return true; });
        if (!chosen) {
            return;
        }
        int type = 0;
        if (OE::Children::AwakeNear(a_player)) {
            // only a drink
        } else if (level >= 2 && cfg->drunkAllowAssault && Chance(cfg->drunkAssaultChance)) {
            type = 2;
        } else if (Chance(cfg->drunkAskSexChance)) {
            type = 1;
        }
        StartApproach(chosen, type);
    }

    void RequestScene()
    {
        auto* npc = NpcRef();
        ReleaseAnchor(npc);
        if (g_st.npcLocked) {
            Unfreeze(npc);
            g_st.npcLocked = false;
        }
        if (g_st.playerLocked) {
            LockPlayer(false);
        }
        HideHint();
        if (!npc) {
            End("npc gone");
            return;
        }
        SetPhase(Phase::kSceneRequested);
        if (g_st.kind != OE::DrunkApproach::Kind::kDrunk && g_st.mode == Mode::kConsent) {
            OE::Script::Call("OEScene", "StartSeduction", npc);
        } else if (g_st.sn && g_st.mode == Mode::kConsent) {
            OE::Script::Call("OEScene", "StartDrunkLed", npc);
        } else {
            OE::Script::Call("OEScene", "StartDrunk", npc, static_cast<std::int32_t>(g_st.mode));
        }
    }

    // One fixed Baka pair per lead-in (authored for an anchored male/female pair). Assault: S01 standing/sitting,
    // S04 (a lying-down struggle) when the player is lying down. Consensual: the KissLove kiss, face to face,
    // standing only.
    // Returns false when no pair fits the player's posture.
    bool PickLeadIn(RE::PlayerCharacter* a_player)
    {
        const bool lying = a_player->AsActorState()->GetSitSleepState() == RE::SIT_SLEEP_STATE::kIsSleeping;
        if (g_st.mode == Mode::kAssault) {
            g_st.animPlayer = lying ? "Babo_Drunk_S04_A01" : "Babo_Drunk_S01_A01";
            g_st.animNpc    = lying ? "Babo_Drunk_S04_A02" : "Babo_Drunk_S01_A02";
            return true;
        }
        if (lying) {
            return false;
        }
        g_st.animPlayer = "BaboKissLoveS01_A1";
        g_st.animNpc    = "BaboKissLoveS01_A2";
        g_st.facing     = true;
        return true;
    }

    void BeginLeadIn(RE::PlayerCharacter* a_player)
    {
        auto* npc = NpcRef();
        if (!npc || npc->IsDead()) {
            End("npc gone");
            return;
        }
        const auto* cfg = Config::GetSingleton();
        if (g_st.aliasSet) {
            CallUtil("SetApproacher", npc, false);
            g_st.aliasSet = false;
        }
        if (g_st.snPackage) {
            OE::Script::Call("OESkyrimNet", "Approach", npc, false);
            g_st.snPackage = false;
        }
        g_snTalking = 0;
        const bool drunk = g_st.kind == OE::DrunkApproach::Kind::kDrunk;
        if (drunk && cfg->drunkNoRepeatOffenders) {
            g_offenders.insert(npc->GetFormID());
        }
        if (g_st.mode == Mode::kForce || g_st.kind == OE::DrunkApproach::Kind::kSeduction) {
            RequestScene();
            return;
        }

        const bool roll = g_st.mode == Mode::kAssault && (drunk ? cfg->drunkResistRoll : cfg->admirerResistRoll);
        // Baka's paired lead-ins are authored for a male/female pair; a same-sex pair misaligns, so skip them.
        auto*      npcBase    = npc->GetActorBase();
        auto*      playerBase = a_player->GetActorBase();
        const bool mixedPair  = npcBase && playerBase && npcBase->GetSex() != playerBase->GetSex();
        g_st.baka             = mixedPair && BakaLoaded() && PickLeadIn(a_player);
        if (!g_st.baka && !roll) {
            if (g_st.mode == Mode::kAssault && g_st.sn &&
                !OE::SkyrimNet::FinishedSpeaking(g_st.npc, g_st.chosenAt)) {
                return;  // nothing plays meanwhile, so the line comes first
            }
            RequestScene();
            return;
        }

        if (a_player->IsWeaponDrawn()) {
            a_player->DrawWeaponMagicHands(false);
        }
        LockPlayer(true);
        CallUtil("Lock", npc, true);
        g_st.npcLocked = true;

        if (g_st.baka) {
            Anim(a_player, "IdleForceDefaultState");
            Anim(npc, "IdleForceDefaultState");
            CallUtil2(g_st.facing ? "AnchorFacing" : "Anchor", a_player, npc);   // SetVehicle anchoring, as SLHH
            g_st.anchored = true;
            g_st.animAt   = g_clock + kAnchorSettleSec;
        }
        g_st.leadInEnd = g_clock + (g_st.baka ? kAnchorSettleSec + kLeadInHoldSec : kNoAnimHoldSec);

        if (roll) {
            const int bonus  = drunk ? static_cast<int>(OE::AnimusLink::DrunkPercent() / 10.0f) : 0;
            g_st.rollTarget  = std::clamp((drunk ? cfg->drunkResistDifficulty : cfg->admirerResistDifficulty) + bonus, 2, 20);
            g_st.rollPending = true;
            g_st.rollAt      = g_clock + (g_st.baka ? kRollRevealSec : kNoAnimHoldSec * 0.5f);
            ShowHint(OE::Strings::Format("$OEncounters_DrunkResistPrompt", g_st.rollTarget), true);
        }
        SetPhase(Phase::kLeadIn);
        Debug(std::format("lead-in (mode {}, baka {}, roll {})", static_cast<int>(g_st.mode), g_st.baka, roll));
    }

    void TickLeadIn(RE::PlayerCharacter* a_player)
    {
        auto* npc = NpcRef();
        if (!npc || npc->IsDead()) {
            End("npc gone");
            return;
        }
        if (g_st.rollPending && g_clock >= g_st.rollAt) {
            g_st.rollPending = false;
            const int  d20     = RandI(1, 20);
            const bool success = d20 == 20 || (d20 != 1 && d20 >= g_st.rollTarget);
            ShowHint(OE::Strings::Format(success ? "$OEncounters_DrunkResistSuccess" : "$OEncounters_DrunkResistFail", d20,
                                             g_st.rollTarget),
                     true);
            Debug(std::format("resist roll {} vs {} -> {}", d20, g_st.rollTarget, success ? "free" : "caught"));
            if (success) {
                SetPhase(Phase::kBreakFree);
                return;
            }
        }
        if (g_st.baka && !g_st.animSent && g_clock >= g_st.animAt) {
            g_st.animSent = true;
            if (!Anim(a_player, g_st.animPlayer)) {
                Debug(std::format("{} did not play - Baka behaviors not generated?", g_st.animPlayer));
            }
            Anim(npc, g_st.animNpc);
        }
        if (!g_st.rollPending && g_clock >= g_st.leadInEnd) {
            RequestScene();
        }
    }

    void TickBreakFree()
    {
        if (g_clock - g_st.phaseStart < kBreakFreeSec) {
            return;
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* npc    = NpcRef();
        Anim(player, "IdleForceDefaultState");
        Anim(npc, "IdleForceDefaultState");
        ReleaseAnchor(npc);
        if (g_st.baka) {
            Anim(npc, "BaboIdleAngry");
        }
        ShowBanner(OE::Strings::Get("$OEncounters_DrunkBreakFree"));
        OE::SkyrimNet::BrokeFree(npc, g_st.kind);
        End("broke free");
    }

    void TickApproach(RE::PlayerCharacter* a_player)
    {
        auto* npc = NpcRef();
        if (g_st.blocked && g_clock - g_st.blockedAt > kRenewBlockSec) {
            HoldBlackout();
        }
        switch (g_st.phase) {
        case Phase::kApproaching:
            if (!npc || npc->IsDead() || npc->IsInCombat() || a_player->IsInCombat()) {
                End("interrupted");
            } else if (DialogueOpen()) {
                if (DialogueSpeaker() == npc) {
                    if (HoldBlackout()) {
                        SetPhase(Phase::kTalking);
                    } else {
                        End("blackout");
                    }
                }
            } else if (g_clock - g_st.phaseStart > kApproachTimeout) {
                End("never greeted");
            }
            break;
        case Phase::kTalking:
            if (!DialogueOpen()) {
                SetPhase(Phase::kAfterTalk);
            }
            break;
        case Phase::kAfterTalk:
            if (g_clock - g_st.phaseStart > kAfterTalkGrace) {
                End("conversation over");
            }
            break;
        case Phase::kPendingLeadIn:
            if (DialogueOpen()) {
                g_st.phaseStart = g_clock;
            } else if (g_clock - g_st.phaseStart > kLeadInDelay) {
                BeginLeadIn(a_player);
            }
            break;
        case Phase::kLeadIn:
            TickLeadIn(a_player);
            break;
        case Phase::kBreakFree:
            TickBreakFree();
            break;
        case Phase::kSceneRequested:
            if (g_clock - g_st.phaseStart > kSceneStartTimeout) {
                End("scene never started");
            }
            break;
        case Phase::kSNWalking:
            if (!npc || npc->IsDead() || npc->IsInCombat() || a_player->IsInCombat()) {
                End("interrupted");
            } else if (npc->GetPosition().GetDistance(a_player->GetPosition()) <= kSNArriveRange) {
                if (!HoldBlackout()) {
                    End("blackout");
                    break;
                }
                SetPhase(Phase::kSNTalking);
                g_snTalking     = npc->GetFormID();
                g_snTalkingKind = static_cast<int>(g_st.kind);
                OE::Courtship::VisitorArrived(npc, g_st.kind, g_st.want);
                Debug(std::format("{} arrived", npc->GetDisplayFullName()));
            } else if (g_clock - g_st.phaseStart > kApproachTimeout) {
                End("never arrived");
            }
            break;
        case Phase::kSNTalking:
            if (!npc || npc->IsDead() || npc->IsInCombat() || a_player->IsInCombat()) {
                End("interrupted");
            } else if (npc->GetPosition().GetDistance(a_player->GetPosition()) > kSNLeaveRange) {
                End("walked away");
            }
            break;
        default:
            break;
        }
    }

    // A fragment picked an outcome. Accepts the current approacher, or any NPC while idle (player-initiated).
    void ChooseOutcome(RE::Actor* a_npc, Mode a_mode)
    {
        if (!a_npc) {
            return;
        }
        const bool current = g_st.npc == a_npc->GetFormID();
        if (!current && g_st.phase != Phase::kIdle) {
            return;
        }
        if (OE::Children::AwakeNear(RE::PlayerCharacter::GetSingleton())) {
            OE::Children::Notice();
            if (current) {
                End("a child is awake nearby");
            }
            return;
        }
        if (a_mode == Mode::kAssault && (!current || g_st.kind == OE::DrunkApproach::Kind::kDrunk) &&
            !Config::GetSingleton()->drunkAllowAssault) {
            if (current) {
                End("assault disabled");
            }
            return;
        }
        if (!current) {
            if (OE::Surrender::IsBusy() || OE::JailTavern::IsBusy()) {
                return;
            }
            g_st     = State{};
            g_st.npc = a_npc->GetFormID();
        }
        if (!g_st.blocked && !HoldBlackout()) {
            End("blackout");
            return;
        }
        g_st.mode     = a_mode;
        g_st.outcome  = true;
        g_st.chosenAt = std::chrono::steady_clock::now();
        SetPhase(Phase::kPendingLeadIn);
    }
}

namespace OE::DrunkApproach
{
    void Tick(float a_delta)
    {
        if (UI::IsBlockingWindowOpen()) {
            return;
        }
        g_clock += a_delta;
        g_scanAccum += a_delta;
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return;
        }
        if (g_scanAccum >= kScanInterval) {
            g_scanAccum = 0.0f;
            UnfreezeWaiting();
            SyncGlobals();
            if (g_st.phase == Phase::kIdle) {
                if (SkyrimNet::ActionsActive() && AnimusLink::HasTalkLines()) {
                    ScanWithSkyrimNet(player);
                } else {
                    Scan(player);
                }
            }
        }
        if (g_st.phase != Phase::kIdle) {
            TickApproach(player);
        }
    }

    void OnLoad()
    {
        if (g_unlockOnLoad) {
            LockPlayer(false);
            g_unlockOnLoad = false;
        }
        auto* cfg = Config::GetSingleton();
        if (!cfg->drunkGenderDefaulted) {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* base   = player ? player->GetActorBase() : nullptr;
            if (base) {
                if (base->GetSex() == RE::SEX::kFemale) {
                    cfg->drunkAllowFemale = false;
                } else {
                    cfg->drunkAllowMale = false;
                }
                cfg->drunkGenderDefaulted = true;
            }
        }
        g_nextCheck.clear();
        g_offenders.clear();
        g_lastEnd   = g_clock;
        g_lastLevel = 0;
        SetGlobal(Forms::DrunkApproachType, 0.0f);
        CallUtil("SetApproacher", nullptr, false);
        CallUtil2("Release", RE::PlayerCharacter::GetSingleton(), nullptr);
    }

    bool IsBusy() { return g_st.phase != Phase::kIdle; }

    void OnBlackout()
    {
        if (g_st.phase != Phase::kIdle) {
            End("blackout");
        }
    }

    void Save(SKSE::SerializationInterface* a_intfc)
    {
        auto frozen = g_frozen;
        if (g_st.npcLocked) {
            frozen.insert(g_st.npc);
        }
        a_intfc->WriteRecordData(static_cast<std::uint8_t>(g_st.playerLocked));
        a_intfc->WriteRecordData(static_cast<std::uint32_t>(frozen.size()));
        for (const auto id : frozen) {
            a_intfc->WriteRecordData(id);
        }
        for (const auto id : g_anchors) {
            a_intfc->WriteRecordData(id);
        }
    }

    void Load(SKSE::SerializationInterface* a_intfc)
    {
        std::uint8_t  locked = 0;
        std::uint32_t count  = 0;
        a_intfc->ReadRecordData(locked);
        a_intfc->ReadRecordData(count);
        g_unlockOnLoad = locked != 0;
        for (std::uint32_t i = 0; i < count; ++i) {
            RE::FormID id = 0;
            if (a_intfc->ReadRecordData(id) && a_intfc->ResolveFormID(id, id)) {
                g_frozen.insert(id);
            }
        }
        for (auto& anchor : g_anchors) {
            RE::FormID id = 0;
            anchor = a_intfc->ReadRecordData(id) && a_intfc->ResolveFormID(id, id) ? id : 0;
        }
    }

    void Revert()
    {
        g_unlockOnLoad = g_st.playerLocked;
        g_st           = State{};
        g_followUpAt   = 0.0f;
        g_snTalking    = 0;
        g_frozen.clear();
        g_anchors = {};
    }

    void SetAnchors(RE::TESObjectREFR* a_first, RE::TESObjectREFR* a_second)
    {
        g_anchors = { a_first ? a_first->GetFormID() : 0, a_second ? a_second->GetFormID() : 0 };
    }

    RE::TESObjectREFR* GetAnchor(std::int32_t a_index)
    {
        const auto id = a_index == 0 || a_index == 1 ? g_anchors[a_index] : 0;
        return id ? RE::TESForm::LookupByID<RE::TESObjectREFR>(id) : nullptr;
    }

    void OnPlayerSceneStart()
    {
        if (g_st.phase == Phase::kSceneRequested) {
            SetPhase(Phase::kInScene);
        }
    }

    void OnPlayerSceneEnd()
    {
        if (g_st.phase == Phase::kInScene) {
            End("scene over");
        }
    }

    void ShareDrink(bool a_gifted)
    {
        Script::OnMain([a_gifted] {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* list   = RE::TESForm::LookupByID<RE::BGSListForm>(kAlcoholicList);
            if (!player || !list || list->forms.empty()) {
                return;
            }
            auto* drink = list->forms[RandI(0, static_cast<int>(list->forms.size()) - 1)];
            auto* alch  = drink ? drink->As<RE::AlchemyItem>() : nullptr;
            auto* caster = player->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant);
            if (!alch || !caster) {
                return;
            }
            caster->CastSpellImmediate(alch, false, player, 1.0f, false, 0.0f, nullptr);
            AnimusLink::NotifyUse("alcohol", alch->data.addictionItem ? alch->data.addictionChance : 0.15f);
            if (a_gifted) {
                RE::SendHUDMessage::ShowHUDMessage(Strings::Get("$OEncounters_DrunkShareDrink").c_str());
            }
            Debug(std::format("shared a drink ({})", alch->GetName()));
        });
    }

    void Drugged()
    {
        Script::OnMain([] { OE::Drugged::Apply(); });
    }

    void ConsensualSex(RE::Actor* a_npc)
    {
        Script::OnMain([a_npc] { ChooseOutcome(a_npc, Mode::kConsent); });
    }

    void Assault(RE::Actor* a_npc)
    {
        Script::OnMain([a_npc] { ChooseOutcome(a_npc, Mode::kAssault); });
    }

    void PlayerForce(RE::Actor* a_npc)
    {
        Script::OnMain([a_npc] { ChooseOutcome(a_npc, Mode::kForce); });
    }

    void EndApproach(RE::Actor* a_npc)
    {
        Script::OnMain([a_npc] {
            if (a_npc && g_st.npc == a_npc->GetFormID() && g_st.phase != Phase::kIdle &&
                g_st.phase != Phase::kPendingLeadIn) {
                End("declined");
            }
        });
    }

    bool SnapshotVisitor(RE::FormID a_npc, Kind a_kind)
    {
        return a_npc && g_snTalking.load() == a_npc && g_snTalkingKind.load() == static_cast<int>(a_kind);
    }

    int Level() { return g_lastLevel; }

    Want NextWant(RE::Actor* a_npc, bool a_afterDrink) { return ChooseWant(a_npc, a_afterDrink); }

    bool WontTakeNo(RE::Actor* a_npc)
    {
        return Level() >= 2 && Config::GetSingleton()->drunkAllowAssault && Capable(a_npc) &&
               RaisedChance(Config::GetSingleton()->drunkAssaultChance);
    }

    void LetBlackoutIn()
    {
        if (g_st.blocked) {
            g_st.blocked = false;
            AnimusLink::ReleaseBlackout();
        }
    }

    bool KeepBlackoutOut() { return HoldBlackout(); }

    void FollowUp(RE::FormID a_not)
    {
        g_followUpNot = a_not;
        g_followUpAt  = g_clock + RandF(kFollowUpMin, kFollowUpMax);
    }

    void SNShareDrink(RE::Actor* a_npc)
    {
        if (!a_npc) {
            return;
        }
        // As the esp dialogue: with assaults on, one drink in ten is drugged.
        const bool drugged = Config::GetSingleton()->drunkAllowAssault && Chance(10);
        if (drugged) {
            OE::Drugged::Apply();
        } else {
            ShareDrink(false);
        }
        SkyrimNet::DrinkShared(a_npc, drugged);
        if (g_st.npc == a_npc->GetFormID() && g_st.phase == Phase::kSNTalking) {
            g_st.outcome = true;
        }
    }

    bool CanStartVisit(bool a_inDialogue)
    {
        return g_st.phase == Phase::kIdle && PlayerAvailable(RE::PlayerCharacter::GetSingleton(), a_inDialogue);
    }

    bool EligibleVisitor(RE::Actor* a_npc) { return Basic(a_npc, RE::PlayerCharacter::GetSingleton()); }

    bool SNVisit(RE::Actor* a_npc, Kind a_kind, Want a_want)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!a_npc || !player || a_want == Want::kNothing || !CanStartVisit() || !Basic(a_npc, player)) {
            return false;
        }
        g_st          = State{};
        g_st.npc      = a_npc->GetFormID();
        g_st.kind     = a_kind;
        g_st.sn       = true;
        g_st.want     = a_want;
        if (a_kind == Kind::kDrunk) {
            SkyrimNet::Approached(a_npc, a_want);
        } else {
            SkyrimNet::VisitorComing(a_npc, a_kind);
        }
        if (a_npc->GetPosition().GetDistance(player->GetPosition()) > kSNArriveRange) {
            Script::Call("OESkyrimNet", "Approach", a_npc, true);
            g_st.snPackage = true;
        }
        SetPhase(Phase::kSNWalking);
        Debug(std::format("{} comes over ({})", a_npc->GetDisplayFullName(), SceneKind()));
        return true;
    }

    void EndVisit(RE::Actor* a_npc, const char* a_why)
    {
        if (a_npc && g_st.npc == a_npc->GetFormID() && g_st.phase == Phase::kSNTalking) {
            End(a_why);
        }
    }

    void SNTurnedDown(RE::Actor* a_npc, bool a_force)
    {
        if (!a_npc || g_st.npc != a_npc->GetFormID() || g_st.phase != Phase::kSNTalking) {
            return;
        }
        if (a_force) {
            ChooseOutcome(a_npc, Mode::kAssault);
        } else {
            End("turned down");
        }
    }

    bool SNSeduced(RE::Actor* a_npc)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!a_npc || !player || !CanStartVisit() || !Basic(a_npc, player)) {
            return false;
        }
        g_st      = State{};
        g_st.npc  = a_npc->GetFormID();
        g_st.kind = Kind::kSeduction;
        if (!HoldBlackout()) {
            End("blackout");
            return false;
        }
        g_st.mode    = Mode::kConsent;
        g_st.outcome = true;
        SetPhase(Phase::kPendingLeadIn);
        Debug(std::format("{} was seduced and the player accepted", a_npc->GetDisplayFullName()));
        return true;
    }

    const char* SceneKind()
    {
        switch (g_st.kind) {
        case Kind::kSeduction:
            return "seduction";
        case Kind::kAdmirer:
            return "admirer";
        case Kind::kSpouse:
            return "spouse";
        default:
            return "drunk";
        }
    }

    void SceneFailed()
    {
        Script::OnMain([] {
            if (g_st.phase == Phase::kSceneRequested) {
                End("no scene found");
            }
        });
    }
}
