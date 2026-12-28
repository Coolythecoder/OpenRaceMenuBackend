#include "FaceRuntime.h"
#include "GameQueue.h"
#include "Configuration.h"
#include "Resources.h"
#include "State.h"
#include "body/Partition.h"
#include "orm/Text.h"
#include "orm/FaceLayer.h"
#include "orm/FaceAPI.h"
#include "orm/FaceChannels.h"
#include "orm/MenuLabels.h"
#include "orm/HeadParts.h"
#include "orm/FaceLoad.h"
#include "orm/FaceModels.h"
#include "orm/Sliders.h"

#include <format>
#include <mutex>
#include <set>

namespace orm::plugin {
namespace {

face::Catalog catalog;
face::ExtendedParts<RE::BGSHeadPart> extendedParts;
constexpr auto prefix = face::callbackPrefix;
using MorphData = RE::BSFaceGenBaseMorphExtraData;
struct Applied {
    face::LayerOwner owner;
    std::string host;
    RE::NiPointer<MorphData> buffer;
    RE::NiPoint3* vertices{};
    std::uintptr_t shapeIdentity{};
    bool pendingRefresh{};
    std::vector<RE::NiPoint3> original;
    std::vector<RE::NiPoint3> result;
    std::shared_ptr<body::FaceLighting> lighting;

