Scriptname RaceMenuBase Extends Quest Hidden

Actor Property _targetActor Auto Hidden
ActorBase Property _targetActorBase Auto Hidden
Actor Property _playerActor Auto Hidden
ActorBase Property _playerActorBase Auto Hidden
String Property _targetMenu = "" Auto Hidden
String Property _targetRoot = "" Auto Hidden
Int Property CATEGORY_RACE = 2 AutoReadOnly
Int Property CATEGORY_BODY = 4 AutoReadOnly
Int Property CATEGORY_HEAD = 8 AutoReadOnly
Int Property CATEGORY_FACE = 16 AutoReadOnly
Int Property CATEGORY_EYES = 32 AutoReadOnly
Int Property CATEGORY_BROW = 64 AutoReadOnly
Int Property CATEGORY_MOUTH = 128 AutoReadOnly
Int Property CATEGORY_HAIR = 256 AutoReadOnly
Int Property CATEGORY_EXTRA = 512 AutoReadOnly
Int Property CATEGORY_COLOR = 512 AutoReadOnly
Int Property BUFFER_TEXTURES = 1 AutoReadOnly
Int Property BUFFER_CATEGORIES = 2 AutoReadOnly
Int Property BUFFER_SLIDERS = 4 AutoReadOnly
String Property RACESEX_MENU = "RaceSex Menu" AutoReadOnly
String Property MENU_NAME = "RaceSex Menu" AutoReadOnly
String Property MENU_ROOT = "_root.RaceSexMenuBaseInstance.RaceSexPanelsInstance." AutoReadOnly

String[] pending
Int count
Bool prepared
Bool building
Bool repeatRequest
String eventPrefix
String[] paintRows
Int paintCount
Int paintRegion
Int ormPaintTicket
String[] _categories
Int categoryCount
Bool collecting
Bool ormStartupBound
Bool ormSentInitialRows
Int ormCaughtGeneration

Int Function GetScriptVersionRelease() Global
    Return 7
EndFunction

Event OnInit()
    Reinitialize()
    OnInitialized()
    ORMStartAddon()
EndEvent

Function BindMenu()
    Reinitialize()
    ORMStartAddon()
EndFunction

Function ORMStartAddon()
    ; Reinitialize already bound the quest, even for a child that skips Parent.OnStartup.
    ormStartupBound = True
    OnStartup()
    ormStartupBound = False
    OnReloadSettings(_playerActor, _playerActorBase)
    ; A quest can bind after the movie has sent its one initialization event.
    ; Only catch up on a completed slider generation. Missing movie fields
    ; leave other frontends on the ordinary mod event path.
    If eventPrefix == "RSM" && _targetMenu == RACESEX_MENU && UI.IsMenuOpen(_targetMenu)
        Int announced = UI.GetInt(_targetMenu, "_root.OpenRaceMenu.announcedSliders")
        If announced > 0 && announced == UI.GetInt(_targetMenu, "_root.OpenRaceMenu.model.generation")
            If !building && !ormSentInitialRows && _targetActor && _targetActorBase
                ormCaughtGeneration = announced
                BuildRows()
            EndIf
        EndIf
    EndIf
EndFunction

Function Reinitialize()
    If _targetMenu != "" && _targetMenu != RACESEX_MENU
        UnregisterForMenu(_targetMenu)
    EndIf
    ResetBuffers()
    _playerActor = Game.GetPlayer()
    If _playerActor
        _playerActorBase = _playerActor.GetActorBase()
    EndIf
    _targetActor = _playerActor
    _targetActorBase = _playerActorBase
    _targetMenu = RACESEX_MENU
    _targetRoot = MENU_ROOT
    RegisterEvents()
EndFunction

Event OnGameReload()
    BindMenu()
EndEvent

