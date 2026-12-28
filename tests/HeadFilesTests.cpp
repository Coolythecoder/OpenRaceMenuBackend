#include "orm/HeadFiles.h"
#include "../src/graphics/NifInput.h"
#include "orm/NifMasks.h"
#include "orm/OverlayStyle.h"
#include <Animation.hpp>
#include <NifFile.hpp>
#include <ExtraData.hpp>

#include <algorithm>
#include <cmath>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include <fstream>
#include <iostream>
#include <limits>
#include <numeric>
#include <sstream>
#include <stdexcept>

namespace {
constexpr auto sourceTint = "Textures\\CharGen\\Exported\\Example.dds";
constexpr auto actorTint = "Textures\\Actors\\Character\\FaceGenData\\FaceTint\\Test.esl\\00000ABC.dds";

template <class F> bool rejected(F action)
{
    try { action(); } catch (const std::invalid_argument&) { return true; }
    return false;
}

bool checkFace(const std::string& bytes,std::string_view tint,const std::string& root)
{
    using namespace nifly;
    NifFile file;
    std::istringstream input(bytes,std::ios::binary);
    if (file.Load(input) || !dynamic_cast<BSFadeNode*>(file.GetRootNode()) || file.GetRootNode()->name.get()!=root)
        return false;
    auto* group=file.FindBlockByName<NiNode>("BSFaceGenNiNodeSkinned");
    if (!group || file.GetParentNode(group)!=file.GetRootNode()) return false;
    bool face{};
    for (auto* part : file.GetShapes()) {
        auto* tri=dynamic_cast<BSTriShape*>(part);
        auto* skin=file.GetHeader().GetBlock<NiSkinInstance>(part->SkinInstanceRef());
        auto* shader=file.GetShader(part);
        if (!tri || !skin || !shader || file.GetParentNode(part)!=group || !tri->IsSkinned() ||
            skin->targetRef.index!=file.GetBlockID(group) || !skin->boneRefs.GetSize()) return false;
        auto* partitions=file.GetHeader().GetBlock(skin->skinPartitionRef);
        if (!partitions || partitions->partitions.empty() || partitions->partitions[0].bones.empty()) return false;
        if (shader->GetShaderType()!=BSLSP_FACE) continue;
        std::string path;
        file.GetTextureSlot(part,path,6);
        if (path!=tint) return false;
        face=true;
    }
    return face;
}

bool fallbackTests(const orm::sculpt::Editor& editor)
{
    using namespace orm;
    using namespace nifly;
    const head::Textures face{"Textures\\face.dds","Textures\\face_msn.dds"};
    const head::Textures brow{"Textures\\brow.dds","Textures\\brow_n.dds"};
    const std::array material{face,brow};
    const auto bytes=head::encode(editor,material,{},sourceTint);
    auto installed=head::forNPC(bytes,actorTint,0xabc);
    if (!checkFace(bytes,sourceTint,"Head.NIF") || !checkFace(installed,actorTint,"00000ABC.NIF")) return false;
    if (!rejected([&]{head::forNPC(bytes,"..\\x.dds",0xabc);}) ||
        !rejected([&]{head::forNPC(bytes,actorTint,0);}) ||
        !rejected([&]{head::encode(editor,{},{},sourceTint);}) ||
        !rejected([&]{head::forNPC(head::encode(editor,{},{}),actorTint,0xabc);})) return false;
    NifFile file;
    std::istringstream input(bytes,std::ios::binary);
    if (file.Load(input)) return false;
    auto* part=file.FindBlockByName<BSDynamicTriShape>("Face");
    auto* skin=part ? file.GetHeader().GetBlock<BSDismemberSkinInstance>(part->SkinInstanceRef()) : nullptr;
    std::unordered_map<std::uint16_t,float> weights;
    std::vector<std::string> bones;
    if (!skin || skin->partitions[0].partID!=230 || file.GetShapeBoneList(part,bones)!=1 ||
        bones[0]!="NPC Head [Head]" || file.GetShapeBoneWeights(part,0,weights)!=3 ||
        weights.at(0)!=1 || weights.at(1)!=1 || weights.at(2)!=1) return false;
    part->vertData.at(1).weights[0]=0;
    std::ostringstream output(std::ios::binary);
    return !file.Save(output) && rejected([&]{head::forNPC(output.str(),actorTint,0xabc);});
}
} // namespace

// A template with an unrelated head rig, an effect material and all
// supported effect channels. Only a single private property can leave it.
static std::string effectFixture(const std::string& source)
{
    using namespace nifly;
    NifFile file;
    std::istringstream input(source,std::ios::binary);
    if (file.Load(input)) throw std::runtime_error("Cannot read effect fixture");
    auto& header=file.GetHeader();
    const auto shader=file.GetShapes().at(0)->ShaderPropertyRef()->index;
    auto effect=std::make_unique<BSEffectShaderProperty>();
    effect->sourceTexture.get()="textures\\effects\\smoke.dds";
    effect->greyscaleTexture.get()="textures\\effects\\ramp.dds";
    effect->name.get()="Original material name";
    effect->shaderFlags1=0x82000008U;
    effect->shaderFlags2=0x40000001U;
    effect->textureClampMode=0xbf03;
    effect->uvOffset={.125F,.25F};
    effect->uvScale={2,3};
    effect->falloffStartAngle=-.125F;
    effect->falloffStopAngle=.875F;
    effect->falloffStartOpacity=.75F;
    effect->falloffStopOpacity=.5F;
    effect->baseColor={.25F,.5F,.75F,.625F};
    effect->baseColorScale=1.5F;
    effect->softFalloffDepth=12.5F;
    auto rgb=std::make_unique<NiPoint3Interpolator>();
    rgb->point3Value={.125F,.625F,.25F};
    auto color=std::make_unique<BSEffectShaderPropertyColorController>();
    color->interpolatorRef.index=header.AddBlock(std::move(rgb));
    color->typeOfControlledColor=0;
    color->targetRef.index=shader;
    color->startTime=0;
    color->stopTime=1;
    auto link=header.AddBlock(std::move(color));
    for (unsigned i=10;i>0;--i) {
        auto value=std::make_unique<NiFloatInterpolator>();
        value->floatValue=float(i)/16;
        auto controller=std::make_unique<BSEffectShaderPropertyFloatController>();
        controller->interpolatorRef.index=header.AddBlock(std::move(value));
        controller->targetRef.index=shader;
        controller->typeOfControlledVariable=i-1;
        controller->startTime=0;
        controller->stopTime=1;
        controller->nextControllerRef.index=link;
        link=header.AddBlock(std::move(controller));
    }
    effect->controllerRef.index=link;
    if (header.ReplaceBlock(shader,std::move(effect))!=shader) throw std::runtime_error("Effect replacement");
    std::ostringstream out(std::ios::binary);
    if (file.Save(out,NifSaveOptions{false,false})) throw std::runtime_error("Effect save");
    return out.str();
}

static constexpr std::uint64_t effectDonor=0x0000002000001002ULL;

