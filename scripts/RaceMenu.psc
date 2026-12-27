Scriptname RaceMenu Extends RaceMenuBase Hidden

; Quest 0x800. The native menu sink owns incoming movie events. The public
; functions below also support callers holding a direct RaceMenu reference.
Int Property RACEMENUBASE_SCRIPT_VERSION = 7 AutoReadOnly
Int Property NIOVERRIDE_SCRIPT_VERSION = 6 AutoReadOnly
Int Property CHARGEN_SCRIPT_VERSION = 4 AutoReadOnly
Int Property SKEE_VERSION = 1 AutoReadOnly
Int Property SKSE_MAJOR_VERSION = 2 AutoReadOnly
Int Property SKSE_MINOR_VERSION = 0 AutoReadOnly
Int Property SKSE_BETA_VERSION = 7 AutoReadOnly
Int Property SKSE_RELEASE_VERSION = 56 AutoReadOnly
Int Property TINT_TYPE_HAIR = 128 AutoReadOnly
Int Property TINT_TYPE_BODYPAINT = 256 AutoReadOnly
Int Property TINT_TYPE_HANDPAINT = 257 AutoReadOnly
Int Property TINT_TYPE_FEETPAINT = 258 AutoReadOnly
Int Property TINT_TYPE_FACEPAINT = 259 AutoReadOnly
Int Property MAX_MORPHS = 19 AutoReadOnly
Int Property MAX_PRESETS = 4 AutoReadOnly
String Property DEFAULT_OVERLAY = "Actors\\Character\\Overlays\\Default.dds" AutoReadOnly

; Preserve the original quest's saved variable names and types. The
; backend checks these against the loaded player and co-save provider.
Int[] _tintTypes
Int[] _tintColors = None
String[] _tintTextures = None
Bool _customHair = False
Int _color = 0
Bool hasInitialized

Event OnGameReload()
    ; A saved quest may still own movie registrations from its old scripts.
    UnregisterForAllModEvents()
    If _customHair || _tintColors || _tintTextures
        CharGen.ORMRecoverQuest(_customHair, _color, _tintTypes, _tintColors, _tintTextures)
    EndIf
    Parent.OnGameReload()
EndEvent

Function RegisterEvents()
    Parent.RegisterEvents()
    RegisterForModEvent("RSM_ShadersInvalidated", "OnShadersInvalidated")
EndFunction

Event OnInitialized()
    hasInitialized = True
EndEvent

; The native menu sink enumerates available warpaints from playable races.
; These four defaults make clearing a region possible without an add-on.
Event OnBodyPaintRequest()
    AddBodyPaint("Default", DEFAULT_OVERLAY)
EndEvent

Event OnHandPaintRequest()
    AddHandPaint("Default", DEFAULT_OVERLAY)
EndEvent

Event OnFeetPaintRequest()
    AddFeetPaint("Default", DEFAULT_OVERLAY)
EndEvent

Event OnFacePaintRequest()
    AddFacePaint("Default", DEFAULT_OVERLAY)
EndEvent

Event OnStartup()
    Parent.OnStartup()
    If !hasInitialized
        OnInitialized()
    EndIf
EndEvent

Event OnMenuOpen(String menuName)
    If menuName == RACESEX_MENU
        _tintTypes = None
    EndIf
EndEvent

Event OnMenuClose(String menuName)
    If menuName == RACESEX_MENU
        _tintTypes = None
    EndIf
    Parent.OnMenuClose(menuName)
EndEvent

Event OnInitializeMenu(Actor target, ActorBase targetBase)
    UpdateRaces()
    LoadDefaults()
EndEvent

Event OnResetMenu(Actor target, ActorBase targetBase)
    LoadDefaults()
EndEvent

Function UpdateRaces()
    If !UI.IsMenuOpen(_targetMenu)
        Return
    EndIf
    Int n = Race.GetNumPlayableRaces()
    Int i = 0
    While i < n
        Race item = Race.GetNthPlayableRace(i)
        If item
            UI.InvokeForm(_targetMenu, _targetRoot + "RSM_ExtendRace", item)
        EndIf
        i += 1
    EndWhile
EndFunction

Function LoadDefaultTypes(Int[] loadedTypes)
    If !loadedTypes
        Return
    EndIf
    Int n = Game.GetNumTintMasks()
    Int i = 0
    While i < loadedTypes.Length && i < n
        loadedTypes[i] = Game.GetNthTintMaskType(i)
        i += 1
    EndWhile
    _tintTypes = loadedTypes
EndFunction

Function LoadDefaults()
    If !_tintTypes || _tintTypes.Length < Game.GetNumTintMasks()
        _tintTypes = New Int[128]
    EndIf
    LoadDefaultTypes(_tintTypes)
EndFunction

Function UpdateColors()
    UpdateTints()
    UpdateOverlays()
