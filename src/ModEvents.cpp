#include "ModEvents.h"

#include "DrunkApproach.h"
#include "SkyrimNetLink.h"

#include <atomic>

namespace
{
    std::atomic_bool g_swap{ false };

    class Sink : public RE::BSTEventSink<SKSE::ModCallbackEvent>
    {
    public:
        static Sink* GetSingleton()
        {
            static Sink singleton;
            return &singleton;
        }
        RE::BSEventNotifyControl ProcessEvent(const SKSE::ModCallbackEvent* a_event,
                                              RE::BSTEventSource<SKSE::ModCallbackEvent>*) override
        {
            if (a_event && a_event->eventName == "Animus_OnBlackout") {
                OE::DrunkApproach::OnBlackout();
            } else if (a_event && a_event->eventName == "ostim_thread_end" && a_event->numArg == 0.0f) {
                const std::string_view payload{ a_event->strArg.c_str() };
                g_swap = payload.contains(R"("originator":"add")") || payload.contains(R"("originator":"remove")") ||
                         payload.contains(R"("originator":"swap")");
            } else if (a_event && a_event->sender) {
                const bool started = a_event->eventName == "SkyrimNet_AudioStarted";
                if (started || a_event->eventName == "SkyrimNet_AudioEnded") {
                    OE::SkyrimNet::OnSpeech(a_event->sender->GetFormID(), started);
                }
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };
}

namespace OE::ModEvents
{
    void Install()
    {
        if (auto* src = SKSE::GetModCallbackEventSource()) {
            src->AddEventSink(Sink::GetSingleton());
        }
    }

    bool TakeSceneSwap() { return g_swap.exchange(false); }
}