static bool effectTest(const std::string& source)
{
    using namespace orm::materials;
    using Field=OverlayTrack::Field;
    const auto style=inspectOverlay(source);
    constexpr std::array fields{Field::emit,Field::startAngle,Field::stopAngle,Field::startOpacity,
        Field::stopOpacity,Field::alpha,Field::uOffset,Field::uScale,Field::vOffset,Field::vScale,Field::emissive};
    if (!style || style->shader!=OverlayStyle::Shader::effect || !style->effect || style->truncated ||
        style->tracks.size()!=fields.size() || style->effect->clamp!=0xbf03 || style->alpha!=.625F ||
        style->effect->depth!=12.5F || style->effect->falloff!=std::array{-.125F,.875F,.75F,.5F}) return false;
    for (unsigned i=0;i<fields.size();++i) {
        const auto& t=style->tracks[i];
        if (t.field!=fields[i] || (i<10 && t.value(.5F)!=float(i+1)/16)) return false;
    }
    if (style->tracks.back().sample(.5F)!=std::array{.125F,.625F,.25F}) return false;
    const auto property=effectProperty(*style,"textures\\new.dds",effectDonor);
    if (property.empty() || property.contains("Controller") || property.contains("Original material name") ||
        property.contains("NiNode") || !effectProperty(*style,"..\\outside.dds",0).empty()) return false;
    auto invalid=*style;
    invalid.effect->depth=std::numeric_limits<float>::infinity();
    if (!effectProperty(invalid,style->diffuse,0).empty()) return false;
    invalid=*style;
    invalid.effect->greyscale="textures\\..\\outside.dds";
    if (!effectProperty(invalid,style->diffuse,0).empty()) return false;
    invalid=*style;
    invalid.effect->clamp=0xffff;
    return effectProperty(invalid,style->diffuse,0).empty();
}

// Repeated, bounded length-prefixed fixtures let the independent byte
// inspector validate many properties without touching a live scene.
// The independent reader checks times and values from the original NIF
// against the runtime sampler at every key and inside every segment.
static std::string trackSamples(const orm::materials::OverlayStyle& style)
{
    std::string bytes;
    const auto put=[&](auto x) {bytes.append(reinterpret_cast<const char*>(&x),sizeof(x));};
    put(static_cast<std::uint16_t>(style.tracks.size()));
    for (const auto& track:style.tracks) {
        put(static_cast<std::uint8_t>(track.field));
        put(track.flags);
        put(track.frequency);put(track.phase);put(track.start);put(track.stop);
        put(static_cast<std::uint16_t>(track.keys.size()));
        const auto sample=[&](float time) {
            put(time);
            for (auto v:track.sample(time)) put(v);
        };
        for (std::size_t i=0;i<track.keys.size();++i) {
            const auto t=track.keys[i].time;
            if (i) {
                sample(std::lerp(track.keys[i-1].time,t,.25F));
                sample(std::lerp(track.keys[i-1].time,t,.75F));
            }
            sample(t);
        }
    }
    return bytes;
}

// Return parsed fields, never the input block. The independent reader
// compares them with the original little-endian lighting property.
static std::string lightingFields(const orm::materials::OverlayStyle& s)
{
    using Shader=orm::materials::OverlayStyle::Shader;
    if (s.effect || !s.shadows) return {};
    std::string bytes;
    const auto put=[&](auto x) {bytes.append(reinterpret_cast<const char*>(&x),sizeof(x));};
    const auto vector=[&](const auto& values) {for (auto v:values) put(v);};
    put(static_cast<std::uint32_t>(s.shader));
    put(std::uint32_t(int(s.specularEnabled) | (s.eyeEnvironment<<7) | (s.shadows->receive<<8) |
        (s.shadows->cast<<9) | (s.refraction<<15) | (s.ownEmit<<22) | (s.decal<<26)) |
        (std::uint32_t(s.zTest)<<31));
    put(std::uint32_t(int(s.zWrite) | (s.twoSided<<4) | (s.softLight<<25) | (s.rimLight<<26) | (s.snow<<28)));
    vector(s.offset);vector(s.scale);
    vector(s.emissive);put(s.emit);put(s.clamp);put(s.alpha);put(s.refractionPower);
    put(s.gloss);vector(s.specular);put(s.strength);put(s.subsurface);put(s.rim);
    switch (s.shader) {
    case Shader::environment: put(s.environmentScale); break;
    case Shader::skin:
    case Shader::hair: vector(s.tint); break;
    case Shader::occlusion: put(s.parallax.passes);put(s.parallax.scale);break;
    case Shader::multilayer:
        put(s.parallax.thickness);put(s.parallax.refraction);put(s.parallax.u);put(s.parallax.v);
        put(s.environmentScale);
        break;
    case Shader::snow: vector(s.sparkle); break;
    case Shader::eye: put(s.environmentScale);vector(s.leftEye);vector(s.rightEye);break;
    default: break;
    }
    return bytes;
}
enum class Output {effect,lighting,managed,samples,document};
static int modelStreams(Output mode)
{
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    for (;;) {
        std::uint32_t n{};
        if (!std::cin.read(reinterpret_cast<char*>(&n),sizeof(n)))
            return std::cin.eof() && !std::cin.gcount() ? 0 : 76;
        if (!n || n>(mode==Output::document ? 128U : 8U)*1024*1024) return 77;
        std::string bytes(n,'\0');
        if (!std::cin.read(bytes.data(),n)) return 78;
        std::string output;
        if (mode==Output::document) {
            try {
                nifly::NifFile document;
                const auto end=orm::nifio::load(document,bytes,65536);
                if (end!=bytes.size()) output="tail "+std::to_string(bytes.size()-end);
            } catch (const std::exception& e) {output=e.what();}
        } else {
            const auto style=orm::materials::inspectOverlay(bytes);
            if (mode==Output::lighting && style) output=lightingFields(*style);
            else if (mode==Output::samples && style && !style->truncated) output=trackSamples(*style);
            else if (mode==Output::managed && style && !style->truncated) output=orm::materials::managedProperty(*style);
            else if (mode==Output::effect && style && style->effect)
                output=orm::materials::effectProperty(*style,
                    style->diffuse.empty() ? orm::materials::emptyOverlay : style->diffuse,effectDonor);
        }
        n=static_cast<std::uint32_t>(output.size());
        std::cout.write(reinterpret_cast<const char*>(&n),sizeof(n));
        std::cout.write(output.data(),n);
        if (!std::cout) return 79;
    }
}

static bool lightingFixtures(const std::string& source)
{
    using namespace nifly;
    using Shader=orm::materials::OverlayStyle::Shader;
    for (const auto& [type,kind]:std::array{
            std::pair{BSLSP_DEFAULT,Shader::standard},std::pair{BSLSP_FACE,Shader::face},
            std::pair{BSLSP_ENVMAP,Shader::environment},
            std::pair{BSLSP_SKINTINT,Shader::skin},std::pair{BSLSP_HAIRTINT,Shader::hair}}) {
        for (unsigned bits=0;bits<4;++bits) {
            NifFile file;
            std::istringstream input(source,std::ios::binary);
            if (file.Load(input)) return false;
            auto* lighting=dynamic_cast<BSLightingShaderProperty*>(file.GetShader(file.GetShapes().at(0)));
            if (!lighting) return false;
            lighting->SetShaderType(type);
            lighting->environmentMapScale=.8125F;
            lighting->textureClampMode=static_cast<TexClampMode>(bits);
            lighting->shaderFlags1=(lighting->shaderFlags1&~(3U<<8)) | (bits<<8);
            lighting->skinTintColor={.25F,.5F,.75F};
            lighting->hairTintColor={.875F,.5F,.125F};
            std::ostringstream out(std::ios::binary);
            if (file.Save(out,NifSaveOptions{false,false})) return false;
            const auto style=orm::materials::inspectOverlay(out.str());
            const auto expected=kind==Shader::hair ? std::array{.875F,.5F,.125F} :
                kind==Shader::skin ? std::array{.25F,.5F,.75F} : std::array{1.F,1.F,1.F};
            if (!style || style->shader!=kind || style->tint!=expected || !style->shadows ||
                style->clamp!=bits || style->environmentScale!=(kind==Shader::environment ? .8125F : 1.F) ||
                style->shadows->receive!=bool(bits&1) || style->shadows->cast!=bool(bits&2)) return false;
        }
    }
    return true;
}