    void detach()
    {
        if (lighting) ++lighting->revision;
        lighting.reset();
        buffer.reset();
        vertices=nullptr;
        shapeIdentity=0;
        pendingRefresh=false;
    }
};
// Release FOD references on actor unload or game revert before engine teardown.
auto& applied = *new std::map<RE::FormID, std::map<RE::FormID, Applied>>;
std::recursive_mutex faceMutex;

face::TriCache cache;

std::shared_ptr<const face::Tri> tri(const std::string& file)
{
    try {
        return cache.get(file,[](const std::string& path) {
            return resource("meshes\\"+path,face::TriCache::limit);
        });
    } catch (const std::invalid_argument& e) {
        SKSE::log::warn("Face TRI {}: {}",file,e.what());
        return {};
    }
}

// A race can share face sliders with the template only when it shares
// the chargen TRI or both headers describe the same nonempty vertex set.
void raceMaps()
{
    auto* data=RE::TESDataHandler::GetSingleton();
    if (!data) return;
    const auto& cfg=config().face;
    RE::TESRace* base{};
    auto& races=data->GetFormArray<RE::TESRace>();
    for (auto* race:races) {
        if (race && !race->IsDeleted() && lower(race->formEditorID.c_str())==lower(cfg.templateRace)) {
            base=race;
            break;
        }
    }
    using Part=RE::BGSHeadPart;
    using Type=Part::HeadPartType;
    using Morph=Part::MorphIndices;
    const auto host=[](Part* part,Morph::MorphIndex kind) {
        const auto* path=part ? part->morphs[kind].GetModel() : nullptr;
        return path ? face::pathKey(path) : std::string{};
    };
    std::map<std::string,std::uint32_t> dimensions;
    const auto vertices=[&](const std::string& path) {
        auto [it,fresh]=dimensions.try_emplace(path,0);
        if (fresh) {
            auto bytes=resourcePrefix("meshes\\"+path,12);
            if (bytes && bytes->starts_with("FRTRI003")) std::memcpy(&it->second,bytes->data()+8,4);
            if (it->second>65535) it->second=0;
        }
        return it->second;
    };
    std::set<std::string> known;
    std::array<std::map<Type,std::string>,2> parts;
    for (unsigned sex=0;base && sex<2;++sex) {
        const auto* details=base->faceRelatedData[sex];
        if (!details || !details->headParts) continue;
        for (auto* part:*details->headParts) if (part) {
            auto name=host(part,Morph::kChargenMorph);
            if (!name.empty()) {
                parts[sex].try_emplace(part->type.get(),name);
                known.insert(name);
            }
            if (auto race=host(part,Morph::kRaceMorph); !race.empty()) known.insert(std::move(race));
        }
    }
    constexpr const char* keys[]{"iNoseMorphCount","iBrowMorphCount","iEyeMorphCount","iLipMorphCount"};
    auto* settings=RE::GameSettingCollection::GetSingleton();
    std::array<unsigned,std::size(keys)> counts{};
    if (cfg.allowAllMorphs && settings) {
        for (std::size_t i=0;i<counts.size();++i) {
            auto* setting=settings->GetSetting(keys[i]);
            if (!setting || setting->GetType()!=RE::Setting::Type::kInteger) continue;
            const auto value=setting->GetInteger();
            if (value>0 && value<=64) counts[i]=static_cast<unsigned>(value);
        }
    }
    for (auto* race:races) {
        if (!race || race->IsDeleted()) continue;
        for (unsigned sex=0;sex<2;++sex) {
            auto* details=race->faceRelatedData[sex];
            if (!details) continue;
            for (std::size_t i=0;i<counts.size();++i) if (counts[i]) {
                details->availableMorphs[i].morphFlags=UINT32_MAX;
                details->availableMorphs[i].unk04=UINT32_MAX;
                details->numFlagsSet[i]=counts[i];
            }
            if (!base || base==race || !race->data.flags.any(RE::RACE_DATA::Flag::kFaceGenHead) ||
                !details->headParts || race->formEditorID.empty()) continue;
            bool compatible=false;
            for (auto* part:*details->headParts) {
                auto name=host(part,Morph::kChargenMorph);
                if (name.empty()) continue;
                if (!known.contains(name)) {
                    const auto source=parts[sex].find(part->type.get());
                    if (source==parts[sex].end()) continue;
                    auto n=vertices(name);
                    if (!n || n!=vertices(source->second)) continue;
                    catalog.bindHost(name,source->second,n,n);
                }
                compatible|=part->type==Type::kFace;
            }
            if (compatible) catalog.inherit(race->formEditorID.c_str(),cfg.templateRace,sex!=0);
        }
    }
}

const face::Sliders& sliders(RE::TESNPC& npc)
{
    const auto* id = npc.race ? npc.race->GetFormEditorID() : nullptr;
    return catalog.sliders(id ? id : "", npc.GetSex() == RE::SEXES::kFemale);
}

std::vector<RE::BGSHeadPart*> choices(RE::TESNPC& npc, std::uint32_t type,
    RE::BGSHeadPart** reset = nullptr)
{
    std::vector<RE::BGSHeadPart*> result;
    auto* data = RE::TESDataHandler::GetSingleton();
    if (!data || !npc.race || npc.GetSex() >= RE::SEXES::kTotal ||
        type > face::maxSliderType) return result;
    using Flag = RE::BGSHeadPart::Flag;
    const auto flag = npc.GetSex() == RE::SEXES::kFemale ? Flag::kFemale : Flag::kMale;
    for (auto* part : data->GetFormArray<RE::BGSHeadPart>()) {
        if (extendedParts.selectable(part,type) &&
            (config().face.allowAnyGenderPart || part->flags.any(flag)) &&
            (config().face.allowAnyRacePart || (part->validRaces && part->validRaces->HasForm(npc.race)))) {
            if (extendedParts.resetPart(*part)) {
                if (reset) *reset=part;
            } else result.push_back(part);
        }
    }
    return result;
}

RE::BGSHeadPart* defaultPart(RE::TESNPC& npc, std::uint32_t type)
{
    const auto sex = npc.GetSex();
    if (!npc.race || sex >= RE::SEXES::kTotal) return nullptr;
    const auto* details = npc.race->faceRelatedData[sex];
    if (!details || !details->headParts) return nullptr;
    RE::BGSHeadPart* result{};
    for (auto* part : *details->headParts) {
        if (part && !part->IsDeleted() && !part->IsExtraPart() &&
            part->type.underlying() == type) result = part;
    }
    return result;
}

face::MeshCheck observeMesh(RE::BSGeometry& shape,const Applied& layer)
{
    auto* tri=shape.AsDynamicTriShape();
    if (!tri || tri->GetTrishapeRuntimeData().vertexCount!=layer.result.size()) return {};
    auto& rt=tri->GetDynamicTrishapeRuntimeData();
    RE::BSSpinLockGuard guard(rt.lock);
    if (!rt.dynamicData) return {};
    return face::checkMesh({static_cast<const std::byte*>(rt.dynamicData),rt.dataSize},
        layer.original,layer.result);
}

bool update(RE::FormID id,const HeadMesh& mesh,Applied& old,std::span<const Vec3> delta,
            bool restore,FacePass pass,face::LoadReport* report)
{
    auto& buffer = *mesh.positions;
    auto* points = buffer.vertexData;
    if (buffer.vertexCount != delta.size() || !points || buffer.modelVertexCount < delta.size()) return false;
    auto* tri=mesh.shape->AsTriShape();
    if (tri && tri->GetTrishapeRuntimeData().vertexCount!=delta.size()) return false;
    const bool entering=pass==FacePass::opening;
    const bool replaced=old.buffer.get()!=&buffer || old.vertices!=points || old.original.size()!=delta.size();
    if (replaced) {
        old.detach();
        old.buffer.reset(&buffer);
        old.vertices=points;
    }
    // Renderer geometry can be replaced without replacing its FOD.
    // Keep the address as an identity only. Never dereference it later.
    const auto shape=reinterpret_cast<std::uintptr_t>(mesh.shape.get());
    const bool newShape=old.shapeIdentity!=shape;
    old.shapeIdentity=shape;
    const auto layer=face::applyLayer(std::span{points,delta.size()},old.original,old.result,delta,replaced);
    if (entering || layer.inherited) {
        SKSE::log::info("Face layer {:08X} on part {:08X}: editor entry {}, replaced {}, inherited {} vertices, updated {}",
            id,mesh.part->GetFormID(),entering,replaced,layer.inherited,layer.changed);
    }
    // FaceGen can retain both the FOD and the shape while regenerating
    // the independent dynamic positions. Only a proven return to neutral
    // warrants another refresh. Never write an animation buffer ourselves.
    const auto before=report ? observeMesh(*mesh.shape,old) : face::MeshCheck{};
    const bool requested=layer.changed || entering || layer.inherited || newShape ||
        pass==FacePass::loaded || (report && old.pendingRefresh);
    const bool repair=!requested && before.reset();
    const bool redraw=(requested || repair) && (!report || before.available);
    if (redraw) {
        using Rebuild = std::uint32_t (*)(RE::NiAVObject*);
        static REL::Relocation<Rebuild> rebuild{REL::RelocationID(26458, 27044)};
        rebuild(mesh.shape.get());
    }
    if (report) {
        // UpdateModelFace has no success result. Sample the actual float4
        // array again under its own lock, outside the engine call.
        const auto after=redraw ? observeMesh(*mesh.shape,old) : before;
        old.pendingRefresh=!after.available || (redraw && !after.exact());
        report->mesh.observe(after,redraw,repair);
        ++report->parts;
        report->inherited+=layer.inherited;
        report->changed+=layer.changed;
        report->rebuilt+=redraw;
    }
    if (redraw || restore) body::scheduleLighting(id,mesh.shape,old.lighting,restore);
    return true;
}

}  // namespace

std::string sculptHostName(RE::BGSHeadPart& part)
{
    using Index = RE::BGSHeadPart::MorphIndices;
    for (auto index : {Index::kChargenMorph, Index::kDefaultMorph, Index::kRaceMorph}) {
        const char* file = part.morphs[index].GetModel();
        if (file && *file) return file;
    }
    return {};
}

void beginFaceSession()
{
    if (!config().face.disableCache) return;
    std::scoped_lock lock(faceMutex);
    cache.clear();
}

void prepareHeadPartLists()
{
    static_assert(face::primaryTypes==static_cast<unsigned>(RE::BGSHeadPart::HeadPartType::kTotal));
    auto* data=RE::TESDataHandler::GetSingleton();
    if (!data) return;
    std::size_t count{};
    for (auto* part:data->GetFormArray<RE::BGSHeadPart>()) {
        if (!extendedParts.isolate(part)) continue;
        if (++count<=32) {
            const auto* file=part->GetFile(0);
            SKSE::log::info("Head part guard: {:08X} {} type {} from {} excluded from vanilla sliders",
                part->GetFormID(),part->formEditorID.c_str(),part->type.underlying(),
                file ? file->GetFilename() : std::string_view{"unknown"});
        }
    }
    if (count) SKSE::log::info("Head part guard: isolated {} extended head parts",count);
}

void loadFaceAssets()
try {
    for (auto* file : activeFiles()) {
        catalog.load(file->GetFilename(), [](std::string_view path) -> std::optional<std::string> {
            return resource("meshes\\actors\\character\\FaceGenMorphs\\" + std::string(path));
        }, {config().face.extendedMorphs, config().hooks.morphExtensions});
    }
    raceMaps();
    SKSE::log::info("FaceGenMorphs: {} races, {} TRI hosts", catalog.raceCount(), catalog.hostCount());
} catch (const std::exception& e) {
    SKSE::log::warn("FaceGenMorphs: {}", e.what());
}

// The actor can still cache the previous FaceGen node while the new
// third-person root is being attached. A successful load check must
// address the head in the player's current third-person tree.
static RE::BSFaceGenNiNode* currentHead(RE::Actor& actor,face::LoadReport* report)
{
    auto* cached=actor.GetFaceNodeSkinned();
    if (!report || !actor.IsPlayerRef()) return cached;
    auto* live=face::attachedHead(actor.Get3D1(false),cached,[](RE::NiAVObject& third) {
        auto* named=third.GetObjectByName("BSFaceGenNiNodeSkinned");
        return named ? netimmerse_cast<RE::BSFaceGenNiNode*>(named) : nullptr;
    });
    report->mesh.alternateHead=live && live!=cached;
    return live;
}

static std::vector<HeadMesh> collectHeadMeshes(RE::Actor& actor,face::LayerFrame* frame,
    face::LoadReport* report=nullptr)
{
    std::vector<HeadMesh> result;
    auto* npc = actor.GetActorBase();
    auto* head = currentHead(actor,report);
    if (!npc || (!head && !frame)) return result;
    const bool overlay = npc->HasOverlays();
    auto** parts = overlay ? npc->GetBaseOverlays() : npc->headParts;
    const auto count = overlay ? npc->GetNumBaseOverlays() : static_cast<std::uint32_t>(npc->numHeadParts);
    if (!parts || !count || count > 256) return result;
    if (frame) frame->enumerated=true;
    std::set<RE::BGSHeadPart*> seen;
    std::set<RE::BSGeometry*> shapes;
    const auto add = [&](this auto&& self, RE::BGSHeadPart* part) -> void {
        if (!part || seen.size() >= 256 || !seen.insert(part).second) return;
        if (frame) frame->expected.emplace(part->GetFormID(),sculptHostName(*part));
        auto* node = !head || part->formEditorID.empty() ? nullptr : head->GetObjectByName(part->formEditorID);
        auto* shape = node ? node->AsGeometry() : nullptr;
        if (shape && shapes.insert(shape).second) {
            auto* extra = shape->GetExtraData("FOD");
            auto* fod = extra ? netimmerse_cast<MorphData*>(extra) : nullptr;
            if (fod && (!fod->vertexData || !fod->vertexCount || fod->vertexCount > 65535 ||
                    fod->modelVertexCount < fod->vertexCount)) fod = nullptr;
            result.push_back({part, RE::NiPointer{shape}, RE::NiPointer{fod}, sculptHostName(*part)});
        }
        for (auto* extra : part->extraParts) self(extra);
    };
    for (std::uint32_t i = 0; i < count; ++i) add(parts[i]);
    return result;
}

std::vector<HeadMesh> headMeshes(RE::Actor& actor)
{
    return collectHeadMeshes(actor,nullptr);
}

void applyHair(RE::Actor& actor, std::uint32_t rgb,bool selectCustom)
{
    // Only the player's optional, dedicated custom color is writable.
    // Never change a race palette entry or a caller-supplied NPC form.
    if (&actor==RE::PlayerCharacter::GetSingleton()) {
        auto* npc=actor.GetActorBase();
        auto* palette=npc && npc->headRelatedData ? npc->headRelatedData->hairColor : nullptr;
        auto* form=assetForm("RaceMenu.esp|801");
        auto* custom=form && !form->IsDeleted() ? form->As<RE::BGSColorForm>() : nullptr;
        if (npc && custom && (selectCustom || palette==custom)) {
            custom->color=RE::Color(rgb);
            if (selectCustom && palette!=custom) {
                npc->SetHairColor(custom);
                npc->AddChange(RE::TESNPC::ChangeFlags::kFace);
            }
            if (selectCustom) RE::PlayerCharacter::GetSingleton()->UpdateHairColor();
        }
    }
    if (auto* root = actor.GetFaceNodeSkinned()) {
        const auto component = [&](unsigned shift) { return static_cast<float>((rgb >> shift) & 255) / 255.0F; };
        root->UpdateHairColor({component(16), component(8), component(0)});
    }
}

bool applyFaceChanges(RE::Actor& actor,const AppearanceData& data,bool includeHair,FacePass pass,
                      face::LoadReport* report)
{
    if (report) report->count(data);
    std::set<const SculptHost*> matched;
    const bool entering=pass==FacePass::opening;
    std::scoped_lock lock(faceMutex);
    if (includeHair && data.hair) applyHair(actor, *data.hair);
    auto* npc = actor.GetActorBase();
    const auto id = actor.GetFormID();
    if (!npc) return false;
    if (data.sculpt.empty() && data.custom.empty() && !applied.contains(id)) return true;
    face::TargetPass targets{face::weights(sliders(*npc),data.custom)};
    auto& state = applied[id];
    face::LayerFrame frame;
    frame.owner={npc->GetFormID(),npc->race ? npc->race->GetFormID() : 0,static_cast<std::uint32_t>(npc->GetSex())};
    const auto parts=collectHeadMeshes(actor,&frame,report);
    for (const auto& mesh : parts) {
        if (!mesh.positions || mesh.host.empty()) continue;
        const auto partID = mesh.part->GetFormID();
        std::vector<Vec3> offsets(mesh.positions->vertexCount);
        targets.apply(mesh.host,offsets,catalog,tri);
        const auto* sculpt=face::findSculpt(data,mesh.host);
        if (sculpt) {
            if (!face::addSculpt(offsets,*sculpt)) {
                SKSE::log::warn("Skipped incompatible sculpt for {} ({} versus {} vertices)",
                    mesh.host, sculpt->vertices, offsets.size());
                sculpt=nullptr;
            }
        }
        if (std::ranges::any_of(offsets, [](const Vec3& v) {
            return !(std::abs(v.x) <= 1000 && std::abs(v.y) <= 1000 && std::abs(v.z) <= 1000);
        })) continue;
        const bool changed = std::ranges::any_of(offsets, [](const Vec3& v) { return v != Vec3{}; });
        if (!changed && !state.contains(partID)) {
            if (report && sculpt && matched.insert(sculpt).second) report->matched+=sculpt->offsets.size();
            continue;
        }
        auto& record=state[partID];
        frame.bind(record,mesh.host);
        if (!update(id,mesh,record,offsets,!changed,pass,report)) continue;
        if (report && sculpt && matched.insert(sculpt).second) report->matched+=sculpt->offsets.size();
        if (changed) frame.painted.insert(partID);
        else state.erase(partID);  // Keep the final queued lighting restore valid.
    }
    if (report) {
        report->targets=targets.wanted().size();
        report->resolved=targets.matched();
    }
    const auto suspended=frame.finish(state);
    if (entering && suspended)
        SKSE::log::info("Face layer {:08X}: retained {} baselines while waiting for head geometry",id,suspended);
    if (state.empty()) applied.erase(id);
    if (suspended) return false;
    if (id!=0x14 || pass==FacePass::normal) return true;
    // Do not read absent parts' TRI models on ordinary scene updates.
    const auto ready=[&](RE::FormID part) {
        return std::ranges::any_of(parts,[&](const auto& p) {
            return p.part->GetFormID()==part && p.positions;
        });
    };
    return targets.complete() && !frame.pending(data,targets.wanted(),catalog,ready,tri);
}

void releaseFace(RE::FormID id)
{
    std::scoped_lock lock(faceMutex);
    if (id) applied.erase(id);
    else retireCollection(applied);
}

std::optional<face::SliderInfo> faceSliderInfo(RE::TESNPC& npc, std::string_view callback,
    std::vector<RE::BGSHeadPart*>& parts)
{
    if (!config().hooks.nativeSliders || !npc.race || npc.GetSex() >= RE::SEXES::kTotal) return {};
    auto info = face::sliderInfo(sliders(npc), callback);
    if (info && info->partType) parts = choices(npc, *info->partType);
    return info;
}

std::vector<std::string> faceSliders(RE::Actor& actor)
{
    std::vector<std::string> result;
    auto* npc = actor.GetActorBase();
    if (!npc || !config().hooks.nativeSliders) return result;
    const auto& cfg=config().face;
    auto data = actorLook(actor);
    const auto values=face::channels(data.custom);
    for (const auto& [key, s] : sliders(*npc)) {
        auto maxValue = s.maximum(cfg.sliderMultiplier);
        const auto stored=values.find(key);
        auto value=stored==values.end() ? 0.F : stored->second;
        if (s.kind == face::Slider::Kind::headPart) {
            const auto list = choices(*npc, s.count);
            if (list.empty()) continue;
            maxValue = static_cast<float>(list.size() - 1);
            auto* current=face::currentPrimary<RE::BGSHeadPart>(*npc,s.count);
            value=static_cast<float>(face::currentIndex<RE::BGSHeadPart>(list,current));
        }
        const auto tag = s.category == 512 ? "ORM.Extra" : s.category == 1024 ? "ORM.Expressions" : "";
        result.push_back(std::format("{};;{};;{}{};;{};;{};;{};;{};;{};;0",
            menu::displayLabel(s.name,true,translatedLabel), s.category, prefix, s.name,
            std::min(value, s.minimum(cfg.sliderMultiplier)), std::max(value, maxValue),
            s.step(cfg.sliderInterval), value, tag));
    }
    return result;
}

bool setFaceSlider(RE::Actor& actor, std::string_view callback, float value)
{
    auto* npc = actor.GetActorBase();
    if (!config().hooks.sliderCallbacks || !npc || !callback.starts_with(prefix) || !std::isfinite(value)) return false;
    const auto& definitions = sliders(*npc);
    const auto key = lower(callback.substr(prefix.size()));
    const auto it = definitions.find(key);
    if (it == definitions.end()) return false;
    const auto& slider = it->second;
    if (slider.kind == face::Slider::Kind::headPart) {
        RE::BGSHeadPart* reset{};
        const auto list = choices(*npc, slider.count, &reset);
        if (list.empty()) return false;
        auto* current=face::currentPrimary<RE::BGSHeadPart>(*npc,slider.count);
        auto* target = selectHeadPart<RE::BGSHeadPart>(list, value, current,
            value == -1 && slider.count<face::primaryTypes ? defaultPart(*npc, slider.count) : reset);
        if (!target) return false;
        if (current == target) return true;
        npc->ChangeHeadPart(target);
        npc->AddChange(RE::TESNPC::ChangeFlags::kFace);
        if (auto* player = RE::PlayerCharacter::GetSingleton(); player == &actor) player->DoReset3D(true);
    } else {
        if (slider.kind == face::Slider::Kind::continuous) {
            if (std::abs(value) > 10) return false;
        } else if (value < 0 || value > slider.maximum() || std::trunc(value) != value) return false;
        bool accepted{};
        edit(subject(actor),[&](auto& data) {accepted=face::change(data.custom,slider.name,value);});
        if (!accepted) return false;
    }
    applyFaceChanges(actor, actorLook(actor));
    return true;
}

}  // namespace orm::plugin
