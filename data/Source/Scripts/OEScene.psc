Scriptname OEScene Hidden
{Picks and starts the OStim scenes. OStim asks the player about furniture, beds, extra actors and roles only
when something is left undecided, so every scene goes through Launch, which always decides all of it.}

; akFurniture None = explicitly no furniture. Returns the thread id, -1 if it did not start.
int Function Launch(Actor[] akSorted, String asAnim, ObjectReference akFurniture, String asMetadata) global
	if asAnim == ""
		return -1
	endIf
	return OThreadBuilder.Start(Build(akSorted, asAnim, akFurniture, asMetadata))
EndFunction

int Function Build(Actor[] akSorted, String asAnim, ObjectReference akFurniture, String asMetadata) global
	Int builder = OThreadBuilder.Create(akSorted)
	OThreadBuilder.SetStartingAnimation(builder, asAnim)
	if akFurniture
		OThreadBuilder.SetFurniture(builder, akFurniture)
	else
		OThreadBuilder.NoFurniture(builder)
	endIf
	OThreadBuilder.SetMetadataCSV(builder, asMetadata)
	return builder
EndFunction

; asFurniture "" = a scene without furniture
String Function Find(Actor[] akSorted, bool abAggressive, String asFurniture) global
	if abAggressive
		return OLibrary.GetRandomSceneSuperloadCSV(akSorted, FurnitureType = asFurniture, AnySceneTag = "rape,forced")
	endIf
	return OLibrary.GetRandomSceneSuperloadCSV(akSorted, FurnitureType = asFurniture, SceneTagBlacklist = "idle,intro,rape,forced,aggressive")
EndFunction

String Function FindAny(Actor[] akSorted) global
	return OLibrary.GetRandomSceneSuperloadCSV(akSorted, SceneTagBlacklist = "idle,intro")
EndFunction

; ---- drunk approaches: the closest free furniture within about 5 m that has a fitting scene, else standing ----

; aiMode = 0 consensual / 1 NPC aggressor / 2 player aggressor
Function StartDrunk(Actor akNpc, Int aiMode) global
	Actor player = Game.GetPlayer()
	if !akNpc || akNpc.IsDead()
		OEncounters.DrunkSceneFailed()
		return
	endIf
	Actor[] all = OActorUtil.ToArray(akNpc, player)
	Actor[] dominant = OActorUtil.EmptyArray()
	if aiMode == 1
		dominant = OActorUtil.ToArray(akNpc)
	elseIf aiMode == 2
		dominant = OActorUtil.ToArray(player)
	endIf
	Actor[] sorted = OActorUtil.Sort(all, dominant)
	bool aggressive = aiMode != 0

	ObjectReference furn = None
	String anim = ""
	ObjectReference[] near = OFurniture.FindFurniture(2, player, 350.0, 96.0)
	Int i = 0
	while i < near.Length && anim == ""
		if near[i]
			anim = Find(sorted, aggressive, OFurniture.GetFurnitureType(near[i]))
			if anim != ""
				furn = near[i]
			endIf
		endIf
		i += 1
	endWhile
	if anim == ""
		anim = Find(sorted, aggressive, "")
	endIf
	if anim == ""
		anim = FindAny(sorted)
	endIf
	if Launch(sorted, anim, furn, "OEncountersDrunk") < 0
		OEncounters.DrunkSceneFailed()
	endIf
EndFunction

; ---- jail and tavern ----

; The partners are already placed and the screen is held black. akBed = the rented bed (tavern).
Function RunEncounter(Actor a1, Actor a2, Actor a3, Actor a4, bool abAggressive, bool abAnimate, ObjectReference akBed, bool abJail) global
	Actor player = Game.GetPlayer()
	Actor[] partners = OActorUtil.EmptyArray()
	if a1
		partners = OEncounters.AddActor(partners, a1)
	endIf
	if a2
		partners = OEncounters.AddActor(partners, a2)
	endIf
	if a3
		partners = OEncounters.AddActor(partners, a3)
	endIf
	if a4
		partners = OEncounters.AddActor(partners, a4)
	endIf
	if partners.Length == 0
		OEncounters.EncounterResolve(true)
		return
	endIf

	if abAnimate
		ObjectReference bed = akBed
		if abJail
			bed = CellBed(player)
		endIf
		if StartGroup(partners, player, abAggressive, bed)
			Utility.Wait(1.5) ; let the scene settle before the screen fades back
			OEncounters.EncounterResolve(true)
			return
		endIf
	endIf

	OEncounters.EncounterResolve(false)
	Int i = 0
	while i < partners.Length
		partners[i].EvaluatePackage()
		i += 1
	endWhile
EndFunction

; The bed in the player's own cell: close, on the same floor and in sight.
ObjectReference Function CellBed(Actor akPlayer) global
	ObjectReference bed = OFurniture.FindFurnitureOfType("bed", akPlayer, 300.0, 96.0)
	if bed && akPlayer.HasLOS(bed)
		return bed
	endIf
	return None
EndFunction

; Drop partners from the end until an installed scene fits the group: on the bed, then without furniture. First
; with the event type's tags, then with any scene.
bool Function StartGroup(Actor[] akPartners, Actor akPlayer, bool abAggressive, ObjectReference akBed) global
	String bedType = ""
	if akBed
		bedType = OFurniture.GetFurnitureType(akBed)
	endIf
	bool strict = true
	while true
		Actor[] group = akPartners
		while group.Length > 0
			Actor[] dominant = OActorUtil.EmptyArray()
			if abAggressive
				dominant = group
			endIf
			Actor[] sorted = OActorUtil.Sort(OEncounters.AddActor(group, akPlayer), dominant)
			String anim = ""
			if strict
				if bedType != ""
					anim = Find(sorted, abAggressive, bedType)
					if anim != ""
						return Launch(sorted, anim, akBed, "OEncountersCustody") >= 0
					endIf
				endIf
				anim = Find(sorted, abAggressive, "")
			else
				anim = FindAny(sorted)
			endIf
			if anim != ""
				return Launch(sorted, anim, None, "OEncountersCustody") >= 0
			endIf
			group = OEncounters.RemoveActor(group, group[group.Length - 1])
		endWhile
		if !strict
			return false
		endIf
		strict = false
	endWhile
	return false
EndFunction