static bool spellFixture(const std::string& source)
{
    using namespace nifly;
    NifFile file;
    std::istringstream input(source,std::ios::binary);
    if (file.Load(input)) return false;
    auto& header=file.GetHeader();
    auto* shape=file.GetShapes().at(0);
    auto* lighting=dynamic_cast<BSLightingShaderProperty*>(file.GetShader(shape));
    if (!lighting) return false;
    auto curve=std::make_unique<NiFloatData>();
    auto* scalar=curve.get();
    curve->data.SetInterpolationType(LINEAR_KEY);
    NiAnimationKey<float> key;
    key.time=1;key.value=.25F;curve->data.AddKey(key);
    key.time=2;key.value=.75F;curve->data.AddKey(key);
    auto interpolator=std::make_unique<NiFloatInterpolator>();
    interpolator->dataRef.index=header.AddBlock(std::move(curve));
    auto controller=std::make_unique<BSEffectShaderPropertyFloatController>();
    controller->interpolatorRef.index=header.AddBlock(std::move(interpolator));
    controller->targetRef.index=shape->ShaderPropertyRef()->index;
    controller->typeOfControlledVariable=5;
    controller->startTime=1;
    controller->stopTime=2;
    controller->frequency=3;
    controller->phase=.25F;
    auto* first=controller.get();
    lighting->controllerRef.index=header.AddBlock(std::move(controller));
    auto colorKeys=std::make_unique<NiPosData>();
    auto* colors=colorKeys.get();
    colorKeys->data.SetInterpolationType(QUADRATIC_KEY);
    NiAnimationKey<Vector3> color;
    color.time=1;color.value={0,1,0};color.forward={1,0,0};colorKeys->data.AddKey(color);
    color.time=2;color.value={1,0,2};color.backward={0,0,1};colorKeys->data.AddKey(color);
    auto rgb=std::make_unique<NiPoint3Interpolator>();
    rgb->dataRef.index=header.AddBlock(std::move(colorKeys));
    auto rgbIndex=header.AddBlock(std::move(rgb));
    auto second=std::make_unique<BSLightingShaderPropertyColorController>();
    auto* channel=second.get();
    second->interpolatorRef.index=rgbIndex;
    second->targetRef.index=first->targetRef.index;
    second->startTime=1;second->stopTime=2;
    second->typeOfControlledColor=1;
    first->nextControllerRef.index=header.AddBlock(std::move(second));
    auto fixed=std::make_unique<NiFloatInterpolator>();
    fixed->floatValue=-2.25F;
    auto fixedIndex=header.AddBlock(std::move(fixed));
    auto* tail=static_cast<NiTimeController*>(channel);
    for (unsigned variable : {0U,9U,10U,11U,12U,20U,21U,22U,23U}) {
        auto next=std::make_unique<BSLightingShaderPropertyFloatController>();
        next->targetRef.index=first->targetRef.index;
        next->typeOfControlledVariable=variable;
        next->startTime=1;next->stopTime=2;
        next->interpolatorRef.index=fixedIndex;
        auto* added=next.get();
        tail->nextControllerRef.index=header.AddBlock(std::move(next));
        tail=added;
    }
    const auto read=[&] {
        std::ostringstream out(std::ios::binary);
        if (file.Save(out,NifSaveOptions{false,false})) throw std::runtime_error("overlay fixture");
        return orm::materials::inspectOverlay(out.str());
    };
    const auto oldAlpha=lighting->alpha;
    for (float value:{-.35F,1.000001F,1.3F,100.F}) {
        lighting->alpha=value;
        const auto parsed=read();
        if (!parsed || parsed->alpha!=std::clamp(value,0.F,1.F)) return false;
    }
    for (float value:{1.e20F,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}) {
        lighting->alpha=value;
        if (read()) return false;
    }
    lighting->alpha=oldAlpha;
    auto style=read();
    using Field=orm::materials::OverlayTrack::Field;
    constexpr std::array fields{Field::alpha,Field::emissive,Field::refraction,Field::gloss,Field::strength,
        Field::emit,Field::alpha,Field::uOffset,Field::uScale,Field::vOffset,Field::vScale};
    if (!style || style->truncated || style->tracks.size()!=fields.size()) return false;
    for (unsigned i=0;i<fields.size();++i) {
        const auto& t=style->tracks[i];
        if (t.field!=fields[i] || !t.valid()) return false;
        if (i>1 && t.value(1.5F)!=(t.field==Field::alpha ? 0.F : -2.25F)) return false;
    }
    const auto& track=style->tracks.front();
    if (track.frequency!=3 || track.phase!=.25F || track.value(0)!=.25F ||
        track.value(1.5F)!=.5F || track.value(3)!=.75F ||
        style->tracks[1].sample(1.5F)!=std::array{.625F,.5F,.875F}) return false;
    scalar->data.SetInterpolationType(TBC_KEY);
    colors->data.SetInterpolationType(TBC_KEY);
    auto middle=scalar->data.GetKey(1);
    middle.tbc={1,0,0};
    scalar->data.SetKey(1,middle);
    auto ramp=colors->data.GetKey(0);
    ramp.tbc={.5F,-1,1};
    colors->data.SetKey(0,ramp);
    auto adjusted=read();
    if (!adjusted || adjusted->truncated || adjusted->tracks.size()!=fields.size() ||
        adjusted->tracks[0].value(1.5F)!=.5625F ||
        adjusted->tracks[1].sample(1.5F)!=std::array{.375F,.625F,.75F}) return false;
    middle.tbc={0,0,2};
    scalar->data.SetKey(1,middle);
    auto invalid=read();
    if (!invalid || !invalid->truncated || !invalid->tracks.empty()) return false;
    scalar->data.SetInterpolationType(LINEAR_KEY);
    colors->data.SetInterpolationType(QUADRATIC_KEY);
    channel->typeOfControlledColor=0;
    auto specular=read();
    if (!specular || specular->tracks.size()!=fields.size() || specular->tracks[1].field!=Field::specular)
        return false;
    const auto stopped=[&](std::size_t size) {
        auto parsed=read();
        return parsed && parsed->truncated && parsed->tracks.size()==size;
    };
    channel->typeOfControlledColor=42;
    if (!stopped(1)) return false;
    channel->typeOfControlledColor=0;
    channel->targetRef.index=file.GetBlockID(shape);
    if (!stopped(1)) return false;
    channel->targetRef.index=first->targetRef.index;
    channel->interpolatorRef.index=fixedIndex;
    if (!stopped(1)) return false;
    channel->interpolatorRef.index=rgbIndex;
    tail->nextControllerRef.index=lighting->controllerRef.index;
    return stopped(fields.size());
}

