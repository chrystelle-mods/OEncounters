#include "OStimBridge.h"

#include "DrunkApproach.h"
#include "HubIdle.h"
#include "ModEvents.h"
#include "Script.h"
#include "SkyrimNetLink.h"
#include "Surrender.h"

#include "PluginInterface/InterfaceExchangeMessage.h"
#include "PluginInterface/Threading/ThreadInterface.h"

namespace
{
    OStim::ThreadInterface* g_threads = nullptr;

    // OStim can free an NPC while the scene's animation is still being applied, leaving it posed. After the player's
    // scene stops, check its NPCs and reset any still animation-driven and not in another scene.
    struct Freed
    {
        RE::ActorHandle actor;
        int             resets = 0;
    };
    constexpr float    kCleanupWindow   = 10.0f;
    constexpr float    kCleanupInterval = 0.5f;
    constexpr int      kCleanupResets   = 4;
    std::vector<Freed> g_freed;  // main thread only
    float              g_cleanupTime = 0.0f;
    float              g_cleanupNext = 0.0f;

    void ResetGraph(RE::Actor* a_actor)
    {
        if (a_actor->HasKeywordString("ActorTypeNPC")) {
            a_actor->NotifyAnimationGraph("IdleForceDefaultState");
        } else {
            for (const auto* event : { "Reset", "ReturnToDefault", "FNISDefault", "IdleReturnToDefault", "ForceFurnExit",
                                       "ReturnDefaultState" }) {
                a_actor->NotifyAnimationGraph(event);
            }
        }
        a_actor->EvaluatePackage();
    }

    std::vector<RE::ActorHandle> SceneNPCs(OStim::Thread* a_thread)
    {
        std::vector<RE::ActorHandle> handles;
        for (std::uint32_t i = 0; i < a_thread->getActorCount(); ++i) {
            auto* threadActor = a_thread->getActor(i);
            auto* actor       = threadActor ? static_cast<RE::Actor*>(threadActor->getGameActor()) : nullptr;
            if (actor && !actor->IsPlayerRef()) {
                handles.push_back(actor->GetHandle());
            }
        }
        return handles;
    }

    class StartListener : public OStim::ThreadEventListener
    {
    public:
        void listen(OStim::Thread* a_thread) override
        {
            if (a_thread && a_thread->isPlayerThread()) {
                std::vector<RE::ActorHandle> handles;
                for (std::uint32_t i = 0; i < a_thread->getActorCount(); ++i) {
                    auto* threadActor = a_thread->getActor(i);
                    if (auto* actor = threadActor ? static_cast<RE::Actor*>(threadActor->getGameActor()) : nullptr) {
                        handles.push_back(actor->GetHandle());
                    }
                }
                OE::Script::OnMain([handles] {
                    std::vector<RE::Actor*> actors;
                    for (const auto& handle : handles) {
                        if (const auto actor = handle.get()) {
                            actors.push_back(actor.get());
                        }
                    }
                    OE::SkyrimNet::OnPlayerSceneStart();
                    OE::Surrender::OnPlayerSceneStart(actors);
                    OE::DrunkApproach::OnPlayerSceneStart();
                });
            }
        }
    };

    class StopListener : public OStim::ThreadEventListener
    {
    public:
        void listen(OStim::Thread* a_thread) override
        {
            if (a_thread && a_thread->isPlayerThread()) {
                OE::Script::OnMain([npcs = SceneNPCs(a_thread)] {
                    g_freed.clear();
                    for (const auto& handle : npcs) {
                        g_freed.push_back({ handle });
                    }
                    g_cleanupTime = 0.0f;
                    g_cleanupNext = kCleanupInterval;
                    OE::Surrender::OnPlayerSceneEnd(OE::ModEvents::TakeSceneSwap());
                    OE::DrunkApproach::OnPlayerSceneEnd();
                    OE::SkyrimNet::OnPlayerSceneEnd();
                    OE::HubIdle::Clear();
                });
            }
        }
    };

    // What the player's thread is showing right now: sex or not, lying down or not.
    void ReportAnimation()
    {
        auto* thread = g_threads ? g_threads->getThread(0) : nullptr;
        auto* node   = thread ? thread->getCurrentNode() : nullptr;
        if (!node) {
            return;
        }
        bool sexual = false;
        for (std::uint32_t i = 0; i < node->getActionCount() && !sexual; ++i) {
            auto* action = node->getAction(i);
            auto* type   = action ? action->getType() : nullptr;
            sexual       = type && type->hasTag("sexual");
        }
        bool lying = false;
        for (std::uint32_t i = 0; i < node->getActorCount() && !lying; ++i) {
            auto* actor = node->getActor(i);
            lying = actor && (actor->hasTag("lyingback") || actor->hasTag("lyingfront") || actor->hasTag("lyingside") || actor->hasTag("lying"));
        }
        OE::SkyrimNet::OnSceneAnimation(sexual, lying);
    }

