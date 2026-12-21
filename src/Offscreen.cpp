#include "Offscreen.h"

#include "AnimusLink.h"
#include "Config.h"
#include "PregnancyMods.h"
#include "SkyrimNetLink.h"

#include <algorithm>
#include <random>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

namespace OE::Offscreen
{
    namespace
    {
        constexpr RE::FormID kSpouse          = 0x0142CA;  // Skyrim.esm association types
        constexpr RE::FormID kCourting        = 0x01EE23;
        constexpr RE::FormID kPlayerMarried   = 0x0C6472;  // PlayerMarriedFaction
        constexpr RE::FormID kPlayerCourting  = 0x07431A;  // MarriageCourtingFaction
        constexpr float      kBaseChance      = 50.0f;
        constexpr float      kMinChance       = 5.0f;
        constexpr float      kMaxChance       = 90.0f;

        float g_nextPoll = -1.0f;  // game day of the next poll; negative until scheduled

        float Now()
        {
            const auto* cal = RE::Calendar::GetSingleton();
            return cal ? cal->GetCurrentGameTime() : 0.0f;
        }

        float Roll()
        {
            static std::mt19937 rng{ std::random_device{}() };
            return std::uniform_real_distribution<float>(0.0f, 100.0f)(rng);
        }

        struct Couple
        {
            RE::TESNPC* first;
            RE::TESNPC* second;
            bool        married;
        };

        std::vector<Couple> Couples()
        {
            std::vector<Couple>                              out;
            std::set<std::pair<RE::TESNPC*, RE::TESNPC*>> seen;
            auto* dh = RE::TESDataHandler::GetSingleton();
            if (!dh) {
                return out;
            }
            for (auto* rel : dh->GetFormArray<RE::BGSRelationship>()) {
                const auto type = rel && rel->assocType ? rel->assocType->GetFormID() : 0;
                if ((type == kSpouse || type == kCourting) && rel->npc1 && rel->npc2 && rel->npc1 != rel->npc2 &&
                    seen.insert(std::minmax(rel->npc1, rel->npc2)).second) {
                    out.push_back({ rel->npc1, rel->npc2, type == kSpouse });
                }
            }
            return out;
        }

        // The placed actor for each couple member's base.
        std::unordered_map<RE::TESNPC*, RE::Actor*> ActorsFor(const std::vector<Couple>& a_couples)
        {
            std::unordered_map<RE::TESNPC*, RE::Actor*> out;
            for (const auto& c : a_couples) {
                out.emplace(c.first, nullptr);
                out.emplace(c.second, nullptr);
            }
            const auto& [map, lock] = RE::TESForm::GetAllForms();
            const RE::BSReadLockGuard guard{ lock };
            if (!map) {
                return out;
            }
            for (auto& [id, form] : *map) {
                auto* actor = form ? form->As<RE::Actor>() : nullptr;
                auto* base  = actor ? actor->GetActorBase() : nullptr;
                if (const auto it = base ? out.find(base) : out.end(); it != out.end() && !it->second) {
                    it->second = actor;
                }
            }
            return out;
        }

        bool Available(RE::Actor* a_actor)
        {
            static auto* married  = RE::TESForm::LookupByID<RE::TESFaction>(kPlayerMarried);
            static auto* courting = RE::TESForm::LookupByID<RE::TESFaction>(kPlayerCourting);
            if (!a_actor || a_actor->IsPlayerRef() || a_actor->IsDead() || a_actor->IsDisabled() || a_actor->IsDeleted() ||
                a_actor->Is3DLoaded() || a_actor->IsChild()) {
                return false;
            }
            auto* race = a_actor->GetRace();
            if (race && race->IsChildRace()) {
                return false;
            }
            return !(married && a_actor->IsInFaction(married)) && !(courting && a_actor->IsInFaction(courting));
        }

        // 50%, up with a happy, aroused couple and down with stress; 5-90%.
        float Chance(RE::Actor* a_first, RE::Actor* a_second)
        {
            const float pleasure = (AnimusLink::Pleasure(a_first) + AnimusLink::Pleasure(a_second)) * 0.5f;
            const float arousal  = (AnimusLink::Arousal(a_first) + AnimusLink::Arousal(a_second)) * 0.5f;
            const float stress   = (AnimusLink::Stress(a_first) + AnimusLink::Stress(a_second)) * 0.5f;
            const float chance   = kBaseChance * (pleasure / 50.0f) * (0.5f + arousal / 100.0f) * (1.0f - stress / 200.0f);
            return std::clamp(chance, kMinChance, kMaxChance);
        }

        void Poll()
        {
            const auto couples = Couples();
            const auto actors  = ActorsFor(couples);
            int        checked = 0;
            int        happened = 0;
            for (const auto& c : couples) {
                auto* first  = actors.at(c.first);
                auto* second = actors.at(c.second);
                if (!Available(first) || !Available(second)) {
                    continue;
                }
                ++checked;
                if (Roll() >= Chance(first, second)) {
                    continue;
                }
                ++happened;
                AnimusLink::NotifyOffscreenSex({ first, second }, nullptr);
                PregnancyMods::Report(first, second);
                SkyrimNet::OffscreenCouple(first, second, c.married);
                logger::info("Offscreen: {} and {}.", first->GetDisplayFullName(), second->GetDisplayFullName());
            }
            logger::info("Offscreen: {} couples off screen, {} together.", checked, happened);
        }
    }

    void Tick()
    {
        const auto* cfg = Config::GetSingleton();
        if (!cfg->OffscreenActive()) {
            return;
        }
        const float now  = Now();
        const float days = static_cast<float>(std::clamp(cfg->offscreenDays, 1, 5));
        if (g_nextPoll < 0.0f || g_nextPoll > now + days) {
            g_nextPoll = now + days;
            return;
        }
        if (now < g_nextPoll) {
            return;
        }
        g_nextPoll = now + days;
        Poll();
    }

    void Save(SKSE::SerializationInterface* a_intfc)
    {
        if (a_intfc->OpenRecord(kRecord, kVersion)) {
            a_intfc->WriteRecordData(g_nextPoll);
        }
    }

    void Load(SKSE::SerializationInterface* a_intfc) { a_intfc->ReadRecordData(g_nextPoll); }

    void Revert() { g_nextPoll = -1.0f; }
}
