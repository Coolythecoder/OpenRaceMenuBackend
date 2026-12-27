#include "orm/Configuration.h"
#include "orm/MenuData.h"

#include <fstream>
#include <map>
#include <set>

namespace orm {
namespace {
// The Windows profile API resolves the first key in a section, strips outer
// quotes and returns at most 255 bytes with the reference's 256-byte buffer.
using Key = std::pair<std::string,std::string>;
struct Field {
    std::string value;
    std::size_t layer;
};
struct Profile {
    std::map<Key,Field> fields;
    std::vector<std::string>& warnings;

    void read(std::string_view text,std::size_t index)
    {
        std::set<Key> seen;
        std::set<std::string> sections;
        std::string section;
        eachLine(text,[&](std::string_view line) {
            if (line.front()=='[') {
                const auto end=line.find(']');
                section=end>1 && end<=128 ? lower(trim(line.substr(1,end-1))) : "";
                if (!sections.insert(section).second) section.clear();
                return;
            }
            const auto eq=line.find('=');
            if (section.empty() || !eq || eq>128) return;
            Key key{section,lower(trim(line.substr(0,eq)))};
            if (!seen.insert(key).second) return;
            auto value=trim(line.substr(eq+1));
            if (value.size()>=2 && value.front()==value.back() &&
                (value.front()=='"' || value.front()=='\'')) {
                value=value.substr(1,value.size()-2);
            }
            if (!value.empty()) fields.insert_or_assign(key,Field{std::string(value.substr(0,255)),index});
        });
    }

