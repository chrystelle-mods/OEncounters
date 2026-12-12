#include "OStimBridge.h"

#include "DrunkApproach.h"
#include "Script.h"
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
                });
            }
        }
    };

    StartListener g_start;
    StopListener  g_stop;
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
        logger::info("OStim thread interface found.");
    }

    bool IsPresent() { return g_threads != nullptr; }

    bool IsPlayerSceneRunning() { return g_threads && g_threads->getThread(0) != nullptr; }
}
