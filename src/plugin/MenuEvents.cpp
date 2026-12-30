#include "StateQueries.h"
#include "GameQueue.h"
#include "MenuEvents.h"
#include "EditorEntry.h"
#include "Configuration.h"
#include "FaceRuntime.h"
#include "Items.h"
#include "PlayerTints.h"
#include "Presets.h"
#include "State.h"
#include "SkeletonRuntime.h"
#include "Visuals.h"
#include "OverlayScene.h"
#include "orm/MenuData.h"
#include "orm/PanelTints.h"
#include "../companion/SkinIni.h"
#include "orm/QuestAppearance.h"
#include "Resources.h"

#include <atomic>
#include <chrono>
#include <format>
#include <mutex>
#include <set>

namespace orm::plugin {
namespace {

std::int64_t nowMs();
struct Message {
    std::string event,text;
    float value{};
    menu::PresetEpoch epoch=presetEpoch();
    std::int64_t received=nowMs();
};
std::atomic<std::uint64_t> session{};
std::atomic<std::uint64_t> cacheEvent{};
std::atomic<std::int64_t> fallbackAt{};
std::int64_t nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
std::mutex queueMutex;
std::vector<Message> pending;
std::recursive_mutex handling;
struct Editing {
    std::uint64_t session{};
    menu::Clipboard clip;
    std::optional<menu::PresetTints> masks;
    struct Hair { RE::FormID palette{}; std::optional<std::uint32_t> color; };
    std::optional<Hair> hair;
    std::optional<RE::TESNPC::FaceData> morphs,parts;
    menu::HairReadback hairReadback;
#ifndef ORM_SKYRIM_VR
    bool lightEnabled{true};
#endif
    menu::Publication publication;
};
Editing editing;
#ifndef ORM_SKYRIM_VR
struct PreviewLamp {
    RE::NiPointer<RE::NiPointLight> lamp;
    RE::NiPointer<RE::ShadowSceneNode> scene;
    std::uint64_t sessionID{};

    void clear()
    {
        if (!lamp) return;
        if (scene) scene->RemoveLight(lamp.get());
        if (lamp->parent) lamp->parent->DetachChild(lamp.get());
        lamp.reset();
        scene.reset();
    }

