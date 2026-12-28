Scriptname NiOverride Hidden Native

; Papyrus API level in the 0.5.0.0 reference scripts. Independent of the SKSE plugin version.
Int Function GetScriptVersion() Global
    Return 8
EndFunction

Bool Function HasBodyMorph(ObjectReference ref, String morphName, String keyName) Global Native
Function SetBodyMorph(ObjectReference ref, String morphName, String keyName, Float value) Global Native
Float Function GetBodyMorph(ObjectReference ref, String morphName, String keyName) Global Native
Function ClearBodyMorph(ObjectReference ref, String morphName, String keyName) Global Native
Bool Function HasBodyMorphKey(ObjectReference ref, String keyName) Global Native
Bool Function HasBodyMorphName(ObjectReference ref, String keyName) Global Native
Function ClearBodyMorphKeys(ObjectReference ref, String keyName) Global Native
Function ClearBodyMorphNames(ObjectReference ref, String morphName) Global Native
Function ClearMorphs(ObjectReference ref) Global Native
Function UpdateModelWeight(ObjectReference ref) Global Native
String[] Function GetMorphNames(ObjectReference ref) Global Native
String[] Function GetMorphKeys(ObjectReference ref, String morphName) Global Native
ObjectReference[] Function GetMorphedReferences() Global Native
String[] Function GetCachedMorphNames() Global Native
Function ForEachMorphedReference(String callback, Form target) Global Native

Bool Function AttachMesh(ObjectReference akRef, Bool firstPerson, String nifPath, String shapeName, Bool replace = False, String[] filter = None) Global Native
Bool Function DetachMesh(ObjectReference akRef, Bool firstPerson, String shapeName) Global Native

Bool Function HasNodeTransformPosition(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String key) Global Native
Function AddNodeTransformPosition(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String key, Float[] pos) Global Native
Float[] Function GetNodeTransformPosition(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String key) Global Native
Bool Function RemoveNodeTransformPosition(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String key) Global Native
Bool Function HasNodeTransformRotation(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String key) Global Native
Function AddNodeTransformRotation(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String key, Float[] rotation) Global Native
Float[] Function GetNodeTransformRotation(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String key, Int type = 0) Global Native
Bool Function RemoveNodeTransformRotation(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String key) Global Native
Bool Function HasNodeTransformScale(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String key) Global Native
Function AddNodeTransformScale(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String key, Float scale) Global Native
Float Function GetNodeTransformScale(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String key) Global Native
Bool Function RemoveNodeTransformScale(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String key) Global Native
Bool Function HasNodeTransformScaleMode(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String key) Global Native
Function AddNodeTransformScaleMode(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String key, Int scaleMode) Global Native
Float Function GetNodeTransformScaleMode(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String key) Global Native
Bool Function RemoveNodeTransformScaleMode(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String key) Global Native
Function UpdateAllReferenceTransforms(ObjectReference akRef) Global Native
Function UpdateNodeTransform(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName) Global Native
Function RemoveAllReferenceTransforms(ObjectReference akRef) Global Native
Function RemoveAllTransforms() Global Native
String[] Function GetNodeTransformNames(ObjectReference akRef, Bool firstPerson, Bool isFemale) Global Native
String[] Function GetNodeTransformKeys(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName) Global Native
; The engine reference arrays carry the position and rotation outputs.
Float Function GetInverseTransform(Float[] in_out_pos, Float[] in_out_rotation, Float in_scale = 1.0) Global Native
; Retain the packed return for callers of backend versions through 0.9.
Float[] Function ORMInverse(Float[] position, Float[] rotation, Float scale) Global Native

; RaceMenu's legacy helpers share the same owner used by MRDT v1.
; Older OpenRaceMenuBackend scripts used "NiOverride". Keep those existing
; entries addressable without duplicating the contribution on the next edit.
String Function ORMLegacyOwner(ObjectReference ref, String morphName) Global
    If !HasBodyMorph(ref, morphName, "RSMLegacy") && HasBodyMorph(ref, morphName, "NiOverride")
        Return "NiOverride"
    EndIf
    Return "RSMLegacy"
EndFunction

Function SetMorphValue(ObjectReference ref, String morphName, Float value) Global
    SetBodyMorph(ref, morphName, ORMLegacyOwner(ref, morphName), value)