static bool dyeFixture(const std::string& source)
{
    using namespace nifly;
    NifFile file;
    std::istringstream input(source,std::ios::binary);
    if (file.Load(input)) return false;
    auto* shape = file.GetShapes().at(0);
    auto paths = std::make_unique<NiStringsExtraData>();
    auto colors = std::make_unique<NiIntegersExtraData>();
    auto alpha = std::make_unique<NiFloatsExtraData>();
    paths->name.get() = "MASKT";
    colors->name.get() = "MASKC";
    alpha->name.get() = "MASKA";
    paths->stringsData.resize(2);
    colors->integersData.resize(2);
    alpha->floatsData.resize(1);
    paths->stringsData[0].get() = "a.dds";
    paths->stringsData[1].get() = "b.dds";
    colors->integersData[0] = 0x336699;
    colors->integersData[1] = 0xfffffffe;
    alpha->floatsData[0] = 0.5F;
    file.AssignExtraData(shape,std::move(paths));
    file.AssignExtraData(shape,std::move(colors));
    file.AssignExtraData(shape,std::move(alpha));
    std::ostringstream out(std::ios::binary);
    if (file.Save(out)) return false;
    auto layers = orm::dyes::inspectMasks(out.str());
    return layers.size()==2 && layers.at({0,0}).argb == 0x7f336699 &&
        layers.at({0,1}).source == orm::dyes::ColorSource::skin && layers.at({0,1}).path == "b.dds" &&
        (layers.at({0,1}).argb>>24)==0 && layers.at({0,1}).blend=="normal";
}

static std::string rigFixture(const orm::sculpt::Editor& editor,bool broken=false)
{
    using namespace nifly;
    using namespace orm;
    const head::Textures face{"Textures\\face.dds","Textures\\face_msn.dds"};
    const std::array<head::Textures,1> textures{face};
    auto bytes=head::encode(editor,textures,{},sourceTint);
    NifFile source;
    std::istringstream in(bytes,std::ios::binary);
    if (source.Load(in)) throw std::runtime_error("Failed fixture load");
    auto* shape=source.GetShapes().at(0);
    auto* head=source.FindBlockByName<NiNode>("NPC Head [Head]");
    // A template may be a nested rig in a non-neutral pose. The exported
    // skeleton contains only fresh nodes for referenced bones. Their
    // transforms are independent of the retained skin-to-bone matrices.
    MatTransform pose;
    pose.translation={3,-6,7};
    pose.scale=1.5F;
    auto* stale=source.AddNode("Unused template ancestor",pose);
    auto* spine=source.AddNode("NPC Spine2 [Spn2]",pose,stale);
    source.SetParentNode(head,spine);
    head->transform=pose;
    head->flags=0x4000e;
    source.AddNode("Unused helper",pose,head);
    source.AddNode("Unrelated root branch",pose);
    std::vector<int> ids{static_cast<int>(source.GetBlockID(spine)),static_cast<int>(source.GetBlockID(head))};
    source.SetShapeBoneIDList(shape,ids);
    MatTransform shift;
    shift.translation.y=8;
    source.SetShapeTransformSkinToBone(shape,0,shift);
    std::unordered_map<std::uint16_t,float> neck{{0,0.75F},{1,0.25F}},skull{{0,0.25F},{1,0.75F},{2,1.F}};
    source.SetShapeBoneWeights("Face",0,neck);
    source.SetShapeBoneWeights("Face",1,skull);
    std::vector<std::uint8_t> indices{0,1};
    for (std::uint16_t i=0;i<3;++i) {
        std::vector<float> weights{neck[i],skull[i]};
        source.SetShapeVertWeights("Face",i,indices,weights);
    }
    source.UpdateSkinPartitions(shape);
    auto* instance=source.GetHeader().GetBlock<NiSkinInstance>(shape->SkinInstanceRef());
    auto* skin=source.GetHeader().GetBlock(instance->dataRef);
    // Model a stale NiSkinData table with correct render and partition weights.
    skin->bones[0].vertexWeights.front().weight=0.123F;
    if (broken) {
        auto* parts=source.GetHeader().GetBlock(instance->skinPartitionRef);
        parts->partitions[0].boneIndices.at(0).i1=3;
    }
    std::ostringstream out(std::ios::binary);
    if (source.Save(out)) throw std::runtime_error("Failed fixture save");
    bytes=out.str();
    head::Material live;
    live.opacity=0.625F;
    live.alpha=head::Material::Alpha{4845,97};
    live.specular=head::Material::Specular{{0.25F,0.5F,0.75F},2.F,1.25F};
    return head::encode(editor,textures,[&](auto){return bytes;},sourceTint,true,
        head::Binding::requireTemplate,std::span(&live,1));
}

// Static skinned SSE shapes carry their vertices in NiSkinPartition
// instead of a trailing BSDynamicTriShape stream (e.g. Valerica).
static std::string staticRig(const std::string& source)
{
    using namespace nifly;
    NifFile file;
    std::istringstream in(source,std::ios::binary);
    if (file.Load(in)) throw std::runtime_error("Failed static fixture load");
    auto* dynamic=dynamic_cast<BSDynamicTriShape*>(file.GetShapes().at(0));
    if (!dynamic) throw std::runtime_error("Expected dynamic face fixture");
    auto shape=std::make_unique<BSTriShape>(*static_cast<BSTriShape*>(dynamic));
    shape->SetVertices(true);
    shape->SetFullPrecision(true);
    const auto id=file.GetBlockID(dynamic);
    if (file.GetHeader().ReplaceBlock(id,std::move(shape))!=id)
        throw std::runtime_error("Failed static fixture replacement");
    file.UpdateSkinPartitions(file.GetShapes().at(0));
    std::ostringstream out(std::ios::binary);
    if (file.Save(out)) throw std::runtime_error("Failed static fixture save");
    return out.str();
}

// Build the LE variant from our own multi-bone fixture. Exercise both
// directions of the partition mismatch and verify the input stays LE.
static bool legacyRig(const std::string& bytes,const orm::sculpt::Editor& editor)
{
    using namespace nifly;
    using namespace orm;
    NifFile file;
    nifio::load(file,bytes);
    OptOptions options;
    options.targetVersion=NiVersion::getSK();
    options.removeParallax=false;
    if (file.OptimizeFor(options).versionMismatch) return false;
    auto& header=file.GetHeader();
    auto* shape=file.GetShapes().at(0);
    auto* slots=header.GetBlock<BSDismemberSkinInstance>(shape->SkinInstanceRef());
    auto* skin=slots ? header.GetBlock(slots->skinPartitionRef) : nullptr;
    if (!skin || skin->numPartitions!=1 || slots->partitions.size()!=1) return false;
    const auto tag=slots->partitions[0];
    const auto encode=[&] {
        std::ostringstream out(std::ios::binary);
        if (file.Save(out,NifSaveOptions{false,false})) throw std::runtime_error("Cannot save LE fixture");
        const auto source=out.str();
        return head::encode(editor,{},[&](auto){return source;},sourceTint,true,head::Binding::requireTemplate);
    };
    for (unsigned count:{3U,0U}) {
        slots->partitions.resize(count);
        for (auto& entry:slots->partitions) entry=tag;
        if (!rejected([&]{nifio::convertLegacy(file,true);}) || !header.GetVersion().IsSK()) return false;
        try { (void)encode(); return false; }
        catch (const std::invalid_argument& ex) {
            if (!std::string_view(ex.what()).contains("Mismatched LE body parts")) return false;
        }
    }
    slots->partitions.resize(1);
    slots->partitions[0]=tag;
    auto& part=skin->partitions.front();
    const auto old=part.vertexMap.at(0);
    part.vertexMap[0]=65535;
    if (!rejected([&]{nifio::convertLegacy(file,true);}) || !header.GetVersion().IsSK()) return false;
    part.vertexMap[0]=old;
    return head::read(encode()).at(0).points==head::read(bytes).at(0).points;
}

