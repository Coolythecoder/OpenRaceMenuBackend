#pragma once

#include "orm/Face.h"
#include <RE/Skyrim.h>

namespace orm::face {struct LoadReport;}

namespace orm::plugin {

struct HeadMesh {
    RE::BGSHeadPart* part;
    RE::NiPointer<RE::BSGeometry> shape;
    RE::NiPointer<RE::BSFaceGenBaseMorphExtraData> positions;
    std::string host;
};

void loadFaceAssets();
void prepareHeadPartLists();
void beginFaceSession();
std::string sculptHostName(RE::BGSHeadPart& part);
std::vector<HeadMesh> headMeshes(RE::Actor& actor);
enum class FacePass { normal, opening, retry, loaded, verify };
// During editor entry or retry, false means a contributing part is missing.
bool applyFaceChanges(RE::Actor& actor, const AppearanceData& data, bool includeHair=true,
                      FacePass pass=FacePass::normal,face::LoadReport* report=nullptr);
void releaseFace(RE::FormID id);
void applyHair(RE::Actor& actor, std::uint32_t rgb,bool selectCustom=false);
std::optional<face::SliderInfo> faceSliderInfo(RE::TESNPC& npc, std::string_view callback,
    std::vector<RE::BGSHeadPart*>& parts);
std::vector<std::string> faceSliders(RE::Actor& actor);
bool setFaceSlider(RE::Actor& actor, std::string_view callback, float value);

}  // namespace orm::plugin