EndFunction
Float Function GetMorphValue(ObjectReference ref, String morphName) Global
    Return GetBodyMorph(ref, morphName, ORMLegacyOwner(ref, morphName))
EndFunction
Function ClearMorphValue(ObjectReference ref, String morphName) Global
    ClearBodyMorph(ref, morphName, ORMLegacyOwner(ref, morphName))
EndFunction

Int Function GetNumBodyOverlays() Global Native
Int Function GetNumHandOverlays() Global Native
Int Function GetNumFeetOverlays() Global Native
Int Function GetNumFaceOverlays() Global Native
Int Function GetNumSpellBodyOverlays() Global Native
Int Function GetNumSpellHandOverlays() Global Native
Int Function GetNumSpellFeetOverlays() Global Native
Int Function GetNumSpellFaceOverlays() Global Native
Function AddOverlays(ObjectReference ref) Global Native
Bool Function HasOverlays(ObjectReference ref) Global Native
Function RemoveOverlays(ObjectReference ref) Global Native
Function RevertOverlays(ObjectReference ref) Global Native
Function RevertOverlay(ObjectReference ref, String nodeName, Int armorMask, Int addonMask) Global Native
Function RevertHeadOverlays(ObjectReference ref) Global Native
Function RevertHeadOverlay(ObjectReference ref, String nodeName, Int partType, Int shaderType) Global Native

Bool Function HasArmorAddonNode(ObjectReference ref, Bool firstPerson, Armor arm, ArmorAddon addon, String node, Bool debug = False) Global Native
Bool Function HasOverride(ObjectReference ref, Bool isFemale, Armor arm, ArmorAddon addon, String node, Int key, Int index) Global Native
Function AddOverrideFloat(ObjectReference ref, Bool isFemale, Armor arm, ArmorAddon addon, String node, Int key, Int index, Float value, Bool persist = True) Global Native
Float Function GetOverrideFloat(ObjectReference ref, Bool isFemale, Armor arm, ArmorAddon addon, String node, Int key, Int index) Global Native
Float Function GetPropertyFloat(ObjectReference ref, Bool firstPerson, Armor arm, ArmorAddon addon, String node, Int key, Int index) Global Native
Function AddOverrideInt(ObjectReference ref, Bool isFemale, Armor arm, ArmorAddon addon, String node, Int key, Int index, Int value, Bool persist = True) Global Native
Int Function GetOverrideInt(ObjectReference ref, Bool isFemale, Armor arm, ArmorAddon addon, String node, Int key, Int index) Global Native
Int Function GetPropertyInt(ObjectReference ref, Bool firstPerson, Armor arm, ArmorAddon addon, String node, Int key, Int index) Global Native
Function AddOverrideBool(ObjectReference ref, Bool isFemale, Armor arm, ArmorAddon addon, String node, Int key, Int index, Bool value, Bool persist = True) Global Native
Bool Function GetOverrideBool(ObjectReference ref, Bool isFemale, Armor arm, ArmorAddon addon, String node, Int key, Int index) Global Native
Bool Function GetPropertyBool(ObjectReference ref, Bool firstPerson, Armor arm, ArmorAddon addon, String node, Int key, Int index) Global Native
Function AddOverrideString(ObjectReference ref, Bool isFemale, Armor arm, ArmorAddon addon, String node, Int key, Int index, String value, Bool persist = True) Global Native
String Function GetOverrideString(ObjectReference ref, Bool isFemale, Armor arm, ArmorAddon addon, String node, Int key, Int index) Global Native
String Function GetPropertyString(ObjectReference ref, Bool firstPerson, Armor arm, ArmorAddon addon, String node, Int key, Int index) Global Native
Function AddOverrideTextureSet(ObjectReference ref, Bool isFemale, Armor arm, ArmorAddon addon, String node, Int key, Int index, TextureSet value, Bool persist = True) Global Native
TextureSet Function GetOverrideTextureSet(ObjectReference ref, Bool isFemale, Armor arm, ArmorAddon addon, String node, Int key, Int index) Global Native
Function ApplyOverrides(ObjectReference ref) Global Native
Function RemoveOverride(ObjectReference ref, Bool isFemale, Armor arm, ArmorAddon addon, String node, Int key, Int index) Global Native
Function RemoveAllOverrides() Global Native
Function RemoveAllReferenceOverrides(ObjectReference ref) Global Native
Function RemoveAllArmorOverrides(ObjectReference ref, Bool isFemale, Armor arm) Global Native
Function RemoveAllArmorAddonOverrides(ObjectReference ref, Bool isFemale, Armor arm, ArmorAddon addon) Global Native
Function RemoveAllArmorAddonNodeOverrides(ObjectReference ref, Bool isFemale, Armor arm, ArmorAddon addon, String node) Global Native