Function Subscribe(String prefix)
    If eventPrefix != "" && prefix != eventPrefix
        UnregisterForModEvent(eventPrefix + "_Initialized")
        UnregisterForModEvent(eventPrefix + "_Reinitialized")
        UnregisterForModEvent(eventPrefix + "_CategoriesInitialized")
        UnregisterForModEvent(eventPrefix + "_SliderChange")
        UnregisterForModEvent(eventPrefix + "_LoadPlugins")
    EndIf
    eventPrefix = prefix
    RegisterForModEvent(prefix + "_CategoriesInitialized", "OnMenuCategoriesInitialized")
    RegisterForModEvent(prefix + "_Initialized", "OnMenuInitialized")
    RegisterForModEvent(prefix + "_Reinitialized", "OnMenuReinitialized")
    RegisterForModEvent(prefix + "_SliderChange", "OnMenuSliderChange")
    RegisterForModEvent(prefix + "_LoadPlugins", "OnMenuLoadPlugins")
EndFunction

Function RegisterEvents()
    RegisterForMenu(RACESEX_MENU)
    Subscribe("RSM")
    RegisterForModEvent("ORM_RequestPaints", "ORMCollectPaints")
    RegisterForModEvent("RSM_RaceChanged", "ORMRace")
    RegisterForModEvent("RSM_PresetLoaded", "ORMPreset")
    RegisterForModEvent("RSMDT_SendPrefix", "OnReceivePrefix")
    RegisterForModEvent("RSMDT_SendRootName", "OnReceiveRootName")
    RegisterForModEvent("RSMDT_SendMenuName", "OnReceiveMenuName")
    RegisterForModEvent("RSMDT_SendTargetActor", "OnReceiveTargetActor")
    RegisterForModEvent("RSMDT_SendDataRequest", "OnReceiveDataRequest")
    RegisterForModEvent("RSMDT_SendRestore", "OnReceiveRestore")
EndFunction

Function ResetBuffers()
    pending = None
    paintRows = None
    _categories = None
    categoryCount = 0
    paintCount = 0
    ormPaintTicket = 0
    count = 0
    prepared = False
    ormSentInitialRows = False
    ormCaughtGeneration = 0
    repeatRequest = False
    building = False
    collecting = False
EndFunction

Function OnReceiveTargetActor(Form target)
    Actor selected = target as Actor
    If selected
        _targetActor = selected
        _targetActorBase = selected.GetActorBase()
    EndIf
EndFunction

Event OnReceiveMenuName(String eventName, String strArg, Float numArg, Form formArg)
    If strArg != ""
        If _targetMenu != "" && _targetMenu != RACESEX_MENU && _targetMenu != strArg
            UnregisterForMenu(_targetMenu)
        EndIf
        _targetMenu = strArg
        RegisterForMenu(strArg)
    EndIf
EndEvent

Event OnReceiveRootName(String eventName, String strArg, Float numArg, Form formArg)
    If strArg != ""
        _targetRoot = strArg
    EndIf
EndEvent

Event OnReceivePrefix(String eventName, String strArg, Float numArg, Form formArg)
    If strArg != ""
        Subscribe(strArg)
    EndIf
EndEvent

Event OnReceiveRestore(String eventName, String strArg, Float numArg, Form formArg)
    Reinitialize()
EndEvent

Event OnReceiveDataRequest(String eventName, String strArg, Float numArg, Form formArg)
    RequestData(numArg As Int)
EndEvent

Event OnMenuClose(String menuName)
    If menuName == _targetMenu
        ResetBuffers()
        OnMenuClosed()
        If menuName != RACESEX_MENU
            Reinitialize()
        EndIf
    EndIf
EndEvent

; SKSE mod-event callback. Run just the paint hooks, without changing the
; selected actor, opening a movie or requesting sliders. A reload invalidates
; the in-flight pass. Menu initialization received during it is replayed below.
Function ORMCollectPaints(String eventName, String strArg, Float numArg, Form formArg)
    If eventName != "ORM_RequestPaints" || !(numArg >= 1.0 && numArg <= 16777215.0)
        Return
    EndIf
    Int ticket = numArg As Int
    If numArg != (ticket As Float) || _targetMenu == "" || UI.IsMenuOpen(RACESEX_MENU) || UI.IsMenuOpen(_targetMenu)
        Return
    EndIf
    If building || collecting || ormPaintTicket != 0
        Return
    EndIf
    ormPaintTicket = ticket
    building = True
    repeatRequest = False
    paintRows = None
    paintCount = 0
    OnWarpaintRequest()
    If ormPaintTicket == ticket
        OnBodyPaintRequest()
    EndIf
    If ormPaintTicket == ticket
        OnHandPaintRequest()
    EndIf
    If ormPaintTicket == ticket
        OnFeetPaintRequest()
    EndIf
    If ormPaintTicket == ticket
        OnFacePaintRequest()
    EndIf
    If ormPaintTicket == ticket
        FlushBuffer(BUFFER_TEXTURES)
    EndIf
    If ormPaintTicket == ticket
        ormPaintTicket = 0
        building = False
        If repeatRequest && UI.IsMenuOpen(_targetMenu)
            BuildRows()
        EndIf
    EndIf
