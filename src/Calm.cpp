#include "Calm.h"

#include <atomic>
#include <mutex>
#include <shared_mutex>
#include <unordered_set>

namespace
{
    constexpr float kJoinRadius   = 4096.0f;   // allies who may join a surrender scene
    constexpr float kReleaseDelay = 1.0f;

    std::shared_mutex              g_lock;  // the hooks and Papyrus don't share one thread
    std::atomic_bool               g_any{ false };
    std::unordered_set<RE::FormID> g_calmed;
    float                          g_release = 0.0f;  // seconds left, 0 = not counting down

    bool IsCalmed(const RE::Actor* a_actor)
    {
        if (!a_actor || !g_any) {
            return false;
        }
        std::shared_lock guard{ g_lock };
        return g_calmed.contains(a_actor->GetFormID());
    }

    // Caller holds the lock.
    void ReleaseAll()
    {
        g_release = 0.0f;
        g_calmed.clear();
        g_any = false;
    }

    // Someone outside the calm hit a calmed NPC: let the NPCs go, so the fight starts and OStim ends the scene. The
    // player stays calmed; they can end the scene themselves.
    class HitSink : public RE::BSTEventSink<RE::TESHitEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent* a_event,
                                              RE::BSTEventSource<RE::TESHitEvent>*) override
        {
            if (!g_any || !a_event || !a_event->target || !a_event->cause) {
                return RE::BSEventNotifyControl::kContinue;
            }
            auto* target = a_event->target->As<RE::Actor>();
            auto* cause  = a_event->cause->As<RE::Actor>();
            if (target && cause && !target->IsPlayerRef() && IsCalmed(target) && !IsCalmed(cause)) {
                const auto targetID = target->GetFormID();
                const auto causeID  = cause->GetFormID();
                SKSE::GetTaskInterface()->AddTask([targetID, causeID] {
                    std::unique_lock guard{ g_lock };
                    const auto player = RE::PlayerCharacter::GetSingleton()->GetFormID();
                    if (!g_any || !g_calmed.contains(targetID)) {
                        return;
                    }
                    logger::info("{:08X} hit calmed {:08X}; releasing the calmed NPCs.", causeID, targetID);
                    std::erase_if(g_calmed, [player](RE::FormID a_id) { return a_id != player; });
                    g_any = !g_calmed.empty();
                });
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    HitSink g_hitSink;

    // UpdateCombat runs on job threads in parallel; StopCombat edits the shared combat group, so it runs on the
    // main thread.
    std::mutex                     g_stopLock;
    std::unordered_set<RE::FormID> g_stopPending;

    void QueueStopCombat(RE::Actor* a_actor)
    {
        const auto id = a_actor->GetFormID();
        {
            std::scoped_lock guard{ g_stopLock };
            if (!g_stopPending.insert(id).second) {
                return;
            }
        }
        SKSE::GetTaskInterface()->AddTask([id] {
            {
                std::scoped_lock guard{ g_stopLock };
                g_stopPending.erase(id);
            }
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (actor && actor->IsInCombat() && IsCalmed(actor)) {
                actor->StopCombat();
            }
        });
    }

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
                    QueueStopCombat(a_this);
                }
                return;
            }
            func(a_this);
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };

    // No single signal is enough: bandits have a neutral faction reaction, and undetected predators only show up by
    // faction.
    bool MayAttack(RE::Actor* a_actor, RE::Actor* a_target)
    {
        if (a_target->IsPlayerRef() && a_actor->IsPlayerTeammate()) {
            return false;
        }
        const auto  reaction = a_actor->GetFactionReaction(a_target);
        const auto* base     = a_actor->GetActorBase();
        const bool  fierce   = base && base->GetAggressionLevel() >= RE::ACTOR_AGGRESSION::kVeryAggressive;
        return a_actor->IsHostileToActor(a_target) || reaction == RE::FIGHT_REACTION::kEnemy ||
               (fierce && reaction != RE::FIGHT_REACTION::kAlly && reaction != RE::FIGHT_REACTION::kFriend);
    }

    bool Fighting(RE::Actor* a_actor, RE::Actor* a_target)
    {
        auto target = a_actor->GetActorRuntimeData().currentCombatTarget.get();
        return target.get() == a_target;
    }

    // An Ally or Friend reaction (faction members give each other one) and neither would attack the other.
    bool Allied(RE::Actor* a_actor, RE::Actor* a_target)
    {
        const auto reaction = a_actor->GetFactionReaction(a_target);
        return (reaction == RE::FIGHT_REACTION::kAlly || reaction == RE::FIGHT_REACTION::kFriend) &&
               !MayAttack(a_actor, a_target) && !MayAttack(a_target, a_actor);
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

        if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
            events->AddEventSink<RE::TESHitEvent>(&g_hitSink);
        }
    }

    std::vector<RE::Actor*> NearbyAllies(RE::Actor* a_target)
    {
        std::vector<RE::Actor*> result;
        auto*                   lists  = RE::ProcessLists::GetSingleton();
        auto*                   player = RE::PlayerCharacter::GetSingleton();
        if (!lists || !player || !a_target) {
            return result;
        }
        const auto origin = player->GetPosition();
        for (auto* handles : { &lists->highActorHandles, &lists->middleHighActorHandles,
                               &lists->middleLowActorHandles, &lists->lowActorHandles }) {
            for (auto& handle : *handles) {
                auto  ptr   = handle.get();
                auto* actor = ptr.get();
                if (!actor || actor == a_target || actor->IsPlayerRef() || actor->IsPlayerTeammate() ||
                    actor->IsDisabled() || actor->IsDead() || actor->IsChild() || !actor->Is3DLoaded() ||
                    actor->GetPosition().GetSquaredDistance(origin) > kJoinRadius * kJoinRadius) {
                    continue;
                }
                if (Allied(actor, a_target) && !Fighting(actor, a_target) && !Fighting(a_target, actor)) {
                    result.push_back(actor);
                }
            }
        }
        return result;
    }

    void Begin(const std::vector<RE::Actor*>& a_sceneActors)
    {
        {
            std::unique_lock guard{ g_lock };
            g_release = 0.0f;
            for (auto* actor : a_sceneActors) {
                if (actor) {
                    g_calmed.insert(actor->GetFormID());
                }
            }
            g_any = !g_calmed.empty();
        }

        // The engine's StopCombatAlarm: whoever is fighting a calmed actor stands down from them.
        auto* lists = RE::ProcessLists::GetSingleton();
        for (auto* actor : a_sceneActors) {
            if (!actor) {
                continue;
            }
            if (lists) {
                lists->StopCombatAndAlarmOnActor(actor, false);
            }
            if (actor->IsInCombat()) {
                actor->StopCombat();
            }
        }
        logger::info("Calmed {} actor(s).", g_calmed.size());
    }

    void EndSoon()
    {
        std::unique_lock guard{ g_lock };
        if (g_any) {
            g_release = kReleaseDelay;
            logger::info("Releasing {} calmed actor(s) in {:.0f} s.", g_calmed.size(), kReleaseDelay);
        }
    }

    void Clear()
    {
        std::unique_lock guard{ g_lock };
        ReleaseAll();
    }

    void Tick(float a_delta)
    {
        if (!g_any) {
            return;
        }
        std::unique_lock guard{ g_lock };
        if (g_release > 0.0f && (g_release -= a_delta) <= 0.0f) {
            ReleaseAll();
            logger::info("Calm released.");
        }
    }
}
