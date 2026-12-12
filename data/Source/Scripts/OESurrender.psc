Scriptname OESurrender Hidden
{The surrender scene, started by OEncounters.dll. Always where the player stands, without furniture.}

Function Run(Actor akAggressor) global
	Actor player = Game.GetPlayer()
	player.RestoreActorValue("health", 50)
	Game.ForceThirdPerson()
	Game.DisablePlayerControls(true, true, false, false, true, true, true, true)
	Debug.SendAnimationEvent(player, "bleedoutStart")
	Utility.Wait(2.0)
	Actor[] enemies = OEncounters.RemoveActor(OEncounters.SurrenderEnemies(), akAggressor)
	bool started = false
	if akAggressor.HasKeywordString("ActorTypeNPC")
		started = StartPeople(akAggressor, enemies, player)
	else
		started = StartCreatures(akAggressor, enemies, player)
	endIf
	if !started
		Release()
		OEncounters.SurrenderFailed()
		Debug.Notification("No animations found for OStim scene")
	endIf
EndFunction

Function EnableControls() global
	Game.EnablePlayerControls()
EndFunction

Function Release() global
	Debug.SendAnimationEvent(Game.GetPlayer(), "bleedoutStop")
	Game.EnablePlayerControls()
EndFunction

bool Function Launch(Actor[] akSorted, String asAnim) global
	if asAnim == ""
		return false
	endIf
	OEncounters.SurrenderCalm(akSorted)
	return OEScene.Launch(akSorted, asAnim, None, "OEncountersSurrender") >= 0
EndFunction

bool Function StartPeople(Actor akAggressor, Actor[] akEnemies, Actor akPlayer) global
	Int aggressorSex = akAggressor.GetLeveledActorBase().GetSex()
	Actor[] aggressors = OActorUtil.ToArray(akAggressor)
	Actor[] sorted = OActorUtil.Sort(OEncounters.AddActor(aggressors, akPlayer), aggressors)
	if OLibrary.GetRandomScene(sorted) == ""
		return false
	endIf
	; add other enemies of the same sex, then drop them again until a scene fits
	Int j = 0
	while j < akEnemies.Length && aggressors.Length < 5
		if akEnemies[j].HasKeywordString("ActorTypeNPC") && !akEnemies[j].HasKeywordString("ActorTypeCreature") && akEnemies[j].GetLeveledActorBase().GetSex() == aggressorSex
			aggressors = OEncounters.AddActor(aggressors, akEnemies[j])
		endIf
		j += 1
	endWhile
	sorted = OActorUtil.Sort(OEncounters.AddActor(aggressors, akPlayer), aggressors)
	while aggressors.Length > 1 && OLibrary.GetRandomScene(sorted) == ""
		aggressors = OEncounters.RemoveActor(aggressors, aggressors[aggressors.Length - 1])
		sorted = OActorUtil.Sort(OEncounters.AddActor(aggressors, akPlayer), aggressors)
	endWhile
	bool playerFirst = sorted.Find(akPlayer) == 0
	String anim = ""
	if !playerFirst
		anim = OLibrary.GetRandomSceneWithAnySceneTagCSV(sorted, "rape,forced")
	endIf
	if anim == ""
		String sceneTag = ""
		String actionType = ""
		if playerFirst
			sceneTag = "cowgirl"
		elseIf aggressorSex == 1
			actionType = "lickingvagina,cunnilingus"
		else
			sceneTag = "missionary,prone,doggy"
		endIf
		anim = OLibrary.GetRandomSceneSuperloadCSV(sorted, AnySceneTag = sceneTag, SceneTagBlacklist = "idle,rape,forced", AnyActionType = actionType)
	endIf
	if anim == ""
		anim = OLibrary.GetRandomSceneSuperloadCSV(sorted, SceneTagBlacklist = "idle")
	endIf
	return Launch(sorted, anim)
EndFunction

bool Function StartCreatures(Actor akAggressor, Actor[] akEnemies, Actor akPlayer) global
	Actor[] aggressors = OActorUtil.ToArray(akAggressor)
	Actor[] sorted = OActorUtil.Sort(OEncounters.AddActor(aggressors, akPlayer), aggressors)
	if OLibrary.GetRandomScene(sorted) == ""
		return false
	endIf
	; add other creatures of the same race, then drop them again until a scene fits
	Race kind = akAggressor.GetRace()
	Int j = 0
	while kind && j < akEnemies.Length && aggressors.Length < 5
		if akEnemies[j].GetLeveledActorBase().GetRace() == kind
			aggressors = OEncounters.AddActor(aggressors, akEnemies[j])
		endIf
		j += 1
	endWhile
	sorted = OActorUtil.Sort(OEncounters.AddActor(aggressors, akPlayer), aggressors)
	while aggressors.Length > 1 && OEScene.FindAny(sorted) == ""
		aggressors = OEncounters.RemoveActor(aggressors, aggressors[aggressors.Length - 1])
		sorted = OActorUtil.Sort(OEncounters.AddActor(aggressors, akPlayer), aggressors)
	endWhile
	return Launch(sorted, OEScene.FindAny(sorted))
EndFunction