static bool remapped(const std::string& bytes)
{
    using namespace nifly;
    std::istringstream input(bytes,std::ios::binary);
    NifFile file;
    if (file.Load(input) || file.GetNodes().size()!=4 || file.GetRootNode()->childRefs.GetSize()!=3) return false;
    auto* head=file.FindBlockByName<NiNode>("NPC Head [Head]");
    auto* spine=file.FindBlockByName<NiNode>("NPC Spine2 [Spn2]");
    if (!head || !spine || head->flags!=0x4000e) return false;
    for (auto* bone:{head,spine}) {
        const auto& t=bone->transform;
        if (file.GetParentNode(bone)!=file.GetRootNode() || bone->childRefs.GetSize() ||
            t.scale!=1 || t.translation!=Vector3{} || t.rotation[0]!=Vector3{1,0,0} ||
            t.rotation[1]!=Vector3{0,1,0} || t.rotation[2]!=Vector3{0,0,1}) return false;
    }
    MatTransform skin;
    return file.GetShapeTransformSkinToBone(file.GetShapes().at(0),0,skin) && skin.translation.y==8;
}

static bool declaredScene(const std::string& pair)
{
    using namespace nifly;
    using namespace orm;
    NifFile file;
    std::istringstream in(pair,std::ios::binary);
    if (file.Load(in)) return false;
    auto& hdr=file.GetHeader();
    auto* group=file.FindBlockByName<NiNode>("BSFaceGenNiNodeSkinned");
    auto* bone=file.FindBlockByName<NiNode>("NPC Head [Head]");
    const auto shapes=file.GetShapes();
    if (!group || !bone || shapes.size()!=2) return false;
    const auto rootID=file.GetBlockID(file.GetRootNode());
    const auto boneID=file.GetBlockID(bone);
    const auto id0=file.GetBlockID(shapes[0]),id1=file.GetBlockID(shapes[1]);
    const auto write=[&](std::vector<std::uint32_t> roots) {
        hdr.SetRootBlockIds(roots);
        std::ostringstream out(std::ios::binary);
        if (file.Save(out,NifSaveOptions{false,false})) throw std::runtime_error("Scene write failed");
        return out.str();
    };
    auto* first=dynamic_cast<BSLightingShaderProperty*>(file.GetShader(shapes[0]));
    auto* second=dynamic_cast<BSLightingShaderProperty*>(file.GetShader(shapes[1]));
    if (!first || !second || first==second) return false;
    first->glossiness=25;
    second->glossiness=60;
    const auto name0=shapes[0]->name.get(),name1=shapes[1]->name.get();
    auto mask=std::make_unique<NiStringsExtraData>();
    mask->name.get()="MASKT";
    mask->stringsData.resize(1);
    mask->stringsData[0].get()="hidden.dds";
    file.AssignExtraData(shapes[0],std::move(mask));
    const auto absent=write({boneID});
    if (!rejected([&]{(void)head::read(absent);}) || !rejected([&]{(void)head::readImport(absent);}) ||
        materials::inspectOverlay(absent) || !dyes::inspectMasks(absent).empty()) return false;
    const auto one=write({id1});
    const auto standalone=materials::inspectOverlay(one);
    if (!standalone || standalone->gloss!=60 || head::read(one).size()!=1 || !dyes::inspectMasks(one).empty() ||
        !rejected([&]{(void)head::forNPC(one,actorTint,1);})) return false;
    const auto two=write({id1,id0});
    if (head::read(two).size()!=2 || head::read(two)[0].name!=name1 ||
        head::readImport(two).size()!=1 || dyes::inspectMasks(two).size()!=1) return false;
    group->childRefs.Clear();
    group->childRefs.SetKeepEmptyRefs();
    group->childRefs.AddBlockRef(id1);
    group->childRefs.AddBlockRef(NIF_NPOS);
    group->childRefs.AddBlockRef(id0);
    const auto swapped=write({rootID});
    const auto reordered=head::readImport(swapped);
    const auto overlay=materials::inspectOverlay(swapped);
    if (!overlay || overlay->gloss!=60 || reordered.size()!=2 || reordered.at(0).name!=name1 ||
        reordered.at(1).name!=name0) return false;
    group->childRefs.AddBlockRef(rootID);
    const auto cyclic=write({rootID});
    if (!rejected([&]{(void)head::read(cyclic);})) return false;
    group->childRefs.Clear();
    group->childRefs.AddBlockRef(id0);
    const auto hidden=write({rootID});
    return head::read(hidden).size()==1 && !rejected([&]{(void)head::readImport(hidden);}) &&
        rejected([&]{(void)head::forNPC(hidden,actorTint,1);});
}

static bool templateNames(const orm::sculpt::Surface& sample)
{
    using namespace orm;
    using namespace orm::sculpt;
    const auto make=[&](std::string sibling,bool reverse,bool extend=false) {
        Editor pair;
        auto other=sample;
        other.name=std::move(sibling);
        other.host="Brow.tri";
        other.primary=false;
        auto first=sample;
        if (reverse) first.triangles={{0,2,1}};
        if (extend) {
            first.points.push_back({2,0,2});
            first.uv.push_back({1,1});
            first.triangles.push_back({1,3,2});
        }
        if (!pair.add(first) || !pair.add(other)) throw std::runtime_error("Missing template shape");
        const std::array<head::Textures,2> textures{
            head::Textures{"Textures\\face.dds"},head::Textures{"Textures\\brows.dds"}};
        return head::encode(pair,textures,{});
    };
    const auto write=[&](const std::string& source,std::string name) {
        Editor live;
        auto part=sample;
        part.name=std::move(name);
        if (!live.add(part)) throw std::runtime_error("Missing editor mesh");
        return head::encode(live,{},[&](auto){return source;},{},true,head::Binding::requireTemplate);
    };
    const auto matches=[&](const std::string& source,const std::string& name,const std::string& texture) {
        const auto live=head::capture(source,name,sample.points.size(),sample.points);
        if (!live || live->name!=name || live->points!=sample.points) return false;
        auto bytes=write(source,name);
        nifly::NifFile out;
        std::istringstream stream(bytes,std::ios::binary);
        if (out.Load(stream) || out.GetShapes().size()!=1) return false;
        auto* shape=out.GetShapes().front();
        std::string path;
        out.GetTextureSlot(shape,path,0);
        return path==texture && shape->name.get()==name && shape->IsSkinned();
    };
    const auto pair=make("Brow",false);
    if (!matches(pair,"face","Textures\\face.dds") || !matches(pair,"BROW","Textures\\brows.dds") ||
        !rejected([&]{write(pair,"Other");})) return false;
    const auto both=make("FACE",false);
    if (head::capture(both,"face",3,sample.points) || !rejected([&]{write(both,"face");}) ||
        !matches(both,"Face","Textures\\face.dds") || !matches(both,"FACE","Textures\\brows.dds")) return false;
    // A compatible sibling is never a substitute for a named shape with
    // different winding. That would silently borrow another part's skin.
    const auto changed=make("Brow",true);
    const auto larger=make("Brow",false,true);
    return rejected([&]{write(changed,"Face");}) && rejected([&]{write(changed,"face");}) &&
        !head::capture(larger,"face",3,sample.points) && rejected([&]{write(larger,"Face");}) &&
        matches(larger,"brow","Textures\\brows.dds");
}

