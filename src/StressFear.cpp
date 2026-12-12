#include "StressFear.h"

#include "Strings.h"

#include <algorithm>
#include <cmath>

namespace
{
    RE::TESGlobal* g_total   = nullptr;
    RE::TESGlobal* g_enabled = nullptr;
    bool           g_looked  = false;

    void Resolve()
    {
        if (g_looked) {
            return;
        }
        if (auto* dh = RE::TESDataHandler::GetSingleton()) {
            g_total   = dh->LookupForm<RE::TESGlobal>(0x801, "Stress and Fear.esp");
            g_enabled = dh->LookupForm<RE::TESGlobal>(0x8A5, "Stress and Fear.esp");
            g_looked  = true;
        }
    }

    bool Enabled()
    {
        Resolve();
        return g_total && !(g_enabled && g_enabled->value <= 0.0f);
    }
}

namespace OE::StressFear
{
    bool Available()
    {
        Resolve();
        return g_total != nullptr;
    }

    float Current()
    {
        return Enabled() ? g_total->value : -1.0f;
    }

    void Change(float a_delta)
    {
        if (a_delta == 0.0f || !Enabled()) {
            return;
        }
        const float oldValue = g_total->value;
        float       newValue = oldValue + a_delta;
        if (newValue < 0.0f || (a_delta < 0.0f && newValue < 1.0f)) {
            newValue = 0.0f;
        }
        newValue        = (std::min)(newValue, 100.0f);
        g_total->value  = newValue;
        const float applied = newValue - oldValue;
        const int   amount  = (std::max)(1, static_cast<int>(std::lround(std::fabs(applied))));

        std::string msg;
        if (applied < 0.0f) {
            msg = newValue <= 0.0f ? Strings::Get("$OEncounters_StressCleared")
                                   : Strings::Format("$OEncounters_StressReduced", amount);
        } else if (applied > 0.0f) {
            msg = Strings::Format("$OEncounters_StressIncreased", amount);
        }
        if (!msg.empty()) {
            RE::SendHUDMessage::ShowHUDMessage(msg.c_str());
        }
        logger::info("StressFear: stress {:.1f} -> {:.1f}.", oldValue, newValue);
    }
}
