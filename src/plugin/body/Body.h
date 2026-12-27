#pragma once

#include "orm/NativeAPI.h"
#include "orm/AppearanceData.h"
#include "orm/BodySettings.h"
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

namespace orm::plugin::body {

IBodyMorphInterface& api();
IBodyMorphInterface& obodyAPI();
void installPreviewFrames() noexcept;
void previewCamera(const SKSE::CameraEvent& event) noexcept;
void previewSnapshot(RE::TESObjectREFR* actor) noexcept;
void previewFrame() noexcept;
void resetPreview() noexcept;
obm::Store& values();
struct CacheCounts { std::size_t bytes{},files{}; };
struct TemplateCounts { std::size_t loaded{}; std::array<std::size_t,2> candidates{}; };
CacheCounts cacheCounts();
TemplateCounts templateCounts();
const BodySettings& options();
void configure();
void onMessage(SKSE::MessagingInterface::Message& message);
void reset();
void loadTemplates();
bool useBodyGen();
std::uint32_t evaluateTemplates(RE::TESObjectREFR* actor, bool onlyIfEmpty = false);
void refresh(RE::Actor& actor);
void resumeVisible(RE::Actor& actor);
void blendAttachment(RE::BSGeometry& low, RE::BSGeometry& originalHigh, RE::BSGeometry& high, float weight);
void forget(RE::FormID actor);
void replace(RE::Actor& actor, const BodyMorphs& body, bool keepOtherKeys = true);
BodyMorphs capture(RE::FormID actor);
bool registerPapyrus(RE::BSScript::IVirtualMachine* vm);
std::vector<RE::BSFixedString> cachedNames();

}  // namespace orm::plugin::body