EndFunction

Function RequestData(Int flags)
    If ormPaintTicket != 0
        Return
    EndIf
    If !_targetActor || !_targetActorBase || !UI.IsMenuOpen(_targetMenu)
        Return
    EndIf
    If Math.LogicalAnd(flags, 64) != 0
        collecting = True
        OnCategoryRequest()
        collecting = False
        FlushBuffer(BUFFER_CATEGORIES)
        prepared = True
    EndIf
    If Math.LogicalAnd(flags, 1) != 0
        OnWarpaintRequest()
    EndIf
    If Math.LogicalAnd(flags, 2) != 0
        OnBodyPaintRequest()
    EndIf
    If Math.LogicalAnd(flags, 4) != 0
        OnHandPaintRequest()
    EndIf
    If Math.LogicalAnd(flags, 8) != 0
        OnFeetPaintRequest()
    EndIf
    If Math.LogicalAnd(flags, 16) != 0
        OnFacePaintRequest()
    EndIf
    FlushBuffer(BUFFER_TEXTURES)
    If Math.LogicalAnd(flags, 32) != 0
        OnSliderRequest(_targetActor, _targetActorBase, _targetActor.GetRace(), _targetActorBase.GetSex() == 1)
        FlushBuffer(BUFFER_SLIDERS)
    EndIf
EndFunction

; Some external menus register this shorter name directly. Do not subscribe twice.
Event OnCategoriesInitialized(String eventName, String strArg, Float numArg, Form formArg)
    OnMenuCategoriesInitialized(eventName, strArg, numArg, formArg)
EndEvent

Event OnMenuCategoriesInitialized(String eventName, String strArg, Float numArg, Form formArg)
    RequestData(64)
EndEvent

Bool Function ORMCaughtUp(String eventName)
    ; The matching movie event may still be waiting in the Papyrus queue.
    If ormCaughtGeneration > 0 && (eventName == "RSM_Initialized" || eventName == "RSM_Reinitialized")
        If UI.GetInt(_targetMenu, "_root.OpenRaceMenu.announcedSliders") == ormCaughtGeneration
            Return True
        EndIf
        ormCaughtGeneration = 0
    EndIf
    Return False
EndFunction

Event OnMenuInitialized(String eventName, String strArg, Float numArg, Form formArg)
    If !ORMCaughtUp(eventName)
        BuildRows()
    EndIf
EndEvent

Event OnMenuReinitialized(String eventName, String strArg, Float numArg, Form formArg)
    If ormPaintTicket != 0
        repeatRequest = True
        Return
    EndIf
    If ORMCaughtUp(eventName)
        Return
    EndIf
    ; A quest registered after the initial movie event still needs its paint
    ; lists and categories. Later generations only replace the slider rows.
    If eventName == "RSM_Reinitialized" && !building && !ormSentInitialRows
        BuildRows()
        Return
    EndIf
    OnResetMenu(_targetActor, _targetActorBase)
    If building
        repeatRequest = True
    Else
        building = True
        RequestData(32)
        building = False
        If repeatRequest
            BuildRows()
        EndIf
    EndIf
EndEvent

