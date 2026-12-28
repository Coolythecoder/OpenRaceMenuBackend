#include "Visuals.h"
#include "Resources.h"
#include "GameTexture.h"
#include "GameQueue.h"
#include <array>
#include "orm/MenuData.h"
#include "orm/ControllerChain.h"
#include "orm/ShaderBinding.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <type_traits>

namespace orm::plugin::visuals::shader {
namespace {

using Lighting = RE::BSLightingShaderProperty;
using Feature = RE::BSShaderMaterial::Feature;
using Material = RE::BSLightingShaderMaterialBase;
using Environment = RE::BSLightingShaderMaterialEnvmap;
using Eye = RE::BSLightingShaderMaterialEye;
using Snow = RE::BSLightingShaderMaterialSnow;
using Occlusion = RE::BSLightingShaderMaterialParallaxOcc;
using Multilayer = RE::BSLightingShaderMaterialMultiLayerParallax;
using Tint = RE::BSLightingShaderMaterialFacegenTint;
using Hair = RE::BSLightingShaderMaterialHairTint;
using Flag = RE::BSShaderProperty::EShaderPropertyFlag8;
using Slot = RE::BSTextureSet::Texture;

RE::NiColor color(std::int32_t rgb)
{
    const auto c = static_cast<std::uint32_t>(rgb);
    return {float((c >> 16) & 255) / 255, float((c >> 8) & 255) / 255, float(c & 255) / 255};
}

RE::NiColor* allocateColor(const RE::NiColor& value = {})
{
    auto* slot = RE::malloc<RE::NiColor>();
    return slot ? std::construct_at(slot, value) : nullptr;
}

std::int32_t packed(const RE::NiColor& c)
{
    auto channel = [](float n) { return std::isfinite(n) ? static_cast<std::int32_t>(std::clamp(n,0.0F,1.0F)*255) : 0; };
    return (channel(c.red) << 16) | (channel(c.green) << 8) | channel(c.blue);
}

void updateEffect(RE::BSEffectShaderMaterial& material,OverlayTrack::Field field,
    const OverlayTrack::Values& sample)
{
    using Field=OverlayTrack::Field;
    switch (field) {
    case Field::emit: material.baseColorScale=sample[0]; break;
    case Field::startAngle: material.falloffStartAngle=sample[0]; break;
    case Field::stopAngle: material.falloffStopAngle=sample[0]; break;
    case Field::startOpacity: material.falloffStartOpacity=sample[0]; break;
    case Field::stopOpacity: material.falloffStopOpacity=sample[0]; break;
    case Field::alpha: material.baseColor.alpha=sample[0]; break;
    case Field::emissive:
        material.baseColor={sample[0],sample[1],sample[2],material.baseColor.alpha};
        break;
    case Field::uOffset: for (auto& uv:material.texCoordOffset) uv.x=sample[0]; break;
    case Field::uScale: for (auto& uv:material.texCoordScale) uv.x=sample[0]; break;
    case Field::vOffset: for (auto& uv:material.texCoordOffset) uv.y=sample[0]; break;
    case Field::vScale: for (auto& uv:material.texCoordScale) uv.y=sample[0]; break;
    default: break;
    }
}

// Each channel has an independent engine clock, pause state and target.
class OverlayController final : public RE::NiTimeController {
public:
    explicit OverlayController(const OverlayTrack& track) : track_(track)
    {
        flags=static_cast<RE::NiTimeController::Flag>(track.flags&0xdfU);
        frequency=track.frequency;
        phase=track.phase;
        loKeyTime=track.start;
        hiKeyTime=track.stop;
    }
    bool IsStreamable() const override {return false;}
    bool TargetIsRequiredType() const override
    {
        return target && (netimmerse_cast<Lighting*>(target) || netimmerse_cast<RE::BSEffectShaderProperty*>(target));
    }
    void Update(float time) override
    {
        if (!flags.any(RE::NiTimeController::Flag::kActive) || !target || !std::isfinite(time)) return;
        const auto value=track_.update(ComputeScaledTime(time));
        if (!value) return;
        const auto& sample=*value;
        if (auto* effect=netimmerse_cast<RE::BSEffectShaderProperty*>(target)) {
            if (auto* material=effect->GetMaterial()) updateEffect(*material,track_.field,sample);
            return;
        }
        auto* light=netimmerse_cast<Lighting*>(target);
        if (!light || !light->material) return;
        auto& material=*static_cast<Material*>(light->material);
        using Field=OverlayTrack::Field;
        switch (track_.field) {
        case Field::alpha: light->SetMaterialAlpha(sample[0]); break;
        case Field::refraction: material.refractionPower=sample[0]; break;
        case Field::gloss: material.specularPower=sample[0]; break;
        case Field::environmentScale:
            if (material.GetFeature()==Feature::kEnvironmentMap)
                static_cast<Environment&>(material).envMapScale=sample[0];
            break;
        case Field::strength: material.specularColorScale=sample[0]; break;
        case Field::emit: light->emissiveMult=sample[0]; break;
        case Field::uOffset: for (auto& uv:material.texCoordOffset) uv.x=sample[0]; break;
        case Field::uScale: for (auto& uv:material.texCoordScale) uv.x=sample[0]; break;
        case Field::vOffset: for (auto& uv:material.texCoordOffset) uv.y=sample[0]; break;
        case Field::vScale: for (auto& uv:material.texCoordScale) uv.y=sample[0]; break;
        case Field::specular: material.specularColor=RE::NiColor{sample[0],sample[1],sample[2]}; break;
        case Field::emissive:
            if (light->emissiveColor) *light->emissiveColor=RE::NiColor{sample[0],sample[1],sample[2]};
            break;
        default: break;
        }
    }
    RE::NiObject* CreateClone(RE::NiCloningProcess&) override
    {
        auto* copy=new OverlayController(track_);
        copy->flags=flags;
        copy->frequency=frequency;
        copy->phase=phase;
        copy->loKeyTime=loKeyTime;
        copy->hiKeyTime=hiKeyTime;
        return copy;
    }
private:
    OverlayTrack track_;
};

// Only load bounded anonymous properties written by our own serializer.
// Keep the root alive after the engine releases its stream and link table.
RE::NiPointer<RE::BSShaderProperty> loadPrivateShader(std::string& bytes,std::size_t maxBlocks)
{
    if (!isGameThread() || bytes.empty() || bytes.size()>16384 || !maxBlocks || maxBlocks>258) return {};
    using Stream=RE::NiStream;
    static REL::Relocation<Stream* (*)(Stream*)> create{REL::RelocationID(68971, 70324)};
    static REL::Relocation<void (*)(Stream*)> destroy{REL::RelocationID(68972, 70325)};
    alignas(Stream) std::array<std::byte,sizeof(Stream)> storage{};
    const auto release=[](Stream* stream){destroy(stream);};
    const std::unique_ptr<Stream,decltype(release)> stream(create(reinterpret_cast<Stream*>(storage.data())),release);
    if (!stream || !stream->Load2(bytes.data(),bytes.size()) || stream->topObjects.size()!=1 ||
        stream->objects.size()>maxBlocks) return {};
    auto* root=netimmerse_cast<RE::BSShaderProperty*>(stream->topObjects[0].get());
    return RE::NiPointer<RE::BSShaderProperty>{root};
}

bool overlayControllers(RE::BSShaderProperty& dest,const OverlayStyle& style)
{
    using Pointer=RE::NiPointer<RE::NiTimeController>;
    RE::NiPointer<RE::BSShaderProperty> managed;
    const auto count=std::ranges::count_if(style.tracks,[](const auto& t){return t.blend.has_value();});
    if (count) {
        auto bytes=managedProperty(style);
        const bool effect=style.effect.has_value();
        managed=loadPrivateShader(bytes,(effect ? 1U : 2U)+2U*static_cast<std::size_t>(count));
        if (!managed || !managed->controllers || !dest.material) return false;
        if (effect) {
            if (!netimmerse_cast<RE::BSEffectShaderProperty*>(managed.get()) ||
                !netimmerse_cast<RE::BSEffectShaderProperty*>(&dest)) return false;
        } else if (!netimmerse_cast<Lighting*>(managed.get()) || !netimmerse_cast<Lighting*>(&dest)) return false;
    }
    const auto accept=[&](RE::NiTimeController& node,const OverlayTrack& track) {
        if (!node.flags.any(RE::NiTimeController::Flag::kManagerControlled) ||
            !node.TargetIsRequiredType() || node.frequency!=track.frequency || node.phase!=track.phase ||
            node.loKeyTime!=track.start || node.hiKeyTime!=track.stop) return false;
        if (track.field==OverlayTrack::Field::environmentScale &&
            dest.material->GetFeature()!=Feature::kEnvironmentMap) return false;
        auto* ctl=netimmerse_cast<RE::NiInterpController*>(&node);
        auto* interp=ctl && ctl->GetInterpolatorCount()==1 ? ctl->GetInterpolator() : nullptr;
        const auto* type=interp ? interp->GetRTTI() : nullptr;
        if (!type || !type->GetName()) return false;
        const bool color=track.field==OverlayTrack::Field::specular || track.field==OverlayTrack::Field::emissive;
        return std::string_view(type->GetName())==(color ? "NiBlendPoint3Interpolator" : "NiBlendFloatInterpolator");
    };
    return installControllers(dest,managed.get(),style.tracks,accept,[](const OverlayTrack& t) {
        return Pointer{new OverlayController(t)};
    });
}

bool controllers(RE::BSShaderProperty& dest,RE::BSShaderProperty& original,const OverlayStyle* style)
{
    if (&dest==&original) return false;
    if (style) return overlayControllers(dest,*style);
    // Controller values belong to the shader property. Retargeting an
    // original chain would animate other actors even after restoration.
    return copyControllers(dest,original,[](RE::NiTimeController& src) {
        RE::NiPointer<RE::NiObject> object{src.Clone()};
        return RE::NiPointer<RE::NiTimeController>{
            object ? netimmerse_cast<RE::NiTimeController*>(object.get()) : nullptr};
    });
}

RE::NiTimeController* controller(RE::NiObjectNET& object, std::int16_t index)
{
    if (index<0 || index>=128) return nullptr;
    auto* c = object.GetControllers();
    while (index-- > 0 && c) c = c->GetNext();
    return c;
}

void animate(RE::NiObjectNET& object, const Property& prop)
{
    auto* c = controller(object,prop.index);
    if (!c) return;
    if (auto* number = std::get_if<float>(&prop.data)) {
        switch (prop.key) {
        case 20:
            c->Start(std::max(0.F,*number));
            if (*number<0) c->Stop();
            break;
        case 21: c->loKeyTime = *number; break;
        case 22: c->hiKeyTime = *number; break;
        case 23: c->frequency = *number; break;
        case 24: c->phase = *number; break;
        }
    } else if (auto* enabled = std::get_if<bool>(&prop.data); prop.key == 20 && enabled) {
        *enabled ? c->Start(0) : c->Stop();
    }
}

void applyEffect(RE::BSEffectShaderProperty& effect,const Properties& props)
{
    auto* material=effect.GetMaterial();
    for (const auto& p:props) {
        if (p.key==0) {
            if (const auto* argb=std::get_if<std::int32_t>(&p.data)) {
                auto rgb=color(*argb);
                material->baseColor={rgb.red,rgb.green,rgb.blue,float(std::uint32_t(*argb)>>24)/255.F};
            }
        } else if (p.key==1) {
            if (const auto* scale=std::get_if<float>(&p.data)) material->baseColorScale=*scale;
        } else if (p.key>=20 && p.key<=24) animate(effect,p);
    }
}

bool replaceEffect(Shape& shape,RE::BSEffectShaderProperty& source,const Properties& props)
{
    using Effect=RE::BSEffectShaderProperty;
    if (!source.material || std::ranges::none_of(props,[](const Property& p) {
        return p.key<=1 || (p.key>=20 && p.key<=24);
    })) return false;
    // Effects can share their property, texture objects and controller list
    // across instances. Request a private property through the engine.
    RE::NiPointer<RE::NiObject> object;
    source.CreateDeepCopy(object);
    auto* effect=object ? netimmerse_cast<Effect*>(object.get()) : nullptr;
    if (!effect || effect==&source) return false;
    effect->SetMaterial(source.material,true);
    if (!effect->material || effect->material==source.material || !controllers(*effect,source,nullptr)) return false;
    auto* material=effect->GetMaterial();
    if (!material) return false;
    applyEffect(*effect,props);
    auto& data=shape.GetGeometryRuntimeData();
    return bindShader(data.shaderProperty,data.alphaProperty,
        RE::NiPointer<RE::BSShaderProperty>{effect},data.alphaProperty,
        [&](auto* property){return property->SetupGeometry(&shape);});
}

RE::NiPointer<RE::NiAlphaProperty> blending()
{
    // Empty NiProperty base, no extra data or controllers. The engine owns
    // the intrusive object from here, including its matching heap destructor.
    auto* alpha = RE::calloc<RE::NiAlphaProperty>(1);
    if (!alpha) return {};
    RE::stl::emplace_vtable(alpha);
    using Blend = RE::NiAlphaProperty::AlphaFunction;
    alpha->SetAlphaBlending(true);
    alpha->SetSrcBlendMode(Blend::kSrcAlpha);
    alpha->SetDestBlendMode(Blend::kInvSrcAlpha);
    return RE::NiPointer<RE::NiAlphaProperty>{alpha};
}

RE::NiPointer<RE::NiAlphaProperty> overlayAlpha(const OverlayStyle& style)
{
    auto alpha=blending();
    if (!alpha) return {};
    const auto& cfg=settings();
    alpha->alphaFlags=cfg.alphaOverride ? cfg.alphaFlags : style.alphaFlags;
    alpha->alphaThreshold=cfg.alphaOverride ? cfg.alphaThreshold : style.threshold;
    return alpha;
}

RE::NiPointer<RE::BSEffectShaderProperty> loadEffect(std::string& bytes)
{
    if (bytes.size()>8192) return {};
    auto root=loadPrivateShader(bytes,1);
    auto* effect=netimmerse_cast<RE::BSEffectShaderProperty*>(root.get());
    if (!effect || !effect->material || effect->material->GetType()!=RE::BSShaderMaterial::Type::kEffect ||
        effect->controllers) return {};
    return RE::NiPointer<RE::BSEffectShaderProperty>{effect};
}

bool effectOverlay(Shape& shape,Lighting& donor,const OverlayStyle& style,const Properties& props)
{
    if (!style.effect) return false;
    auto path=style.diffuse;
    if (const auto* set=get(props,6)) {
        const auto* id=std::get_if<std::string>(&set->data);
        auto* form=id ? assetForm(*id) : nullptr;
        auto* textures=form ? form->As<RE::BGSTextureSet>() : nullptr;
        const auto* base=textures ? textures->GetTexturePath(static_cast<Slot>(0)) : nullptr;
        if (!base) return false;
        path=base;
    }
    if (const auto* diffuse=get(props,9,0)) {
        const auto* file=std::get_if<std::string>(&diffuse->data);
        if (!file) return false;
        path=*file;
    }
    if (path.empty()) path=emptyOverlay;
    auto bytes=effectProperty(style,path,donor.flags.underlying());
    auto effect=loadEffect(bytes);
    if (!effect || !controllers(*effect,donor,&style)) return false;
    auto* material=effect->GetMaterial();
    if (!material->sourceTexture) material->sourceTexture=sourceTexture(path);
    if (!material->sourceTexture) return false;
    if (!style.effect->greyscale.empty() && !material->greyscaleTexture) {
        material->greyscaleTexture=sourceTexture(style.effect->greyscale);
        if (!material->greyscaleTexture) return false;
    }
    applyEffect(*effect,props);
    auto alpha=overlayAlpha(style);
    if (!alpha) return false;
    auto& runtime=shape.GetGeometryRuntimeData();
    return bindShader(runtime.shaderProperty,runtime.alphaProperty,
        RE::NiPointer<RE::BSShaderProperty>{effect.get()},std::move(alpha),
        [&](auto* property){return property->SetupGeometry(&shape);});
}

RE::NiPointer<RE::NiAlphaProperty> setOverlay(Lighting& light,Material& material,const OverlayStyle& style)
{
    auto alpha=overlayAlpha(style);
    if (!alpha) return {};
    const auto& cfg=settings();
    if (style.shadows) {
        light.SetFlags(Flag::kReceiveShadows,style.shadows->receive);
        light.SetFlags(Flag::kCastShadows,style.shadows->cast);
    }
    // Keep the donor's vertex-alpha, model-space and skin flags.
    light.SetFlags(Flag::kZBufferWrite,style.zWrite);
    light.SetFlags(Flag::kZBufferTest,style.zTest);
    light.SetFlags(Flag::kTwoSided,style.twoSided);
    light.SetFlags(Flag::kDecal,cfg.forceDecal || style.decal);
    light.SetFlags(Flag::kSpecular,style.specularEnabled);
    light.SetFlags(Flag::kRimLighting,style.rimLight);
    light.SetFlags(Flag::kSoftLighting,style.softLight);
    light.SetFlags(Flag::kOwnEmit,style.ownEmit);
    light.SetFlags(Flag::kRefraction,style.refraction);
    material.refractionPower=style.refractionPower;
    material.textureClampMode=static_cast<std::int32_t>(style.clamp);
    // Check the actual destination feature. Key 7 can have replaced the
    // requested material with a tint material with different storage.
    switch (material.GetFeature()) {
    case Feature::kEnvironmentMap:
        static_cast<Environment&>(material).envMapScale=style.environmentScale;
        break;
    case Feature::kParallaxOcc: {
        auto& m=static_cast<Occlusion&>(material);
        m.parallaxOccMaxPasses=style.parallax.passes;
        m.parallaxOccScale=style.parallax.scale;
        break;
    }
    case Feature::kMultilayerParallax: {
        auto& m=static_cast<Multilayer&>(material);
        m.parallaxLayerThickness=style.parallax.thickness;
        m.parallaxRefractionScale=style.parallax.refraction;
        m.parallaxInnerLayerUScale=style.parallax.u;
        m.parallaxInnerLayerVScale=style.parallax.v;
        m.envmapScale=style.environmentScale;
        break;
    }
    case Feature::kMultiIndexTriShapeSnow:
        static_cast<Snow&>(material).sparkleParams={style.sparkle[0],style.sparkle[1],style.sparkle[2],style.sparkle[3]};
        break;
    case Feature::kEye: {
        auto& m=static_cast<Eye&>(material);
        m.envMapScale=style.environmentScale;
        m.eyeCenter[0]={style.leftEye[0],style.leftEye[1],style.leftEye[2]};
        m.eyeCenter[1]={style.rightEye[0],style.rightEye[1],style.rightEye[2]};
        break;
    }
    default: break;
    }
    const auto rgb=[](const auto& v){return RE::NiColor{v[0],v[1],v[2]};};
    if (style.ownEmit) {
        if (!light.emissiveColor) {
            light.emissiveColor = allocateColor();
            if (!light.emissiveColor) return {};
        }
        *light.emissiveColor = rgb(style.emissive);
    }
    light.emissiveMult=style.emit;
    material.specularColor=rgb(style.specular);
    material.specularPower=style.gloss;
    material.specularColorScale=style.strength;
    material.subSurfaceLightRolloff=style.subsurface;
    material.rimLightPower=style.rim;
    material.materialAlpha=style.alpha;
    if (material.GetFeature()==Feature::kFaceGenRGBTint) static_cast<Tint&>(material).tintColor=rgb(style.tint);
    if (material.GetFeature()==Feature::kHairTint) static_cast<Hair&>(material).tintColor=rgb(style.tint);
    for (unsigned i=0;i<2;++i) {
        material.texCoordOffset[i]={style.offset[0],style.offset[1]};
        material.texCoordScale[i]={style.scale[0],style.scale[1]};
    }
    return alpha;
}

bool setTexturePaths(Lighting& shader, Material& material, const Properties& props)
{
    RE::BSTextureSet* base = material.textureSet.get();
    bool changed{};
    if (auto* prop = get(props,6)) {
        if (auto* id = std::get_if<std::string>(&prop->data)) {
            auto* form = assetForm(*id);
            if (auto* set = form ? form->As<RE::BGSTextureSet>() : nullptr) {
                base = set;
                changed = true;
            }
        }
    }
    if (!changed && std::ranges::none_of(props, [](const auto& p) {return p.key == 9;})) return !get(props,6);
    RE::NiPointer<RE::BSShaderTextureSet> copy{RE::BSShaderTextureSet::Create()};
    if (!copy) return false;
    for (std::int16_t i = 0; i < RE::BSTextureSet::Textures::kTotal; ++i) {
        const auto slot = static_cast<Slot>(i);
        const char* path = base ? base->GetTexturePath(slot) : nullptr;
        if (const auto* prop = get(props,9,i)) {
            if (const auto* file = std::get_if<std::string>(&prop->data); file && menu::texture(*file)) {
                path = file->c_str();
                changed = true;
            }
        }
        if (path && *path) copy->SetTexturePath(slot,path);
    }
    if (changed) {
        material.ClearTextures();
        material.SetTextureSet(copy);
        using Invalidate = void (*)(Lighting*, std::uint32_t);
        static REL::Relocation<Invalidate> clear{REL::RelocationID(99865, 106510)};
        clear(&shader,0);
    }
    return changed;
}

template<class T>
bool convertMaterial(Lighting& dest,Lighting& source)
{
    auto* material=Material::CreateMaterial<T>();
    if (!material) return false;
    // CreateMaterial allocates on the thread's scrap heap. SetMaterial
    // makes an independent copy, including any retained texture objects.
    const auto release=[](T* value) {
        value->~T();
        RE::MemoryManager::GetSingleton()->GetThreadScrapHeap()->Deallocate(value);
    };
    const std::unique_ptr<T,decltype(release)> owned(material,release);
    material->CopyBaseMembers(static_cast<Material*>(source.material));
    if constexpr (std::is_same_v<T,Tint> || std::is_same_v<T,Hair>) material->tintColor={1,1,1};
    dest.SetMaterial(material,true);
    return dest.material && dest.material!=source.material && dest.material->GetFeature()==T::FEATURE;
}

bool copyMaterial(Lighting& dest,Lighting& source,bool tintOverride,const OverlayStyle* style)
{
    const auto original=source.material->GetFeature();
    auto selected=original;
    if (style) {
        using Kind=OverlayStyle::Shader;
        switch (style->selected(tintOverride)) {
        case Kind::standard: selected=Feature::kDefault; break;
        case Kind::environment: selected=Feature::kEnvironmentMap; break;
        case Kind::glow: selected=Feature::kGlowMap; break;
        case Kind::parallax: selected=Feature::kParallax; break;
        case Kind::occlusion: selected=Feature::kParallaxOcc; break;
        case Kind::multilayer: selected=Feature::kMultilayerParallax; break;
        case Kind::snow: selected=Feature::kMultiIndexTriShapeSnow; break;
        case Kind::eye: selected=Feature::kEye; break;
        case Kind::face: selected=Feature::kFaceGen; break;
        case Kind::hair: selected=Feature::kHairTint; break;
        case Kind::skin: selected=Feature::kFaceGenRGBTint; break;
        case Kind::effect: return false;
        }
    } else if (tintOverride && original!=Feature::kHairTint) {
        selected=Feature::kFaceGenRGBTint;
    }
    if (style || selected!=original) {
        dest.SetFlags(Flag::kFace,selected==Feature::kFaceGen);
        dest.SetFlags(Flag::kEnvMap,selected==Feature::kEnvironmentMap ||
            (selected==Feature::kEye && style && style->eyeEnvironment));
        dest.SetFlags(Flag::kEyeReflect,selected==Feature::kEye);
        dest.SetFlags(Flag::kGlowMap,selected==Feature::kGlowMap);
        dest.SetFlags(Flag::kParallax,selected==Feature::kParallax);
        dest.SetFlags(Flag::kParallaxOcclusion,selected==Feature::kParallaxOcc);
        dest.SetFlags(Flag::kMultiLayerParallax,selected==Feature::kMultilayerParallax);
        dest.SetFlags(Flag::kMultiIndexSnow,false);
        dest.SetFlags(Flag::kSnow,selected==Feature::kMultiIndexTriShapeSnow ||
            (selected==Feature::kDefault && style && style->snow));
        dest.SetFlags(Flag::kFaceGenRGBTint,selected==Feature::kFaceGenRGBTint);
        dest.SetFlags(Flag::kHairTint,selected==Feature::kHairTint);
    }
    if (selected==original) {
        dest.SetMaterial(source.material,true);
        return dest.material && dest.material!=source.material && dest.material->GetFeature()==selected;
    }
    switch (selected) {
    case Feature::kDefault: return convertMaterial<RE::BSLightingShaderMaterial>(dest,source);
    case Feature::kEnvironmentMap: return convertMaterial<Environment>(dest,source);
    case Feature::kGlowMap: return convertMaterial<RE::BSLightingShaderMaterialGlowmap>(dest,source);
    case Feature::kParallax: return convertMaterial<RE::BSLightingShaderMaterialParallax>(dest,source);
    case Feature::kParallaxOcc: return convertMaterial<Occlusion>(dest,source);
    case Feature::kMultilayerParallax: return convertMaterial<Multilayer>(dest,source);
    case Feature::kMultiIndexTriShapeSnow: return convertMaterial<Snow>(dest,source);
    case Feature::kEye: return convertMaterial<Eye>(dest,source);
    case Feature::kFaceGen: return convertMaterial<RE::BSLightingShaderMaterialFacegen>(dest,source);
    case Feature::kHairTint: return convertMaterial<Hair>(dest,source);
    case Feature::kFaceGenRGBTint: return convertMaterial<Tint>(dest,source);
    default: return false;
    }
}

}  // namespace

Lighting* lighting(Shape* shape)
{
    auto* property = shape ? shape->GetGeometryRuntimeData().shaderProperty.get() : nullptr;
    return property && property->material ? netimmerse_cast<Lighting*>(property) : nullptr;
}

bool skin(Shape& shape)
{
    if (auto* light = lighting(&shape)) {
        const auto feature = light->material->GetFeature();
        return feature == Feature::kFaceGenRGBTint || feature == Feature::kFaceGen;
    }
    return false;
}

void setup(Shape& shape)
{
    auto* shader = lighting(&shape);
    if (!shader) {
        const auto& property=shape.GetGeometryRuntimeData().shaderProperty;
        if (property) property->SetupGeometry(&shape);
        return;
    }
    using Init = std::uint32_t (*)(Lighting*, Shape*);
    static REL::Relocation<Init> initialize{REL::RelocationID(99862, 106507)};
    initialize(shader,&shape);
}

bool replace(Shape& shape, RE::BSShaderProperty& property, const Properties& props, bool overlay, bool tangentSpace,const OverlayStyle* style)
{
    if (!property.material) return false;
    if (auto* effect=netimmerse_cast<RE::BSEffectShaderProperty*>(&property))
        return !overlay && replaceEffect(shape,*effect,props);
    auto* base=netimmerse_cast<Lighting*>(&property);
    if (!base) return false;
    auto& original=*base;
    if (overlay && style && style->shader==OverlayStyle::Shader::effect)
        return effectOverlay(shape,original,*style,props);
    if (overlay && style) {
        using Vertex=RE::BSGraphics::Vertex;
        const auto& data=shape.GetGeometryRuntimeData();
        const auto& desc=data.vertexDesc;
        const OverlayStyle::Geometry geometry{
            .eyeData=desc.HasFlag(Vertex::VF_EYEDATA),
            .skinInstance=data.skinInstance!=nullptr,
            .skinnedShader=original.flags.any(RE::BSShaderProperty::EShaderPropertyFlag::kSkinned),
            .uv=desc.HasFlag(Vertex::VF_UV),
            .normal=desc.HasFlag(Vertex::VF_NORMAL),
            .tangent=desc.HasFlag(Vertex::VF_TANGENT)};
        if (!style->acceptsGeometry(get(props,7)!=nullptr,geometry)) return false;
    }
    RE::NiPointer<Lighting> light{Lighting::Create()};
    if (!light) return false;
    light->CopyMembers(&original);
    // CopyMembers can leave a borrowed emissive pointer on some builds.
    if (light->emissiveColor && light->emissiveColor==original.emissiveColor) {
        light->emissiveColor=allocateColor(*original.emissiveColor);
        if (!light->emissiveColor) return false;
    }
    std::optional<OverlayStyle> fallback;
    if (overlay && !style) {
        fallback=defaultStyle(false);
        style=&*fallback;
    }
    if (!copyMaterial(*light,original,get(props,7)!=nullptr,overlay ? style : nullptr) ||
        !controllers(*light,original,style)) return false;
    if (tangentSpace) light->SetFlags(Flag::kModelSpaceNormals,false);
    auto& material = *static_cast<Material*>(light->material);
    RE::NiPointer<RE::NiAlphaProperty> alpha;
    if (overlay) {
        alpha=setOverlay(*light,material,*style);
        if (!alpha) return false;
    }
    for (const auto& p : props) {
        if (p.key >= 20 && p.key <= 24) {
            animate(*light,p);
            continue;
        }
        if (auto* value = std::get_if<float>(&p.data)) {
            switch (p.key) {
            case 1: light->emissiveMult = *value; break;
            case 2: material.specularPower = *value; break;
            case 3: material.specularColorScale = *value; break;
            case 4: material.subSurfaceLightRolloff = *value; break;
            case 5: material.rimLightPower = *value; break;
            case 8: material.materialAlpha = std::clamp(*value,0.0F,1.0F); break;
            }
        }
        if (auto* rgb = std::get_if<std::int32_t>(&p.data)) {
            if (p.key == 0) {
                if (!light->emissiveColor) {
                    light->emissiveColor = allocateColor();
                    if (!light->emissiveColor) return false;
                }
                light->SetFlags(Flag::kOwnEmit,true);
                *light->emissiveColor = color(*rgb);
            } else if (p.key == 7) {
                if (material.GetFeature() == Feature::kHairTint) static_cast<Hair&>(material).tintColor = color(*rgb);
                if (material.GetFeature() == Feature::kFaceGenRGBTint) static_cast<Tint&>(material).tintColor = color(*rgb);
            }
        }
    }
    if (!setTexturePaths(*light,material,props)) return false;
    if (alpha) shape.GetGeometryRuntimeData().alphaProperty=std::move(alpha);
    shape.GetGeometryRuntimeData().shaderProperty = light;
    setup(shape);
    if (light->material && light->material->GetFeature() == Feature::kFaceGen) {
        if (const auto* prop = get(props,9,6)) {
            if (const auto* path = std::get_if<std::string>(&prop->data)) {
                if (auto tex = sourceTexture(*path)) {
                    static_cast<RE::BSLightingShaderMaterialFacegen*>(light->material)->tintTexture = std::move(tex);
                }
            }
        }
    }
    return true;
}

std::optional<Property> read(Shape& shape, Key key, Index index)
{
    auto* property=shape.GetGeometryRuntimeData().shaderProperty.get();
    if (!property || !property->material) return {};
    if (key >= 20 && key <= 24) {
        auto* c = controller(*property, index == 255 ? -1 : index);
        if (c) {
            const float values[]{0.F,c->loKeyTime,c->hiKeyTime,c->frequency,c->phase};
            return number(key,values[key - 20],index);
        }
        return {};
    }
    if (auto* effect=netimmerse_cast<RE::BSEffectShaderProperty*>(property)) {
        const auto* material=effect->GetMaterial();
        if (!material) return {};
        if (key==1) return number(key,material->baseColorScale);
        if (key==0) {
            const auto& c=material->baseColor;
            const auto alpha=std::isfinite(c.alpha) ? static_cast<std::uint32_t>(std::clamp(c.alpha,0.F,1.F)*255) : 0U;
            const auto rgb=packed({c.red,c.green,c.blue});
            return integer(key,static_cast<std::int32_t>((alpha<<24)|static_cast<std::uint32_t>(rgb)));
        }
        return {};
    }
    auto* light=lighting(&shape);
    if (!light) return {};
    auto* material = static_cast<Material*>(light->material);
    switch (key) {
    case 0: return integer(key, light->emissiveColor ? packed(*light->emissiveColor) : 0);
    case 1: return number(key,light->emissiveMult);
    case 2: return number(key,material->specularPower);
    case 3: return number(key,material->specularColorScale);
    case 4: return number(key,material->subSurfaceLightRolloff);
    case 5: return number(key,material->rimLightPower);
    // A runtime texture set is not a TESForm. The native callback receives
    // a null BGSTextureSet for this query, as in the reference implementation.
    case 6: return string(key,"",index);
    case 7:
        if (material->GetFeature() == Feature::kFaceGenRGBTint) return integer(key,packed(static_cast<Tint*>(material)->tintColor));
        if (material->GetFeature() == Feature::kHairTint) return integer(key,packed(static_cast<Hair*>(material)->tintColor));
        break;
    case 8: return number(key,material->materialAlpha);
    case 9:
        if (material->textureSet && index < RE::BSTextureSet::Textures::kTotal) {
            const auto* path = material->textureSet->GetTexturePath(static_cast<Slot>(index));
            if (path && !index && lower(path)==lower(emptyOverlay)) return string(key,blankTexture(),index);
            return string(key,path ? path : "",index);
        }
        break;
    }
    return {};
}

}  // namespace orm::plugin::visuals::shader
