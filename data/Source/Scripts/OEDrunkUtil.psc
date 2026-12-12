Scriptname OEDrunkUtil Hidden
{Drunken Approaches helpers called natively: the approacher alias and NPC restraint have no native equivalent.}

ReferenceAlias Function ApproacherAlias() global
	Quest q = Game.GetFormFromFile(0x00000F18, "OEncounters.esp") as Quest
	if !q
		return none
	endIf
	if !q.IsRunning()
		q.Start()
	endIf
	return q.GetAlias(0) as ReferenceAlias
EndFunction

Function SetApproacher(Actor akActor, bool abOn) global
	ReferenceAlias approacher = ApproacherAlias()
	if !approacher
		return
	endIf
	if abOn && akActor
		approacher.ForceRefTo(akActor)
	else
		Actor previous = approacher.GetActorReference()
		approacher.Clear()
		if previous
			previous.EvaluatePackage()
		endIf
	endIf
	if akActor
		akActor.EvaluatePackage()
	endIf
EndFunction

Function Lock(Actor akActor, bool abOn) global
	if !akActor || akActor == Game.GetPlayer()
		return
	endIf
	akActor.SetRestrained(abOn)
	akActor.SetDontMove(abOn)
	if !abOn
		akActor.EvaluatePackage()
	endIf
EndFunction

; Pin both actors to one marker so Baka's paired lead-ins line up (SLHH's alignment).
Function Anchor(Actor akVictim, Actor akAggressor) global
	if !akVictim || !akAggressor
		return
	endIf
	Release(akVictim, akAggressor)
	ObjectReference marker = akVictim.PlaceAtMe(Game.GetFormFromFile(0x00000034, "Skyrim.esm"))
	if !marker
		return
	endIf
	marker.MoveTo(akVictim)
	akAggressor.MoveTo(akVictim)
	akVictim.SetVehicle(marker)
	akAggressor.SetVehicle(marker)
	OEncounters.SetAnchors(marker, none)
EndFunction

; Face-to-face pairs (the kiss): each actor on its own marker, the aggressor's turned to face the victim.
Function AnchorFacing(Actor akVictim, Actor akAggressor) global
	if !akVictim || !akAggressor
		return
	endIf
	Release(akVictim, akAggressor)
	Form xmarker = Game.GetFormFromFile(0x00000034, "Skyrim.esm")
	ObjectReference victimMarker = akVictim.PlaceAtMe(xmarker)
	ObjectReference aggressorMarker = akVictim.PlaceAtMe(xmarker)
	if !victimMarker || !aggressorMarker
		return
	endIf
	victimMarker.MoveTo(akVictim)
	aggressorMarker.MoveTo(akVictim)
	aggressorMarker.SetAngle(0.0, 0.0, akVictim.GetAngleZ() + 180.0)
	akAggressor.MoveTo(aggressorMarker)
	akVictim.SetVehicle(victimMarker)
	akAggressor.SetVehicle(aggressorMarker)
	OEncounters.SetAnchors(victimMarker, aggressorMarker)
EndFunction

Function Release(Actor akVictim, Actor akAggressor) global
	ObjectReference marker = OEncounters.GetAnchor(0)
	if !marker
		return
	endIf
	if akVictim
		akVictim.SetVehicle(none)
	endIf
	if akAggressor
		akAggressor.SetVehicle(none)
	endIf
	ObjectReference second = OEncounters.GetAnchor(1)
	OEncounters.SetAnchors(none, none)
	marker.Disable()
	marker.Delete()
	if second
		second.Disable()
		second.Delete()
	endIf
EndFunction
