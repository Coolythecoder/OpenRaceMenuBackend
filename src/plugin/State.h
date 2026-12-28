#pragma once

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "orm/AppearanceData.h"
#include "orm/Camera.h"
#include "orm/Skeleton.h"
#include "orm/NativeAPI.h"
#include "orm/Migration.h"
#include "orm/TransformRecords.h"

namespace orm::characters {struct Assignment;}

namespace orm::plugin {

using Subject = migration::Subject;

std::uint64_t stateGeneration() noexcept;
bool gameActive() noexcept;
std::uint64_t playerPresetRevision() noexcept;
void beginCameraSession(bool open);
std::optional<camera::Request> captureEditorView(std::uintptr_t root);
std::optional<camera::Request> observeEditorView(std::uintptr_t root);
void retireEditorView(const camera::Request& request);
bool currentEditorView(const camera::Request& request);
bool finishEditorView(const camera::Request& request);
bool rememberEditorView(const Position& offsets,std::uintptr_t root,const camera::Request* expected=nullptr);
Subject subject(RE::Actor& actor);
AppearanceData snapshot(Subject actor);
AppearanceData actorLook(RE::Actor& actor);
IPluginInterface& nativeFaces();
void edit(Subject actor, const std::function<void(AppearanceData&)>& change);
bool editCurrent(Subject actor,std::uint64_t world,std::uint64_t preset,
    const std::function<bool(AppearanceData&)>& change);
void clearSculpt(Subject actor);
void setOverlayMembership(RE::FormID id,bool value);
// Only a deliberate nullopt selects all owners. Form ID zero never means global.
void editAll(const std::function<void(Subject,AppearanceData&)>& change,std::optional<RE::FormID> id);
void checkAssignment(RE::Actor& actor,const characters::Assignment& data);
void assign(RE::Actor& actor,const characters::Assignment& data);
void forget(RE::FormID id);
void refresh(RE::Actor& actor);
void requestRefresh(RE::FormID id);
void installState();
void checkFirstCell();
void queuePlayerFace();
void resumeLoadedPlayer();
void loadingClosedPlayer();
void cancelLoadedPlayer();
void stateMessage(SKSE::MessagingInterface::Message& message);
using TransformTarget=skeleton::NodeUpdate;
void applyTransforms(RE::TESObjectREFR& ref,const AppearanceData& data,const TransformTarget* target=nullptr);
void requestTransforms(RE::FormID id,std::optional<TransformTarget> target={});
void clearTransforms();
migration::TransformMap savedTransforms();
void restoreTransforms(migration::Snapshot data);
void releaseTransforms(RE::FormID id);
INiTransformInterface& transforms();
bool registerTransforms(RE::BSScript::IVirtualMachine* vm);
bool registerExtraScripts(RE::BSScript::IVirtualMachine* vm);

}  // namespace orm::plugin