    void show(RE::RaceSexMenu& menu,RE::PlayerCharacter& player)
    {
        auto* world=RE::BSShaderManager::State::GetSingleton().shadowSceneNode[0];
        const auto id=session.load();
        if (lamp && sessionID==id && scene.get()==world) return;
        clear();
        auto* camera=menu.GetRuntimeData().camera.cameraRoot.get();
        if (!world || !camera) return;
        lamp.reset(RE::NiPointLight::Create());
        if (!lamp) return;
        sessionID=id;
        scene.reset(world);

        // Read the optional LIGH so an override of the compatibility form
        // also affects the preview. Never spawn a persistent reference.
        auto* form=assetForm("RaceMenu.esp|803");
        auto* source=form && !form->IsDeleted() ? form->As<RE::TESObjectLIGH>() : nullptr;
        const float radius=source && source->data.radius && source->data.radius<=65535 ?
            static_cast<float>(source->data.radius) : 256.F;
        const auto color=source ? source->data.color : RE::Color(0xFFFFFFU);
        auto& info=lamp->GetLightRuntimeData();
        info.diffuse={color.red/255.F,color.green/255.F,color.blue/255.F};
        info.radius={radius,radius,radius};
        info.fade=source && std::isfinite(source->fade) && source->fade>=0.F ? source->fade : 1.F;
        lamp->SetLightAttenuation(radius);
        RE::NiNode* parent=camera;
        lamp->local.translate={-12,8,18};
        if (const auto offset=quest::lightOffset(player.GetAngleZ(),player.GetHeight());
            offset && std::isfinite(world->world.scale) && world->world.scale>0) {
            auto target=player.GetPosition()+RE::NiPoint3{(*offset)[0],(*offset)[1],(*offset)[2]};
            const auto local=world->world.Invert()*target;
            if (std::isfinite(local.x) && std::isfinite(local.y) && std::isfinite(local.z)) {
                parent=world;
                lamp->local.translate=local;
            }
        }
        parent->AttachChild(lamp.get(),true);
        RE::NiUpdateData update{};
        lamp->Update(update);
        scene->AddLight(lamp.get());
    }
};
// The engine owns the renderer at shutdown. Clear scene references on the
// game task queue while it is still alive, never from a DLL destructor.
auto& previewLamp=*new PreviewLamp;
#endif
quest::Recovery recovery;

std::uint32_t rgb(const RE::Color& c)
{
    return (std::uint32_t{c.red} << 16) | (std::uint32_t{c.green} << 8) | c.blue;
}

Tint readMask(const RE::TintMask& mask, std::uint32_t index)
{
    const auto alpha = std::isfinite(mask.alpha) ? std::clamp(mask.alpha, 0.0F, 1.0F) : 0.0F;
    return {index, (static_cast<std::uint32_t>(std::lround(255 * alpha)) << 24) | rgb(mask.color),
        mask.texture ? mask.texture->textureName.c_str() : ""};
}

void scheduleRecovery(std::optional<quest::Appearance> pendingQuest)
{
    if (!pendingQuest) return;
    postGame([saved=std::move(*pendingQuest)] {
        if (saved.generation!=stateGeneration()) return;
        auto* player=RE::PlayerCharacter::GetSingleton();
        if (!player || !player->GetActorBase()) return;
        try {
            std::vector<quest::Mask> current;
            auto& masks=playerTints(*player).tintMasks;
            const auto count=std::min<std::size_t>(masks.size(),saved.masks.size());
            current.reserve(count);
            for (std::uint32_t i=0; i<count; ++i) {
                if (auto* mask=masks[i]) {
                    auto row=readMask(*mask,i);
                    current.push_back({mask->type.underlying(),row.color,std::move(row.texture)});
                } else current.push_back({UINT32_MAX,0,{}});
            }
            std::size_t skipped{};
            const auto tints=quest::recover(saved,current,skipped);
            // Validate every applicable tint against live texture slots first.
            if (!tints.empty()) setTints(*player,tints);
            if (saved.hair) {
                edit(subject(*player),[&](auto& data){data.hair=saved.hair;});
                applyHair(*player,*saved.hair,true);
            }
            if (!tints.empty()) updateTints(*player);
            if (saved.hair || !tints.empty()) requestRefresh(player->GetFormID());
            SKSE::log::info("Recovered saved RaceMenu quest: custom hair {}, {} tint changes, {} incompatible masks",
                saved.hair.has_value(),tints.size(),skipped);
        } catch (const std::exception& ex) {
            SKSE::log::warn("Could not restore saved quest appearance: {}",ex.what());
        }
    });
}

void recoverQuest(RE::StaticFunctionTag*,bool custom,std::int32_t color,std::vector<std::int32_t> types,
    std::vector<std::int32_t> colors,std::vector<RE::BSFixedString> textures)
try {
    quest::Appearance data;
    data.generation=stateGeneration();
    if (custom) data.hair=static_cast<std::uint32_t>(color)&0xFFFFFF;
    if (types.size()<=128 && types.size()==colors.size() && types.size()==textures.size()) {
        for (std::size_t i=0; i<types.size(); ++i) {
            if (textures[i].size()>1024) throw std::invalid_argument("Oversized legacy quest texture");
            data.masks.push_back({static_cast<std::uint32_t>(types[i]),
                static_cast<std::uint32_t>(colors[i]),textures[i].c_str()});
        }
    } else if (!colors.empty() || !textures.empty()) {
        SKSE::log::warn("Skipped mismatched saved RaceMenu tint arrays");
    }
    if (data.hair || !data.masks.empty()) scheduleRecovery(recovery.submit(std::move(data)));
} catch (const std::exception& ex) {
    SKSE::log::warn("Rejected old RaceMenu quest data: {}",ex.what());
}

bool publishTints(RE::PlayerCharacter& player, bool textures, bool rebuild=false)
{
    auto* npc = player.GetActorBase();
    if (!npc) return false;
    auto& masks = playerTints(player).tintMasks;
    std::vector<std::string> rows;
    menu::Warpaints paints;
    for (std::uint32_t i = 0; i < masks.size() && i < 1000; ++i) {
        const auto* mask = masks[i];
        if (!mask || mask->type.underlying() >= 15) {
            rows.emplace_back("0;;0;;;;0");
            continue;
        }
        const auto value = readMask(*mask, i);
        rows.push_back(std::format("{};;{};;{};;0", mask->type.underlying(), value.color, value.texture));
        if (textures && mask->type == RE::TintMask::Type::kWarPaint) paints.add(value.texture);
    }
    if (auto* data=RE::TESDataHandler::GetSingleton(); textures && data) {
        visuals::collectMakeup();
        using Layer=RE::TESRace::FaceRelatedData::TintAsset::TintLayer;
        for (const auto* race : data->GetFormArray<RE::TESRace>()) {
            if (!race || race->IsDeleted() || !race->GetPlayable()) continue;
            for (const auto* face : race->faceRelatedData) {
                if (!face || !face->tintMasks) continue;
                for (const auto* asset : *face->tintMasks) {
                    if (asset && asset->texture.skinTone==Layer::SkinTone::kPaint) {
                        paints.add(asset->texture.file.textureName.c_str());
                    }
                }
            }
        }
    }
    if (textures) {
        // flushMenu serializes publications. The fixed catalog caches
        // at most 124 path checks and no engine resources.
        static menu::Warpaints::Files files;
        const auto* quest=assetForm("RaceMenuPlugin.esp|801");
        paints.supplement(files,quest && !quest->IsDeleted() && quest->As<RE::TESQuest>(),
            [](const auto& name) {return resourcePrefix("textures\\"+name,4)=="DDS ";});
    }
    auto color = storedAppearance().hair(subject(player));
    if (!color && npc->headRelatedData && npc->headRelatedData->hairColor) {
        color = rgb(npc->headRelatedData->hairColor->color);
    }
    if (color) rows.push_back(std::format("128;;{};;;;0", *color | 0xff000000));
    sendMenu("RSM_AddTints", std::move(rows));
    const bool stock=paints.hasStock();
    // Keep the initial stock hair readback even if a fallback published
    // these textures before the movie announced readiness.
    if (!paints.rows.empty()) sendMenu("RSM_AddWarpaints", std::move(paints.rows),
        rebuild ? MenuRows::newWarpaints : MenuRows::batched);
    return stock;
}

bool changeMask(RE::PlayerCharacter& player, const Message& m)
{
    const auto slot = menu::tintSlot(m.value);
    if (!slot || slot->type >= 15) return false;
    auto& masks = playerTints(player).tintMasks;
    std::uint32_t ordinal{};
    for (std::uint32_t i = 0; i < masks.size(); ++i) {
        auto* mask = masks[i];
        if (!mask || mask->type.underlying() != slot->type || ordinal++ != slot->index) continue;
        auto t = readMask(*mask, i);
        if (m.event == "RSM_TintColorChange") {
            const auto packed = menu::color(m.text);
            if (!packed) return false;
            t.color = *packed;
        } else {
            if (!menu::texture(m.text) || !mask->texture) return false;
            if (m.text.empty()) t.color &= 0xffffff;
            else t.texture = m.text;
        }
        setTints(player, {t});
        return true;
    }
    return false;
}

void copyFace(RE::TESNPC& npc)
{
    if (!npc.faceData) return;
    std::vector<std::string> rows;
    for (auto value : npc.faceData->morphs) {
        rows.push_back(std::format("{}", std::abs(value) <= 10 ? value : 0));
    }
    for (auto value : npc.faceData->parts) rows.push_back(std::to_string(value >= 0 && value < 255 ? value : -1));
    sendMenu("RSM_SaveClipboard", std::move(rows));
}

void pasteFace(RE::PlayerCharacter& player, RE::RaceSexMenu& menu)
{
    auto* npc = player.GetActorBase();
    auto& clip = editing.clip;
    if (!clip.finish() || !npc || !npc->faceData) return;
    for (std::size_t i = 0; i < clip.count; ++i) {
        if (i < 19) {
            if (i == 18 && !clip.values[i] && npc->faceData->morphs[i] == std::numeric_limits<float>::max()) continue;
            npc->faceData->morphs[i] = clip.values[i];
        } else npc->faceData->parts[i - 19] = static_cast<std::int32_t>(clip.values[i]);
    }
    npc->AddChange(RE::TESNPC::ChangeFlags::kFace);
    rebuildSliders(menu, player);
    player.DoReset3D(true);
    requestRefresh(player.GetFormID());
}

void publishSliders(RE::PlayerCharacter& player)
{
    const auto rows = faceSliders(player);
    std::vector<std::string> categories;
    for (const auto& row : rows) {
        if (row.contains(";;ORM.Extra;;")) {
            categories.emplace_back("ORM.Extra;;Extra;;0");
            break;
        }
    }
    for (const auto& row : rows) {
        if (row.contains(";;ORM.Expressions;;")) {
            categories.emplace_back("ORM.Expressions;;Expressions;;1");
            break;
        }
    }
    if (!categories.empty()) sendMenu("RSM_AddCategories", std::move(categories));
    if (!rows.empty()) sendMenu("RSM_AddSliders", rows, MenuRows::batched);
    SKSE::log::info("Queued {} face sliders and {} tint slots", rows.size(),
        playerTints(player).tintMasks.size());
}

void process(const Message& m, RE::PlayerCharacter& player, RE::RaceSexMenu& menu, bool& dirty, bool& publish)
{
    auto* npc = player.GetActorBase();
    if (!npc) return;
    const auto& name = m.event;
    // OpenRaceMenu also sends the zero masks and hair as separate edits
    // after ReloadSliders. A later assignment invalidates queued colors.
    if ((name=="RSM_RequestTintSave" || name=="RSM_RequestTintLoad" ||
        name=="RSM_TintColorChange" || name=="RSM_TintTextureChange" ||
        name=="RSM_HairColorChange") && m.epoch!=presetEpoch()) return;
    if (name == "RSM_Initialized" || name == "RSM_Reinitialized" || name == "ORM_OpenFallback") {
        const auto start=nowMs();
        const bool rebuild=name=="RSM_Reinitialized";
        const bool fallback = name=="ORM_OpenFallback";
        if (!editing.publication.accept(fallback,rebuild)) return;
        fallbackAt = 0;
        bool entering{};
        if (rebuild) entry::cancel();
        else try {entering=entry::restore(editing.session,player,menu);}
        catch (const std::exception& ex) {SKSE::log::warn("Editor entry check failed: {}",ex.what());}
        const auto appearance=actorLook(player);
        // Skyrim can restore a vanilla palette entry while opening the menu.
        // Restore the custom colour before notifying the frontend.
        if (appearance.hair) applyHair(player,*appearance.hair,true);
#ifndef ORM_SKYRIM_VR
        if (editing.lightEnabled) previewLamp.show(menu,player);
#endif
        publishSliders(player);
        editing.hairReadback.published(name=="RSM_Initialized",publishTints(player,true,rebuild));
        visuals::publish(player);
        const auto pass=entering ? FacePass::opening : FacePass::normal;
        if (!applyFaceChanges(player,appearance,false,pass) && entering)
            entry::waitForGeometry(editing.session);
        SKSE::log::info("Editor {}: game queue {} ms, backend {} ms",name,start-m.received,nowMs()-start);
    } else if (name == "RSM_SliderChange") {
        if (m.text=="ChangeSex")
            SKSE::log::info("Editor ChangeSex callback after game change: game queue {} ms",nowMs()-m.received);
        if (setFaceSlider(player, m.text, m.value)) return;
        if (m.text == "ChangeHairColorPreset") {
            if (editing.hairReadback.changesPalette(m.value)) {
                entry::cancel();
                edit(subject(player), [](auto& data) { data.hair.reset(); });
                player.UpdateHairColor();
            }
            publish = true;
        } else if (m.text.contains("Mask") || m.text.contains("Tint") || m.text.contains("Color")) {
            publish = true;
        } else if (m.text.starts_with("Change")) {
            requestRefresh(player.GetFormID());
        }
    } else if (name == "RSM_HairColorChange") {
        if (auto packed = menu::color(m.text)) {
            edit(subject(player), [&](auto& data) { data.hair = *packed & 0xffffff; });
            applyHair(player, *packed,true);
            if (config().syncEnabled()) requestRefresh(player.GetFormID());
        }
    } else if (name == "RSM_TintColorChange" || name == "RSM_TintTextureChange") {
        dirty |= changeMask(player, m);
    } else if (name.starts_with("RSM_Overlay")) {
        visuals::change(player,name,m.text,m.value);
    } else if (name == "RSM_RequestTintSave") {
        editing.masks.reset();
        menu::PresetTints captured{presetOwner(),{}};
        auto& masks = playerTints(player).tintMasks;
        for (std::uint32_t i=0;i<masks.size();++i)
            if (masks[i]) captured.slots.push_back(readMask(*masks[i],i));
        editing.masks=std::move(captured);
    } else if (name == "RSM_RequestTintLoad") {
        auto saved=menu::PresetTints::take(editing.masks,presetOwner());
        if (saved && !saved->slots.empty()) setTints(player,saved->slots);
        visuals::publish(player);
        dirty = publish = true;
#ifndef ORM_SKYRIM_VR
    } else if (name == "RSM_ToggleLight") {
        editing.lightEnabled=m.value!=0;
        if (editing.lightEnabled) previewLamp.show(menu,player);
        else previewLamp.clear();
#endif
    } else if (name == "RSM_RequestSaveClipboard") {
        copyFace(*npc);
    } else if (name == "RSM_RequestLoadClipboard") {
        editing.clip.begin();
        sendMenu("RSM_LoadClipboard");
    } else if (name == "RSM_ClipboardData") {
        editing.clip.receive(m.text, m.value);
    } else if (name == "RSM_ClipboardFinished") {
        pasteFace(player, menu);
    } else if (name == "ORM_SaveHair") {
        auto* palette = npc->headRelatedData ? npc->headRelatedData->hairColor : nullptr;
        editing.hair = Editing::Hair{palette ? palette->GetFormID() : 0,storedAppearance().hair(subject(player))};
    } else if (name == "ORM_LoadHair" && editing.hair) {
        const auto& saved = *editing.hair;
        auto* palette = RE::TESForm::LookupByID<RE::BGSColorForm>(saved.palette);
        if (palette && !palette->IsDeleted()) npc->SetHairColor(palette);
        edit(subject(player),[&](auto& data){data.hair=saved.color;});
        player.UpdateHairColor();
        if (saved.color) applyHair(player,*saved.color);
        publish = true;
    } else if (name == "ORM_SaveMorphs" && npc->faceData) {
        editing.morphs = *npc->faceData;
    } else if (name == "ORM_SavePresets" && npc->faceData) {
        editing.parts = *npc->faceData;
    } else if (name == "ORM_LoadMorphs" || name == "ORM_LoadPresets") {
        if (!npc->faceData) return;
        if (name == "ORM_LoadMorphs" && editing.morphs) {
            std::ranges::copy(editing.morphs->morphs,npc->faceData->morphs);
        } else if (name == "ORM_LoadPresets" && editing.parts) {
            std::ranges::copy(editing.parts->parts,npc->faceData->parts);
        } else return;
        npc->AddChange(RE::TESNPC::ChangeFlags::kFace);
        rebuildSliders(menu,player);
        player.DoReset3D(true);
        requestRefresh(player.GetFormID());
    } else if (name == "ORM_ClearTints") {
        editing.masks.reset();
    } else if (name == "ORM_UpdateTints") {
        publish = true;
    } else if (name == "ORM_UpdateOverlays") {
        visuals::publish(player);
    } else if (name == "ORM_InvalidateShaders") {
        requestRefresh(player.GetFormID());
        dirty = publish = true;
    }
}

#ifdef ORM_SKYRIM_VR
// Camera.as calls the vanilla ZoomPC delegate directly on a toggle and as
// a wheel fallback when the native camera position is unavailable. Override
// only those desktop controls on this movie's camera, never GameDelegate.
class TrackedView final : public RE::GFxFunctionHandler {
public:
    void Call(Params& p) override
    {
        if (p.retVal) p.retVal->SetUndefined();
        if (!p.movie || !p.thisPtr || !p.thisPtr->IsObject()) return;
        RE::GFxValue owner, message;
        if (!p.thisPtr->GetMember("menu",&owner) || !owner.IsObject()) return;
        p.movie->CreateString(&message,"Desktop camera and face light controls are unavailable in VR.");
        owner.Invoke("status",nullptr,&message,1);
    }
};

void guardTrackedView(RE::GFxMovieView& movie,std::uint64_t current)
try {
    // Only the UI task touches this token. Retry on the first publication
    // if the movie was still initializing when the menu opened.
    static std::optional<std::uint64_t> guarded;
    if (guarded==current) return;
    RE::GFxValue camera;
    if (!movie.GetVariable(&camera,"_root.OpenRaceMenu.camera") || !camera.IsObject()) return;
    RE::GFxValue disabled;
    auto* handler=new TrackedView;
    movie.CreateFunction(&disabled,handler);
    handler->Release();
    if (disabled.IsUndefined() || disabled.IsNull()) return;
    bool complete=true;
    for (const auto* control : {"zoom","toggleZoom","toggleLight","setValue"})
        if (!camera.SetMember(control,disabled)) complete=false;
    // capture() leaves offsets unset when a camera is unavailable, but
    // render() still formats all three disabled rows. Supply only their
    // display values. The position and rotation remain unavailable.
    RE::GFxValue offsets;
    movie.CreateObject(&offsets);
    if (complete && camera.SetMember("light",false) && offsets.IsObject() &&
        offsets.SetMember("x",0.0) && offsets.SetMember("y",0.0) && offsets.SetMember("z",0.0) &&
        camera.SetMember("offsets",offsets)) guarded=current;
    else SKSE::log::warn("Cannot disable all desktop camera controls for VR");
} catch (...) {SKSE::log::warn("Could not configure the editor for a tracked VR camera");}
#endif

class Sink final : public RE::BSTEventSink<SKSE::ModCallbackEvent>, public RE::BSTEventSink<RE::MenuOpenCloseEvent>,
    public RE::BSTEventSink<RE::InputEvent*> {
    using Result = RE::BSEventNotifyControl;
    static void queue(Message message)
    {
        std::uint64_t expected{};
        {
            std::scoped_lock lock(queueMutex);
            if (pending.size() >= 2048) return;
            expected = session.load();
            const auto& event=message.event;
            if (event=="RSM_SliderChange" || event=="RSM_HairColorChange" || event=="RSM_TintColorChange" ||
                event=="RSM_TintTextureChange" || event=="RSM_RequestTintLoad" || event=="RSM_ClipboardFinished" ||
                event=="ORM_LoadMorphs" || event=="ORM_LoadPresets" || event=="ORM_LoadHair") {
                entry::cancel(event=="RSM_SliderChange" && message.text=="ChangeHairColorPreset" && message.value==0);
            }
            pending.push_back(std::move(message));
            if (pending.size() != 1) return;
        }
        postGame([expected] {
            if (session != expected) return;
            auto* ui = RE::UI::GetSingleton();
            if (ui) if (auto menu = ui->GetMenu<RE::RaceSexMenu>()) {
                flushMenu(*menu);
                return;
            }
            std::scoped_lock lock(queueMutex);
            if (session == expected) pending.clear();
        });
    }
public:
    static void script(RE::StaticFunctionTag*,RE::BSFixedString action,RE::BSFixedString text,float value)
    {
        if (!session.load() || !std::isfinite(value)) return;
        const auto event = menu::eventName(action.c_str());
        if (text.size()>(event=="RSM_OverlayTextureChange" ? 8200u : 1024u)) return;
        if (!event.empty()) return queue({std::string(event),text.c_str(),value});
        constexpr std::string_view commands[]{"ORM_SaveHair","ORM_LoadHair","ORM_SaveMorphs","ORM_LoadMorphs",
            "ORM_SavePresets","ORM_LoadPresets","ORM_ClearTints","ORM_UpdateTints","ORM_UpdateOverlays",
            "ORM_InvalidateShaders"};
        for (const auto name : commands) {
            if (lower(action.c_str())==lower(name)) return queue({std::string(name),text.c_str(),value});
        }
    }
    Result ProcessEvent(RE::InputEvent* const*, RE::BSTEventSource<RE::InputEvent*>*) override
    {
        items::inventoryPulse(nowMs());
        visuals::layers::syncAnimated();
        auto due = fallbackAt.load();
        if (due && nowMs() >= due && fallbackAt.compare_exchange_strong(due,0)) {
            queue({"ORM_OpenFallback",{},0});
        }
        return Result::kContinue;
    }
    Result ProcessEvent(const SKSE::ModCallbackEvent* e, RE::BSTEventSource<SKSE::ModCallbackEvent>*) override
    {
        if (!e || !session.load() || !std::isfinite(e->numArg)) return Result::kContinue;
        const auto name=menu::eventName(std::string_view(e->eventName));
        if (e->strArg.size()>(name=="RSM_OverlayTextureChange" ? 8200u : 1024u)) return Result::kContinue;
        if (!name.empty()) queue({std::string(name),e->strArg.c_str(),e->numArg});
        return Result::kContinue;
    }
    Result ProcessEvent(const RE::MenuOpenCloseEvent* e, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
    {
        if (e && (e->menuName==RE::LoadingMenu::MENU_NAME || e->menuName==RE::RaceSexMenu::MENU_NAME))
            SKSE::log::info("Menu {} {}",e->menuName.c_str(),e->opening ? "opening" : "closing");
        if (e && e->opening && (e->menuName==RE::LoadingMenu::MENU_NAME || e->menuName==RE::MainMenu::MENU_NAME))
            gameSceneReady(false);
        if (e && ((e->opening && e->menuName==RE::RaceSexMenu::MENU_NAME) ||
            (!e->opening && e->menuName==RE::LoadingMenu::MENU_NAME))) wakeGameTasks();
        if (e && !e->opening && e->menuName==RE::LoadingMenu::MENU_NAME) loadingClosedPlayer();
        if (e) items::inventoryMenu(*e);
        if (e && e->opening && e->menuName==RE::MainMenu::MENU_NAME) {
            postGame([] {
                auto* ui=RE::UI::GetSingleton();
                if (ui && ui->IsMenuOpen(RE::MainMenu::MENU_NAME)) equipment::leaveScene();
            });
        }
        if (e && e->menuName == RE::RaceSexMenu::MENU_NAME) {
            // Do not drop the last renderer references under a menu event
            // lock. Superseded opens and closes must not change a later menu.
            postGame([open=e->opening,ticket=++cacheEvent,epoch=stateGeneration()] {
                if (ticket==cacheEvent && epoch==stateGeneration()) items::cache(open,dyes::TextureUse::editor);
            });
            if (e->opening) {
#ifdef ORM_SKYRIM_VR
                SKSE::GetTaskInterface()->AddUITask([expected=session.load()] {
                    auto* ui=RE::UI::GetSingleton();
                    if (!ui || session!=expected) return;
                    const auto menu=ui->GetMenu<RE::RaceSexMenu>();
                    if (menu && menu->uiMovie) guardTrackedView(*menu->uiMovie,expected);
                });
#endif
                // OpenRaceMenu announces readiness after a 500 ms quiet period.
                // Retain a delayed fallback for movies without that notification.
                fallbackAt = nowMs()+1000;
                return Result::kContinue;
            }
#ifndef ORM_SKYRIM_VR
            const auto closing=session.load();
#endif
            beginMenu(MenuTransition::close);
            postGame([=] {
#ifndef ORM_SKYRIM_VR
                if (previewLamp.sessionID<=closing) previewLamp.clear();
#endif
                if (auto* player = RE::PlayerCharacter::GetSingleton()) equipment::requestSkeleton(player->GetFormID());
            });
        }
        return Result::kContinue;
    }
} sink;

}  // namespace

void beginQuestRecovery(std::uint64_t generation)
{
    recovery.reset(generation);
}

void finishQuestRecovery(std::uint64_t generation,bool imported)
{
    scheduleRecovery(recovery.finish(generation,imported));
}

void resetMenu()
{
    ++cacheEvent;
    beginMenu(MenuTransition::reset);
#ifndef ORM_SKYRIM_VR
    const auto version=session.load();
    postGame([version] {
        if (previewLamp.sessionID<version) previewLamp.clear();
    });
#endif
}

namespace {
menu::EditorDelivery delivery;
menu::WarpaintDelivery warpaintDelivery;

void applyPanelTints(RE::GFxMovieView& movie,std::uint64_t current)
try {
    // Called exclusively from the existing UI task. Cache only values,
    // never hold a Scaleform object across movie destruction.
    static std::optional<std::uint64_t> loaded;
    static menu::PanelTints palette;
    if (loaded!=current) {
        palette={};
        loaded=current;
        orm::skin::read(gameRoot()/"Data/Interface/openrm/skin.ini",
            [](auto section,auto key,auto value) {palette.setting(section,key,value);});
    }
    palette.pending([&](const char* clip,const auto& rgb) {
        const auto path=std::string("_root.OpenRaceMenu.ui.")+clip;
        RE::GFxValue panel;
        if (!movie.GetVariable(&panel,path.c_str()) || !panel.IsDisplayObject()) return false;
        RE::GRenderer::Cxform transform;
        if (!panel.GetCxform(&transform)) return false;
        for (std::size_t i=0;i<rgb.size();++i) {
            transform.matrix[i][RE::GRenderer::Cxform::kMult]*=rgb[i];
            transform.matrix[i][RE::GRenderer::Cxform::kAdd]*=rgb[i];
        }
        return panel.SetCxform(transform);
    });
} catch (...) {SKSE::log::warn("Skipped optional editor panel tints");}

void reportDelivery(std::uint64_t expected,std::string_view method,bool success)
{
    using Event=menu::EditorDelivery::Event;
    Event result;
    {
        std::scoped_lock lock(queueMutex);
        if (session!=expected) return;
        result=delivery.record(method,success);
    }
    if (result==Event::accepted) {
        SKSE::log::info("OpenRaceMenu accepted both slider and tint updates");
        return;
    }
    if (result!=Event::rejected) return;
    SKSE::log::warn("Editor rejected both slider and tint updates. Verify Interface/racesex_menu.swf and Interface/openrm from OpenRaceMenu 1.0.1, including mesheditor.swf. Check menu conflicts and restart Skyrim");
    // A delayed movie can recover before this task runs. Do not send a
    // notification in a later editor, or for a transient callback failure.
    postGame([expected] {
        const auto stillMissing=[&] {
            std::scoped_lock lock(queueMutex);
            return session==expected && delivery.unavailable();
        };
        if (!stillMissing()) return;
        const auto hasResource=[](const char* name) {
            std::error_code ec;
            const auto path=gameRoot()/"Data"/name;
            if (std::filesystem::is_regular_file(path,ec)) {
                const auto size=std::filesystem::file_size(path,ec);
                if (!ec && size>=8) return true;
            }
            return resourcePrefix(name,8).has_value();
        };
        if (hasResource("Interface/openrm/mesheditor.swf") || !stillMissing()) return;
        SKSE::log::error("OpenRaceMenu UI incomplete. Cannot read Interface/openrm/mesheditor.swf. Deploy the complete interface and keep the backend companion DLL");
        auto* vm=RE::BSScript::Internal::VirtualMachine::GetSingleton();
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
        if (vm) vm->DispatchStaticCall("Debug","Notification",RE::MakeFunctionArguments(
            RE::BSFixedString("OpenRaceMenu UI missing. Deploy the interface files and restart Skyrim.")),callback);
    });
}
} // namespace

void beginMenu(MenuTransition mode)
{
    if (mode==MenuTransition::close) closePresetSession();
#ifndef ORM_SKYRIM_VR
    beginCameraSession(mode==MenuTransition::bind);
#endif
    cancelLoadedPlayer();
    beginFaceSession();
    fallbackAt = 0;
    visuals::resetPaintCatalog();
    std::scoped_lock lock(queueMutex);
    const auto token=++session;
    if (mode==MenuTransition::bind) entry::open(token);
    else entry::reset(mode==MenuTransition::close);
    delivery={};
    warpaintDelivery={};
    pending.clear();
}

void sendMenu(std::string method, std::vector<std::string> rows, MenuRows mode)
{
    SKSE::GetTaskInterface()->AddUITask([expected = session.load(), queued=nowMs(), method = std::move(method),
                                         rows = std::move(rows), mode]() mutable {
        auto* ui = RE::UI::GetSingleton();
        if (!ui || session != expected) return;
        const auto menu = ui->GetMenu<RE::RaceSexMenu>();
        auto* movie = menu ? menu->uiMovie.get() : nullptr;
        if (!movie || session != expected) return;
#ifdef ORM_SKYRIM_VR
        guardTrackedView(*movie,expected);
#endif
        if (method=="RSM_AddTints" || method=="RSM_AddSliders") applyPanelTints(*movie,expected);
        const auto path = "_root.RaceSexMenuBaseInstance.RaceSexPanelsInstance." + method;
        const auto start=nowMs();
        const auto total=rows.size();
        const bool paints=method=="RSM_AddWarpaints";
        if (paints && mode==MenuRows::newWarpaints) {
            std::scoped_lock lock(queueMutex);
            if (expected!=session) return;
            warpaintDelivery.filter(rows);
        }
        const auto batchSize = mode==MenuRows::all ? rows.size() : std::size_t{64};
        std::size_t index = 0;
        // Empty tint snapshots clear slots. A fully retained paint list
        // needs no invocation. Never hold the session lock across Invoke.
        for (bool invoke=!paints || !rows.empty(); invoke; invoke=index<rows.size() && expected==session) {
            const auto count = std::min(batchSize, rows.size() - index);
            std::vector<RE::GFxValue> args(count);
            for (auto& arg : args) movie->CreateString(&arg, rows[index++].c_str());
            if (!movie->Invoke(path.c_str(), nullptr, args.data(), static_cast<std::uint32_t>(args.size()))) {
                SKSE::log::warn("OpenRaceMenu did not accept {}", method);
                reportDelivery(expected,method,false);
                return;
            }
            if (paints) {
                std::scoped_lock lock(queueMutex);
                if (expected!=session) return;
                warpaintDelivery.accepted(std::span(rows).subspan(index-count,count));
            }
        }
        const auto elapsed=nowMs()-start;
        if (paints || elapsed>=50)
            SKSE::log::info("Editor {}: sent {} of {} rows, UI queue {} ms, delivery {} ms",
                method,index,total,start-queued,elapsed);
        if (index==rows.size()) reportDelivery(expected,method,true);
    });
}

void updateTints(RE::PlayerCharacter& player)
{
    player.UpdateSkinColor();
    // Use the installed SKSE task that rebuilds the layered face texture.
    auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
    RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
    if (!vm || !vm->DispatchStaticCall("Game", "UpdateTintMaskColors", RE::MakeFunctionArguments(), callback)) {
        player.DoReset3D(true);
        requestRefresh(player.GetFormID());
    }
}

void flushMenu(RE::RaceSexMenu& menu)
{
    std::scoped_lock guard(handling);
    std::vector<Message> batch;
    {
        std::scoped_lock lock(queueMutex);
        if (pending.empty()) return;
        if (editing.session != session) {
            editing = {};
            editing.session = session.load();
        }
        batch.swap(pending);
    }
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player) return;
    bool dirty{}, publish{};
    for (const auto& message : batch) {
        if (editing.session != session) return;
        try {
            process(message, *player, menu, dirty, publish);
        } catch (const std::exception& e) {
            SKSE::log::warn("Menu {}: {}", message.event, e.what());
        }
    }
    if (dirty) updateTints(*player);
    if ((dirty || publish) && config().syncEnabled()) requestRefresh(player->GetFormID());
    if (publish) publishTints(*player, false);
}

void installMenuEvents()
{
    if (auto* input = RE::BSInputDeviceManager::GetSingleton()) input->AddEventSink(&sink);
    if (auto* source = SKSE::GetModCallbackEventSource()) source->AddEventSink(&sink);
    if (auto* ui = RE::UI::GetSingleton()) ui->AddEventSink<RE::MenuOpenCloseEvent>(&sink);
}

bool registerMenuScripts(RE::BSScript::IVirtualMachine* vm)
{
    vm->RegisterFunction("ORMRecoverQuest", "CharGen", recoverQuest);
    vm->RegisterFunction("ORMMenuAction", "CharGen", Sink::script);
    return true;
}

}  // namespace orm::plugin
