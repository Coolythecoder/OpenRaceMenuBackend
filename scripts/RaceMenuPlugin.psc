Scriptname RaceMenuPlugin Extends RaceMenuBase Hidden

; Optional node-scale quest 0x801. Keep a separate key so resetting these
; controls leaves values from the skeleton and other mods in place.
Bool Property HEIGHT_ENABLED = True AutoReadOnly
Bool Property WEAPONS_ENABLED = True AutoReadOnly
Int Property SKEE_VERSION = 1 AutoReadOnly
Int Property NIOVERRIDE_SCRIPT_VERSION = 2 AutoReadOnly
String Property CATEGORY_KEY = "rsm_body_scale" AutoReadOnly
String Property MOD_OVERRIDE_KEY = "RSMPlugin" AutoReadOnly
String Property NINODE_NPC = "NPC" AutoReadOnly
String Property NINODE_HEAD = "NPC Head [Head]" AutoReadOnly
String Property NINODE_LEFT_BREAST = "NPC L Breast" AutoReadOnly
String Property NINODE_LEFT_BREAST_FORWARD = "NPC L Breast01" AutoReadOnly
String Property NINODE_LEFT_BUTT = "NPC L Butt" AutoReadOnly
String Property NINODE_LEFT_BICEP = "NPC L UpperarmTwist1 [LUt1]" AutoReadOnly
String Property NINODE_LEFT_BICEP_2 = "NPC L UpperarmTwist2 [LUt2]" AutoReadOnly
String Property NINODE_RIGHT_BREAST = "NPC R Breast" AutoReadOnly
String Property NINODE_RIGHT_BREAST_FORWARD = "NPC R Breast01" AutoReadOnly
String Property NINODE_RIGHT_BUTT = "NPC R Butt" AutoReadOnly
String Property NINODE_RIGHT_BICEP = "NPC R UpperarmTwist1 [RUt1]" AutoReadOnly
String Property NINODE_RIGHT_BICEP_2 = "NPC R UpperarmTwist2 [RUt2]" AutoReadOnly
String Property NINODE_QUIVER = "QUIVER" AutoReadOnly
String Property NINODE_BOW = "WeaponBow" AutoReadOnly
String Property NINODE_AXE = "WeaponAxe" AutoReadOnly
String Property NINODE_SWORD = "WeaponSword" AutoReadOnly
String Property NINODE_MACE = "WeaponMace" AutoReadOnly
String Property NINODE_SHIELD = "SHIELD" AutoReadOnly
String Property NINODE_WEAPON_BACK = "WeaponBack" AutoReadOnly
String Property NINODE_WEAPON = "WEAPON" AutoReadOnly

Bool _versionValid
String[] nodes
String[] callbacks
String[] labels

Function Row(Int index, String node, String key, String title)
    nodes[index] = node
    callbacks[index] = key
    labels[index] = title
EndFunction

Event OnStartup()
    Parent.OnStartup()
    _versionValid = NiOverride.GetScriptVersion() >= NIOVERRIDE_SCRIPT_VERSION
    nodes = New String[20]
    callbacks = New String[20]
    labels = New String[20]
    Row(0, NINODE_NPC, "ChangeHeight", "Height")
    Row(1, NINODE_HEAD, "ChangeHeadSize", "Head size")
    Row(2, NINODE_LEFT_BREAST, "ChangeLeftBreast", "Left chest")
    Row(3, NINODE_RIGHT_BREAST, "ChangeRightBreast", "Right chest")
    Row(4, NINODE_LEFT_BREAST_FORWARD, "ChangeLeftBreastCurve", "Left chest curve")
    Row(5, NINODE_RIGHT_BREAST_FORWARD, "ChangeRightBreastCurve", "Right chest curve")
    Row(6, NINODE_LEFT_BUTT, "ChangeLeftButt", "Left hip")
    Row(7, NINODE_RIGHT_BUTT, "ChangeRightButt", "Right hip")
    Row(8, NINODE_LEFT_BICEP, "ChangeLeftBiceps", "Left upper arm")
    Row(9, NINODE_RIGHT_BICEP, "ChangeRightBiceps", "Right upper arm")
    Row(10, NINODE_LEFT_BICEP_2, "ChangeLeftBiceps2", "Left lower bicep")
    Row(11, NINODE_RIGHT_BICEP_2, "ChangeRightBiceps2", "Right lower bicep")
    Row(12, NINODE_QUIVER, "ChangeQuiverScale", "Quiver")
    Row(13, NINODE_BOW, "ChangeBowScale", "Bow")
    Row(14, NINODE_AXE, "ChangeAxeScale", "Axe")
    Row(15, NINODE_SWORD, "ChangeSwordScale", "Sword")
    Row(16, NINODE_MACE, "ChangeMaceScale", "Mace")
    Row(17, NINODE_SHIELD, "ChangeShieldScale", "Shield")
    Row(18, NINODE_WEAPON_BACK, "ChangeWeaponBackScale", "Back weapon")
    Row(19, NINODE_WEAPON, "ChangeWeaponScale", "Weapon")