    template<class T>
    void get(std::string_view section,std::string_view key,T& out) const
    {
        auto it=fields.find({lower(section),lower(key)});
        if (it==fields.end()) return;
        const auto& field=it->second;
        auto warn=[&] {
            warnings.emplace_back(std::string(Configuration::names[field.layer])+" ["+
                std::string(section)+"] "+std::string(key)+" rejected");
        };
        if constexpr (std::is_same_v<T,std::string>) {
            if (key=="sDefaultTexture" && !menu::texture(field.value)) return warn();
            out=field.value;
        } else {
            auto input=trim(field.value);
            if (input.starts_with('+')) input.remove_prefix(1);
            if (input.empty()) return warn();
            const auto* first=input.data();
            const auto* last=first+input.size();
            // Decimal numeric prefixes allow the inline comments in skee64.ini.
            // Reject overflows and non-finite input before narrowing.
            if constexpr (std::is_floating_point_v<T>) {
                T number{};
                auto [end,ec]=std::from_chars(first,last,number);
                if (ec!=std::errc{} || end==first || !std::isfinite(number)) return warn();
                out=number;
            } else {
                std::uint64_t number{};
                const bool negative=input.front()=='-';
                if (negative) ++first;
                auto [end,ec]=std::from_chars(first,last,number,10);
                if (ec!=std::errc{} || end==first) return warn();
                if constexpr (std::is_same_v<T,bool>) {
                    if (number>UINT32_MAX) return warn();
                    out=number!=0;
                } else {
                    if (negative) return warn();
                    if (key=="iNumOverlays" || key=="iSpellOverlays") number=std::min<std::uint64_t>(number,127);
                    if (key=="iAlphaThreshold") number=std::min<std::uint64_t>(number,255);
                    if ((key=="iScaleMode" && number>3) || (key=="iBodyMorphMode" && number>2) ||
                        number>std::numeric_limits<T>::max()) return warn();
                    out=static_cast<T>(number);
                }
            }
        }
    }
};

// The supported names are ASCII. Keep UTF-8 values verbatim and transcode
// UTF-16 LE profiles written by Windows editors, rejecting invalid surrogates.
bool decode(std::string& text)
{
    if (!text.starts_with("\xff\xfe")) return !text.contains('\0');
    if (text.size()%2!=0) return false;
    std::string result;
    auto word=[&](std::size_t i) {
        return std::uint32_t(static_cast<unsigned char>(text[i])) |
            (std::uint32_t(static_cast<unsigned char>(text[i+1]))<<8);
    };
    for (std::size_t i=2;i<text.size();i+=2) {
        auto c=word(i);
        if (c==0 || (c>=0xdc00 && c<=0xdfff)) return false;
        if (c>=0xd800 && c<=0xdbff) {
            i+=2;
            if (i>=text.size() || word(i)<0xdc00 || word(i)>0xdfff) return false;
            c=0x10000+((c-0xd800)<<10)+(word(i)-0xdc00);
        }
        if (c<128) {result.push_back(static_cast<char>(c));continue;}
        if (c<0x800) result.push_back(static_cast<char>(0xc0|(c>>6)));
        else {
            if (c<0x10000) result.push_back(static_cast<char>(0xe0|(c>>12)));
            else {
                result.push_back(static_cast<char>(0xf0|(c>>18)));
                result.push_back(static_cast<char>(0x80|((c>>12)&63)));
            }
            result.push_back(static_cast<char>(0x80|((c>>6)&63)));
        }
        result.push_back(static_cast<char>(0x80|(c&63)));
    }
    text=std::move(result);
    return true;
}

void brush(const Profile& ini,const std::string& section,sculpt::Range& range,float smallest,float largest)
{
    auto r=range;
    ini.get(section,"dbDefault",r.value);
    ini.get(section,"dbMin",r.minimum);
    ini.get(section,"dbMax",r.maximum);
    ini.get(section,"dbInterval",r.step);
    if (r.minimum<smallest || r.maximum>largest || r.minimum>r.maximum ||
        r.step<0 || r.step>largest || (!r.step && r.maximum!=r.minimum)) {
        ini.warnings.emplace_back("Invalid brush limits ["+section+"]");
        return;
    }
    r.value=std::clamp(r.value,r.minimum,r.maximum);
    range=r;
}
}  // namespace

Configuration Configuration::load(const std::filesystem::path& plugins)
{
    Configuration result;
    std::array<std::string,names.size()> storage;
    Layers layers{};
    for (std::size_t i=0;i<names.size();++i) {
        auto file=plugins/names[i];
        std::error_code error;
        if (!std::filesystem::exists(file,error) && !error) continue;
        const auto length=std::filesystem::file_size(file,error);
        if (error || length>fileLimit) {
            result.warnings.emplace_back(std::string(names[i])+" is unreadable or larger than 1 MiB");
            continue;
        }
        auto& text=storage[i];
        text.resize(static_cast<std::size_t>(length));
        std::ifstream stream(file,std::ios::binary);
        if (!stream.read(text.data(),static_cast<std::streamsize>(length)) || !decode(text)) {
            result.warnings.emplace_back(std::string(names[i])+" failed to read or decode");
            continue;
        }
        layers[i]=text;
        result.loaded[i]=true;
    }
    result.apply(layers);
    return result;
}

void Configuration::apply(Layers layers)
{
    Profile ini{{},warnings};
    for (std::size_t i=0;i<layers.size();++i) ini.read(layers[i],i);
    auto merge=static_cast<unsigned>(body.merge);
    ini.get("General","iBodyMorphMode",merge);
    body.merge=static_cast<obm::Merge>(merge);
    ini.get("General","iScaleMode",body.scaleMode);
    ini.get("General","bDeferredBodyMorph",body.deferred);
    ini.get("General","bParallelMorphing",body.parallel);
    ini.get("General","bBodyMorphGPUCopy",body.gpuCopy);
    ini.get("General","bBodyMorphRebind",body.rebind);
    ini.get("General","uTintHairSlot",hairSlot);
    std::uint64_t cache=body.cacheBytes.value_or(0);
    ini.get("General","uBodyMorphMemoryLimit",cache);
    body.cacheBytes=std::min<std::uint64_t>(cache,1ULL<<30);

    ini.get("Editor","bRememberCameraOffsets",rememberCameraOffsets);
    ini.get("Features","bEnableOverlays",overlays.enabled);
    ini.get("Features","bEnableFaceOverlays",overlays.face);
    ini.get("Features","bEnableSculpting",sculpting);
    ini.get("Features","bEnableHeadExport",headExport);
    ini.get("Features","bEnableBodyGen",body.bodyGen);
    ini.get("Features","bEnableBodyMorph",body.bodyMorph);
    ini.get("Features","bEnableAutoTransforms",body.autoTransforms);
    ini.get("Features","bEnableEquippableTransforms",body.equippableTransforms);
    ini.get("Features","bEnableTintSync",tintSync);
    ini.get("Features","bEnableTintInventory",tintInventory);
    ini.get("Features","bEnableTintHairSlot",tintHair);
    ini.get("Features","bEnableTangentSpaceCorrection",body.tangentCorrection);
    ini.get("Features","bEnableFaceNormalRecalculate",body.faceNormals);
    ini.get("Features","bEnableBodyNormalRecalculate",body.recalculateNormals);
    ini.get("Features","bEnableEarlyRegistration",earlyRegistration);
    ini.get("Hooks","bBipedAttach",hooks.bipedAttach);
    ini.get("Hooks","bNativeSliders",hooks.nativeSliders);
    ini.get("Hooks","bMorphUpdates",hooks.morphUpdates);
    ini.get("Hooks","bMorphExtensions",hooks.morphExtensions);
    ini.get("Hooks","bSliderCallbacks",hooks.sliderCallbacks);
    ini.get("Hooks","bTintInventory",hooks.tintInventory);
    ini.get("Hooks","bHeadPreprocessing",hooks.headPreprocessing);
    ini.get("Hooks","bFaceOverlays",hooks.faceOverlays);
    ini.get("Hooks","bTinting",hooks.tinting);
    ini.get("Overlays","bPlayerOnly",overlays.playerOnly);
    ini.get("Overlays","bImmediateArmor",overlays.immediateArmor);
    ini.get("Overlays","bImmediateFace",overlays.immediateFace);
    for (std::size_t i=0;i<materials::parts.size();++i) {
        const auto section="Overlays/"+std::string(materials::parts[i]);
        ini.get(section,"iNumOverlays",overlays.slots[i]);
        ini.get(section,"iSpellOverlays",overlays.spells[i]);
    }
    ini.get("Overlays/Data","bAlphaOverride",overlays.alphaOverride);
    ini.get("Overlays/Data","iAlphaFlags",overlays.alphaFlags);
    ini.get("Overlays/Data","iAlphaThreshold",overlays.alphaThreshold);
    ini.get("Overlays/Data","bForceDecal",overlays.forceDecal);
    ini.get("Overlays/Data","sDefaultTexture",overlays.defaultTexture);
    ini.get("FaceGen","sTemplateRace",face.templateRace);
    ini.get("FaceGen","fSliderMultiplier",face.sliderMultiplier);
    ini.get("FaceGen","fSliderInterval",face.sliderInterval);
    if (face.sliderMultiplier<=0) face.sliderMultiplier=0.01F;
    face.sliderMultiplier=std::min(face.sliderMultiplier,10.F);
    if (face.sliderInterval<=0) face.sliderInterval=0.01F;
    face.sliderInterval=std::min(face.sliderInterval,1.F);
    ini.get("FaceGen","bDisableFaceGenCache",face.disableCache);
    ini.get("FaceGen","bExternalHeads",face.externalHeads);
    ini.get("FaceGen","bExtendedMorphs",face.extendedMorphs);
    ini.get("FaceGen","bAllowAllMorphs",face.allowAllMorphs);
    ini.get("FaceGen","bAllowAnyRacePart",face.allowAnyRacePart);
    ini.get("FaceGen","bAllowAnyGenderPart",face.allowAnyGenderPart);
    ini.get("FaceGen","bExportSkinToBone",face.exportSkinToBone);
    ini.get("Sculpting","fPanSpeed",sculpt.panSpeed);
    ini.get("Sculpting","fFOV",sculpt.fov);
    ini.get("Sculpting","iWidth",sculpt.width);
    ini.get("Sculpting","iHeight",sculpt.height);
    ini.get("Sculpting","fBackgroundR",sculpt.background[0]);
    ini.get("Sculpting","fBackgroundG",sculpt.background[1]);
    ini.get("Sculpting","fBackgroundB",sculpt.background[2]);
    ini.get("Sculpting","fBackgroundA",sculpt.background[3]);
    ini.get("Sculpting","fOffsetX",sculpt.offset[0]);
    ini.get("Sculpting","fOffsetY",sculpt.offset[1]);
    ini.get("Sculpting","fOffsetZ",sculpt.offset[2]);
    ini.get("Sculpting","bDrawBrushPoint",sculpt.drawPoint);
    ini.get("Sculpting","bDrawBrushRadius",sculpt.drawRadius);
    for (auto* d : {&sculpt.width,&sculpt.height}) {
        if (*d<64 || *d>4096 || *d%8!=0) {
            warnings.emplace_back("Sculpt dimension must be a multiple of 8 between 64 and 4096");
            *d=1024;
        }
    }
    if (sculpt.fov<1 || sculpt.fov>175) sculpt.fov=45;
    sculpt.panSpeed=std::clamp(sculpt.panSpeed,-10.F,10.F);
    for (auto& c : sculpt.background) c=std::clamp(c,0.F,1.F);
    for (auto& c : sculpt.offset) c=std::clamp(c,-1000.F,1000.F);
    constexpr const char* tools[]{"MaskAdd","MaskSubtract","Inflate","Deflate","Move","Smooth"};
    for (std::size_t i=0;i<sculpt.brushes.size();++i) {
        auto& b=sculpt.brushes[i];
        const auto section="Brush/"+std::string(tools[i])+"/";
        brush(ini,section+"Radius",b.radius,0.0001F,1000.F);
        brush(ini,section+"Strength",b.strength,0.F,i==5 ? 1.F : 100.F);
        brush(ini,section+"Falloff",b.falloff,0.F,100.F);
    }
}

void BodySettings::parse(std::string_view text)
{
    Configuration c;
    c.body=*this;
    c.apply({text});
    *this=c.body;
}

void materials::Settings::parse(std::string_view text)
{
    Configuration c;
    c.overlays=*this;
    c.apply({text});
    *this=std::move(c.overlays);
}
}  // namespace orm
