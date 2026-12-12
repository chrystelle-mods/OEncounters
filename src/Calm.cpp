#include "Calm.h"

#include <unordered_set>

namespace
{
    constexpr float kCalmRadius   = 10240.0f;  // outdoors; indoors the whole cell is calmed
    constexpr float kJoinRadius   = 4096.0f;   // enemies who may join the scene
    constexpr float kReleaseDelay = 5.0f;

    std::unordered_set<RE::FormID> g_calmed;
    float                          g_release = 0.0f;  // seconds left, 0 = not counting down

    bool IsCalmed(const RE::Actor* a_actor) { return a_actor && g_calmed.contains(a_actor->GetFormID()); }

    struct DetectHook
    {
        static std::uint8_t* thunk(RE::Actor* a_viewer, RE::Actor* a_target, std::int32_t& a_detectval,
                                   std::uint8_t& a_unk04, std::uint8_t& a_unk05, std::uint32_t& a_unk06,
                                   RE::NiPoint3& a_pos, float& a_unk08, float& a_unk09, float& a_unk10)
        {
            if (IsCalmed(a_viewer) || IsCalmed(a_target)) {
                a_detectval = -1000;
                return nullptr;
            }
            return func(a_viewer, a_target, a_detectval, a_unk04, a_unk05, a_unk06, a_pos, a_unk08, a_unk09, a_unk10);
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };

    struct CombatHook
    {
        static void thunk(RE::Character* a_this)
        {
            if (IsCalmed(a_this)) {
                if (a_this->IsInCombat()) {
                    a_this->StopCombat();
                }
                return;
            }
            func(a_this);
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };

    // No single signal is enough: bandits have a neutral faction reaction, and undetected predators only show up by
    // faction. Calming a neutral by mistake does nothing.
    bool MayAttack(RE::Actor* a_actor, RE::PlayerCharacter* a_player)
    {
        if (a_actor->IsPlayerTeammate()) {
            return false;
        }
        const auto  reaction = a_actor->GetFactionReaction(a_player);
        const auto* base     = a_actor->GetActorBase();
        const bool  fierce   = base && base->GetAggressionLevel() >= RE::ACTOR_AGGRESSION::kVeryAggressive;
        return a_actor->IsHostileToActor(a_player) || reaction == RE::FIGHT_REACTION::kEnemy ||
               (fierce && reaction != RE::FIGHT_REACTION::kAlly && reaction != RE::FIGHT_REACTION::kFriend);
    }

    std::vector<RE::Actor*> Hostiles(float a_radius, bool a_wholeInterior)
    {
        std::vector<RE::Actor*> result;
        auto*                   lists  = RE::ProcessLists::GetSingleton();
        auto*                   player = RE::PlayerCharacter::GetSingleton();
        if (!lists || !player) {
            return result;
        }
        const auto  origin  = player->GetPosition();
        const auto* cell    = player->GetParentCell();
        const bool  whole   = a_wholeInterior && cell && cell->IsInteriorCell();
        const auto  inRange = [&](RE::Actor* a_actor) {
            return whole ? a_actor->GetParentCell() == cell :
                           a_actor->Is3DLoaded() &&
                               a_actor->GetPosition().GetSquaredDistance(origin) <= a_radius * a_radius;
        };
        for (auto* handles : { &lists->highActorHandles, &lists->middleHighActorHandles,
                               &lists->middleLowActorHandles, &lists->lowActorHandles }) {
            for (auto& handle : *handles) {
                auto  ptr   = handle.get();
                auto* actor = ptr.get();
                if (actor && !actor->IsPlayerRef() && !actor->IsDisabled() && !actor->IsDead() &&
                    inRange(actor) && MayAttack(actor, player)) {
                    result.push_back(actor);
                }
            }
        }
        return result;
    }
}

namespace OE::Calm
{
    void InstallHooks()
    {
        REL::Relocation<std::uintptr_t> detect{ REL::RelocationID(41659, 42742),
                                                REL::VariantOffset(0x526, 0x67B, 0x526) };
        DetectHook::func = SKSE::GetTrampoline().write_call<5>(detect.address(), DetectHook::thunk);

        REL::Relocation<std::uintptr_t> vtbl{ RE::Character::VTABLE[0] };
        CombatHook::func = vtbl.write_vfunc(REL::Module::IsVR() ? 0x0E6 : 0x0E4, CombatHook::thunk);
    }

    std::vector<RE::Actor*> NearbyEnemies()
    {
        auto enemies = Hostiles(kJoinRadius, false);
        std::erase_if(enemies, [](RE::Actor* a_actor) { return !a_actor->IsInCombat(); });
        return enemies;
    }

    void Begin(const std::vector<RE::Actor*>& a_sceneActors)
    {
        g_release = 0.0f;
        for (auto* actor : a_sceneActors) {
            if (actor) {
                g_calmed.insert(actor->GetFormID());
            }
        }
        for (auto* actor : Hostiles(kCalmRadius, true)) {
            g_calmed.insert(actor->GetFormID());
        }
        logger::info("Calmed {} actor(s) for the scene.", g_calmed.size());
    }

    void EndSoon()
    {
        if (!g_calmed.empty()) {
            g_release = kReleaseDelay;
        }
    }

    void Clear()
    {
        g_release = 0.0f;
        g_calmed.clear();
    }

    void Tick(float a_delta)
    {
        if (g_release > 0.0f && (g_release -= a_delta) <= 0.0f) {
            Clear();
        }
    }
}