static bool reorderedRig(orm::sculpt::Surface mesh)
{
    using namespace orm;
    mesh.points.push_back({2,0,2});
    mesh.triangles.push_back({1,3,2});
    mesh.uv.push_back({1,1});
    sculpt::Editor editor;
    if (!editor.add(mesh)) return false;
    const auto templateBytes=head::encode(editor,{},{});
    nifly::NifFile file;
    std::istringstream input(templateBytes,std::ios::binary);
    if (file.Load(input)) return false;
    auto& header=file.GetHeader();
    std::vector<std::uint32_t> order(header.GetNumBlocks());
    std::iota(order.begin(),order.end(),0U);
    const auto id=file.GetBlockID(file.FindBlockByName<nifly::NiNode>("NPC Head [Head]"));
    if (!id || id>=order.size()) return false;
    std::swap(order.front(),order[id]);
    header.SetBlockOrder(order);
    std::ostringstream out(std::ios::binary);
    if (file.Save(out,nifly::NifSaveOptions{false,false})) return false;
    const auto exportWith=[&](const auto& triangles) {
        auto part=mesh;
        part.triangles=triangles;
        sculpt::Editor changed;
        if (!changed.add(part)) throw std::runtime_error("Reordered shape");
        return head::encode(changed,{},[&](auto){return out.str();},{},true,head::Binding::requireTemplate);
    };
    using Triangles=decltype(mesh.triangles);
    const auto imported=head::read(exportWith(Triangles{{3,2,1},{2,0,1}}));
    return imported.size()==1 && imported[0].points==mesh.points &&
        rejected([&]{(void)exportWith(Triangles{{3,1,2},{2,0,1}});}) &&
        rejected([&]{(void)exportWith(Triangles{{2,0,1},{2,0,1}});});
}

static int emit(const std::string& bytes)
{
#ifdef _WIN32
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    std::cout.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));
    return std::cout ? 0 : 50;
}

static bool eyeImport()
{
    using namespace orm;
    using namespace orm::sculpt;
    // A standalone FaceGen head with a different eye height and spacing.
    // Each eyelid has a row of boundary contacts in the separate eye mesh.
    Surface face,eyes;
    face.name="Face";
    face.host="head.tri";
    face.primary=true;
    eyes.name="Eyes";
    eyes.host="eyes.tri";
    face.morphable=eyes.morphable=true;
    eyes.locked=true;
    for (float side:{-1.F,1.F}) {
        const auto start=static_cast<std::uint16_t>(face.points.size());
        for (float x:{1.F,1.25F,1.5F,1.75F,2.F}) {
            face.points.push_back({side*x,8,3});
            eyes.points.push_back({side*x,8,3.001F});
        }
        face.points.push_back({side*1.5F,8,3.5F});
        eyes.points.push_back({side*1.5F,8,2.5F});
        const auto hub=static_cast<std::uint16_t>(start+5);
        for (auto i=start;i<start+4;++i) {
            face.triangles.push_back({i,static_cast<std::uint16_t>(i+1),hub});
            eyes.triangles.push_back(face.triangles.back());
        }
    }
    Editor editor;
    SculptHost old;
    old.vertices=static_cast<Index>(face.points.size());
    old.offsets[0]={0,0,0.5F};
    if (!editor.add(face,&old) || !editor.add(eyes)) return false;
    head::Imported parts{{0,face},{1,eyes}};
    for (auto& [_,part]:parts)
        for (auto& p:part.points) {
            p.x+=p.x<0 ? -0.25F : 0.25F;
            p.z+=0.5F;
        }
    const auto attempt=[&](int a,int b) {
        return head::applyImport(editor,parts,std::array{a,b},1);
    };
    if (attempt(0,-1) || attempt(-1,1) || editor.actions()!=0 || editor.pending() ||
        editor.meshes()[0].surface.points!=face.points || editor.meshes()[1].surface.points!=eyes.points)
        return false;
    const auto result=attempt(0,1);
    if (!result || result->size()!=2 || editor.meshes()[0].surface.points!=parts[0].points ||
        editor.meshes()[1].surface.points!=parts[1].points ||
        editor.meshes()[0].offsets().offsets.at(0).z!=1.F) return false;
    editor.goTo(-1);
    if (editor.meshes()[0].offsets()!=old || editor.meshes()[1].surface.points!=eyes.points) return false;
    parts[0]=face;
    parts[0].points[5].z+=0.75F;
    return attempt(0,-1).has_value() && editor.meshes()[0].surface.points==parts[0].points;
}