Function BuildRows()
    If building
        repeatRequest = True
        Return
    EndIf
    building = True
    repeatRequest = True
    While repeatRequest && UI.IsMenuOpen(_targetMenu)
        repeatRequest = False
        If !_targetActor
            OnReceiveTargetActor(Game.GetPlayer())
        EndIf
        If _targetActor
            _targetActorBase = _targetActor.GetActorBase()
        EndIf
        If !prepared && !collecting
            RequestData(64)
        EndIf
        RequestData(31)
        OnInitializeMenu(_targetActor, _targetActorBase)
        RequestData(32)
        If _targetActor && _targetActorBase && UI.IsMenuOpen(_targetMenu)
            ormSentInitialRows = True
        EndIf
    EndWhile
    building = False
EndFunction

Event OnMenuSliderChange(String eventName, String strArg, Float numArg, Form formArg)
    If _targetActor && UI.IsMenuOpen(_targetMenu)
        OnSliderChanged(strArg, numArg)
    EndIf
EndEvent

Event OnMenuLoadPlugins(String eventName, String strArg, Float numArg, Form formArg)
    OnReloadSettings(_targetActor, _targetActorBase)
EndEvent

; These entries also accept registrations stored by earlier backend builds.
Event ORMCategories(String topic, String text, Float value, Form sender)
    OnMenuCategoriesInitialized(topic, text, value, sender)
EndEvent
Event ORMSliders(String topic, String text, Float value, Form sender)
    If topic == "RSM_Reinitialized"
        OnMenuReinitialized(topic, text, value, sender)
    Else
        OnMenuInitialized(topic, text, value, sender)
    EndIf
EndEvent
Event ORMChanged(String topic, String callback, Float value, Form sender)
    OnMenuSliderChange(topic, callback, value, sender)
EndEvent
Event ORMRace(String topic, String text, Float value, Form sender)
    If _targetActor
        OnChangeRace(_targetActor)
        OnRaceSwitchComplete()
    EndIf
EndEvent
Event ORMPreset(String topic, String text, Float value, Form sender)
    OnReloadSettings(_targetActor, _targetActorBase)
EndEvent

Function AddCategory(String keyName, String name, Int priority = 0)
    If ormPaintTicket != 0
        Return
    EndIf
    String row = keyName + ";;" + name + ";;" + priority
    If !collecting
        String[] single = New String[1]
        single[0] = row
        AddCategories(single)
        Return
    EndIf
    If !_categories
        _categories = New String[32]
        categoryCount = 0
    EndIf
    _categories[categoryCount] = row
    categoryCount += 1
    If categoryCount == _categories.Length
        FlushBuffer(BUFFER_CATEGORIES)
    EndIf
EndFunction

Function AddCategories(String[] categories)
    If ormPaintTicket == 0 && categories && UI.IsMenuOpen(_targetMenu)
        UI.InvokeStringA(_targetMenu, _targetRoot + "RSM_AddCategories", CharGen.ORMMenuLabels(categories, True))
    EndIf
EndFunction

Function AddSliders(String[] sliders)
    If ormPaintTicket == 0 && sliders && UI.IsMenuOpen(_targetMenu)
        UI.InvokeStringA(_targetMenu, _targetRoot + "RSM_AddSliders", CharGen.ORMMenuLabels(sliders, False))
    EndIf
EndFunction

Function FlushSliders()
    If count > 0
        AddSliders(pending)
    EndIf
    count = 0
    pending = None
EndFunction

Function FlushBuffer(Int bufferType)
    If Math.LogicalAnd(bufferType, BUFFER_CATEGORIES) != 0 && categoryCount > 0
        AddCategories(_categories)
        categoryCount = 0
        _categories = None
    EndIf
    If Math.LogicalAnd(bufferType, BUFFER_SLIDERS) != 0
        FlushSliders()
    EndIf
    If Math.LogicalAnd(bufferType, BUFFER_TEXTURES) != 0 && paintCount > 0
        SendPaints(paintRegion, paintRows)
        paintRows = None
        paintCount = 0
    EndIf
EndFunction

Function QueueRow(String row)
    If ormPaintTicket != 0 || !UI.IsMenuOpen(_targetMenu)
        Return
    EndIf
    If !building
        String[] single = New String[1]
        single[0] = row
        AddSliders(single)
        Return
    EndIf
    If !pending
        pending = New String[64]
        count = 0
    EndIf
    pending[count] = row
    count += 1
    If count == 64
        FlushSliders()
    EndIf
