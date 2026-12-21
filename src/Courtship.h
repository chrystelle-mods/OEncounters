#pragma once

#include <chrono>

#include "DrunkApproach.h"

// Admirers and spouses: who may come over, how often, and what a no does. SkyrimNet decides who actually comes and
// writes the talk; DrunkApproach runs the walk-up, the lead-in and the scene.
namespace OE::Courtship
{
    void Install();  // kDataLoaded, after SkyrimNet
    void Tick();     // main thread, about twice a second

    // SkyrimNet's action checks (worker threads).
    bool CanBeSeduced(RE::FormID a_npc);
    std::string SeductionText(RE::FormID a_npc);  // how easily this NPC is won over, for their prompt

    // SkyrimNet actions (main thread).
    void TurnedDown(RE::Actor* a_npc);  // the player's seduction

    // An admirer, a spouse or a drunk approacher has walked up (main thread). The player answers in Animus's dialogue menu, by typing or speaking, or in the
    // yes/no box when that menu is off.
    enum class Answer
    {
        kNeutral,
        kYes,
        kNo
    };
    void VisitorArrived(RE::Actor* a_npc, DrunkApproach::Kind a_kind, DrunkApproach::Want a_want);
    bool FreeToCome(RE::Actor* a_npc);             // awake, not busy and not in a scripted scene
    std::string OfferTo(RE::FormID a_npc);         // what the player is answering, for the AI; empty when nothing is asked
    bool AwaitsAnswer(RE::FormID a_npc);  // any thread: what the player says to them is the answer
    void Answered(RE::FormID a_npc, Answer a_answer, std::chrono::steady_clock::time_point a_when);  // typed or spoken

    void Seduced(RE::Actor* a_npc);  // gives in: once they have finished speaking, the player is asked

    inline constexpr std::uint32_t kRecord  = 'CRTS';
    inline constexpr std::uint32_t kVersion = 2;
    void Save(SKSE::SerializationInterface* a_intfc);
    void Load(SKSE::SerializationInterface* a_intfc);
    void Revert();
}
