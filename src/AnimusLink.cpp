#include "AnimusLink.h"

// Pulls in <Windows.h>; keep it confined to this file.
#include "Animus_API.h"

namespace OE::AnimusLink
{
    namespace
    {
        constexpr const char* kOwner   = "OEncounters";
        constexpr float       kSeconds = 60.0f;

        AnimusAPI::IVAnimus5* g_api  = nullptr;
        AnimusAPI::IVAnimus9* g_talk = nullptr;

        struct TalkLine
        {
            bool (*offer)(RE::Actor*)  = nullptr;
            void (*picked)(RE::Actor*) = nullptr;
        };
        TalkLine                 g_line;
        std::function<void(int)> g_answer;
        std::function<void(int)> g_choice;
    }

    void Init()
    {
        g_api  = AnimusAPI::GetAPI5();
        g_talk = AnimusAPI::GetAPI9();
        if (!g_talk) {
            logger::warn("Animus is too old for Seduction; it stays off.");
        }
    }

    bool  IsDrunk() { return g_api->IsInAcuteStatus("alcohol"); }
    float DrunkPercent() { return g_api->GetAcutePercent("alcohol"); }
    void  NotifyUse(const char* a_category, float a_amount) { g_api->NotifyUse(a_category, a_amount); }

    void NotifyOffscreenSex(const std::vector<RE::Actor*>& a_actors, RE::Actor* a_victim)
    {
        g_api->NotifyOffscreenSex(a_actors.data(), static_cast<std::uint32_t>(a_actors.size()), a_victim);
    }

    float Attraction(RE::Actor* a_npc, RE::Actor* a_target) { return g_api->GetAttraction(a_npc, a_target); }
    float Interest(RE::Actor* a_npc, RE::Actor* a_target) { return g_api->GetInterest(a_npc, a_target); }
    float Honesty(RE::Actor* a_npc) { return g_api->GetFactor(a_npc, "H", true); }
    void  LowerMood(RE::Actor* a_npc, float a_amount) { g_api->NudgeMood(a_npc, -a_amount, 0.0f, 0.0f); }
    float Pleasure(RE::Actor* a_npc) { return g_api->GetMood(a_npc, "Pleasure"); }
    float Arousal(RE::Actor* a_npc) { return g_api->GetArousal(a_npc); }
    float Stress(RE::Actor* a_npc) { return g_api->GetStress(a_npc); }

    bool IsBlackoutActive() { return g_api->IsBlackoutActive(); }
    bool BlockBlackout() { return g_api->BlockBlackout(RE::PlayerCharacter::GetSingleton(), kOwner, kSeconds); }
    void ReleaseBlackout() { g_api->ReleaseBlackout(RE::PlayerCharacter::GetSingleton(), kOwner); }

    bool HasTalkLines() { return g_talk != nullptr; }

    void AddTalkLine(const char* a_meaning, bool (*a_offer)(RE::Actor*), void (*a_picked)(RE::Actor*))
    {
        if (!g_talk) {
            return;
        }
        g_line = { a_offer, a_picked };
        g_talk->AddTalkLine(
            a_meaning, [](RE::Actor* a_npc, void*) { return g_line.offer(a_npc); },
            [](RE::Actor* a_npc, void*) { g_line.picked(a_npc); }, nullptr);
    }

    bool IsTalking(RE::Actor* a_npc) { return g_talk && g_talk->IsTalking(a_npc); }

    void EndTalk(RE::Actor* a_npc)
    {
        if (g_talk) {
            g_talk->EndTalk(a_npc);
        }
    }

    bool HasDialogueMenu() { return g_talk && g_talk->HasDialogueMenu(); }

    bool AskPlayer(RE::Actor* a_npc, const std::string& a_situation, const std::vector<const char*>& a_answers, bool a_npcFirst,
                   std::function<void(int)> a_done)
    {
        if (!g_talk || !g_talk->CanAskPlayer(a_npc)) {
            return false;
        }
        g_choice = std::move(a_done);
        return g_talk->AskPlayer(
            a_npc, a_situation.c_str(), a_answers.data(), static_cast<std::uint32_t>(a_answers.size()), a_npcFirst, true,
            [](RE::Actor*, std::int32_t a_answer, void*) {
                if (auto done = std::exchange(g_choice, nullptr)) {
                    done(a_answer);
                }
            },
            nullptr);
    }

    bool CanAskYesNo() { return g_talk && g_talk->CanAskYesNo(); }

    bool AskYesNo(const std::string& a_text, const std::string& a_yes, const std::string& a_no, std::function<void(int)> a_done)
    {
        if (!CanAskYesNo()) {
            return false;
        }
        g_answer = std::move(a_done);
        return g_talk->AskYesNo(
            a_text.c_str(), a_yes.c_str(), a_no.c_str(),
            [](RE::Actor*, std::int32_t a_answer, void*) {
                if (auto done = std::exchange(g_answer, nullptr)) {
                    done(a_answer);
                }
            },
            nullptr);
    }
}