EndFunction

Function AddSlider(String name, Int section, String callback, Float min, Float max, Float interval, Float position)
    QueueRow(name + ";;" + section + ";;" + callback + ";;" + min + ";;" + max + ";;" + interval + ";;" + position + ";;;;0")
EndFunction

Function AddSliderEx(String name, String category_key, String callback, Float min, Float max, Float interval, Float position, Int section = 0, Int priority = 0)
    QueueRow(name + ";;" + section + ";;" + callback + ";;" + min + ";;" + max + ";;" + interval + ";;" + position + ";;" + category_key + ";;" + priority)
EndFunction

Function SetSliderParameters(String callback, Float min, Float max, Float interval, Float position)
    If ormPaintTicket != 0
        Return
    EndIf
    String[] row = New String[6]
    row[0] = callback
    row[1] = min As String
    row[2] = max As String
    row[3] = interval As String
    row[4] = position As String
    row[5] = "0"
    UI.InvokeStringA(_targetMenu, _targetRoot + "RSM_SetSliderParameters", row)
EndFunction

Function SetSliderParametersEx(String[] callback, Float[] min, Float[] max, Float[] interval, Float[] position, Int[] flags)
    If ormPaintTicket != 0
        Return
    EndIf
    Int i = 0
    Int size = callback.Length
    If size > min.Length || size > max.Length || size > interval.Length || size > position.Length || size > flags.Length
        Return
    EndIf
    String[] columns = New String[6]
    String sep = ""
    While i < size
        If callback[i] != ""
            columns[0] = columns[0] + sep + callback[i]
            columns[1] = columns[1] + sep + min[i]
            columns[2] = columns[2] + sep + max[i]
            columns[3] = columns[3] + sep + interval[i]
            columns[4] = columns[4] + sep + position[i]
            columns[5] = columns[5] + sep + flags[i]
            sep = ";;"
        EndIf
        i += 1
    EndWhile
    If sep != ""
        UI.InvokeStringA(_targetMenu, _targetRoot + "RSM_SetSliderParametersEx", columns)
    EndIf
EndFunction

Function SendPaints(Int region, String[] rows)
    If !rows
        Return
    EndIf
    If ormPaintTicket != 0
        CharGen.ORMRecordPaints(Self, region, rows, ormPaintTicket)
        Return
    EndIf
    If !UI.IsMenuOpen(_targetMenu)
        Return
    EndIf
    If eventPrefix == "RSM" && _targetMenu == RACESEX_MENU
        CharGen.ORMRecordPaints(Self, region, rows, 0)
    EndIf
    If region == 4
        UI.InvokeStringA(_targetMenu, _targetRoot + "RSM_AddWarpaints", CharGen.ORMMenuLabels(rows, False))
        Return
    EndIf
    String[] visible = CharGen.ORMPaintRows(region, rows)
    If !visible
        Return
    EndIf
    If region == 0
        UI.InvokeStringA(_targetMenu, _targetRoot + "RSM_AddBodyPaints", visible)
    ElseIf region == 1
        UI.InvokeStringA(_targetMenu, _targetRoot + "RSM_AddHandPaints", visible)
    ElseIf region == 2
        UI.InvokeStringA(_targetMenu, _targetRoot + "RSM_AddFeetPaints", visible)
    ElseIf region == 3
        UI.InvokeStringA(_targetMenu, _targetRoot + "RSM_AddFacePaints", visible)
    EndIf
EndFunction

Function QueuePaint(Int region, String title, String path)
    If paintCount > 0 && region != paintRegion
        FlushBuffer(BUFFER_TEXTURES)
    EndIf
    If !paintRows
        paintRows = New String[64]
        paintRegion = region
        paintCount = 0
    EndIf
    paintRows[paintCount] = title + ";;" + path
    paintCount += 1
    If !building || paintCount == paintRows.Length
        FlushBuffer(BUFFER_TEXTURES)
    EndIf
EndFunction

Function AddBodyPaint(String name, String texturePath)
    QueuePaint(0, name, texturePath)
