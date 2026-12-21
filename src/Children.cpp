#include "Children.h"

#include "SkyrimNetLink.h"
#include "Strings.h"

namespace
{
    constexpr float kEarshot = 1600.0f;

    bool Any(RE::TESObjectREFR* a_center, float a_radius, bool a_awakeOnly)
    {
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!OE::SkyrimNet::Connected() || !a_center || !lists) {
            return false;
        }
        for (auto& handle : lists->highActorHandles) {
            auto  ptr   = handle.get();
            auto* actor = ptr.get();
            if (!actor || actor->IsPlayerRef() || actor->IsDead() || !actor->Is3DLoaded()) {
                continue;
            }
            const auto* race = actor->GetRace();
            if (!actor->IsChild() && !(race && race->IsChildRace())) {
                continue;
            }
            const auto* state = actor->AsActorState();
            if (a_awakeOnly && state && state->GetSitSleepState() == RE::SIT_SLEEP_STATE::kIsSleeping) {
                continue;
            }
            if (actor->GetPosition().GetDistance(a_center->GetPosition()) <= a_radius) {
                return true;
            }
        }
        return false;
    }
}

namespace OE::Children
{
    bool AwakeNear(RE::TESObjectREFR* a_center) { return Any(a_center, kEarshot, true); }
    bool Beside(RE::TESObjectREFR* a_place, float a_radius) { return Any(a_place, a_radius, false); }
    void Notice() { RE::SendHUDMessage::ShowHUDMessage(Strings::Get("$OEncounters_ChildNear").c_str()); }
}
