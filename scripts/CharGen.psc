Scriptname CharGen Hidden Native

; The face is always applied. Optional flags add node and equipment overrides
; (1), body morphs (2), node transforms (4) and skin overrides (8).
Int Function GetScriptVersion() Global
    Return 4
EndFunction

Function SaveCharacter(String characterName) Global Native
Bool Function LoadCharacterEx(Actor akDestination, Race akRace, String characterName, Int flags = 0) Global Native
Function DeleteCharacter(String characterName) Global Native
Int Function DeleteFaceGenData(ActorBase actorBase) Global Native
Bool Function ClearPreset(ActorBase npc) Global Native
Function ClearPresets() Global Native
Function SaveExternalCharacter(String characterName) Global Native
Bool Function LoadExternalCharacterEx(Actor akDestination, Race akRace, String characterName, Int flags = 0) Global Native
Bool Function IsExternalEnabled() Global Native
Function ExportHead(String fileName) Global Native
Function ExportSlot(String fileName) Global Native
Bool Function LoadCharacterPresetEx(Actor akDestination, String characterName, ColorForm hairColor, Int flags = -1) Global Native
Function SaveCharacterPreset(Actor akSource, String characterName) Global Native

; Ask registered add-on quests for their paint lists while the editor is closed.
; Replies are asynchronous. Check the revision for changes and read up to 64
; name;;texture rows per page. Extended rows keep their pipe-separated channels.
; Use 256..259 for body, hands, feet and face or 0..14 except 6 for tints (7 is warpaint).
Bool Function ORMRequestPaints() Global Native
Int Function ORMPaintRevision() Global Native
String[] Function ORMGetPaints(Int kind, Int offset = 0) Global Native

; Internal submission from RaceMenuBase. Zero identifies live editor batches.
Function ORMRecordPaints(Quest source, Int region, String[] rows, Int ticket) Global Native

; Preserve the full texture set while the browser previews its diffuse layer.
String[] Function ORMPaintRows(Int region, String[] rows) Global Native
String[] Function ORMMenuLabels(String[] rows, Bool categories) Global Native
Function ORMRecoverQuest(Bool customHair, Int color, Int[] tintTypes, Int[] tintColors, String[] tintTextures) Global Native
Function ORMMenuAction(String action, String text = "", Float value = 0.0) Global Native

Bool Function LoadCharacter(Actor akDestination, Race akRace, String characterName) Global
    Return LoadCharacterEx(akDestination, akRace, characterName)
EndFunction

Bool Function LoadExternalCharacter(Actor akDestination, Race akRace, String characterName) Global
    Return LoadExternalCharacterEx(akDestination, akRace, characterName)
EndFunction

Bool Function LoadCharacterPreset(Actor akDestination, String characterName, ColorForm hairColor) Global
    Return LoadCharacterPresetEx(akDestination, characterName, hairColor)
EndFunction

Bool Function LoadPreset(String characterName) Global
    Actor player = Game.GetPlayer()
    ColorForm hair
    Int index = Game.GetModByName("RaceMenu.esp")
    If index >= 0 && index < 255
        hair = Game.GetFormFromFile(0x801, "RaceMenu.esp") As ColorForm
    EndIf
    If player && LoadCharacterPresetEx(player, characterName, hair)
        player.SendModEvent("RSM_RequestTintSave")
        Return True
    EndIf
    Return False
EndFunction

Function SavePreset(String characterName) Global
    SaveCharacterPreset(Game.GetPlayer(), characterName)
EndFunction
