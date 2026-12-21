#pragma once

#include "DrunkApproach.h"

#include <chrono>

// SkyrimNet (optional): what NPCs are told about encounters, what they remember, the drunk-approach actions they
// can choose, and the tavern visitor decision. Every function does nothing when SkyrimNet is not installed.
namespace OE::SkyrimNet
{
    void Connect();     // kDataLoaded
    void OnGameLoad();  // kPostLoadGame / kNewGame
    void Tick();        // main thread, about twice a second, also during scenes: a line now and then while one runs

    [[nodiscard]] bool Connected();
    [[nodiscard]] bool ActionsActive();    // NPCs decide drunk approaches themselves; the roll is off

    // The scene about to start (OEScene.Launch, any thread). An empty kind clears it: the scene did not start.
    void SceneStarting(const std::string& a_kind, const std::string& a_intent, const std::vector<RE::Actor*>& a_main,
                       const std::vector<RE::Actor*>& a_secondary);
    void OnPlayerSceneStart();
    void OnPlayerSceneEnd();
    void OnSceneAnimation(bool a_sexual, bool a_lying);  // what the player's scene is showing now
    void Note(const std::string& a_text);  // added to what the participants remember

    // Busy from an encounter's lead-up until the encounter ends (main thread). A held actor who joins the scene
    // stays busy until the scene ends.
    void HoldBusy(RE::Actor* a_npc);
    void ReleaseBusy(RE::FormID a_npc);

    // Flirting (any thread). The NPC answers a flirt in full, and the player says something more, before they can give in.
    void Flirted(RE::Actor* a_npc);  // the player picked the flirty line
    bool FlirtReady(RE::FormID a_npc);
    void ForgetFlirt(RE::FormID a_npc);
    void Declined(RE::Actor* a_npc);  // the player backed out (main thread)
    void OnSpeech(RE::FormID a_npc, bool a_started);
    bool IsSpeaking(RE::FormID a_npc);  // also between two sentences
    // What they were asked to say after a_since has been said. Gives up on a line that never comes or never ends.
    bool FinishedSpeaking(RE::FormID a_npc, std::chrono::steady_clock::time_point a_since);
    bool IsBusy(RE::FormID a_npc);  // with any mod

    // Drunk approaches (main thread).
    void Approached(RE::Actor* a_npc, DrunkApproach::Want a_want);
    bool ApproachReady(RE::FormID a_npc);  // not someone who came over in the last days
    void DrinkShared(RE::Actor* a_npc, bool a_drugged);
    void BrokeFree(RE::Actor* a_npc, DrunkApproach::Kind a_kind);
    void ApproachEnded(RE::Actor* a_npc, bool a_outcome);

    // Admirers and spouses (main thread).
    void VisitorComing(RE::Actor* a_npc, DrunkApproach::Kind a_kind);

    // Admirers and spouses who have come over (main thread).
    void        VisitorReached(RE::Actor* a_npc);  // only what the player says from now on is an answer
    std::string VisitorSituation(RE::Actor* a_npc, DrunkApproach::Kind a_kind, DrunkApproach::Want a_want, int a_drinks, bool a_first);
    void        VisitorSpeaks(RE::Actor* a_npc, DrunkApproach::Kind a_kind, DrunkApproach::Want a_want, int a_drinks);
    void        VisitorRefused(RE::Actor* a_npc);  // turned down in the box: they answer
    void        Forces(RE::Actor* a_npc, bool a_afterNo);  // they say one sentence as they grab the player
    void        Sidestepped(RE::Actor* a_npc, DrunkApproach::Kind a_kind, bool a_last);
    void        Ignored(RE::Actor* a_npc, DrunkApproach::Kind a_kind);
    void TurnedDown(RE::Actor* a_npc, DrunkApproach::Kind a_kind, bool a_force);

    // Surrender and jail (main thread).
    void Surrendered(RE::Actor* a_to);
    void JailVisitorsArrive(const std::vector<RE::Actor*>& a_guards, bool a_aggressive);

    // Off-screen couples (main thread). Neither is loaded.
    void OffscreenCouple(RE::Actor* a_first, RE::Actor* a_second, bool a_married);

}