    // Fires after OStim has sent a scene's animation: on entering the scene and on every speed change.
    class SpeedListener : public OStim::ThreadEventListener
    {
    public:
        void listen(OStim::Thread* a_thread) override
        {
            if (a_thread && a_thread->isPlayerThread()) {
                OE::HubIdle::OnSceneAnimation();
                OE::Script::OnMain(ReportAnimation);
            }
        }
    };

    StartListener g_start;
    StopListener  g_stop;
    SpeedListener g_speed;

    // OStim's standing idle, or a pack hub posed on it. IDs are lowercase.
    bool IsStandingHub(OStim::Node* a_node)
    {
        const std::string_view id = a_node->getNodeID();
        const bool hub = id == "ostim2pstandingapartmf" ||
                         (!id.starts_with("ostim") && (id.contains("hub") || id.starts_with("ll")));
        if (!hub || a_node->getActorCount() != 2 || !a_node->hasTag("idle") || a_node->hasTag("creature")) {
            return false;
        }
        for (const auto word : { "wall", "table", "chair", "bench", "bed" }) {
            if (id.contains(word)) {
                return false;
            }
        }
        for (std::uint32_t i = 0; i < 2; ++i) {
            auto* actor = a_node->getActor(i);
            if (!actor || !actor->hasTag("standing") || actor->hasTag("facingaway")) {
                return false;
            }
        }
        return true;
    }
}

namespace OE::OStimBridge
{
    void Init()
    {
        OStim::InterfaceExchangeMessage msg;
        SKSE::GetMessagingInterface()->Dispatch(OStim::InterfaceExchangeMessage::MESSAGE_TYPE, &msg,
                                                sizeof(OStim::InterfaceExchangeMessage), "OStim");
        if (msg.interfaceMap) {
            g_threads = static_cast<OStim::ThreadInterface*>(
                msg.interfaceMap->queryInterface(OStim::ThreadInterface::NAME));
        }
        if (!g_threads) {
            logger::error("OStim thread interface not found; encounters that need a scene will not run.");
            return;
        }
        g_threads->registerThreadStartListener(&g_start);
        g_threads->registerThreadStopListener(&g_stop);
        g_threads->registerSpeedChangedListener(&g_speed);
        logger::info("OStim thread interface found.");
    }

    std::vector<RE::Actor*> StandingHubActors()
    {
        std::vector<RE::Actor*> out;
        auto* thread = g_threads ? g_threads->getThread(0) : nullptr;
        auto* node   = thread ? thread->getCurrentNode() : nullptr;
        if (!node || thread->getActorCount() != 2 || !IsStandingHub(node)) {
            return out;
        }
        for (std::uint32_t i = 0; i < 2; ++i) {
            auto* actor = thread->getActor(i);
            out.push_back(actor ? static_cast<RE::Actor*>(actor->getGameActor()) : nullptr);
        }
        return out;
    }

    bool IsPresent() { return g_threads != nullptr; }

    bool IsPlayerSceneRunning() { return g_threads && g_threads->getThread(0) != nullptr; }

    void Tick(float a_delta)
    {
        if (g_freed.empty()) {
            return;
        }
        if ((g_cleanupTime += a_delta) > kCleanupWindow) {
            g_freed.clear();
            return;
        }
        if ((g_cleanupNext -= a_delta) > 0.0f) {
            return;
        }
        g_cleanupNext = kCleanupInterval;
        std::erase_if(g_freed, [](Freed& a_freed) {
            auto  ptr   = a_freed.actor.get();
            auto* actor = ptr.get();
            bool  posed = false;
            if (!actor || actor->IsDead() || (g_threads && g_threads->getActor(actor)) ||
                !actor->GetGraphVariableBool("bAnimationDriven", posed) || !posed) {
                return true;
            }
            if (a_freed.resets >= kCleanupResets) {
                logger::warn("{:08X} is still posed after {} resets.", actor->GetFormID(), a_freed.resets);
                return true;
            }
            ++a_freed.resets;
            logger::info("{:08X} was left posed by its scene; resetting it.", actor->GetFormID());
            ResetGraph(actor);
            return false;
        });
    }

}