int main(int argc,char** argv)
try {
    using namespace orm;
    using namespace orm::sculpt;
    if (argc==2 && std::string_view(argv[1])=="--weight-sse") {
#ifdef _WIN32
        if (_setmode(_fileno(stdin),_O_BINARY)==-1) return 90;
#endif
        const std::string input(std::istreambuf_iterator<char>(std::cin),{});
        nifly::NifFile source;
        nifio::load(source,input);
        if (source.HasUnknown() || !source.GetHeader().GetVersion().IsSK() ||
            nifio::shapes(source,true).empty()) return 91;
        // The diagnostic compares vertex streams only. Some armor labels
        // several equipment slots for a single geometry partition. Count
        // extra tags explicitly and omit them in this temporary copy only.
        // A real head export must preserve all tags or decline conversion.
        auto& header=source.GetHeader();
        std::size_t extra=0;
        for (auto* shape:source.GetShapes()) {
            auto* slots=header.GetBlock<nifly::BSDismemberSkinInstance>(shape->SkinInstanceRef());
            if (!slots) continue;
            auto* skin=header.GetBlock(slots->skinPartitionRef);
            if (skin && skin->numPartitions && slots->partitions.size()>skin->numPartitions) {
                extra+=slots->partitions.size()-skin->numPartitions;
                slots->partitions.resize(skin->numPartitions);
            }
        }
        nifio::convertLegacy(source,false);
        std::cerr<<extra<<'\n';
        std::ostringstream out(std::ios::binary);
        if (source.Save(out)) return 93;
        return emit(out.str());
    }
    if (argc==2 && std::string_view(argv[1])=="--effect-stream") return modelStreams(Output::effect);
    if (argc==2 && std::string_view(argv[1])=="--lighting-stream") return modelStreams(Output::lighting);
    if (argc==2 && std::string_view(argv[1])=="--managed-stream") return modelStreams(Output::managed);
    if (argc==2 && std::string_view(argv[1])=="--track-stream") return modelStreams(Output::samples);
    if (argc==2 && std::string_view(argv[1])=="--document-stream") return modelStreams(Output::document);
    const bool flags=argc==2 && std::string_view(argv[1])=="--overlay-flags";
    if (flags || (argc==2 && std::string_view(argv[1])=="--overlay")) {
#ifdef _WIN32
        _setmode(_fileno(stdin),_O_BINARY);
#endif
        const std::string input(std::istreambuf_iterator<char>(std::cin),{});
        const auto style=materials::inspectOverlay(input);
        if (!style) return 61;
        auto alpha=std::ranges::find(style->tracks,materials::OverlayTrack::Field::alpha,&materials::OverlayTrack::field);
        if (style->truncated) return 63;
        if (flags) {
            if (!style->shadows) return 74;
            using Shader=materials::OverlayStyle::Shader;
            switch (style->shader) {
            case Shader::standard: std::cout<<"standard "; break;
            case Shader::environment: std::cout<<"environment "; break;
            case Shader::glow: std::cout<<"glow "; break;
            case Shader::parallax: std::cout<<"parallax "; break;
            case Shader::occlusion: std::cout<<"occlusion "; break;
            case Shader::multilayer: std::cout<<"multilayer "; break;
            case Shader::snow: std::cout<<"snow "; break;
            case Shader::eye: std::cout<<"eye "; break;
            case Shader::face: std::cout<<"face "; break;
            case Shader::skin: std::cout<<"skin "; break;
            case Shader::hair: std::cout<<"hair "; break;
            case Shader::effect: std::cout<<"effect "; break;
            }
            std::cout<<style->shadows->receive<<' '<<style->shadows->cast<<' ';
        }
        std::cout<<style->alphaFlags<<' '<<unsigned(style->threshold)<<' '<<style->gloss<<' '
            <<style->strength<<' '<<style->subsurface<<' '<<style->rim<<' '
            <<(alpha!=style->tracks.end() ? alpha->frequency : 0)<<' '
            <<(alpha!=style->tracks.end() ? alpha->value(5) : 0)<<' '<<style->diffuse<<'\n';
        return 0;
    }
    Surface sample;
    sample.name = "Face";
    sample.host = "Face.tri";
    sample.model = "head.nif";
    sample.primary = sample.morphable = true;
    sample.points = {{-1,0,0},{1,0,0},{0,0,2}};
    sample.triangles = {{0,1,2}};
    sample.uv = {{0,0},{1,0},{0.5F,1}};
    Editor editor;
    if (!editor.add(sample)) return 1;
    const auto rigged=rigFixture(editor);
    auto edited=head::forNPC(rigged,actorTint,0xabc);
    if (!remapped(rigged) || !remapped(edited)) {
        std::cerr<<"Template pose or extra nodes leaked into remapped FaceGen skeleton.\n";
        return 71;
    }
    if (!rejected([&]{(void)rigFixture(editor,true);}) ||
        !rejected([&]{(void)head::encode(editor,{},{},{},true,head::Binding::requireTemplate);})) return 28;
    if (argc==2 && std::string_view(argv[1])=="--fixture") return emit(edited);
    const auto fixed=head::forNPC(staticRig(rigged),actorTint,0xabc);
    if (!remapped(fixed) || !checkFace(fixed,actorTint,"00000ABC.NIF") ||
        head::read(fixed).at(0).points!=head::read(edited).at(0).points) return 72;
    if (argc==2 && std::string_view(argv[1])=="--static-fixture") return emit(fixed);
    if (!legacyRig(staticRig(rigged),editor)) {
        std::cerr<<"LE partition validation or skin round trip failed.\n";
        return 94;
    }
    const auto nif = head::encode(editor,{},{});
    const auto effect=effectFixture(rigged);
    if (argc==2 && std::string_view(argv[1])=="--effect-fixture") return emit(effect);
    if (!effectTest(effect)) {
        std::cerr<<"Invalid isolated effect property or controller sequence.\n";
        return 75;
    }
    if (!lightingFixtures(rigged)) {
        std::cerr<<"Overlay lost template shader, tint or shadow settings.\n";
        return 73;
    }
    if (!spellFixture(rigged)) return 63;
    const auto look=materials::inspectOverlay(rigged);
    if (!look || look->threshold!=97 || look->alphaFlags!=4845 || look->alpha!=.625F ||
        look->specular[1]!=.5F || look->strength!=2 || look->gloss!=1.25F || !look->tracks.empty() || look->truncated ||
        materials::inspectOverlay("bad") || materials::inspectOverlay(std::string_view(nif).substr(0,40))) return 62;
    if (!orm::dyes::inspectMasks(nif).empty() || !dyeFixture(nif)) return 11;
    // Exact stock eye metadata is retained. It must not authorize
    // arbitrary control bytes, different slots or a different shader.
    auto eye=[&](std::string path,unsigned index,bool isEye) {
        nifly::NifFile file;
        std::istringstream stream(nif,std::ios::binary);
        if (file.Load(stream)) throw std::runtime_error("Cannot load eye fixture");
        auto* shape=file.GetShapes().at(0);
        auto* shader=dynamic_cast<nifly::BSLightingShaderProperty*>(file.GetShader(shape));
        if (!shader) throw std::runtime_error("Cannot find eye fixture shader");
        if (isEye) shader->SetShaderType(nifly::BSLSP_EYE);
        file.SetTextureSlot(shape,path,index);
        std::ostringstream source(std::ios::binary);
        if (file.Save(source)) throw std::runtime_error("Cannot save eye fixture");
        return head::encode(editor,{},[&](auto){return source.str();},{},true,head::Binding::requireTemplate);
    };
    if (!eye("\x08NOR",1,true).contains(std::string("\4\0\0\0\x08NOR",8)) ||
        !rejected([&]{(void)eye("\x08NOR",1,false);}) ||
        !rejected([&]{(void)eye("\x08NOR",0,true);}) ||
        !rejected([&]{(void)eye("\x08" "BAD",1,true);})) return 72;
    const auto exportError=[&](const std::string& source,std::string_view expected) {
        try { (void)head::encode(editor,{},[&](auto){return source;},{},true,head::Binding::requireTemplate); }
        catch (const std::invalid_argument& e) {
            std::string_view why=e.what();
            return why.contains("Face") && why.contains("head.nif") && why.contains(expected);
        }
        return false;
    };
    for (bool material:{true,false}) {
        nifly::NifFile file;
        std::istringstream in(nif,std::ios::binary);
        if (file.Load(in)) return 73;
        auto* shape=dynamic_cast<nifly::BSTriShape*>(file.GetShapes().at(0));
        if (!shape) return 73;
        if (material) shape->ShaderPropertyRef()->Clear();
        else shape->vertData.at(1).weights[0]=0;
        std::ostringstream stream(std::ios::binary);
        if (file.Save(stream) || !exportError(stream.str(),material ? "lighting material" : "1 of 3 vertices")) return 74;
    }
    auto shapes = head::read(nif);
    if (shapes.size() != 1 || shapes[0].name != "Face" || shapes[0].points != sample.points ||
        shapes[0].triangles != sample.triangles) return 2;
    {
        nifly::NifFile source;
        std::istringstream original(nif,std::ios::binary);
        if (source.Load(original)) return 24;
        nifly::MatTransform transform;
        transform.translation.x=4.F;
        source.SetShapeTransformSkinToBone(source.GetShapes().front(),0,transform);
        std::ostringstream output(std::ios::binary);
        if (source.Save(output)) return 25;
        const auto templateBytes=output.str();
        for (bool preserve:{true,false}) {
            const auto result=head::encode(editor,{},[&](auto){return templateBytes;},{},preserve);
            if (head::read(result).front().points!=sample.points) return 26;
            nifly::NifFile parsed;
            std::istringstream bytes(result,std::ios::binary);
            nifly::MatTransform bound;
            if (parsed.Load(bytes) || !parsed.GetShapeTransformSkinToBone(parsed.GetShapes().front(),0,bound) ||
                bound.translation.x!=(preserve ? 4.F : 0.F)) return 27;
        }
    }
    auto other = sample;
    other.host = "Brow.tri";
    other.name = "Brow";
    other.primary = false;
    if (!editor.add(other)) return 3;
    if (!fallbackTests(editor)) return 18;
    auto pair = head::encode(editor,{},[&](auto) {return nif;});
    if (head::read(pair).size() != 2) return 4;
    {
        // Extra head parts include both visible hairlines and shaderless
        // collision shapes. Classify the selected shape, never the whole file.
        nifly::NifFile file;
        std::istringstream input(pair,std::ios::binary);
        if (file.Load(input)) return 81;
        auto* brow=file.FindBlockByName<nifly::NiShape>("Brow");
        if (!brow || !brow->ShaderPropertyRef()) return 82;
        brow->ShaderPropertyRef()->index=0xffffffffU;
        std::ostringstream output(std::ios::binary);
        if (file.Save(output,nifly::NifSaveOptions{false,false})) return 83;
        auto helper=head::capture(output.str(),"Brow",3,{});
        const auto hairline=head::capture(output.str(),"Face",3,{});
        if (!helper || !hairline || !helper->physicsHelper(true,false) ||
            helper->physicsHelper(false,false) || helper->physicsHelper(true,true) ||
            hairline->physicsHelper(true,false)) return 84;
        helper->primary=true;
        if (helper->physicsHelper(true,false)) return 85;
        helper->primary=false;
        helper->morphable=true;
        if (helper->physicsHelper(true,false)) return 86;
    }
    if (!eyeImport()) throw std::runtime_error("Standalone eye and face import");
    if (!declaredScene(pair)) throw std::runtime_error("Scene roots or detached shapes");
    if (!templateNames(sample)) throw std::runtime_error("Head template name, topology or material");
    if (!reorderedRig(sample)) throw std::runtime_error("Reordered rig or topology");
    {
        auto src = head::readImport(pair);
        if (src.size()!=2 || !src.contains(0) || !src.contains(1)) return 31;
        src[0].points[0].x+=0.5F;
        src[1].points[0].y+=0.25F;
        src[1].triangles={{0,2,1}};
        // Mismatches and malformed later parts cannot leave a partial undo record.
        if (head::applyImport(editor,src,std::array{0,1}) || head::applyImport(editor,src,std::array{0,7}) ||
            head::applyImport(editor,src,std::array{0,-2})) return 32;
        src[1].triangles={{1,2,0}};
        src[1].points[0].x=3000;
        if (head::applyImport(editor,src,std::array{0,1}) || editor.actions()!=0 ||
            editor.meshes()[0].surface.points!=sample.points) return 33;
        src[1].points[0].x=-1;
        auto applied=head::applyImport(editor,src,std::array{0,1});
        if (!applied || applied->size()!=2 || editor.actions()!=2 ||
            editor.meshes()[1].surface.points!=src[1].points) return 34;
        editor.goTo(-1);
        auto partial=head::applyImport(editor,src,std::array{0});
        if (!partial || partial->size()!=1 || editor.meshes()[1].surface.points!=other.points) return 35;
        editor.goTo(-1);
        auto a=sample;
        a.points.push_back({2,0,2});
        a.triangles.push_back({1,3,2});
        auto b=a;
        b.triangles={{3,2,1},{2,0,1}};
        if (!head::compatible(a,b)) return 36;
        b.triangles[0]=b.triangles[1];
        if (head::compatible(a,b)) return 37;
    }
    {
        // A non-mesh child still occupies a gIndex. A shape outside the
        // FaceGen group must never be silently relabeled as a head part.
        nifly::NifFile file;
        std::istringstream in(pair,std::ios::binary);
        if (file.Load(in)) return 38;
        auto* group=file.FindBlockByName<nifly::NiNode>("BSFaceGenNiNodeSkinned");
        if (!group) return 39;
        auto* extra=file.AddNode("Helper",nifly::MatTransform{},group);
        auto parts=file.GetShapes();
        file.SetParentNode(parts[1],file.GetRootNode());
        file.SetParentNode(parts[0],file.GetRootNode());
        file.SetParentNode(parts[0],group);
        std::ostringstream out(std::ios::binary);
        if (!extra || file.Save(out)) return 40;
        auto imported=head::readImport(out.str());
        if (imported.size()!=1 || !imported.contains(1) || head::read(out.str()).size()!=2) return 41;
    }
    auto neutral = sample.points;
    neutral.front().x -= 0.25F;
    const auto live = head::capture(pair,"face",3,neutral);
    if (!live || live->name != "face" || live->points != neutral || live->mirrorReference != sample.points ||
        live->triangles != sample.triangles || live->uv.size() != sample.uv.size()) return 12;
    if (head::capture(pair,"Unknown",3,neutral) || head::capture(pair,"Face",4,neutral) ||
        head::capture(nif,"Face",4,{})) return 13;
    if (!head::capture(nif,"Renamed",0,neutral)) return 14;
    neutral[0].x = std::numeric_limits<float>::quiet_NaN();
    if (head::capture(nif,"Face",3,neutral)) return 15;
    for (auto input : {std::string{},nif.substr(0,49),std::string("unrelated")}) {
        try {
            auto invalid = head::read(input);
            return 5;
        } catch (const std::invalid_argument&) {}
    }
    for (int arg=1; arg<argc; ++arg) {
        const bool stream=std::string_view(argv[arg])=="--stream";
        std::ifstream file;
        if (!stream) file.open(argv[arg],std::ios::binary);
#ifdef _WIN32
        if (stream) _setmode(_fileno(stdin),_O_BINARY);
#endif
        const std::string body{std::istreambuf_iterator<char>(stream ? std::cin : file),{}};
        auto parts = head::read(body);
        Editor working;
        std::size_t n{};
        for (auto& part : parts) {
            std::vector<Vec3> local;
            for (auto p : part.points) local.push_back(part.basis.inverse(p));
            const auto bound = head::capture(body,part.name,local.size(),local);
            if (!bound || bound->triangles != part.triangles || bound->points.size() != part.points.size() ||
                bound->mirrorReference != part.points) return 16;
            for (std::size_t i=0; i<part.points.size(); ++i) {
                const auto a = part.points[i], b = bound->points[i];
                if (std::abs(a.x-b.x) > 0.001F || std::abs(a.y-b.y) > 0.001F ||
                    std::abs(a.z-b.z) > 0.001F) return 17;
            }
            part.morphable = true;
            part.model = "custom.nif";
            part.host = part.name+".tri";
            part.primary = n == 0;
            n += part.points.size();
            if (!working.add(part)) return 6;
        }
        auto edit = parts.front().points;
        edit.at(0).x += 0.125F;
        if (!working.importMesh(0,edit)) return 7;
        auto exported = head::encode(working,{},[&](auto) {return body;},{},true,head::Binding::requireTemplate);
        auto reloaded = head::read(exported);
        if (reloaded.size() != parts.size() || !working.clear(0) || !working.importMesh(0,reloaded.front().points)) return 8;
        if (std::abs(working.meshes()[0].surface.points[0].x-edit[0].x) > 0.001F) return 9;
        nifly::NifFile source;
        std::istringstream in(body,std::ios::binary);
        if (source.Load(in)) return 19;
        bool face{};
        for (auto* part : source.GetShapes()) {
            auto* shader=source.GetShader(part);
            if (shader && shader->GetShaderType()==nifly::BSLSP_FACE) face=true;
        }
        if (face) {
            auto npc=head::forNPC(exported,actorTint,0xabc);
            if (!checkFace(npc,actorTint,"00000ABC.NIF")) return 20;
            nifly::NifFile converted;
            std::istringstream bytes(npc,std::ios::binary);
            if (converted.Load(bytes)) return 21;
            for (auto* part : source.GetShapes()) {
                auto* dst=converted.FindBlockByName<nifly::NiShape>(part->name.get());
                std::vector<std::string> before,after;
                source.GetShapeBoneList(part,before);
                converted.GetShapeBoneList(dst,after);
                if (!dst || (!before.empty() && before!=after)) return 22;
            }
        }
        if (stream) return emit(face ? head::forNPC(exported,actorTint,0xabc) : exported);
        std::cout << "NIF round trip verified for " << n << " vertices in " << parts.size() << " shapes"
            << (face ? " with NPC skin, bones and tint" : "") << '\n';
    }
    return 0;
} catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 10;
}