EndEvent

Event OnCategoryRequest()
    AddCategory(CATEGORY_KEY, "Body scales", 0)
EndEvent

Bool Function IncludeNode(Actor target, Int index, Bool isFemale)
    If index == 0
        Return HEIGHT_ENABLED
    ElseIf index >= 2 && index < 8 && !isFemale
        Return False
    ElseIf index >= 8 && index < 12
        Return True
    ElseIf index >= 12 && !WEAPONS_ENABLED
        Return False
    EndIf
    Return NetImmerse.HasNode(target, nodes[index], False)
EndFunction

Event OnSliderRequest(Actor target, ActorBase targetBase, Race actorRace, Bool isFemale)
    If !nodes
        OnStartup()
    EndIf
    If !target || !_versionValid
        Return
    EndIf
    Int i = 0
    While i < nodes.Length
        If IncludeNode(target, i, isFemale)
            Float minimum = 0.1
            Float maximum = 3.0
            If i == 0
                minimum = 0.25
                maximum = 2.0
            ElseIf i == 1
                minimum = 0.01
            ElseIf i >= 8 && i < 12
                maximum = 2.0
            EndIf
            AddSliderEx(labels[i], CATEGORY_KEY, callbacks[i], minimum, maximum, 0.01, GetNodeScale(target, isFemale, nodes[i]))
        EndIf
        i += 1
    EndWhile
EndEvent

Event OnSliderChanged(String callback, Float value)
    If !_versionValid || !nodes || !_targetActor || !_targetActorBase
        Return
    EndIf
    Int i = nodes.Length
    While i > 0
        i -= 1
        If callbacks[i] == callback
            SetNodeScale(_targetActor, _targetActorBase.GetSex() == 1, nodes[i], value)
            Return
        EndIf
    EndWhile
EndEvent

Float Function GetNodeScale(Actor akActor, Bool isFemale, String nodeName)
    If akActor && NiOverride.HasNodeTransformScale(akActor, False, isFemale, nodeName, MOD_OVERRIDE_KEY)
        Return NiOverride.GetNodeTransformScale(akActor, False, isFemale, nodeName, MOD_OVERRIDE_KEY)
    EndIf
    Return 1.0
EndFunction

Function RemoveNodeTransforms(Actor akActor, Bool isFemale, String nodeName)
    If akActor && nodeName != ""
        NiOverride.RemoveNodeTransformScale(akActor, False, isFemale, nodeName, MOD_OVERRIDE_KEY)
        NiOverride.RemoveNodeTransformScale(akActor, True, isFemale, nodeName, MOD_OVERRIDE_KEY)
        NiOverride.UpdateNodeTransform(akActor, False, isFemale, nodeName)
        NiOverride.UpdateNodeTransform(akActor, True, isFemale, nodeName)
    EndIf
EndFunction

Function SetNodeScale(Actor akActor, Bool isFemale, String nodeName, Float value)
    If !akActor || nodeName == "" || value <= 0.0 || value > 10.0
        Return
    EndIf
    If value == 1.0
        RemoveNodeTransforms(akActor, isFemale, nodeName)
    Else
        NiOverride.AddNodeTransformScale(akActor, False, isFemale, nodeName, MOD_OVERRIDE_KEY, value)
        NiOverride.AddNodeTransformScale(akActor, True, isFemale, nodeName, MOD_OVERRIDE_KEY, value)
        NiOverride.UpdateNodeTransform(akActor, False, isFemale, nodeName)
        NiOverride.UpdateNodeTransform(akActor, True, isFemale, nodeName)
    EndIf
EndFunction
