#include "Papyrus.h"

#include "Calm.h"
#include "DrunkApproach.h"
#include "JailTavern.h"
#include "Script.h"
#include "Surrender.h"

namespace
{
    using Tag = RE::StaticFunctionTag;

    void DrunkShareDrink(Tag*, RE::Actor*, bool a_gifted) { OE::DrunkApproach::ShareDrink(a_gifted); }
    void DrunkDrugged(Tag*, RE::Actor*) { OE::DrunkApproach::Drugged(); }
    void DrunkSex(Tag*, RE::Actor* a_npc) { OE::DrunkApproach::ConsensualSex(a_npc); }
    void DrunkAssault(Tag*, RE::Actor* a_npc) { OE::DrunkApproach::Assault(a_npc); }
    void DrunkPlayerForce(Tag*, RE::Actor* a_npc) { OE::DrunkApproach::PlayerForce(a_npc); }
    void DrunkApproachEnd(Tag*, RE::Actor* a_npc) { OE::DrunkApproach::EndApproach(a_npc); }
    void DrunkSceneFailed(Tag*) { OE::DrunkApproach::SceneFailed(); }
    void EncounterResolve(Tag*, bool a_started)
    {
        OE::Script::OnMain([a_started] { OE::JailTavern::Resolve(a_started); });
    }
    std::vector<RE::Actor*> SurrenderEnemies(Tag*) { return OE::Calm::NearbyEnemies(); }
    void SurrenderCalm(Tag*, std::vector<RE::Actor*> a_actors) { OE::Calm::Begin(a_actors); }
    std::vector<RE::Actor*> AddActor(Tag*, std::vector<RE::Actor*> a_actors, RE::Actor* a_actor)
    {
        a_actors.push_back(a_actor);
        return a_actors;
    }
    std::vector<RE::Actor*> RemoveActor(Tag*, std::vector<RE::Actor*> a_actors, RE::Actor* a_actor)
    {
        std::erase(a_actors, a_actor);
        return a_actors;
    }
    void SetAnchors(Tag*, RE::TESObjectREFR* a_first, RE::TESObjectREFR* a_second) { OE::DrunkApproach::SetAnchors(a_first, a_second); }
    RE::TESObjectREFR* GetAnchor(Tag*, std::int32_t a_index) { return OE::DrunkApproach::GetAnchor(a_index); }
    void SurrenderFailed(Tag*)
    {
        OE::Script::OnMain([] { OE::Surrender::Failed(); });
    }
}

bool OE::Papyrus::Bind(RE::BSScript::IVirtualMachine* a_vm)
{
    constexpr auto kClass = "OEncounters";
    a_vm->RegisterFunction("DrunkShareDrink", kClass, DrunkShareDrink);
    a_vm->RegisterFunction("DrunkDrugged", kClass, DrunkDrugged);
    a_vm->RegisterFunction("DrunkSex", kClass, DrunkSex);
    a_vm->RegisterFunction("DrunkAssault", kClass, DrunkAssault);
    a_vm->RegisterFunction("DrunkPlayerForce", kClass, DrunkPlayerForce);
    a_vm->RegisterFunction("DrunkApproachEnd", kClass, DrunkApproachEnd);
    a_vm->RegisterFunction("DrunkSceneFailed", kClass, DrunkSceneFailed);
    a_vm->RegisterFunction("EncounterResolve", kClass, EncounterResolve);
    a_vm->RegisterFunction("SurrenderEnemies", kClass, SurrenderEnemies);
    a_vm->RegisterFunction("SurrenderCalm", kClass, SurrenderCalm);
    a_vm->RegisterFunction("AddActor", kClass, AddActor);
    a_vm->RegisterFunction("RemoveActor", kClass, RemoveActor);
    a_vm->RegisterFunction("SetAnchors", kClass, SetAnchors);
    a_vm->RegisterFunction("GetAnchor", kClass, GetAnchor);
    a_vm->RegisterFunction("SurrenderFailed", kClass, SurrenderFailed);
    return true;
}
