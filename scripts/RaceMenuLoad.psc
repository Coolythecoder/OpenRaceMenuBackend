Scriptname RaceMenuLoad Extends ReferenceAlias Hidden

Event OnPlayerLoadGame()
    RaceMenuBase addon = GetOwningQuest() As RaceMenuBase
    If addon
        addon.OnGameReload()
    EndIf
EndEvent

Event OnLoad()
    RaceMenuBase addon = GetOwningQuest() As RaceMenuBase
    If addon
        addon.On3DLoaded(GetReference())
    EndIf
EndEvent

Event OnCellLoad()
    RaceMenuBase addon = GetOwningQuest() As RaceMenuBase
    If addon
        addon.OnCellLoaded(GetReference())
    EndIf
EndEvent

Event OnRaceSwitchComplete()
    RaceMenuBase addon = GetOwningQuest() As RaceMenuBase
    If addon
        addon.OnChangeRace(GetReference() As Actor)
    EndIf
EndEvent
