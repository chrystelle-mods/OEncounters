Scriptname OEncounters Hidden
{Natives in OEncounters.dll, called by the encounter dialogue and scene scripts.}

; Drunk approaches
Function DrunkShareDrink(Actor akNpc, bool abGifted) global native
Function DrunkDrugged(Actor akNpc) global native
Function DrunkSex(Actor akNpc) global native
Function DrunkAssault(Actor akNpc) global native
Function DrunkPlayerForce(Actor akNpc) global native
Function DrunkApproachEnd(Actor akNpc) global native
Function DrunkSceneFailed() global native

; Jail and tavern: the scene started (true), or the fade outcome applies (false)
Function EncounterResolve(bool abSceneStarted) global native

; Surrender: no scene started; OEncounters stands the player up
Function SurrenderFailed() global native

; The scene about to start, for SkyrimNet: asKind is the scene metadata, asIntent lustful or aggressive, akMain who
; leads it. An empty asKind clears it (the scene did not start).
Function SceneStarting(String asKind, String asIntent, Actor[] akMain, Actor[] akSecondary) global native

; A child, awake or asleep, within afRadius of this spot: no scene goes there
bool Function ChildBeside(ObjectReference akPlace, float afRadius = 350.0) global native

; Scene IDs, for OEScene. ForcedScenes: shuffled first stages whose sexes fit, which OStim still has to confirm.
String[] Function ForcedScenes(Actor[] akSorted, String asFurniture) global native
String Function FirstStageOf(String asScene) global native

; Helpers
Actor[] Function AddActor(Actor[] akActors, Actor akActor) global native
Actor[] Function RemoveActor(Actor[] akActors, Actor akActor) global native
Function SetAnchors(ObjectReference akFirst, ObjectReference akSecond) global native
ObjectReference Function GetAnchor(Int aiIndex) global native
