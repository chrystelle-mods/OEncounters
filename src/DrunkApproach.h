#pragma once

// Drunken approaches. While the player is drunk (Animus), nearby NPCs may walk up and force-greet them: share
// a drink, ask for sex, or (opt-in) assault. Dialogue and packages live in OEncounters.esp (OEDrunkQuest);
// the dialogue fragments call back here. An optional Baka Motion Data Pack lead-in plays before the scene,
// and an assault can be resisted with a visible d20 roll. Main thread only unless noted.
namespace OE::DrunkApproach
{
    void Tick(float a_delta);
    void OnLoad();
    bool IsBusy();
    void OnBlackout();  // cancels whatever is in progress

    void Save(SKSE::SerializationInterface* a_intfc);
    void Load(SKSE::SerializationInterface* a_intfc);
    void Revert();

    // The markers a pair animation is pinned to, kept here so OEDrunkUtil can clean them up after a reload.
    void               SetAnchors(RE::TESObjectREFR* a_first, RE::TESObjectREFR* a_second);
    RE::TESObjectREFR* GetAnchor(std::int32_t a_index);

    void OnPlayerSceneStart();
    void OnPlayerSceneEnd();

    // Dialogue fragments and scripts (any thread).
    void ShareDrink(bool a_gifted);
    void Drugged();
    void ConsensualSex(RE::Actor* a_npc);
    void Assault(RE::Actor* a_npc);
    void PlayerForce(RE::Actor* a_npc);
    void EndApproach(RE::Actor* a_npc);
    void SceneFailed();
}
