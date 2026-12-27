#include "Papyrus.h"

#include "Children.h"
#include "DrunkApproach.h"
#include "ForcedScenes.h"
#include "HubIdle.h"
#include "JailTavern.h"
#include "Script.h"
#include "SkyrimNetLink.h"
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
    void SceneStarting(Tag*, RE::BSFixedString a_kind, RE::BSFixedString a_intent, std::vector<RE::Actor*> a_main,
                       std::vector<RE::Actor*> a_secondary)
    {
        OE::HubIdle::SceneStarting(a_kind.c_str(), a_intent.c_str(), a_main);
        OE::SkyrimNet::SceneStarting(a_kind.c_str(), a_intent.c_str(), a_main, a_secondary);
    }
    bool ChildBeside(Tag*, RE::TESObjectREFR* a_place, float a_radius) { return OE::Children::Beside(a_place, a_radius); }
    std::vector<std::string> ForcedSceneIDs(Tag*, std::vector<RE::Actor*> a_sorted, RE::BSFixedString a_furniture)
    {
        return OE::ForcedScenes::For(a_sorted, a_furniture.c_str());
    }
    RE::BSFixedString FirstStageOf(Tag*, RE::BSFixedString a_scene) { return OE::ForcedScenes::FirstStageOf(a_scene.c_str()); }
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
    a_vm->RegisterFunction("AddActor", kClass, AddActor);
    a_vm->RegisterFunction("RemoveActor", kClass, RemoveActor);
    a_vm->RegisterFunction("SetAnchors", kClass, SetAnchors);
    a_vm->RegisterFunction("GetAnchor", kClass, GetAnchor);
    a_vm->RegisterFunction("SurrenderFailed", kClass, SurrenderFailed);
    a_vm->RegisterFunction("SceneStarting", kClass, SceneStarting);
    a_vm->RegisterFunction("ChildBeside", kClass, ChildBeside);
    a_vm->RegisterFunction("ForcedScenes", kClass, ForcedSceneIDs);
    a_vm->RegisterFunction("FirstStageOf", kClass, FirstStageOf);
    return true;
}
