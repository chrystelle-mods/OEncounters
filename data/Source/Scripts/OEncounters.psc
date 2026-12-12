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

; Surrender: enemies near the player that are fighting; keep the scene's actors and nearby hostiles out of combat
Actor[] Function SurrenderEnemies() global native
Function SurrenderCalm(Actor[] akSceneActors) global native
Function SurrenderFailed() global native

; Helpers
Actor[] Function AddActor(Actor[] akActors, Actor akActor) global native
Actor[] Function RemoveActor(Actor[] akActors, Actor akActor) global native
Function SetAnchors(ObjectReference akFirst, ObjectReference akSecond) global native
ObjectReference Function GetAnchor(Int aiIndex) global native
