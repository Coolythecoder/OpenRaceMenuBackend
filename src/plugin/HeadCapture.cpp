#include "GameQueue.h"
#include "Configuration.h"
#include "HeadCapture.h"
#include "FaceRuntime.h"
#include "State.h"
#include "Visuals.h"
#include "Presets.h"
#include "Resources.h"
#include "orm/HeadFiles.h"
#include "orm/PresetFiles.h"
#include "orm/MenuData.h"

#include <cmath>

namespace orm::plugin {
namespace {

using namespace sculpt;
using PartType = RE::BGSHeadPart::HeadPartType;
using Feature = RE::BSShaderMaterial::Feature;

bool geometry(HeadCapture& snapshot,const HeadMesh& source,RE::BSGraphics::Renderer& renderer,Surface& model)
{
    const auto* path = source.part->GetModel();
    if (!path || !*path) return false;
    const auto key = face::pathKey(path);
    if (!key.ends_with(".nif")) return false;
    const std::string name = source.shape->name.c_str();

    // A Scaleform callback can run while equipment and FaceGen are replacing
    // renderer buffers. Never walk live skin bones, index lists or packed
    // vertex buffers here. FOD is the same neutral, per-character array to
    // which we apply edits. Topology, UVs and the bind pose come from the NIF.
    std::vector<Vec3> neutral;
    std::size_t count{};
    {
        RenderLock guard(renderer);
        if (auto* shape = source.shape->AsTriShape()) count = shape->GetTrishapeRuntimeData().vertexCount;
        if (const auto& fod = source.positions) {
            if (!fod->vertexData || !fod->vertexCount || fod->vertexCount > 65535 ||
                fod->vertexCount > fod->modelVertexCount || (count && count != fod->vertexCount)) return false;
            neutral.reserve(fod->vertexCount);
            for (unsigned i=0; i<fod->vertexCount; ++i) {
                const auto& v = fod->vertexData[i];
                neutral.push_back({v.x,v.y,v.z});
            }
        }
    }
    // Hold a bounded copy of the actual template used to establish vertex
    // order. A later resource change must not silently change the exported rig.
    const auto found=snapshot.templates.find(key);
    std::optional<std::string> loaded;
    if (found==snapshot.templates.end()) {
        loaded=resource("meshes\\"+key,128*1024*1024);
        if (!loaded) return false;
    }
    const auto& bytes=loaded ? *loaded : found->second;
    auto part=head::capture(bytes,name,count,neutral);
    if (!part) return false;
    if (loaded && snapshot.templateBytes+loaded->size()<=64*1024*1024) {
        snapshot.templateBytes+=loaded->size();
        snapshot.templates.emplace(key,std::move(*loaded));
    }
    model = std::move(*part);
    model.model = path;
    model.host = source.host;
    model.part = source.part->GetFormID();
    model.primary = source.part->type == PartType::kFace;
    model.locked = !model.primary;
    model.visible = !(source.part->type == PartType::kHair && source.part->IsExtraPart());
    model.morphable = !neutral.empty() && !model.host.empty();
    constexpr std::uint32_t colors[]{0xffc2ddff,0xffa9e5d1,0xffefb869,0xffc2a5fa,0xfff2df9a,0xff80dbe4,0xfff6938b};
    model.wireColor = colors[source.part->type.underlying()%std::size(colors)];
    return true;
}

void material(HeadCapture& out,const HeadMesh& source,bool primary)
{
    auto& p = out.paints.emplace_back();
    auto& paths = out.textures.emplace_back();
    auto& live=out.materials.emplace_back();
    auto* light = visuals::shader::lighting(source.shape.get());
    if (!light) return;
    auto* mat = static_cast<RE::BSLightingShaderMaterialBase*>(light->material);
    const auto hold = [&](const TexturePtr& texture) -> void* {
        if (!texture || !texture->rendererTexture) return nullptr;
        out.sources.push_back(texture);
        return texture->rendererTexture->resourceView;
    };
    if (auto* set = mat->textureSet.get()) {
        for (std::size_t slot=0; slot<RE::BSTextureSet::Textures::kUsedTotal; ++slot) {
            auto* file = set->GetTexturePath(static_cast<RE::BSTextureSet::Texture>(slot));
            if (file && *file && menu::texture(file)) paths[slot] = file;
        }
    }
    p.diffuse = hold(mat->diffuseTexture);
    if (std::isfinite(mat->materialAlpha)) {
        p.opacity=std::clamp(mat->materialAlpha,0.F,1.F);
        live.opacity=p.opacity;
    }
    const auto& spec=mat->specularColor;
    live.specular=head::Material::Specular{{spec.red,spec.green,spec.blue},mat->specularColorScale,mat->specularPower};
    if (auto& alpha = source.shape->GetGeometryRuntimeData().alphaProperty) {
        live.alpha=head::Material::Alpha{alpha->alphaFlags,alpha->alphaThreshold};
        if (alpha->GetAlphaTesting()) p.alphaCutoff = float(alpha->alphaThreshold)/255;
        p.blending = alpha->GetAlphaBlending();
    }
    const auto color = [&](const RE::NiColor& c) {
        p.tint = {c.red,c.green,c.blue};
        live.tint=Vec3{c.red,c.green,c.blue};
    };
    switch (mat->GetFeature()) {
    case Feature::kFaceGen: {
        auto& tint = static_cast<RE::BSLightingShaderMaterialFacegen*>(mat)->tintTexture;
        p.tintMap = hold(tint);
        if (primary) out.faceTint = tint;
        break;
    }
    case Feature::kFaceGenRGBTint: color(static_cast<RE::BSLightingShaderMaterialFacegenTint*>(mat)->tintColor); break;
    case Feature::kHairTint: color(static_cast<RE::BSLightingShaderMaterialHairTint*>(mat)->tintColor); break;
    default: break;
    }
}

HeadIdentity identify(RE::Actor& actor,const std::vector<HeadMesh>& parts)
{
    auto* npc=actor.GetActorBase();
    if (!npc || actor.IsDeleted() || npc->IsDeleted()) return {};
    HeadIdentity id{actor.GetFormID(),npc->GetFormID(),npc->race ? npc->race->GetFormID() : 0,
        subject(actor).female,stateGeneration(),actor.IsPlayerRef() ? playerPresetRevision() : 0,{}};
    for (const auto& part:parts) {
        auto* model=part.part->GetModel();
        auto* tri=part.shape->AsTriShape();
        const std::size_t vertices=part.positions ? part.positions->vertexCount :
            tri ? tri->GetTrishapeRuntimeData().vertexCount : 0;
        id.parts.push_back({part.part->GetFormID(),part.shape->name.c_str(),model ? model : "",part.host,
            reinterpret_cast<std::uintptr_t>(part.shape.get()),reinterpret_cast<std::uintptr_t>(part.positions.get()),
            vertices});
    }
    return id;
}
}  // namespace

HeadIdentity HeadIdentity::read(RE::Actor& target)
{
    auto* renderer=RE::BSGraphics::Renderer::GetSingleton();
    if (!renderer) return {};
    RenderLock guard(*renderer);
    return identify(target,headMeshes(target));
}

bool HeadIdentity::current(RE::Actor& target) const
{
    return actor && generation==stateGeneration() && !parts.empty() && *this==read(target);
}

bool HeadCapture::captureTint(RE::Actor& target)
{
    // SaveCharacter needs the rendered face tint without a head export.
    // Missing TRI data or an unavailable rig must not block this read.
    auto* renderer=RE::BSGraphics::Renderer::GetSingleton();
    if (!renderer || owner.actor) return false;
    RenderLock guard(*renderer);
    auto parts=headMeshes(target);
    owner=identify(target,parts);
    if (!owner.actor) return false;
    for (const auto& part:parts) {
        if (part.part->type!=PartType::kFace) continue;
        auto* light=visuals::shader::lighting(part.shape.get());
        if (!light || !light->material || light->material->GetFeature()!=Feature::kFaceGen) continue;
        const auto& tint=static_cast<RE::BSLightingShaderMaterialFacegen*>(light->material)->tintTexture;
        if (!tint || !tint->rendererTexture) continue;
        faceTint=tint;
        return true;
    }
    return false;
}

bool HeadCapture::capture(RE::Actor& target)
{
    auto* npc = target.GetActorBase();
    auto* renderer = RE::BSGraphics::Renderer::GetSingleton();
    if (!npc || !renderer || !editor.meshes().empty()) return false;
    const auto actor=target.GetFormID();
    const auto before=target.IsPlayerRef() ? playerPresetRevision() : 0;
    const auto world=stateGeneration();
    const auto look = actorLook(target);
    SKSE::log::info("Head capture: resolving parts for {:08X}",actor);
    std::vector<HeadMesh> parts;
    {
        RenderLock guard(*renderer);
        parts = headMeshes(target);
        owner=identify(target,parts);
        if (!owner.actor || owner.preset!=before || owner.generation!=world) return false;
    }
    SKSE::log::info("Head capture: {} live parts",parts.size());
    auto expected=parts.size();
    std::ranges::stable_sort(parts,[](const HeadMesh& a,const HeadMesh& b) {
        return (a.part->type == PartType::kFace) > (b.part->type == PartType::kFace);
    });
    for (const auto& part : parts) {
        Surface model;
        SKSE::log::info("Head capture: reading {:08X} {}",part.part->GetFormID(),part.shape->name.c_str());
        try {
            if (!geometry(*this,part,*renderer,model)) {
                SKSE::log::warn("Skipped missing or mismatched head geometry {}",part.shape->name.c_str());
                continue;
            }
        } catch (const std::exception& ex) {
            SKSE::log::warn("Skipped head part {:08X}: {}",part.part->GetFormID(),ex.what());
            continue;
        }
        // SMP hair registers invisible collision geometry as extra Misc
        // head parts. Keep it in the full owner identity for stale checks,
        // but never submit it to the opaque fallback or the FaceGen writer.
        bool liveShader;
        {
            RenderLock guard(*renderer);
            liveShader=part.shape->GetGeometryRuntimeData().shaderProperty.get()!=nullptr;
        }
        if (model.physicsHelper(part.part->IsExtraPart(),liveShader)) {
            SKSE::log::info("Head capture: omitted shaderless physics helper {:08X} {} ({} vertices)",
                model.part,model.name,model.points.size());
            --expected;
            continue;
        }
        const auto* initial = face::findSculpt(look,part.host);
        const auto primary = model.primary;
        if (initial && ((initial->vertices && initial->vertices != model.points.size()) ||
            (!initial->offsets.empty() && initial->offsets.rbegin()->first >= model.points.size()))) initial = nullptr;
        if (!editor.add(std::move(model),initial)) continue;
        if (part.part->type==PartType::kEyes && !part.part->IsExtraPart())
            eyes=static_cast<Index>(editor.meshes().size()-1);
        SKSE::log::info("Head capture: material for {:08X} ({} vertices, editable {})",part.part->GetFormID(),
            editor.meshes().back().surface.points.size(),editor.meshes().back().surface.morphable);
        RenderLock guard(*renderer);
        material(*this,part,primary);
    }
    complete=editor.meshes().size()==expected && expected!=0 && editor.meshes().front().surface.primary;
    editor.frame();
    return !editor.meshes().empty() && current(target);
}

bool HeadCapture::current(RE::Actor& target) const {return owner.current(target);}

bool HeadCapture::publish(RE::Actor& target)
{
    if (!editor.pending()) return true;
    auto batch=editor.prepare();
    if (!current(target)) return false;
    if (!editCurrent({owner.actor,owner.female},owner.generation,owner.preset,
        [&](AppearanceData& data) {return editor.publish(batch,data);})) return false;
    if (isGameThread()) {
        applyFaceChanges(target,actorLook(target));
    } else {
        // Movie playback can run on a separate thread. Commit offsets to
        // the store immediately, but issue live geometry work on the game task.
        postGame([id=owner,handle=target.GetHandle()] {
            try {
                if (auto actor=handle.get();actor && id.current(*actor)) applyFaceChanges(*actor,actorLook(*actor));
            } catch (const std::exception& ex) {
                SKSE::log::warn("Sculpt model update failed: {}",ex.what());
            }
        });
    }
    return true;
}

std::string HeadCapture::faceDDS() const
{
    auto* renderer = RE::BSGraphics::Renderer::GetSingleton();
    if (!renderer || !faceTint || !faceTint->rendererTexture) {
        SKSE::log::warn("Cannot export a head without the actor's rendered face tint");
        return {};
    }
    RenderLock lock(*renderer);
    auto* tint = faceTint->rendererTexture;
    return graphics::captureDDS(tint->resourceView,tint->texture);
}

std::string HeadCapture::encodeNif(std::string tintPath) const
{
    std::ranges::replace(tintPath,'/','\\');
    if (!complete) throw std::invalid_argument("Missing head geometry. Export skipped to avoid an incomplete face");
    return head::encode(editor,textures,[this](std::string_view path)->std::optional<std::string> {
        const auto key=face::pathKey(path);
        if (auto it=templates.find(key);it!=templates.end()) return it->second;
        return resource("meshes\\"+key,128*1024*1024);
    },tintPath,config().face.exportSkinToBone,head::Binding::requireTemplate,materials);
}

bool HeadCapture::exportFiles(RE::Actor& target,std::string_view stem) const
try {
    if (!current(target)) return false;
    const auto dds = faceDDS();
    if (dds.empty() || !graphics::validTint(dds)) {
        SKSE::log::warn("Head export could not capture the face tint");
        return false;
    }
    const auto nif = encodeNif(std::string(stem)+".dds");
    if (!current(target)) return false;
    if (!writeHeadFiles(gameRoot(),stem,nif,dds)) {
        SKSE::log::warn("The head export path is invalid or locked");
        return false;
    }
    SKSE::log::info("Exported {} head parts and face tint for {:08X}",editor.meshes().size(),owner.actor);
    return true;
} catch (const std::exception& ex) {
    SKSE::log::error("Head export failed: {}",ex.what());
    return false;
}

}  // namespace orm::plugin
