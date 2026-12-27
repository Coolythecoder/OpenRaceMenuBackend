#include "orm/OverlayStyle.h"
#include "orm/MenuData.h"
#include "NifInput.h"

#include <Animation.hpp>
#include <algorithm>
#include <cmath>
#include <memory>
#include <sstream>

namespace orm::materials {
namespace {
using namespace nifly;

using Field=OverlayTrack::Field;

// The mapping is shared by the reader and the isolated controller writer.
// https://github.com/niftools/nifxml/blob/develop/nif.xml#L1440-L1485
struct Channel {std::uint32_t code;Field field;};
constexpr Channel lightingFloats[]{
    {0,Field::refraction},{8,Field::environmentScale},{9,Field::gloss},
    {10,Field::strength},{11,Field::emit},{12,Field::alpha},
    {20,Field::uOffset},{21,Field::uScale},{22,Field::vOffset},{23,Field::vScale}};
constexpr Channel effectFloats[]{
    {0,Field::emit},{1,Field::startAngle},{2,Field::stopAngle},{3,Field::startOpacity},
    {4,Field::stopOpacity},{5,Field::alpha},{6,Field::uOffset},{7,Field::uScale},
    {8,Field::vOffset},{9,Field::vScale}};
constexpr Channel lightingColors[]{{0,Field::specular},{1,Field::emissive}};
constexpr Channel effectColors[]{{0,Field::emissive}};

std::span<const Channel> channels(bool effect,bool color)
{
    if (effect) return color ? std::span<const Channel>(effectColors) : std::span<const Channel>(effectFloats);
    return color ? std::span<const Channel>(lightingColors) : std::span<const Channel>(lightingFloats);
}

std::optional<Field> controlled(const NiSingleInterpController& node)
{
    const auto find=[](std::span<const Channel> list,std::uint32_t code)->std::optional<Field> {
        for (auto channel:list) if (channel.code==code) return channel.field;
        return {};
    };
    if (auto* p=dynamic_cast<const BSLightingShaderPropertyFloatController*>(&node))
        return find(lightingFloats,p->typeOfControlledVariable);
    if (auto* p=dynamic_cast<const BSEffectShaderPropertyFloatController*>(&node))
        return find(effectFloats,p->typeOfControlledVariable);
    if (auto* p=dynamic_cast<const BSLightingShaderPropertyColorController*>(&node))
        return find(lightingColors,p->typeOfControlledColor);
    if (auto* p=dynamic_cast<const BSEffectShaderPropertyColorController*>(&node))
        return find(effectColors,p->typeOfControlledColor);
    return {};
}

bool isColor(Field field) {return field==Field::emissive || field==Field::specular;}

OverlayTrack::Values values(float n) {return {n,0,0};}
OverlayTrack::Values values(const Vector3& n) {return {n.x,n.y,n.z};}

template<class Interpolator,class Value>
bool curve(NifFile& file,OverlayTrack& result,const Interpolator& interp,Value fixed)
{
    if (interp.dataRef.IsEmpty()) {
        result.keys.push_back({result.start,values(fixed)});
        return result.valid();
    }
    const auto* data=file.GetHeader().GetBlock(interp.dataRef);
    if (!data || data->data.GetNumKeys()>1024) return false;
    const auto type=data->data.GetInterpolationType();
    std::vector<OverlayTrack::TBC> tbc;
    switch (type) {
    case TBC_KEY: tbc.reserve(data->data.GetNumKeys()); break;
    case LINEAR_KEY: break;
    case QUADRATIC_KEY: result.interpolation=OverlayTrack::Interpolation::cubic; break;
    case CONST_KEY: result.interpolation=OverlayTrack::Interpolation::constant; break;
    default: return false;
    }
    for (unsigned i=0;i<data->data.GetNumKeys();++i) {
        const auto k=data->data.GetKey(static_cast<int>(i));
        result.keys.push_back({k.time,values(k.value),values(k.forward),values(k.backward)});
        if (type==TBC_KEY) tbc.push_back({k.tbc.tension,k.tbc.bias,k.tbc.continuity});
    }
    return type==TBC_KEY ? result.setTBC(tbc) : result.valid();
}

std::optional<OverlayTrack> track(NifFile& file,const NiSingleInterpController& node)
{
    const auto field=controlled(node);
    if (!field) return {};
    OverlayTrack result;
    result.field=*field;
    result.flags=node.flags;
    result.start=node.startTime;
    result.stop=node.stopTime;
    result.phase=node.phase;
    result.frequency=node.frequency;
    auto& header=file.GetHeader();
    if (node.flags&0x20U) {
        // A manager-controlled interpolator has no source key array. It
        // must remain managed, even if a client later starts its clock.
        auto* blend=header.GetBlock<NiBlendInterpolator>(node.interpolatorRef.index);
        if (!blend || blend->flags!=INTERP_BLEND_MANAGER_CONTROLLED || blend->arraySize>32 ||
            !blend->interpItems.empty()) return {};
        if (isColor(*field)) {
            auto* color=dynamic_cast<NiBlendPoint3Interpolator*>(blend);
            if (!color || color->point!=NiVec3Min) return {};
        } else {
            auto* scalar=dynamic_cast<NiBlendFloatInterpolator*>(blend);
            if (!scalar || scalar->value!=NiFloatMin) return {};
        }
        result.blend=OverlayTrack::Blend{static_cast<std::uint8_t>(blend->arraySize),blend->weightThreshold};
        if (!result.valid()) return {};
    } else if (node.interpolatorRef.IsEmpty()) {
        // Only a literal null is unbound. An invalid reference or type
        // mismatch still terminates the chain at its original position.
        result.unbound=true;
        if (!result.valid()) return {};
    } else if (isColor(*field)) {
        auto* interp=header.GetBlock<NiPoint3Interpolator>(node.interpolatorRef.index);
        if (!interp || !curve(file,result,*interp,interp->point3Value)) return {};
    } else {
        auto* interp=header.GetBlock<NiFloatInterpolator>(node.interpolatorRef.index);
        if (!interp || !curve(file,result,*interp,interp->floatValue)) return {};
    }
    return result;
}

void controllers(NifFile& file,BSShaderProperty& property,OverlayStyle& style)
{
    auto& header=file.GetHeader();
    auto index=property.controllerRef.index;
    if (index==NIF_NPOS) return;
    const auto target=file.GetBlockID(&property);
    std::array<std::uint32_t,128> seen{};
    std::size_t total=0;
    // Preserve the original indices used by overrides 20-24. Stop at the
    // first unsupported element so later controls cannot shift into its slot.
    while (index!=NIF_NPOS) {
        auto used=std::span(seen).first(style.tracks.size());
        if (used.size()==seen.size() || std::ranges::find(used,index)!=used.end()) break;
        seen[used.size()]=index;
        auto* node=header.GetBlock<NiSingleInterpController>(index);
        if (!node || (!node->targetRef.IsEmpty() && node->targetRef.index!=target)) break;
        auto channel=track(file,*node);
        if (!channel || (total+=channel->keys.size())>4096) break;
        const auto field=channel->field;
        if (field==Field::environmentScale && style.shader!=OverlayStyle::Shader::environment) break;
        const auto list=channels(style.effect.has_value(),isColor(field));
        if (std::ranges::find(list,field,&Channel::field)==list.end()) break;
        style.tracks.push_back(std::move(*channel));
        index=node->nextControllerRef.index;
    }
    style.truncated=index!=NIF_NPOS;
}
std::optional<float> initialOpacity(float value)
{
    // Some Skyrim properties start outside the unit interval. Use the
    // same saturation as an animated alpha, after bounding the input.
    if (!std::isfinite(value) || std::abs(value)>10000.F) return {};
    return std::clamp(value,0.F,1.F);
}

bool validEffect(const OverlayStyle& style)
{
    if (!style.effect || style.shader!=OverlayStyle::Shader::effect) return false;
    const auto& e=*style.effect;
    const auto finite=[](float n){return std::isfinite(n) && std::abs(n)<=10000;};
    const auto unit=[](float n){return n>=-.002F && n<=1.002F;};
    return menu::texture(style.diffuse) && menu::texture(e.greyscale) &&
        (e.clamp&255U)<=3 && std::ranges::all_of(e.falloff,finite) &&
        std::abs(e.falloff[0])<=1.002F && std::abs(e.falloff[1])<=1.002F &&
        unit(e.falloff[2]) && unit(e.falloff[3]) && unit(style.alpha) &&
        finite(style.emit) && finite(e.depth) && e.depth>=0 &&
        std::ranges::all_of(style.emissive,finite) && std::ranges::all_of(style.offset,finite) &&
        std::ranges::all_of(style.scale,finite);
}

std::optional<OverlayStyle> readEffect(NifFile& file,NiShape& shape,BSEffectShaderProperty& p)
{
    const auto& version=file.GetHeader().GetVersion();
    if (!version.IsSK() && !version.IsSSE()) return {};
    OverlayStyle style;
    style.shader=OverlayStyle::Shader::effect;
    style.effect=OverlayStyle::Effect{p.greyscaleTexture.get(),
        {p.falloffStartAngle,p.falloffStopAngle,p.falloffStartOpacity,p.falloffStopOpacity},
        p.shaderFlags1,p.shaderFlags2,p.textureClampMode,p.softFalloffDepth};
    style.diffuse=p.sourceTexture.get();
    style.offset={p.uvOffset.u,p.uvOffset.v};
    style.scale={p.uvScale.u,p.uvScale.v};
    style.emissive={p.baseColor.r,p.baseColor.g,p.baseColor.b};
    const auto alphaValue=initialOpacity(p.baseColor.a);
    if (!alphaValue) return {};
    style.alpha=*alphaValue;
    style.emit=p.baseColorScale;
    style.shadows=OverlayStyle::Shadows{(p.shaderFlags1&(1U<<8))!=0,(p.shaderFlags1&(1U<<9))!=0};
    style.decal=(p.shaderFlags1&(1U<<26))!=0;
    style.zTest=(p.shaderFlags1&(1U<<31))!=0;
    style.zWrite=(p.shaderFlags2&1U)!=0;
    style.twoSided=(p.shaderFlags2&(1U<<4))!=0;
    if (const auto* alpha=file.GetAlphaProperty(&shape)) {
        style.alphaFlags=alpha->flags;
        style.threshold=alpha->threshold;
    }
    if (!validEffect(style)) return {};
    // Some original templates store tiny excursions outside the unit range.
    for (unsigned i=0;i<4;++i)
        style.effect->falloff[i]=std::clamp(style.effect->falloff[i],i<2 ? -1.F : 0.F,1.F);
    controllers(file,p,style);
    return style;
}
}  // namespace

std::string managedProperty(const OverlayStyle& style)
try {
    using namespace nifly;
    if (style.tracks.empty() || style.tracks.size()>128 ||
        (style.shader==OverlayStyle::Shader::effect)!=style.effect.has_value()) return {};
    if (std::ranges::none_of(style.tracks,[](const auto& t){return t.blend.has_value();})) return {};

    // Build a disposable target, so LinkObject sees the required type. No
    // paths, source names, sequences, palette or foreign blocks are copied.
    NifFile file;
    file.Create(NiVersion::getSSE());
    auto& header=file.GetHeader();
    const bool effect=style.effect.has_value();
    std::unique_ptr<BSShaderProperty> root;
    if (effect) root=std::make_unique<BSEffectShaderProperty>();
    else {
        auto light=std::make_unique<BSLightingShaderProperty>();
        if (style.shader==OverlayStyle::Shader::environment) {
            light->SetShaderType(BSLSP_ENVMAP);
            light->shaderFlags1|=1U<<7;
        }
        light->textureSetRef.index=header.AddBlock(std::make_unique<BSShaderTextureSet>(header.GetVersion()));
        root=std::move(light);
    }
    auto* tail=&root->controllerRef;
    if (header.ReplaceBlock(0,std::move(root))!=0) return {};
    for (const auto& t:style.tracks) {
        if (!t.valid()) return {};
        if (!t.blend) continue;
        if (t.field==Field::environmentScale && style.shader!=OverlayStyle::Shader::environment) return {};
        const bool color=isColor(t.field);
        const auto list=channels(effect,color);
        const auto entry=std::ranges::find(list,t.field,&Channel::field);
        if (entry==list.end()) return {};

        std::unique_ptr<NiBlendInterpolator> blend;
        if (color) {
            auto point=std::make_unique<NiBlendPoint3Interpolator>();
            point->point=NiVec3Min;
            blend=std::move(point);
        } else {
            auto scalar=std::make_unique<NiBlendFloatInterpolator>();
            scalar->value=NiFloatMin;
            blend=std::move(scalar);
        }
        blend->flags=INTERP_BLEND_MANAGER_CONTROLLED;
        blend->arraySize=t.blend->slots;
        blend->weightThreshold=t.blend->threshold;
        const auto make=[&]<class T>() -> std::unique_ptr<NiSingleInterpController> {
            auto part=std::make_unique<T>();
            if constexpr (requires {part->typeOfControlledColor;}) part->typeOfControlledColor=entry->code;
            else part->typeOfControlledVariable=entry->code;
            return part;
        };
        std::unique_ptr<NiSingleInterpController> node;
        if (effect) node=color ? make.operator()<BSEffectShaderPropertyColorController>() :
            make.operator()<BSEffectShaderPropertyFloatController>();
        else node=color ? make.operator()<BSLightingShaderPropertyColorController>() :
            make.operator()<BSLightingShaderPropertyFloatController>();
        node->targetRef.index=0;
        node->interpolatorRef.index=header.AddBlock(std::move(blend));
        node->flags=t.flags;
        node->frequency=t.frequency;
        node->phase=t.phase;
        node->startTime=t.start;
        node->stopTime=t.stop;
        auto* next=&node->nextControllerRef;
        tail->index=header.AddBlock(std::move(node));
        tail=next;
    }
    std::ostringstream output(std::ios::binary);
    if (file.Save(output,NifSaveOptions{false,false}) || !output) return {};
    return std::move(output).str();
} catch (const std::exception&) {return {};}

std::string effectProperty(const OverlayStyle& style,std::string_view diffuse,std::uint64_t geometryFlags)
try {
    if (!validEffect(style) || diffuse.empty() || !menu::texture(diffuse)) return {};
    const auto& e=*style.effect;
    auto p=std::make_unique<nifly::BSEffectShaderProperty>();
    // These four bits describe the donor's actual vertex stream. The
    // effect template controls the remaining rendering flags.
    constexpr auto first=(1U<<1)|(1U<<3)|(1U<<12);
    constexpr auto second=1U<<5;
    p->shaderFlags1=(e.flags1&~first) | (std::uint32_t(geometryFlags)&first);
    p->shaderFlags2=(e.flags2&~second) | (std::uint32_t(geometryFlags>>32)&second);
    p->uvOffset={style.offset[0],style.offset[1]};
    p->uvScale={style.scale[0],style.scale[1]};
    p->sourceTexture.get()=diffuse;
    p->greyscaleTexture.get()=e.greyscale;
    p->textureClampMode=e.clamp;
    p->falloffStartAngle=e.falloff[0];
    p->falloffStopAngle=e.falloff[1];
    p->falloffStartOpacity=e.falloff[2];
    p->falloffStopOpacity=e.falloff[3];
    p->baseColor={style.emissive[0],style.emissive[1],style.emissive[2],style.alpha};
    p->baseColorScale=style.emit;
    p->softFalloffDepth=e.depth;
    nifly::NifFile file;
    file.Create(nifly::NiVersion::getSSE());
    if (file.GetHeader().ReplaceBlock(0,std::move(p))!=0) return {};
    std::ostringstream output(std::ios::binary);
    if (file.Save(output,nifly::NifSaveOptions{false,false}) || !output) return {};
    return std::move(output).str();
} catch (const std::exception&) {return {};}

std::optional<OverlayStyle> inspectOverlay(std::string_view bytes)
try {
    if (bytes.empty() || bytes.size()>8*1024*1024) return {};
    nifly::NifFile file;
    nifio::load(file,bytes);
    for (auto* shape:nifio::shapes(file)) {
        if (!shape) continue;
        auto* property=file.GetShader(shape);
        if (auto* effect=dynamic_cast<nifly::BSEffectShaderProperty*>(property))
            return readEffect(file,*shape,*effect);
        auto* p=dynamic_cast<nifly::BSLightingShaderProperty*>(property);
        if (!p || !file.GetHeader().GetBlock(p->TextureSetRef())) continue;
        const auto type=p->GetShaderType();
        OverlayStyle style;
        using Shader=OverlayStyle::Shader;
        const auto rgb=[](const nifly::Vector3& v){return std::array{v.x,v.y,v.z};};
        switch (type) {
        case nifly::BSLSP_DEFAULT: style.shader=Shader::standard; break;
        case nifly::BSLSP_ENVMAP: style.shader=Shader::environment; break;
        case nifly::BSLSP_GLOWMAP: style.shader=Shader::glow; break;
        case nifly::BSLSP_PARALLAX: style.shader=Shader::parallax; break;
        case nifly::BSLSP_FACE: style.shader=Shader::face; break;
        case nifly::BSLSP_SKINTINT: style.shader=Shader::skin; break;
        case nifly::BSLSP_HAIRTINT: style.shader=Shader::hair; break;
        case nifly::BSLSP_PARALLAXOCC:
            style.shader=Shader::occlusion;
            if (p->maxPasses<0 || p->maxPasses>256) return {};
            style.parallax.passes=p->maxPasses;
            style.parallax.scale=p->scale;
            break;
        case nifly::BSLSP_MULTILAYERPARALLAX:
            style.shader=Shader::multilayer;
            style.parallax.thickness=p->parallaxInnerLayerThickness;
            style.parallax.refraction=p->parallaxRefractionScale;
            style.parallax.u=p->parallaxInnerLayerTextureScale.u;
            style.parallax.v=p->parallaxInnerLayerTextureScale.v;
            style.environmentScale=p->parallaxEnvmapStrength;
            break;
        case nifly::BSLSP_MULTIINDEXSNOW: {
            style.shader=Shader::snow;
            const auto& rgba=p->sparkleParameters;
            style.sparkle={rgba.r,rgba.g,rgba.b,rgba.a};
            break;
        }
        case nifly::BSLSP_EYE:
            style.shader=Shader::eye;
            style.environmentScale=p->eyeCubemapScale;
            style.leftEye=rgb(p->eyeLeftReflectionCenter);
            style.rightEye=rgb(p->eyeRightReflectionCenter);
            style.eyeEnvironment=(p->shaderFlags1&(1U<<7))!=0;
            break;
        default: continue;
        }
        style.snow=(p->shaderFlags2&(1U<<28))!=0;
        style.shadows=OverlayStyle::Shadows{(p->shaderFlags1&(1U<<8))!=0,(p->shaderFlags1&(1U<<9))!=0};
        file.GetTextureSlot(shape,style.diffuse);
        if (!menu::texture(style.diffuse)) return {};
        if (const auto* alpha=file.GetAlphaProperty(shape)) {
            style.alphaFlags=alpha->flags;
            style.threshold=alpha->threshold;
        }
        if (style.shader==Shader::skin) style.tint=rgb(p->skinTintColor);
        if (style.shader==Shader::hair) style.tint=rgb(p->hairTintColor);
        style.emissive=rgb(p->emissiveColor);
        style.specular=rgb(p->specularColor);
        style.gloss=p->glossiness;
        style.clamp=static_cast<std::uint32_t>(p->textureClampMode);
        if (style.clamp>3) return {};
        if (style.shader==Shader::environment) style.environmentScale=p->GetEnvironmentMapScale();
        style.refractionPower=p->refractionStrength;
        style.strength=p->specularStrength;
        style.offset={p->uvOffset.u,p->uvOffset.v};
        style.scale={p->uvScale.u,p->uvScale.v};
        const auto alphaValue=initialOpacity(p->alpha);
        if (!alphaValue) return {};
        style.alpha=*alphaValue;
        style.emit=p->emissiveMultiple;
        style.subsurface=p->softlighting;
        style.rim=p->rimlightPower;
        const auto valid=[](float n){return std::isfinite(n) && std::abs(n)<=10000;};
        const auto& layer=style.parallax;
        if (!std::ranges::all_of(style.tint,valid) || !std::ranges::all_of(style.specular,valid) ||
            !std::ranges::all_of(style.leftEye,valid) || !std::ranges::all_of(style.rightEye,valid) ||
            !std::ranges::all_of(style.sparkle,valid) ||
            !std::ranges::all_of(std::array{layer.passes,layer.scale,layer.thickness,layer.refraction,layer.u,layer.v},valid) ||
            !std::ranges::all_of(style.emissive,valid) || !std::ranges::all_of(style.offset,valid) ||
            !std::ranges::all_of(style.scale,valid) ||
            !std::ranges::all_of(std::array{style.gloss,style.strength,style.alpha,style.emit,
                style.subsurface,style.rim,style.refractionPower,style.environmentScale},valid)) return {};
        style.specularEnabled=(p->shaderFlags1&1U)!=0;
        style.ownEmit=(p->shaderFlags1&(1U<<22))!=0;
        style.decal=(p->shaderFlags1&(1U<<26))!=0;
        style.zTest=(p->shaderFlags1&(1U<<31))!=0;
        style.zWrite=(p->shaderFlags2&1U)!=0;
        style.twoSided=(p->shaderFlags2&(1U<<4))!=0;
        style.softLight=(p->shaderFlags2&(1U<<25))!=0;
        style.rimLight=(p->shaderFlags2&(1U<<26))!=0;
        style.refraction=(p->shaderFlags1&(1U<<15))!=0;
        controllers(file,*p,style);
        return style;
    }
    return {};
} catch (const std::exception&) {return {};}

}  // namespace orm::materials
