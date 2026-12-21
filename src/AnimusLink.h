#pragma once

#include <functional>
#include <string>

// Animus (required): drunkenness, blackouts and the NPC model. Main thread only.
namespace OE::AnimusLink
{
    void Init();  // kPostLoad

    bool  IsDrunk();
    float DrunkPercent();  // over the drunk threshold: 0 = just drunk, 100 = twice that
    void  NotifyUse(const char* a_category, float a_amount);

    void NotifyOffscreenSex(const std::vector<RE::Actor*>& a_actors, RE::Actor* a_victim);

    // The NPC model.
    float Attraction(RE::Actor* a_npc, RE::Actor* a_target);  // 0-100, 50 average
    float Interest(RE::Actor* a_npc, RE::Actor* a_target);    // 0-100: attraction, how they feel about them, arousal, mood
    float Honesty(RE::Actor* a_npc);  // Honesty-Humility of their personality, 0-100, 50 average
    void  LowerMood(RE::Actor* a_npc, float a_amount);
    float Pleasure(RE::Actor* a_npc);  // mood, 0-100, 50 neutral
    float Arousal(RE::Actor* a_npc);   // 0-100
    float Stress(RE::Actor* a_npc);    // 0-100

    bool IsBlackoutActive();
    bool BlockBlackout();  // false: a blackout is already under way, so cancel. Renew within a minute.
    void ReleaseBlackout();

    // "Let's talk..." and the yes/no box.
    bool HasTalkLines();  // false: Animus is older than these
    void AddTalkLine(const char* a_meaning, bool (*a_offer)(RE::Actor*), void (*a_picked)(RE::Actor*));  // once
    bool IsTalking(RE::Actor* a_npc);
    void EndTalk(RE::Actor* a_npc);
    bool HasDialogueMenu();
    // One question in the dialogue menu. a_done: the index picked, -1 left, -2 failed or broke off, -3 typed something.
    // a_npcFirst: they speak about the situation first.
    bool AskPlayer(RE::Actor* a_npc, const std::string& a_situation, const std::vector<const char*>& a_answers, bool a_npcFirst,
                   std::function<void(int)> a_done);
    bool CanAskYesNo();
    // a_done: 0 yes, 1 no, -2 the box did not open
    bool AskYesNo(const std::string& a_text, const std::string& a_yes, const std::string& a_no, std::function<void(int)> a_done);
}