Bool Function HasNodeOverride(ObjectReference ref, Bool isFemale, String node, Int key, Int index) Global Native
Function AddNodeOverrideFloat(ObjectReference ref, Bool isFemale, String node, Int key, Int index, Float value, Bool persist = True) Global Native
Float Function GetNodeOverrideFloat(ObjectReference ref, Bool isFemale, String node, Int key, Int index) Global Native
Float Function GetNodePropertyFloat(ObjectReference ref, Bool firstPerson, String node, Int key, Int index) Global Native
Function AddNodeOverrideInt(ObjectReference ref, Bool isFemale, String node, Int key, Int index, Int value, Bool persist = True) Global Native
Int Function GetNodeOverrideInt(ObjectReference ref, Bool isFemale, String node, Int key, Int index) Global Native
Int Function GetNodePropertyInt(ObjectReference ref, Bool firstPerson, String node, Int key, Int index) Global Native
Function AddNodeOverrideBool(ObjectReference ref, Bool isFemale, String node, Int key, Int index, Bool value, Bool persist = True) Global Native
Bool Function GetNodeOverrideBool(ObjectReference ref, Bool isFemale, String node, Int key, Int index) Global Native
Bool Function GetNodePropertyBool(ObjectReference ref, Bool firstPerson, String node, Int key, Int index) Global Native
Function AddNodeOverrideString(ObjectReference ref, Bool isFemale, String node, Int key, Int index, String value, Bool persist = True) Global Native
String Function GetNodeOverrideString(ObjectReference ref, Bool isFemale, String node, Int key, Int index) Global Native
String Function GetNodePropertyString(ObjectReference ref, Bool firstPerson, String node, Int key, Int index) Global Native
Function AddNodeOverrideTextureSet(ObjectReference ref, Bool isFemale, String node, Int key, Int index, TextureSet value, Bool persist = True) Global Native
TextureSet Function GetNodeOverrideTextureSet(ObjectReference ref, Bool isFemale, String node, Int key, Int index) Global Native
Function ApplyNodeOverrides(ObjectReference ref) Global Native
Function RemoveNodeOverride(ObjectReference ref, Bool isFemale, String node, Int key, Int index) Global Native
Function RemoveAllNodeOverrides() Global Native
Function RemoveAllReferenceNodeOverrides(ObjectReference ref) Global Native
Function RemoveAllNodeNameOverrides(ObjectReference ref, Bool isFemale, String node) Global Native

