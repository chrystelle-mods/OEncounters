#include "ModEvents.h"

#include "DrunkApproach.h"

namespace
{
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
}