EndFunction

Function UpdateOverlay(Int tintType, String tintTemplate, Int tintCount, String tintEvent)
    If tintCount > 0 && tintType >= TINT_TYPE_BODYPAINT && tintType <= TINT_TYPE_FACEPAINT
        CharGen.ORMMenuAction("ORM_UpdateOverlays", tintEvent, tintType)
    EndIf
EndFunction

Event On3DLoaded(ObjectReference akRef)
    If akRef && akRef == _targetActor
        NiOverride.ApplyNodeOverrides(akRef)
    EndIf
EndEvent

Event OnNiNodeUpdate(ObjectReference akRef)
    If akRef && akRef == _targetActor && UI.IsMenuOpen(_targetMenu)
        UpdateColors()
    EndIf
EndEvent

Function SaveMorphs()
    CharGen.ORMMenuAction("ORM_SaveMorphs")
EndFunction

Function LoadMorphs()
    CharGen.ORMMenuAction("ORM_LoadMorphs")
EndFunction

Function SavePresets()
    CharGen.ORMMenuAction("ORM_SavePresets")
EndFunction

Function LoadPresets()
    CharGen.ORMMenuAction("ORM_LoadPresets")
EndFunction

Function SaveHair()
    CharGen.ORMMenuAction("ORM_SaveHair")
EndFunction

Function LoadHair()
    CharGen.ORMMenuAction("ORM_LoadHair")
EndFunction

Function SaveTints()
    CharGen.ORMMenuAction("RSM_RequestTintSave")
EndFunction

Function LoadTints()
    CharGen.ORMMenuAction("RSM_RequestTintLoad")
EndFunction

Function ClearTints()
    CharGen.ORMMenuAction("ORM_ClearTints")
EndFunction

Function UpdateTints()
    CharGen.ORMMenuAction("ORM_UpdateTints")
EndFunction

Function UpdateOverlays()
    CharGen.ORMMenuAction("ORM_UpdateOverlays")
EndFunction

Function InvalidateShaders()
    CharGen.ORMMenuAction("ORM_InvalidateShaders")
EndFunction

Event OnTintColorChange(String eventName, String strArg, Float numArg, Form formArg)
    CharGen.ORMMenuAction("RSM_TintColorChange", strArg, numArg)
EndEvent

Event OnTintTextureChange(String eventName, String strArg, Float numArg, Form formArg)
    CharGen.ORMMenuAction("RSM_TintTextureChange", strArg, numArg)
EndEvent

Event OnHairColorChange(String eventName, String strArg, Float numArg, Form formArg)
    CharGen.ORMMenuAction("RSM_HairColorChange", strArg, numArg)
EndEvent

Event OnOverlayColorChange(String eventName, String strArg, Float numArg, Form formArg)
    CharGen.ORMMenuAction("RSM_OverlayColorChange", strArg, numArg)
EndEvent

Event OnOverlayTextureChange(String eventName, String strArg, Float numArg, Form formArg)
    CharGen.ORMMenuAction("RSM_OverlayTextureChange", strArg, numArg)
EndEvent

Event OnOverlayGlowColorChange(String eventName, String strArg, Float numArg, Form formArg)
    CharGen.ORMMenuAction("RSM_OverlayGlowColorChange", strArg, numArg)
EndEvent

Event OnTintSave(String eventName, String strArg, Float numArg, Form formArg)
    CharGen.ORMMenuAction("RSM_RequestTintSave", strArg, numArg)
EndEvent

Event OnTintLoad(String eventName, String strArg, Float numArg, Form formArg)
    CharGen.ORMMenuAction("RSM_RequestTintLoad", strArg, numArg)
EndEvent

Event OnToggleLight(String eventName, String strArg, Float numArg, Form formArg)
    CharGen.ORMMenuAction("RSM_ToggleLight", strArg, numArg)
EndEvent

Event OnSaveClipboard(String eventName, String strArg, Float numArg, Form formArg)
    CharGen.ORMMenuAction("RSM_RequestSaveClipboard", strArg, numArg)
EndEvent

Event OnLoadClipboard(String eventName, String strArg, Float numArg, Form formArg)
    CharGen.ORMMenuAction("RSM_RequestLoadClipboard", strArg, numArg)
EndEvent

Event OnClipboardData(String eventName, String strArg, Float numArg, Form formArg)
    CharGen.ORMMenuAction("RSM_ClipboardData", strArg, numArg)
EndEvent

Event OnClipboardFinished(String eventName, String strArg, Float numArg, Form formArg)
    CharGen.ORMMenuAction("RSM_ClipboardFinished", strArg, numArg)
EndEvent

Event OnShadersInvalidated(String eventName, String strArg, Float numArg, Form formArg)
    CharGen.ORMMenuAction("ORM_InvalidateShaders", strArg, numArg)
EndEvent