Bool Function HasWeaponNode(ObjectReference ref, Bool firstPerson, Weapon weap, String node, Bool debug = False) Global Native
Bool Function HasWeaponOverride(ObjectReference ref, Bool isFemale, Bool firstPerson, Weapon weap, String node, Int key, Int index) Global Native
Function AddWeaponOverrideFloat(ObjectReference ref, Bool isFemale, Bool firstPerson, Weapon weap, String node, Int key, Int index, Float value, Bool persist = True) Global Native
Float Function GetWeaponOverrideFloat(ObjectReference ref, Bool isFemale, Bool firstPerson, Weapon weap, String node, Int key, Int index) Global Native
Float Function GetWeaponPropertyFloat(ObjectReference ref, Bool firstPerson, Weapon weap, String node, Int key, Int index) Global Native
Function AddWeaponOverrideInt(ObjectReference ref, Bool isFemale, Bool firstPerson, Weapon weap, String node, Int key, Int index, Int value, Bool persist = True) Global Native
Int Function GetWeaponOverrideInt(ObjectReference ref, Bool isFemale, Bool firstPerson, Weapon weap, String node, Int key, Int index) Global Native
Int Function GetWeaponPropertyInt(ObjectReference ref, Bool firstPerson, Weapon weap, String node, Int key, Int index) Global Native
Function AddWeaponOverrideBool(ObjectReference ref, Bool isFemale, Bool firstPerson, Weapon weap, String node, Int key, Int index, Bool value, Bool persist = True) Global Native
Bool Function GetWeaponOverrideBool(ObjectReference ref, Bool isFemale, Bool firstPerson, Weapon weap, String node, Int key, Int index) Global Native
Bool Function GetWeaponPropertyBool(ObjectReference ref, Bool firstPerson, Weapon weap, String node, Int key, Int index) Global Native
Function AddWeaponOverrideString(ObjectReference ref, Bool isFemale, Bool firstPerson, Weapon weap, String node, Int key, Int index, String value, Bool persist = True) Global Native
String Function GetWeaponOverrideString(ObjectReference ref, Bool isFemale, Bool firstPerson, Weapon weap, String node, Int key, Int index) Global Native
String Function GetWeaponPropertyString(ObjectReference ref, Bool firstPerson, Weapon weap, String node, Int key, Int index) Global Native
Function AddWeaponOverrideTextureSet(ObjectReference ref, Bool isFemale, Bool firstPerson, Weapon weap, String node, Int key, Int index, TextureSet value, Bool persist = True) Global Native
TextureSet Function GetWeaponOverrideTextureSet(ObjectReference ref, Bool isFemale, Bool firstPerson, Weapon weap, String node, Int key, Int index) Global Native
Function ApplyWeaponOverrides(ObjectReference ref) Global Native
Function RemoveWeaponOverride(ObjectReference ref, Bool isFemale, Bool firstPerson, Weapon weap, String node, Int key, Int index) Global Native
Function RemoveAllWeaponBasedOverrides() Global Native
Function RemoveAllReferenceWeaponOverrides(ObjectReference ref) Global Native
Function RemoveAllWeaponOverrides(ObjectReference ref, Bool isFemale, Bool firstPerson, Weapon weap) Global Native
Function RemoveAllWeaponNodeOverrides(ObjectReference ref, Bool isFemale, Bool firstPerson, Weapon weap, String node) Global Native

; Read the loaded actor's skin without modifying it. Regions 0, 1, 2 and 3
; are body, hands, feet and face. First person is player-only and has no face.
; Returns nine DDS paths in texture-set order (unused slots are blank), or
; an empty array when the requested surface or its paths are unavailable.
String[] Function ORMGetSkinTextures(Actor target, Bool firstPerson, Int region) Global Native

Bool Function HasSkinOverride(ObjectReference ref, Bool isFemale, Bool firstPerson, Int slotMask, Int key, Int index) Global Native
Function AddSkinOverrideFloat(ObjectReference ref, Bool isFemale, Bool firstPerson, Int slotMask, Int key, Int index, Float value, Bool persist = True) Global Native
Float Function GetSkinOverrideFloat(ObjectReference ref, Bool isFemale, Bool firstPerson, Int slotMask, Int key, Int index) Global Native
Float Function GetSkinPropertyFloat(ObjectReference ref, Bool firstPerson, Int slotMask, Int key, Int index) Global Native
Function AddSkinOverrideInt(ObjectReference ref, Bool isFemale, Bool firstPerson, Int slotMask, Int key, Int index, Int value, Bool persist = True) Global Native
Int Function GetSkinOverrideInt(ObjectReference ref, Bool isFemale, Bool firstPerson, Int slotMask, Int key, Int index) Global Native
Int Function GetSkinPropertyInt(ObjectReference ref, Bool firstPerson, Int slotMask, Int key, Int index) Global Native
Function AddSkinOverrideBool(ObjectReference ref, Bool isFemale, Bool firstPerson, Int slotMask, Int key, Int index, Bool value, Bool persist = True) Global Native
Bool Function GetSkinOverrideBool(ObjectReference ref, Bool isFemale, Bool firstPerson, Int slotMask, Int key, Int index) Global Native
Bool Function GetSkinPropertyBool(ObjectReference ref, Bool firstPerson, Int slotMask, Int key, Int index) Global Native
Function AddSkinOverrideString(ObjectReference ref, Bool isFemale, Bool firstPerson, Int slotMask, Int key, Int index, String value, Bool persist = True) Global Native
String Function GetSkinOverrideString(ObjectReference ref, Bool isFemale, Bool firstPerson, Int slotMask, Int key, Int index) Global Native
String Function GetSkinPropertyString(ObjectReference ref, Bool firstPerson, Int slotMask, Int key, Int index) Global Native
Function AddSkinOverrideTextureSet(ObjectReference ref, Bool isFemale, Bool firstPerson, Int slotMask, Int key, Int index, TextureSet value, Bool persist = True) Global Native
TextureSet Function GetSkinOverrideTextureSet(ObjectReference ref, Bool isFemale, Bool firstPerson, Int slotMask, Int key, Int index) Global Native
Function ApplySkinOverrides(ObjectReference ref) Global Native
Function RemoveSkinOverride(ObjectReference ref, Bool isFemale, Bool firstPerson, Int slotMask, Int key, Int index) Global Native
Function RemoveAllSkinBasedOverrides() Global Native
Function RemoveAllReferenceSkinOverrides(ObjectReference ref) Global Native
Function RemoveAllSkinOverrides(ObjectReference ref, Bool isFemale, Bool firstPerson, Int slotMask) Global Native

