#pragma once

// Drunken approaches. While the player is drunk (Animus), nearby NPCs may walk up and force-greet them: share
// a drink, ask for sex, or (opt-in) assault. Dialogue and packages live in OEncounters.esp (OEDrunkQuest);
// the dialogue fragments call back here. An optional Baka Motion Data Pack lead-in plays before the scene,
// and an assault can be resisted with a visible d20 roll. Main thread only unless noted.
namespace OE::DrunkApproach
{
    // Who came over: a drunk approacher, an admirer or a spouse. The walk-up, the lead-in and the scene are shared.
    enum class Kind
    {
        kDrunk,
        kAdmirer,
        kSpouse,
        kSeduction
    };

    // What someone who came over is after.
    enum class Want
    {
        kNothing = -1,
        kDrink   = 0,
        kSex     = 1,
        kAssault = 2
    };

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

    // With SkyrimNet (main thread). OEncounters picks who comes over and what they want, Courtship runs the talk.
    int  Level();                                     // 0 sober, 1 drunk, 2 very drunk
    Want NextWant(RE::Actor* a_npc, bool a_afterDrink);  // the settings' chances, raised by how drunk the player is
    bool WontTakeNo(RE::Actor* a_npc);                // rolls: very drunk, assaults on, and they are capable of it
    void SNShareDrink(RE::Actor* a_npc);
    void LetBlackoutIn();                             // between two drinks the player may pass out
    bool KeepBlackoutOut();                           // false: they did
    void FollowUp(RE::FormID a_not);                  // someone else may step in shortly

    bool       SnapshotVisitor(RE::FormID a_npc, Kind a_kind);  // this admirer or spouse has arrived

    // Admirers and spouses (main thread). The visitor walks over and SkyrimNet writes the talk; a yes runs the same
    // lead-in and scene as a drunk approach.
    bool        CanStartVisit(bool a_inDialogue = false);  // nothing running, and the player can be approached; true: also mid-dialogue
    bool        EligibleVisitor(RE::Actor* a_npc);  // a nearby adult who is not hostile
    bool        SNVisit(RE::Actor* a_npc, Kind a_kind, Want a_want = Want::kSex);
    void        EndVisit(RE::Actor* a_npc, const char* a_why);  // the visitor who has arrived leaves
    void        SNTurnedDown(RE::Actor* a_npc, bool a_force);  // the visitor heard no: leave, or force
    bool        SNSeduced(RE::Actor* a_npc);  // the player accepted: the lead-in and the scene
    const char* SceneKind();                        // "drunk", "admirer", "spouse" or "seduction"
}