EndFunction

Function AddBodyPaints(String[] textures)
    SendPaints(0, textures)
EndFunction

Function AddBodyPaintEx(String name, String texture0, String texture1 = "ignore", String texture2 = "ignore", String texture3 = "ignore", String texture4 = "ignore", String texture5 = "ignore", String texture6 = "ignore", String texture7 = "ignore")
    QueuePaint(0, name, texture0 + "|" + texture1 + "|" + texture2 + "|" + texture3 + "|" + texture4 + "|" + texture5 + "|" + texture6 + "|" + texture7)
EndFunction

Function AddHandPaint(String name, String texturePath)
    QueuePaint(1, name, texturePath)
EndFunction

Function AddHandPaints(String[] textures)
    SendPaints(1, textures)
EndFunction

Function AddHandPaintEx(String name, String texture0, String texture1 = "ignore", String texture2 = "ignore", String texture3 = "ignore", String texture4 = "ignore", String texture5 = "ignore", String texture6 = "ignore", String texture7 = "ignore")
    QueuePaint(1, name, texture0 + "|" + texture1 + "|" + texture2 + "|" + texture3 + "|" + texture4 + "|" + texture5 + "|" + texture6 + "|" + texture7)
EndFunction

Function AddFeetPaint(String name, String texturePath)
    QueuePaint(2, name, texturePath)
EndFunction

Function AddFeetPaints(String[] textures)
    SendPaints(2, textures)
EndFunction

Function AddFeetPaintEx(String name, String texture0, String texture1 = "ignore", String texture2 = "ignore", String texture3 = "ignore", String texture4 = "ignore", String texture5 = "ignore", String texture6 = "ignore", String texture7 = "ignore")
    QueuePaint(2, name, texture0 + "|" + texture1 + "|" + texture2 + "|" + texture3 + "|" + texture4 + "|" + texture5 + "|" + texture6 + "|" + texture7)
EndFunction

Function AddFacePaint(String name, String texturePath)
    QueuePaint(3, name, texturePath)
EndFunction

Function AddFacePaints(String[] textures)
    SendPaints(3, textures)
EndFunction

Function AddFacePaintEx(String name, String texture0, String texture1 = "ignore", String texture2 = "ignore", String texture3 = "ignore", String texture4 = "ignore", String texture5 = "ignore", String texture6 = "ignore", String texture7 = "ignore")
    QueuePaint(3, name, texture0 + "|" + texture1 + "|" + texture2 + "|" + texture3 + "|" + texture4 + "|" + texture5 + "|" + texture6 + "|" + texture7)
EndFunction

Function AddWarpaint(String name, String texturePath)
    QueuePaint(4, name, texturePath)
EndFunction

Function AddWarpaints(String[] textures)
    SendPaints(4, textures)
EndFunction

Event OnInitialized()
EndEvent
Event OnChangeRace(Actor akActor)
EndEvent
Event OnInitializeMenu(Actor player, ActorBase playerBase)
EndEvent
Event OnResetMenu(Actor player, ActorBase playerBase)
EndEvent

; Extension points implemented by third-party child quests.
Event OnStartup()
    ; Legacy child quests also call Parent.OnStartup independently of OnInit.
    If !ormStartupBound
        Reinitialize()
    EndIf
EndEvent
Event OnCategoryRequest()
EndEvent
Event OnSliderRequest(Actor player, ActorBase playerBase, Race actorRace, Bool isFemale)
EndEvent
Event OnSliderChanged(String callback, Float value)
EndEvent
Event OnReloadSettings(Actor player, ActorBase playerBase)
EndEvent
Event OnRaceSwitchComplete()
EndEvent
Event OnWarpaintRequest()
EndEvent
Event OnBodyPaintRequest()
EndEvent
Event OnHandPaintRequest()
EndEvent
Event OnFeetPaintRequest()
EndEvent
Event OnFacePaintRequest()
EndEvent
Event OnMenuClosed()
EndEvent
Event On3DLoaded(ObjectReference akRef)
EndEvent
Event OnCellLoaded(ObjectReference akRef)
EndEvent
