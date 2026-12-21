#include "OStimBridge.h"

#include "DrunkApproach.h"
#include "HubIdle.h"
#include "Script.h"
#include "SkyrimNetLink.h"
#include "Surrender.h"

#include "PluginInterface/InterfaceExchangeMessage.h"
#include "PluginInterface/Threading/ThreadInterface.h"

namespace
{
    OStim::ThreadInterface* g_threads = nullptr;

    class StartListener : public OStim::ThreadEventListener
    {
    public:
        void listen(OStim::Thread* a_thread) override
        {
            if (a_thread && a_thread->isPlayerThread()) {
                OE::Script::OnMain([] {
                    OE::SkyrimNet::OnPlayerSceneStart();
                    OE::Surrender::OnPlayerSceneStart();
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
                OE::Script::OnMain([] {
                    OE::Surrender::OnPlayerSceneEnd();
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
}
