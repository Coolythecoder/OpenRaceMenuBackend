#include "GameTexture.h"
#include "GameQueue.h"
#include "NativeTints.h"
#include "Items.h"
#include "Resources.h"
#include "Presets.h"
#include "orm/MenuData.h"
#include "orm/PresetFiles.h"

#include <algorithm>
#include <atomic>
#include <format>

namespace orm::plugin {

namespace {

TexturePtr wrapSquare(graphics::Texture& image)
{
    if (!image) return {};
    // Keep the existing in-memory handoff for square 2D textures with an
    // empty engine wrapper. Never overwrite an engine-owned renderer object.
    // Rectangular images have conflicting width/height layout declarations
    // in CommonLib. Cubes also need engine-managed dimension metadata.
    if (image.slices==1 && image.width==image.height) {
        static REL::Relocation<RE::NiSourceTexture* (*)(const RE::BSFixedString&)> create{REL::RelocationID(69335, 70717)};
        static std::atomic<std::uint64_t> serial{};
        const RE::BSFixedString key(std::format("ORM_RT_{:016X}",++serial));
        TexturePtr tex{create(key)};
        if (tex && !tex->rendererTexture && tex->name==key) {
            auto* data = new RE::NiTexture::RendererData(image.width,image.height);
            data->texture = static_cast<REX::W32::ID3D11Texture2D*>(image.image);
            data->resourceView = static_cast<REX::W32::ID3D11ShaderResourceView*>(image.view);
            data->unk1C = image.mips;
            data->unk1D = image.format;
            tex->rendererTexture = reinterpret_cast<RE::BSGraphics::Texture*>(data);
            image.detach();
            return tex;
        }
    }
    return {};
}

TexturePtr gameTexture(graphics::Texture&& image)
{
    if (!image) return {};
    if (auto wrapped=wrapSquare(image)) return wrapped;
    auto* renderer=RE::BSGraphics::Renderer::GetSingleton();
    if (!renderer) return {};
    std::string dds;
    {
        RenderLock guard(*renderer);
        dds=graphics::captureTextureDDS(image.view);
    }
    TexturePtr loaded;
    const bool valid=files::withDyeTexture(gameRoot(),dds,[&](const std::string& path) {
        RE::NiPointer<RE::BSShaderTextureSet> set{RE::BSShaderTextureSet::Create()};
        if (!set) return false;
        const auto slot=image.slices==6 ? RE::BSTextureSet::Texture::kEnvironment : RE::BSTextureSet::Texture::kDiffuse;
        set->SetTexturePath(slot,path.c_str());
        set->SetTexture(slot,loaded);
        if (!loaded || !loaded->rendererTexture || loaded->name.empty() ||
            !lower(loaded->name.c_str()).ends_with(lower(path.substr(path.find_last_of('\\')+1)))) return false;
        return graphics::matchesTexture(image,loaded->rendererTexture->resourceView);
    });
    return valid ? loaded : TexturePtr{};
}

} // namespace

TexturePtr sourceTexture(const std::string& path)
{
    if (path.empty() || !menu::texture(path)) return {};
    RE::NiPointer<RE::NiTexture> texture;
    RE::BSShaderManager::GetTexture(path.c_str(),true,texture,false);
    auto* src = texture ? netimmerse_cast<RE::NiSourceTexture*>(texture.get()) : nullptr;
    return TexturePtr{src};
}

TexturePtr faceTintTexture(const std::string& path)
{
    // Project Legacy can rebind the same named character during one game.
    // A filename-only texture cache would reuse the previous face. Keep
    // the real path in the preset and give this shader a private image.
    auto key=lower(path);
    std::ranges::replace(key,'\\','/');
    if (key.starts_with("textures/chargen/exported/") && isGameThread()) {
        auto* renderer=RE::BSGraphics::Renderer::GetSingleton();
        if (renderer) {
            if (auto bytes=files::readTint(gameRoot(),path)) {
                graphics::Texture image;
                {
                    RenderLock guard(*renderer);
                    image=graphics::uploadTint(renderer->GetRuntimeData().forwarder,*bytes);
                }
                if (auto wrapped=wrapSquare(image)) return wrapped;
            }
        }
    }
    return sourceTexture(path);
}

namespace items {
namespace {

using Material = RE::BSLightingShaderMaterialBase;
using Feature = RE::BSShaderMaterial::Feature;
struct Cache {
    std::mutex mutex;
    std::uint64_t revision{};
    std::size_t bytes{};
    std::map<std::string,std::shared_ptr<const std::string>> effects;
    dyes::TexturePool<TexturePtr> sources;
};

Cache& cacheData()
{
    // Engine refcounts are only valid during a game session. State::revert
    // releases the cache and no process-exit destructor touches game objects.
    static auto* shared = new Cache;
    return *shared;
}

using Effect=std::shared_ptr<const std::string>;
Effect effect(std::string_view name)
{
    if (!graphics::effectName(name)) return {};
    const std::string key(name);
    auto& pool=cacheData();
    std::uint64_t revision;
    {
        std::scoped_lock lock(pool.mutex);
        if (auto it=pool.effects.find(key);it!=pool.effects.end()) return it->second;
        revision=pool.revision;
    }
    // Read exclusively via the game's resources. No includes, filesystem
    // searches, unbounded sources or native libraries are accepted.
    constexpr auto root="SKSE\\Plugins\\NiOverride\\Shaders\\";
    Effect result;
    bool present=false;
    for (bool binary:{true,false}) {
        const auto path=std::string(root)+(binary?"Compiled\\Effects\\":"Effects\\")+key+(binary?".cso":".fx");
        auto raw=resource(path,1024*1024);
        if (!raw) continue;
        present=true;
        auto code=graphics::effectCode(key,*raw,binary);
        if (!code.empty()) {
            result=std::make_shared<const std::string>(std::move(code));
            break;
        }
    }
    if (present && !result) {
        static std::atomic<unsigned> warnings{};
        if (warnings++<8) SKSE::log::warn("Rejected incompatible tint effect {}",key);
    }
    std::scoped_lock lock(pool.mutex);
    const auto bytes=result ? result->size() : 0;
    if (pool.revision==revision && pool.effects.size()<128 && pool.bytes+bytes<=8*1024*1024 &&
        pool.effects.emplace(key,result).second) pool.bytes+=bytes;
    return result;
}

TexturePtr load(const std::string& path)
{
    auto& pool = cacheData();
    dyes::TexturePool<TexturePtr>::Ticket ticket{};
    {
        std::scoped_lock guard(pool.mutex);
        if (auto cached = pool.sources.lookup(path,ticket)) return cached;
    }
    auto tex = sourceTexture(path);
    if (tex && tex->rendererTexture && tex->rendererTexture->resourceView) {
        const auto bytes=graphics::storage(tex->rendererTexture->resourceView);
        std::scoped_lock guard(pool.mutex);
        pool.sources.publish(ticket,path,tex,bytes);
    }
    return tex;
}

using Slot=RE::BSTextureSet::Texture;
struct Channel {
    TexturePtr* texture{};
    Slot source{};
};

// NiOverride layer numbers describe shader roles. The engine's texture
// set numbers are different for glow, height, environment and mask.
Channel destination(Material& mat, int index)
{
    const auto feature=mat.GetFeature();
    switch (index) {
    case 0: return {&mat.diffuseTexture,Slot::kDiffuse};
    case 1: return {&mat.normalTexture,Slot::kNormal};
    case 2:
        if (feature==Feature::kFaceGen)
            return {&static_cast<RE::BSLightingShaderMaterialFacegen&>(mat).subsurfaceTexture,Slot::kSubsurfaceTint};
        if (feature==Feature::kGlowMap)
            return {&static_cast<RE::BSLightingShaderMaterialGlowmap&>(mat).glowTexture,Slot::kGlowMap};
        return {&mat.rimSoftLightingTexture,Slot::kGlowMap};
    case 3:
        if (feature==Feature::kFaceGen)
            return {&static_cast<RE::BSLightingShaderMaterialFacegen&>(mat).detailTexture,Slot::kDetailMap};
        if (feature==Feature::kParallax)
            return {&static_cast<RE::BSLightingShaderMaterialParallax&>(mat).heightTexture,Slot::kHeight};
        if (feature==Feature::kParallaxOcc)
            return {&static_cast<RE::BSLightingShaderMaterialParallaxOcc&>(mat).heightTexture,Slot::kHeight};
        break;
    case 4:
    case 5: {
        const auto environment=[&](auto& m) -> Channel {
            return index==4 ? Channel{&m.envTexture,Slot::kEnvironment} :
                Channel{&m.envMaskTexture,Slot::kEnvironmentMask};
        };
        if (feature==Feature::kEye) return environment(static_cast<RE::BSLightingShaderMaterialEye&>(mat));
        if (feature==Feature::kEnvironmentMap) return environment(static_cast<RE::BSLightingShaderMaterialEnvmap&>(mat));
        if (feature==Feature::kMultilayerParallax)
            return environment(static_cast<RE::BSLightingShaderMaterialMultiLayerParallax&>(mat));
        break;
    }
    case 6:
        if (feature==Feature::kFaceGen)
            return {&static_cast<RE::BSLightingShaderMaterialFacegen&>(mat).tintTexture,Slot::kMultilayer};
        if (feature==Feature::kMultilayerParallax)
            return {&static_cast<RE::BSLightingShaderMaterialMultiLayerParallax&>(mat).layerTexture,Slot::kMultilayer};
        break;
    case 7: return {&mat.specularBackLightingTexture,Slot::kSpecular};
    }
    return {};
}

void* view(const TexturePtr& texture)
{
    if (!texture || !texture->rendererTexture) return nullptr;
    return texture->rendererTexture->resourceView;
}

}  // namespace

TexturePtr textureFor(Material& material,int index)
{
    auto* result = destination(material,index).texture;
    return result ? *result : TexturePtr{};
}

std::string texturePath(Material& material,int index)
{
    auto [target,source]=destination(material,index);
    auto* path=target && material.textureSet ? material.textureSet->GetTexturePath(source) : nullptr;
    if (path && *path) return path;
    if (target && *target && !(*target)->name.empty() && menu::texture((*target)->name.c_str()))
        return (*target)->name.c_str();
    return {};
}

void resetEffects()
{
    auto& pool=cacheData();
    std::scoped_lock guard(pool.mutex);
    ++pool.revision;
    pool.effects.clear();
    pool.bytes=0;
}

namespace {
void updateCache(bool enable, dyes::TextureUse owner, bool reverting)
{
    auto& pool=cacheData();
    std::optional<dyes::TexturePool<TexturePtr>::Table> retired;
    {
        std::scoped_lock guard(pool.mutex);
        if (reverting) retired=pool.sources.revert();
        else retired=pool.sources.set(owner,enable);
        if (!retired) return;
        ++pool.revision;
        pool.effects.clear();
        pool.bytes=0;
    }
    if (!retired->empty() && !isGameThread()) {
        // A cancelled job also drops its captures on a game-thread drain.
        postGame([keep=std::move(*retired)]() mutable {keep.clear();});
    }
}
} // namespace

void cache(bool enable,dyes::TextureUse owner)
{
    updateCache(enable,owner,false);
}

void resetCache()
{
    updateCache(false,dyes::TextureUse::client,true);
}

std::uint32_t render(RE::BSLightingShaderProperty& light, const dyes::Masks& masks)
{
    return renderSlots(light,masks,{}).ready;
}

interop::TintPublication renderSlots(RE::BSLightingShaderProperty& light,const dyes::Masks& masks,
    const PreviousTints& previous)
{
    auto* renderer = RE::BSGraphics::Renderer::GetSingleton();
    if (!light.material || masks.empty()) return {};
    auto& material=*static_cast<Material*>(light.material);
    const auto reuse=[&](int slot) {
        if (!previous.images || !previous.property || !previous.property->material) return false;
        auto& old=*static_cast<Material*>(previous.property->material);
        if (&old==&material || old.GetFeature()!=material.GetFeature()) return false;
        auto* target=destination(material,slot).texture;
        const auto& image=(*previous.images)[slot];
        if (!target || !view(image) || textureFor(old,slot).get()!=image.get() ||
            texturePath(old,slot)!=texturePath(material,slot)) return false;
        *target=image;
        return true;
    };
    const auto paint=[&](int slot) {
        auto [target,source] = destination(material,slot);
        if (!renderer || !target) return false;
        auto src = *target;
        if (!view(src) && material.textureSet) {
            auto* path = material.textureSet->GetTexturePath(source);
            if (path && *path) src = load(path);
        }
        if (!view(src)) return false;
        std::vector<TexturePtr> hold;
        std::vector<Effect> effects;
        std::vector<graphics::Layer> layers;
        for (auto& [key,mask] : masks) {
            if (key.first != slot || !(mask.argb >> 24)) continue;
            void* srv{};
            if (mask.type != 2) {
                hold.push_back(load(mask.path));
                srv = view(hold.back());
                if (!srv) {
                    // Avoid replacing a working output with a partial stack.
                    if (previous.rendered&(1U<<slot)) return false;
                    continue;
                }
            }
            auto shader=effect(mask.blend);
            layers.push_back({srv,mask.argb,mask.type,dyes::blendMode(mask.blend),
                shader ? std::string_view(*shader) : std::string_view{}});
            if (shader) effects.push_back(std::move(shader));
        }
        if (layers.empty()) return false;
        graphics::Texture result;
        {
            RenderLock guard(*renderer);
            result = graphics::composite(view(src),layers);
        }
        if (result && ((slot==4)!=(result.slices==6))) return false;
        if (auto tex = gameTexture(std::move(result))) {
            *target = std::move(tex);
            return true;
        } else {
            static std::atomic<unsigned> failures{};
            if (failures++ < 5) SKSE::log::warn("Dye composition failed for slot {}",slot);
        }
        return false;
    };
    const auto updated=interop::publishSlots(interop::updateSlots(masks,3),previous.rendered,
        previous.unchanged,reuse,paint);
    if (updated.active() && material.GetFeature()==Feature::kHairTint) {
        static_cast<RE::BSLightingShaderMaterialHairTint&>(material).tintColor={0.5F,0.5F,0.5F};
        if (!light.GetExtraData("NO_TINT")) {
            const RE::NiPointer<RE::NiBooleanExtraData> flag{RE::NiBooleanExtraData::Create("NO_TINT",true)};
            if (flag) light.AddExtraData(flag.get());
        }
    }
    return updated;
}

}  // namespace items
}  // namespace orm::plugin