Function SetNodeDestination(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName, String destination) Global Native
String Function GetNodeDestination(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName) Global Native
Bool Function RemoveNodeDestination(ObjectReference akRef, Bool firstPerson, Bool isFemale, String nodeName) Global Native
Bool Function GetBooleanExtraData(ObjectReference akRef, Bool firstPerson, String nodeName, String dataName) Global Native
Int Function GetIntegerExtraData(ObjectReference akRef, Bool firstPerson, String nodeName, String dataName) Global Native
Int[] Function GetIntegersExtraData(ObjectReference akRef, Bool firstPerson, String nodeName, String dataName) Global Native
Float Function GetFloatExtraData(ObjectReference akRef, Bool firstPerson, String nodeName, String dataName) Global Native
Float[] Function GetFloatsExtraData(ObjectReference akRef, Bool firstPerson, String nodeName, String dataName) Global Native
String Function GetStringExtraData(ObjectReference akRef, Bool firstPerson, String nodeName, String dataName) Global Native
String[] Function GetStringsExtraData(ObjectReference akRef, Bool firstPerson, String nodeName, String dataName) Global Native

Int Function GetItemUniqueID(ObjectReference akActor, Int weaponSlot, Int slotMask, Bool makeUnique = True) Global Native
Int Function GetObjectUniqueID(ObjectReference akObject, Bool makeUnique = True) Global Native
Form Function GetFormFromUniqueID(Int uniqueID) Global Native
Form Function GetOwnerOfUniqueID(Int uniqueID) Global Native
Function SetItemDyeColor(Int uniqueID, Int maskIndex, Int color) Global Native
Int Function GetItemDyeColor(Int uniqueID, Int maskIndex) Global Native
Function ClearItemDyeColor(Int uniqudId, Int maskIndex) Global Native
Function UpdateItemDyeColor(ObjectReference akActor, Int uniqueID) Global Native
Function UpdateItemTextureLayers(ObjectReference akActor, Int uniqueID) Global Native
Function EnableTintTextureCache() Global Native
Function ReleaseTintTextureCache() Global Native
Bool Function IsFormDye(Form akForm) Global Native
Int Function GetFormDyeColor(Form akForm) Global Native
Function RegisterFormDyeColor(Form akForm, Int color) Global Native
Function UnregisterFormDyeColor(Form akForm) Global Native
Function SetItemTextureLayerColor(Int uniqueID, Int textureIndex, Int layer, Int color) Global Native
Int Function GetItemTextureLayerColor(Int uniqueID, Int textureIndex, Int layer) Global Native
Function ClearItemTextureLayerColor(Int uniqudId, Int textureIndex, Int layer) Global Native
Function SetItemTextureLayerType(Int uniqueID, Int textureIndex, Int layer, Int type) Global Native
Int Function GetItemTextureLayerType(Int uniqueID, Int textureIndex, Int layer) Global Native
Function ClearItemTextureLayerType(Int uniqudId, Int textureIndex, Int layer) Global Native
Function SetItemTextureLayerBlendMode(Int uniqueID, Int textureIndex, Int layer, String texture) Global Native
String Function GetItemTextureLayerBlendMode(Int uniqueID, Int textureIndex, Int layer) Global Native
Function ClearItemTextureLayerBlendMode(Int uniqudId, Int textureIndex, Int layer) Global Native
Function SetItemTextureLayerTexture(Int uniqueID, Int textureIndex, Int layer, String texture) Global Native
String Function GetItemTextureLayerTexture(Int uniqueID, Int textureIndex, Int layer) Global Native
Function ClearItemTextureLayerTexture(Int uniqudId, Int textureIndex, Int layer) Global Native
