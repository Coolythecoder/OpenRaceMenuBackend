#include "StateQueries.h"
#include "GameQueue.h"
#include "State.h"
#include "ConsoleReport.h"
#include "Configuration.h"
#include "SkeletonRuntime.h"
#include "Bindings.h"
#include "CharacterService.h"
#include "orm/Characters.h"
#include "FaceRuntime.h"
#include "orm/FaceAPI.h"
#include "orm/FaceLoad.h"
#include "orm/Cosave.h"
#include "orm/GameTask.h"
#include "orm/Restore.h"
#include "MenuEvents.h"
#include "EditorEntry.h"
#include "Resources.h"
#include "Visuals.h"
#include "OverlayScene.h"
#include "VisualOwners.h"
#include "Services.h"
#include "Items.h"
#include "NativeTints.h"
#include "body/Body.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <set>

namespace orm::plugin {
namespace {

constexpr auto persistenceID = cosave::provider;
constexpr auto bodyRecord = cosave::body;
constexpr auto lookRecord = cosave::look;
constexpr auto itemRecord = cosave::item;
constexpr auto faceRecord = cosave::face;
static_assert(sizeof(RE::FormID) == sizeof(std::uint32_t));
using Serialization = SKSE::SerializationInterface;
std::map<Subject, AppearanceData> appearances;
cosave::LookSizes lookSizes;
std::set<RE::FormID> faceBases;
std::map<Subject,Subject> faceSources;
bool scanQueued{},playerFaceQueued{};
void scanBases();
std::set<RE::FormID> transient;
enum class Refresh : unsigned { normal=1, load=2, attached=4 };
std::map<RE::FormID,unsigned> queued;
std::set<RE::FormID> skeletons;
std::mutex stateMutex;
Position editorOffsets{};
camera::Session cameraSession;
std::atomic<std::uint64_t> generation{},playerRevision{};
std::atomic<bool> active{},watchPaint{};
tasks::FirstCell firstCell;
face::LoadWatch loadWatch;
// Accessed only from serialized SKSE load/revert callbacks and post-load.
migration::LoadOrder incoming;
bool importedLegacy{};

void revert(Serialization*)
{
    resetGameTasks();
    incoming = {};
    firstCell.cancel();
    active = false;
    importedLegacy=false;
    beginQuestRecovery(++generation);
    visuals::paintLibrary().Revert();
    resetMenu();
    body::reset();
    releaseTransforms(0);
    equipment::reset();
    releaseFace(0);
    visuals::release(0);
    services::release(0);
    services::resetAttachments();
    // The world has already been detached. Skip the public provider's
    // live dye refresh to avoid enqueueing obsolete actors in a new game.
    items::store().Store::Revert();
    character::provider().Revert();
    items::nativeTints().Revert();
    std::scoped_lock lock(stateMutex);
    editorOffsets={};
    appearances.clear();
    lookSizes.clear();
    faceBases.clear();
    faceSources.clear();
    scanQueued = false;
    playerFaceQueued = false;
    watchPaint=false;
    loadWatch.cancel();
    transient.clear();
    queued.clear();
    skeletons.clear();
}

void save(Serialization* out)
try {
    std::map<Subject, AppearanceData> looks;
    std::set<RE::FormID> skip;
    std::set<RE::FormID> bases;
    Position offsets{};
    {
        std::scoped_lock lock(stateMutex);
        offsets=editorOffsets;
        skip = transient;
        bases = faceBases;
        for (const auto& [actor, data] : appearances) {
            if (!skip.contains(actor.id) && !data.empty()) looks.emplace(actor, data);
        }
    }
    std::vector<obm::EmptyName> names;
    auto values = body::values().entries(&names);
    std::erase_if(names,[&](const auto& e) {return skip.contains(e.actor);});
    const auto empty=names.empty() ? obm::Bytes{} : obm::encodeEmptyNames(names);
    std::erase_if(values, [&](const auto& e) { return skip.contains(e.actor); });
    const auto bytes = obm::encodeState(values);
    // SKSE cannot rewind a write. Validate the complete snapshot first.
    const auto itemData = items::store().save();
    const auto pending = services::pendingAttachments();
    const auto jobs = pending.empty() ? std::string{} : attachments::encode(pending);
    if (itemData.empty() || itemData.size() > cosave::maxJson) throw std::length_error("Invalid ITEM record size");
    cosave::AppearanceBudget budget;
    std::vector<std::pair<Subject,std::string>> prepared;
    prepared.reserve(looks.size());
    for (auto& [actor,data] : looks) {
        auto json = serializeAppearance(data);
        budget.json(json.size());
        prepared.emplace_back(actor,std::move(json));
        data = {};
    }
    const bool hasView=offsets!=Position{};
    const auto view=cosave::encodeView(offsets);
    const auto count=cosave::plannedRecords(prepared.size(),!empty.empty(),!jobs.empty(),hasView);
    if (!out->WriteRecord(cosave::plan,1,&count,sizeof(count))) throw std::runtime_error("Could not write ORMB plan");
    if (!out->WriteRecord(bodyRecord, 1, bytes.data(), static_cast<std::uint32_t>(bytes.size()))) {
        throw std::runtime_error("Could not write body morphs");
    }
    if (!empty.empty() && !out->WriteRecord(cosave::emptyNames,1,empty.data(),static_cast<std::uint32_t>(empty.size())))
        throw std::runtime_error("Could not write registered morph names");
    for (const auto& [actor,json] : prepared) {
        const std::uint8_t sex = actor.female ? 1 : 0;
        if (!out->OpenRecord(bases.contains(actor.id) ? faceRecord : lookRecord, 1) || !out->WriteRecordData(actor.id) ||
            !out->WriteRecordData(sex) ||
            !out->WriteRecordData(json.data(), static_cast<std::uint32_t>(json.size()))) {
            throw std::runtime_error("Could not write actor appearance");
        }
    }
    if (!out->WriteRecord(itemRecord,1,itemData.data(),static_cast<std::uint32_t>(itemData.size()))) {
        throw std::runtime_error("Could not write item data");
    }
    if (!jobs.empty() && !out->WriteRecord(cosave::attachment,1,jobs.data(),static_cast<std::uint32_t>(jobs.size()))) {
        throw std::runtime_error("Could not write pending attachments");
    }
    if (hasView && !out->WriteRecord(cosave::view,1,view.data(),static_cast<std::uint32_t>(view.size())))
        throw std::runtime_error("Could not write editor offsets");
    if (hasView) SKSE::log::info("Saved editor camera offsets x={} y={} z={}",offsets[0],offsets[1],offsets[2]);
    SKSE::log::info("Saved {} keyed body values and {} appearance records", values.size(), looks.size());
} catch (const std::exception& ex) {
    SKSE::log::error("Appearance save failed: {}", ex.what());
}

cosave::Target restoreTarget()
{
    return {body::values(),items::store(),services::attachmentQueue(),stateMutex,appearances,faceBases,faceSources,editorOffsets,&lookSizes};
}

RE::FormID remapForm(Serialization& reader,RE::FormID old)
{
    if (!old) return 0;
    // A game-created form has no saved plugin index. Do not attach stale
    // appearance or equipment data to a deleted or absent reference.
    if ((old>>24)==0xFF) {
        const auto* form=RE::TESForm::LookupByID(old);
        return form && !form->IsDeleted() ? old : 0;
    }
    RE::FormID id{};
    return reader.ResolveFormID(old,id) ? id : 0;
}

RE::FormID remapHandle(Serialization& reader,std::uint64_t old)
{
    const auto low=static_cast<RE::FormID>(old);
    if ((low>>24)==0xFF) return remapForm(reader,low);
    RE::VMHandle id{};
    return reader.ResolveHandle(old,id) ? static_cast<RE::FormID>(id) : 0;
}

void reportLoad(std::string_view provider,const migration::Diagnostics& d,bool committed)
{
    SKSE::log::info("{} co-save: {} imported of {} records, {} skipped, {} unresolved, {} unsupported versions, {} rejected, {} unknown. Omitted {} keyed values, {} empty names, {} items or dyes, {} blend names and {} override properties",
        provider,committed ? d.imported() : 0,d.records,d.skipped,d.unresolved,d.unsupported,d.rejected,
        d.unknown,d.skippedBodyValues,d.missingNames,d.missingItems,d.skippedBlends,d.discardedProperties);
}

void publish(cosave::Transaction& restore,std::string_view provider)
{
    restore.publish(restoreTarget());
    const auto& r=restore.report();
    SKSE::log::info("Loaded {} keyed body values and {} appearance records, {} empty names, {} pending attachments, {} equipment transforms to rebuild",
        r.keys,r.appearances,r.names,r.requests,r.retiredTransforms);
    const auto view=[] {
        std::scoped_lock lock(stateMutex);
        return editorOffsets;
    }();
    if (view!=Position{}) SKSE::log::info("Loaded editor camera offsets x={} y={} z={}",view[0],view[1],view[2]);
    reportLoad(provider,r,true);
}

void commitLegacy(bool complete = false)
{
    auto snapshot=incoming.take(complete);
    if (!snapshot) return;
    cosave::Transaction restore;
    try {
        restore.legacy(std::move(*snapshot));
        publish(restore,"SKEE");
        importedLegacy=true;
    } catch (const std::exception& e) {
        reportLoad("SKEE",restore.report(),false);
        SKSE::log::error("SKEE migration could not be applied: {}",e.what());
    }
}

void load(Serialization* input)
{
    cosave::Transaction restore;
    std::uint32_t type{},version{};
    try {
        obm::Bytes buffer;
        auto next=[&]() -> std::optional<migration::Record> {
            std::uint32_t length{};
            if (!input->GetNextRecordInfo(type,version,length)) return {};
            // A nonempty ORMB always wins, even if its first record is bad.
            incoming.backend(true);
            cosave::validateSize(type,length);
            buffer.resize(length);
            if (length && input->ReadRecordData(buffer.data(),length)!=length)
                throw std::runtime_error("Short ORMB record");
            return migration::Record{type,version,buffer};
        };
        if (!restore.backend(next,[&](auto old){return remapForm(*input,old);})) {
            incoming.backend(false);
            commitLegacy();
            return;
        }
        publish(restore,"ORMB");
    } catch (const std::exception& ex) {
        reportLoad("ORMB",restore.report(),false);
        SKSE::log::error("Rejected ORMB section after record {:08X} v{}: {}",type,version,ex.what());
    }
}

using LoadClock=tasks::GameQueue::Clock;

void checkLoadedPlayer(std::uint64_t world);
void playerLoadPass(std::uint64_t world,bool closing)
{
    if (!isGameThread() || !active || world!=generation || RE::Main::GetSingleton()->GetRuntimeData().quitGame) return;
    const auto ticket=[&] {
        std::scoped_lock guard(stateMutex);
        return loadWatch.current(world,playerRevision.load());
    }();
    if (!ticket) return;
    face::LoadReport report;
    materials::PaintReport paint;
    materials::PlayerLayers layers;
    const char* reason="waiting for gameplay";
    try {
        // The closing event can still hold the UI's event lock and the
        // loading menu can still be registered. Only touch player layers
        // here. Never query UI, bind an editor or drain other jobs.
        auto* ui=closing ? nullptr : RE::UI::GetSingleton();
        if (ui && ui->IsMenuOpen(RE::RaceSexMenu::MENU_NAME)) {
            cancelLoadedPlayer();
            return;
        }
        if (closing || (ui && !ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) && !ui->IsMenuOpen(RE::MainMenu::MENU_NAME))) {
            auto* player=RE::PlayerCharacter::GetSingleton();
            auto* npc=player && !player->IsDeleted() ? player->GetActorBase() : nullptr;
            reason="waiting for player third-person 3D";
            if (npc && !npc->IsDeleted() && npc->race && player->Get3D1(false)) {
                const face::LayerOwner identity{npc->GetFormID(),npc->race->GetFormID(),
                    static_cast<std::uint32_t>(npc->GetSex())};
                const auto current=actorLook(*player);
                bool eligible{};
                {
                    std::scoped_lock guard(stateMutex);
                    if (!active || world!=generation || playerRevision!=ticket->revision ||
                        transient.contains(0x14)) return;
                    eligible=loadWatch.select(*ticket,identity);
                }
                layers=materials::playerLayers(visuals::settings(),current);
                if (layers.face) report.count(current);
                if (!eligible) reason="waiting for matching player identity";
                else {
                    // A player with only tattoos needs no FaceGen work.
                    // Inspect the current layers, never replay a preset.
                    report.ready=!layers.face || applyFaceChanges(*player,current,false,
                        ticket->first ? FacePass::loaded : FacePass::verify,&report);
                    reason=report.complete() ? "ready" : !report.mesh.complete() ?
                        "waiting for third-person mesh" : report.resolved!=report.targets ?
                        "waiting for custom face models" : "waiting for compatible head parts";
                    if (!closing && layers.face && report.ready && ticket->first) entry::sample();
                    if (layers.paints && active && world==generation && playerRevision==ticket->revision)
                        paint=visuals::restorePlayerPaint(*player,current,closing);
                }
            }
        }
    } catch (const std::exception& e) {
        SKSE::log::warn("Player layer load check {} failed: {}",ticket->number,e.what());
        reason="check failed";
        report.ready=false;
    }
    face::LoadWatch::Millis delay;
    {
        std::scoped_lock guard(stateMutex);
        if (world!=generation || !active || loadWatch.current(world,playerRevision.load())!=ticket) return;
        delay=loadWatch.finish(*ticket,report,paint.complete(),paint.updated);
    }
    if (layers.paints) {
        const auto& third=paint.views[0];
        const auto& first=paint.views[1];
        SKSE::log::info("Player paint check {} at {}: {} saved, third person {}/{} matched ({} with skin), "
            "first person {}/{} matched ({} with skin), deferred {}, updated {}",
            ticket->number,closing ? "loading menu close" : "game task",layers.paints,
            third.matched,third.requested,third.surfaces,first.matched,first.requested,first.surfaces,
            paint.deferred,paint.updated);
    }
    if (closing && layers.face) SKSE::log::info("Player face check {} on main thread at loading menu close",ticket->number);
    if (layers.face && (closing || ticket->number==1 || report.rebuilt || !delay.count() || (ticket->first && report.complete()))) {
        SKSE::log::info("Player face load check {}: {}, matched {} of {} sculpt offsets, {} active parts, "
            "{} changed, {} model refreshes, {} inherited vertices",ticket->number,reason,
            report.matched,report.requested,report.parts,report.changed,report.rebuilt,report.inherited);
        if (report.targets)
            SKSE::log::info("Player face model check {}: resolved {} of {} active shape names",ticket->number,
                report.resolved,report.targets);
        const auto& mesh=report.mesh;
        if (report.parts)
            SKSE::log::info("Player face mesh check {}: {} of {} edited vertices match, {} neutral, {} other, "
                "{} unavailable parts, {} failed, {} repairs, alternate head {}",ticket->number,
                mesh.matching,mesh.edited,mesh.neutral,mesh.other,mesh.missing,mesh.failed,mesh.repairs,
                mesh.alternateHead);
    }
    if (delay.count()) checkGameLoad(LoadClock::now()+delay,world,checkLoadedPlayer);
    else {
        if (!report.complete() && layers.face)
            SKSE::log::warn("Player face load incomplete. Waiting for a camera or cell transition");
        if (!paint.complete() || !layers)
            SKSE::log::warn("Player layer load incomplete. Waiting for a camera, equipment or cell transition");
    }
}

void checkLoadedPlayer(std::uint64_t world) {playerLoadPass(world,false);}

void beginLoadedPlayer()
{
    const auto world=generation.load();
    unsigned sexes{};
    std::size_t offsets{},sliders{},paints{};
    {
        std::scoped_lock guard(stateMutex);
        if (!active || generation!=world) return;
        for (bool female:{false,true}) {
            const auto it=appearances.find({0x14,female});
            if (it==appearances.end()) continue;
            const auto& look=it->second;
            const auto layers=materials::playerLayers(visuals::settings(),look);
            if (!layers) continue;
            sexes|=female ? 2U : 1U;
            paints+=layers.paints;
            for (const auto& [_,host]:look.sculpt) offsets+=host.offsets.size();
            sliders+=look.custom.size();
        }
        loadWatch.begin(world,playerRevision.load(),sexes);
        watchPaint=paints!=0;
    }
    if (sexes) {
        if (offsets || sliders) SKSE::log::info("Player face load queued: {} sculpt offsets, {} custom sliders",offsets,sliders);
        if (paints) SKSE::log::info("Player paint load queued: {} textured slots",paints);
        checkGameLoad(LoadClock::now(),world,checkLoadedPlayer);
    }
}

// Only SKSE's successful post-load notification can start a restore flush.
void resumeLoaded()
{
    if (!active) return;
    {
        for (auto id:body::values().actors()) services::restored(Update::body,id);
        for (auto id:items::store().owners()) services::restored(Update::dye,id);
        std::scoped_lock lock(stateMutex);
        for (const auto& [subject,data]:appearances) {
            const auto id=subject.id;
            if (faceBases.contains(id)) continue;
            if (!data.transforms.empty()) services::restored(Update::transform,id);
            if (data.overlays.value_or(false)) services::restored(Update::overlay,id);
            if (!data.overrides.empty()) services::restored(Update::node,id);
            for (const auto& gear:data.gear) services::restored(gear.weapon ? Update::weapon : Update::addon,id);
            if (!data.skin.empty()) services::restored(Update::skin,id);
        }
    }
    SKSE::log::info("Restored actor updates starting");
    services::actorUpdates().Flush();
    SKSE::log::info("Restored actor updates submitted");
}

class Events final : public RE::BSTEventSink<SKSE::CameraEvent>, public RE::BSTEventSink<SKSE::NiNodeUpdateEvent>, public RE::BSTEventSink<RE::TESEquipEvent>,
    public RE::BSTEventSink<RE::TESSwitchRaceCompleteEvent>,
    public RE::BSTEventSink<RE::TESObjectLoadedEvent>, public RE::BSTEventSink<RE::TESFormDeleteEvent> {
public:
    using Result = RE::BSEventNotifyControl;
    Result ProcessEvent(const SKSE::CameraEvent* e,RE::BSTEventSource<SKSE::CameraEvent>*) override
    {
        if (e) body::previewCamera(*e);
        if (e && e->newState) {
            const auto state=e->newState->id;
#ifdef ORM_SKYRIM_VR
            const bool playerView=state==RE::CameraStates::kVR || state==RE::CameraStates::kVRThirdPerson;
#else
            const bool playerView=state==RE::CameraStates::kThirdPerson;
#endif
            if (playerView || (watchPaint && state==RE::CameraStates::kFirstPerson)) resumeLoadedPlayer();
        }
        return Result::kContinue;
    }
    Result ProcessEvent(const RE::TESSwitchRaceCompleteEvent* e,RE::BSTEventSource<RE::TESSwitchRaceCompleteEvent>*) override
    {
        if (e && e->subject) {
            const auto id=e->subject->GetFormID();
            equipment::invalidateTemplates(id);
            equipment::requestSkeleton(id,true);
        }
        return Result::kContinue;
    }
    Result ProcessEvent(const RE::TESEquipEvent* e, RE::BSTEventSource<RE::TESEquipEvent>*) override
    {
        if (config().hooks.bipedAttach && e && e->actor) {
            const auto id=e->actor->GetFormID();
            if (id==0x14 && watchPaint) resumeLoadedPlayer();
            equipment::requestSkeleton(id);
        }
        return Result::kContinue;
    }
    Result ProcessEvent(const SKSE::NiNodeUpdateEvent* e, RE::BSTEventSource<SKSE::NiNodeUpdateEvent>*) override
    {
        if (e && e->reference) {
            equipment::invalidateTemplates(e->reference->GetFormID());
            if (e->reference->GetFormID()==0x14) resumeLoadedPlayer();
            if (e->reference->IsActor()) equipment::requestSkeleton(e->reference->GetFormID());
            else requestRefresh(e->reference->GetFormID());
        }
        return Result::kContinue;
    }
    Result ProcessEvent(const RE::TESObjectLoadedEvent* e, RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override
    {
        if (e && e->formID) equipment::invalidateTemplates(e->formID);
        if (e && e->loaded) {
            if (e->formID==0x14) resumeLoadedPlayer();
            auto* form=RE::TESForm::LookupByID(e->formID);
            if (form && form->Is(RE::FormType::ActorCharacter)) equipment::requestSkeleton(e->formID,true);
            else {
                // Observers and inherited NPC faces only care about actors.
                // Keep every explicit non-actor material or item request.
                if (form) {
                    std::scoped_lock guard(stateMutex);
                    if (!items::interested(e->formID) && !appearances.contains({e->formID,false}) &&
                        !appearances.contains({e->formID,true})) return Result::kContinue;
                }
                requestRefresh(e->formID);
            }
        }
        else if (e && e->formID) {
            const auto id = e->formID;
            {
                std::scoped_lock lock(stateMutex);
                if (!visuals::owners().contains(id) && !skeletons.contains(id) && !services::tracksParts(id) && !items::interested(id) && !appearances.contains({id,false}) && !appearances.contains({id,true})) return Result::kContinue;
            }
            postGame([id,version = generation.load()] {
                if (version != generation) return;
                auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
                if (ref && (ref->Get3D1(false) || (ref->IsPlayerRef() && ref->Get3D1(true)))) return;
                releaseFace(id);
                releaseTransforms(id);
                equipment::release(id);
                visuals::release(id);
                services::release(id);
            });
        }
        return Result::kContinue;
    }
    Result ProcessEvent(const RE::TESFormDeleteEvent* e, RE::BSTEventSource<RE::TESFormDeleteEvent>*) override
    {
        if (!e || !e->formID) return Result::kContinue;
        const auto id = e->formID;
        // Drop queued jobs before the client ID can be reused. Scene
        // releases still belong to the game thread.
        services::cancelUpdates(id);
        equipment::invalidateTemplates(id);
        const auto version = generation.load();
        const bool tracked = items::interested(id);
        items::store().forget(id);
        character::forget(id);
        {
            std::scoped_lock lock(stateMutex);
            if (!tracked && !visuals::owners().contains(id) && !skeletons.contains(id) && !services::tracksParts(id) && !appearances.contains({id, false}) && !appearances.contains({id, true})) return Result::kContinue;
            if (id==0x14) ++playerRevision;
            cosave::invalidateLooks(lookSizes,id);
            appearances.erase({id, false});
            appearances.erase({id, true});
            faceBases.erase(id);
            std::erase_if(faceSources,[&](const auto& x) {return x.first.id == id || x.second.id == id;});
            transient.erase(id);
        }
        postGame([id, version] {
            if (version == generation) {
                releaseTransforms(id);
                equipment::release(id);
                releaseFace(id);
                visuals::release(id);
                services::releaseParts(id);
            }
        });
        return Result::kContinue;
    }
} events;

bool matchesBase(RE::Actor& actor)
{
    auto* base = actor.GetActorBase();
    if (!base) return false;
    std::scoped_lock lock(stateMutex);
    return faceBases.contains(base->GetFormID()) && !transient.contains(actor.GetFormID());
}

// Coalesce several slider writes into one pass over the active references.
// Object-load events handle actors that are not in the process list yet.
void scanBases()
{
    if (!active) return;
    const auto version = generation.load();
    {
        std::scoped_lock lock(stateMutex);
        if (scanQueued || faceBases.empty()) return;
        scanQueued = true;
    }
    postGame([version] {
        if (version != generation) return;
        {
            std::scoped_lock lock(stateMutex);
            scanQueued = false;
        }
        if (auto* processes = RE::ProcessLists::GetSingleton()) {
            processes->ForAllActors([](RE::Actor* actor) {
                if (actor && matchesBase(*actor)) requestRefresh(actor->GetFormID());
                return RE::BSContainer::ForEachResult::kContinue;
            });
        }
    });
}

// Loading a large SKEE save can restore thousands of distant actors before
// object-load events are enabled. Only enqueue refreshes for live 3D now.
void resumeVisible()
{
    postGame([version=generation.load()] {
        if (version!=generation || !active) return;
        SKSE::log::info("Visible actor scan starting");
        logCompatibilityQuests();
        std::set<RE::FormID> ids{0x14};
        for (auto owner : items::store().owners()) ids.insert(owner);
        {
            std::scoped_lock lock(stateMutex);
            for (const auto& [actor, data] : appearances) {
                if (!faceBases.contains(actor.id)) ids.insert(actor.id);
            }
        }
        for (const auto id : ids) {
            auto* ref=RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
            if (ref && ref->Get3D1(false)) {
                if (auto* actor=ref->As<RE::Actor>()) {
                    equipment::requestSkeleton(id,true);
                    body::resumeVisible(*actor);
                } else requestRefresh(id);
            }
        }
        if (auto* processes=RE::ProcessLists::GetSingleton()) {
            processes->ForAllActors([&](RE::Actor* actor) {
                if (actor && !ids.contains(actor->GetFormID())) {
                    if (actor->Get3D1(false)) equipment::requestSkeleton(actor->GetFormID(),true);
                    body::resumeVisible(*actor);
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
        }
        SKSE::log::info("Visible actor scan complete");
    });
}

Subject faceSubject(RE::TESNPC& npc)
{
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (player && player->GetActorBase() == &npc) return subject(*player);
    return {npc.GetFormID(),npc.GetSex() == RE::SEXES::kFemale};
}

MorphValues getNative(RE::TESNPC& npc)
{
    const auto key = faceSubject(npc);
    std::scoped_lock lock(stateMutex);
    MorphValues result;
    if (auto it = faceSources.find(key); it != faceSources.end()) {
        if (auto ref = appearances.find(it->second); ref != appearances.end()) result = ref->second.custom;
    }
    if (auto base = appearances.find(key); base != appearances.end()) {
        face::inherit(result,base->second.custom);
    }
    return result;
}

void setNative(RE::TESNPC& npc,std::string_view name,float value)
{
    const auto key = faceSubject(npc);
    if (!key.id || npc.IsDeleted()) return;
    const bool base = key.id == npc.GetFormID();
    {
        std::scoped_lock lock(stateMutex);
        lookSizes.erase(key);
        if (!face::change(appearances[key].custom,name,value,base)) return;
        if (base) faceBases.insert(key.id);
    }
    if (base) scanBases();
    else requestRefresh(key.id);
}

void clearNative()
{
    std::set<RE::FormID> ids;
    {
        std::scoped_lock lock(stateMutex);
        ++playerRevision;
        lookSizes.clear();
        for (auto& [key,data] : appearances) {
            if (transient.contains(key.id)) continue;
            if (!faceBases.contains(key.id)) ids.insert(key.id);
            data.custom.clear();
            data.sculpt.clear();
        }
        faceSources.clear();
        faceBases.clear();
    }
    for (auto id : ids) requestRefresh(id);
}

}  // namespace

extern "C" __declspec(dllexport) void ORM_ImportSKEE_v1(Serialization* input) noexcept
try {
    if (!backendEnabled || !input || !incoming.wantsOriginal()) return;
    const auto* player = RE::PlayerCharacter::GetSingleton();
    const auto* npc = player ? player->GetActorBase() : nullptr;
    migration::Remap remap{
        [input](auto old){return remapForm(*input,old);},
        [input](auto old){return remapHandle(*input,old);},
        [](auto id) {return visuals::identifier(RE::TESForm::LookupByID(id));},
        npc && npc->GetSex()==RE::SEXES::kFemale
    };
    obm::Bytes buffer;
    auto next = [&]() -> std::optional<migration::Record> {
        std::uint32_t type{},version{},size{};
        if (!input->GetNextRecordInfo(type,version,size)) return {};
        if (size>migration::maxRecord) throw std::length_error("SKEE record too large");
        buffer.resize(size);
        if (size && input->ReadRecordData(buffer.data(),size)!=size) throw std::runtime_error("Short SKEE record");
        return migration::Record{type,version,buffer};
    };
    migration::Diagnostics diagnostics;
    migration::Snapshot data;
    try {
        data=migration::read(next,remap,&diagnostics);
    } catch (...) {
        reportLoad("SKEE",diagnostics,false);
        SKSE::log::error("Last SKEE record {:08X} v{}",diagnostics.lastType,diagnostics.lastVersion);
        throw;
    }
    if (data.records && data.looks.empty() && data.body.empty() && data.emptyNames.empty() && !data.items) {
        reportLoad("SKEE",data,false);
    }
    incoming.original(std::move(data));
    commitLegacy();
} catch (const std::exception& e) {
    SKSE::log::error("Rejected SKEE co-save: {}",e.what());
} catch (...) {
    SKSE::log::error("Failed to read SKEE co-save");
}

void cancelLoadedPlayer()
{
    std::scoped_lock guard(stateMutex);
    watchPaint=false;
    loadWatch.cancel();
}

void loadingClosedPlayer()
{
    if (!isGameThread()) {
        resumeLoadedPlayer();
        return;
    }
    // Only enable late input after a successful save load. A new game
    // waits for its attached player and 3D in checkFirstCell instead.
    gameSceneReady(active && !firstCell.waiting());
    const auto world=generation.load();
    {
        std::scoped_lock guard(stateMutex);
        if (!active || generation!=world || !loadWatch.loadingClosed(world,playerRevision.load())) return;
    }
    cancelGameLoad(world);
    playerLoadPass(world,true);
}

void resumeLoadedPlayer()
{
    const auto world=generation.load();
    {
        std::scoped_lock guard(stateMutex);
        if (!active || generation!=world || !loadWatch.transition(world,playerRevision.load())) return;
    }
    checkGameLoad(LoadClock::now()+std::chrono::milliseconds(100),world,checkLoadedPlayer);
}

// ActorUpdateManager::Flush queues the player's face morphs even for an
// empty batch. Body weight jobs come solely from the ordinary body group.
void queuePlayerFace()
{
    const auto version=generation.load();
    {
        std::scoped_lock lock(stateMutex);
        if (!active || generation!=version || playerFaceQueued) return;
        playerFaceQueued=true;
    }
    try {
        postGame([version] {
            {
                std::scoped_lock lock(stateMutex);
                if (generation!=version) return;
                playerFaceQueued=false;
                if (!active || transient.contains(0x14)) return;
            }
            auto* player=RE::PlayerCharacter::GetSingleton();
            if (player && !player->IsDeleted() && player->GetActorBase() && player->GetFaceNodeSkinned())
                applyFaceChanges(*player,actorLook(*player),false);
        });
    } catch (...) {
        std::scoped_lock lock(stateMutex);
        if (generation==version) playerFaceQueued=false;
        throw;
    }
}

void checkFirstCell()
{
    if (!active || !firstCell.waiting()) return;
    auto* player=RE::PlayerCharacter::GetSingleton();
    auto* cell=player ? player->GetParentCell() : nullptr;
    const bool attached=cell && cell->IsAttached();
    auto* ui=RE::UI::GetSingleton();
    const bool loading=!ui || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) || ui->IsMenuOpen(RE::MainMenu::MENU_NAME);
    if (!firstCell.claim(loading,attached,!loading && attached && player->Get3D1(false))) return;
    gameSceneReady(true);
    SKSE::log::info("New game: first cell ready, submitting actor updates");
    resumeVisible();
    services::actorUpdates().Flush();
    SKSE::log::info("New game: actor updates submitted");
}

IPluginInterface& nativeFaces()
{
    static face::Provider service({getNative,setNative,clearNative});
    return service;
}

AppearanceData actorLook(RE::Actor& actor)
{
    const auto key = subject(actor);
    auto* npc = actor.GetActorBase();
    std::scoped_lock lock(stateMutex);
    auto it = appearances.find(key);
    AppearanceData data = it == appearances.end() ? AppearanceData{} : it->second;
    if (!npc || transient.contains(key.id)) return data;
    const Subject base{npc->GetFormID(),key.female};
    if (faceBases.contains(base.id)) {
        if (auto source = appearances.find(base); source != appearances.end()) {
            face::inherit(data.custom,source->second.custom);
            appearances.try_emplace(key);
        }
    }
    if (!data.custom.empty()) faceSources.insert_or_assign(base,key);
    return data;
}

std::uint64_t stateGeneration() noexcept {return generation.load();}
bool gameActive() noexcept {return active.load();}
bool transientPreview(std::uint32_t id)
{
    std::scoped_lock lock(stateMutex);
    return transient.contains(id);
}
bool hasStoredAppearance(std::uint32_t id)
{
    std::scoped_lock lock(stateMutex);
    return appearances.contains({id,false}) || appearances.contains({id,true});
}
std::uint64_t playerPresetRevision() noexcept {return playerRevision.load();}

void beginCameraSession(bool open)
{
    std::scoped_lock lock(stateMutex);
    cameraSession.begin(open,generation.load());
}

std::optional<camera::Request> captureEditorView(std::uintptr_t root)
{
    std::scoped_lock lock(stateMutex);
    return cameraSession.capture(generation.load(),editorOffsets,root);
}

std::optional<camera::Request> observeEditorView(std::uintptr_t root)
{
    std::scoped_lock lock(stateMutex);
    return cameraSession.observe(generation.load(),editorOffsets,root);
}

void retireEditorView(const camera::Request& request)
{
    std::scoped_lock lock(stateMutex);
    cameraSession.retire(generation.load(),request);
}

bool currentEditorView(const camera::Request& request)
{
    std::scoped_lock lock(stateMutex);
    return cameraSession.current(generation.load(),request);
}

bool finishEditorView(const camera::Request& request)
{
    std::scoped_lock lock(stateMutex);
    return cameraSession.finish(generation.load(),request);
}

bool rememberEditorView(const Position& offsets,std::uintptr_t root,const camera::Request* expected)
{
    std::scoped_lock lock(stateMutex);
    const auto world=generation.load();
    if (expected && (expected->camera!=root || !cameraSession.current(world,*expected))) return false;
    return cameraSession.remember(world,editorOffsets,offsets,root);
}

Subject subject(RE::Actor& actor)
{
    const auto* npc = actor.GetActorBase();
    return {actor.GetFormID(), npc && npc->GetSex() == RE::SEXES::kFemale};
}

console::Counts inspectAppearances(console::Section section,console::Report* report)
{
    std::scoped_lock guard(stateMutex);
    return console::inspect(appearances,section,report);
}

const AppearanceReader& storedAppearance()
{
    static const AppearanceReader reader(stateMutex,appearances);
    return reader;
}

AppearanceData snapshot(Subject actor)
{
    std::scoped_lock lock(stateMutex);
    const auto it = appearances.find(actor);
    return it != appearances.end() ? it->second : AppearanceData{};
}

void edit(Subject actor, const std::function<void(AppearanceData&)>& change)
{
    if (!actor.id) return;
    std::scoped_lock lock(stateMutex);
    lookSizes.erase(actor);
    change(appearances[actor]);
}

void clearSculpt(Subject actor)
{
    std::scoped_lock lock(stateMutex);
    if (actor.id==0x14) ++playerRevision;
    lookSizes.erase(actor);
    if (auto it=appearances.find(actor);it!=appearances.end()) it->second.sculpt.clear();
}

bool editCurrent(Subject actor,std::uint64_t world,std::uint64_t preset,
    const std::function<bool(AppearanceData&)>& change)
{
    if (!actor.id) return false;
    std::scoped_lock lock(stateMutex);
    if (world!=generation || (actor.id==0x14 && preset!=playerRevision)) return false;
    lookSizes.erase(actor);
    const auto [it,inserted]=appearances.try_emplace(actor);
    try {
        if (change(it->second)) return true;
    } catch (...) {
        if (inserted) appearances.erase(it);
        throw;
    }
    if (inserted) appearances.erase(it);
    return false;
}

void setOverlayMembership(RE::FormID id,bool value)
{
    if (id==0x14 || (!id && value)) return;
    std::scoped_lock lock(stateMutex);
    if (id) {
        // The interface is keyed by reference ID, while the co-save stores
        // appearance by reference and sex. Match the AOVL import path.
        cosave::invalidateLooks(lookSizes,id);
        for (bool female:{false,true}) appearances[{id,female}].overlays=value;
    } else {
        lookSizes.clear();
        for (auto& [key,data]:appearances)
            if (key.id!=0x14 && data.overlays.value_or(false)) data.overlays=false;
    }
}

void editAll(const std::function<void(Subject,AppearanceData&)>& change,std::optional<RE::FormID> id)
{
    if (id && !*id) return;
    std::scoped_lock lock(stateMutex);
    if (id) cosave::invalidateLooks(lookSizes,*id);
    else lookSizes.clear();
    for (auto& [actor, data] : appearances) {
        if (!id || *id==actor.id) change(actor,data);
    }
}

void checkAssignment(RE::Actor& actor,const characters::Assignment& data)
{
    const bool preview=data.target==characters::Destination::preview;
    const auto target=subject(actor);
    if (preview || data.restoreBody || !data.body.empty())
        body::values().checkActor(target.id,data.body,!preview && !data.restoreBody);
    if (preview) return;
    const auto* npc=actor.GetActorBase();
    const bool other=!actor.IsPlayerRef();
    const bool replace=npc && (npc->IsUnique() || npc->IsDynamicForm());
    const auto base=replace ? npc->GetFormID() : 0;
    const auto projection=[&] {
        std::scoped_lock lock(stateMutex);
        std::optional<Subject> retire;
        if (base && faceBases.contains(base)) retire=Subject{base,target.female};
        return cosave::AppearanceProjection(appearances,lookSizes,transient,target,
            data.look,data.jsonBytes,other,retire);
    }();
    (void)projection.validate();
}

void assign(RE::Actor& actor,const characters::Assignment& data)
{
    auto look=data.look;
    const bool preview=data.target==characters::Destination::preview;
    const auto target = subject(actor);
    const auto* npc = actor.GetActorBase();
    if (preview || data.restoreBody || !data.body.empty())
        body::replace(actor, data.body, !preview && !data.restoreBody);
    if (!preview) equipment::requestSkeleton(target.id);
    std::scoped_lock lock(stateMutex);
    cosave::invalidateLooks(lookSizes,target.id);
    if (!preview && !actor.IsPlayerRef()) {
        if (look.overlays) appearances[{target.id,!target.female}].overlays=look.overlays;
        else if (auto it=appearances.find(target);it!=appearances.end()) look.overlays=it->second.overlays;
    }
    appearances.insert_or_assign(target, std::move(look));
    // A new preset can leave the head pointers and the Sculpt map unchanged.
    // Never let an editor captured before that assignment publish over it.
    if (target.id==0x14) ++playerRevision;
    if (preview) transient.insert(target.id);
    else if (npc) {
        const Subject base{npc->GetFormID(),target.female};
        faceSources.insert_or_assign(base,target);
        if (faceBases.contains(base.id) && (npc->IsUnique() || npc->IsDynamicForm())) {
            lookSizes.erase(base);
            appearances.erase(base);
            if (!appearances.contains({base.id,!base.female})) faceBases.erase(base.id);
        }
    }
}

void forget(RE::FormID id)
{
    if (!id) return;
    body::forget(id);
    character::forget(id);
    releaseTransforms(id);
    equipment::release(id);
    releaseFace(id);
    visuals::release(id);
    services::release(id);
    std::scoped_lock lock(stateMutex);
    if (id==0x14) ++playerRevision;
    cosave::invalidateLooks(lookSizes,id);
    appearances.erase({id, false});
    appearances.erase({id, true});
    faceBases.erase(id);
    std::erase_if(faceSources,[&](const auto& x) {return x.first.id == id || x.second.id == id;});
    transient.erase(id);
    queued.erase(id);
}

void equipment::applyBindings(Subject key,const skeleton::Nodes& third,const skeleton::Nodes& first)
{
    std::scoped_lock lock(stateMutex);
    cosave::invalidateLooks(lookSizes,key.id);
    skeletons.insert(key.id);
    if (auto it=appearances.find({key.id,!key.female});it!=appearances.end()) skeleton::discard(it->second);
    if (third.empty() && first.empty() && !appearances.contains(key)) return;
    auto& data=appearances[key];
    if (data.transforms.empty() && third.empty() && first.empty()) return;
    auto before=data.transforms;
    try {
        skeleton::update(data,false,third);
        skeleton::update(data,true,first);
    } catch (...) {
        data.transforms.swap(before);
        throw;
    }
}

void equipment::clearBindings(RE::FormID id)
{
    std::scoped_lock lock(stateMutex);
    cosave::invalidateLooks(lookSizes,id);
    skeletons.erase(id);
    for (bool female:{false,true}) {
        auto it=appearances.find({id,female});
        if (it!=appearances.end()) skeleton::discard(it->second);
    }
}

static void refreshActor(RE::Actor& actor,bool transform,bool automatic=false)
{
    const auto data = actorLook(actor);
    if (transform) applyTransforms(actor, data);
    if (!automatic || config().hooks.morphUpdates) applyFaceChanges(actor, data);
    body::refresh(actor);
    if (automatic) visuals::onEquipment(actor,data);
    else visuals::apply(actor,data);
    services::onRefresh(actor);
}

void refresh(RE::Actor& actor)
{
    refreshActor(actor,true);
}

static void enqueueRefresh(RE::FormID id,Refresh reason)
{
    if (!active || !id) return;
    const auto version = generation.load();
    bool onlyBase{};
    {
        std::scoped_lock lock(stateMutex);
        onlyBase = !services::watching() && !items::interested(id) && !visuals::owners().contains(id) && !appearances.contains({id, false}) &&
            !appearances.contains({id, true});
        if ((reason==Refresh::normal && onlyBase && faceBases.empty()) || transient.contains(id)) return;
        auto [it,added]=queued.try_emplace(id,0);
        it->second|=static_cast<unsigned>(reason);
        if (!added) return;
    }
    postGame([version, id] {
        if (version != generation) return;
        bool onlyBase{};
        unsigned reasons{};
        {
            std::scoped_lock lock(stateMutex);
            const auto node=queued.extract(id);
            if (!node || !active || transient.contains(id)) return;
            reasons=node.mapped();
            onlyBase = !services::watching() && !items::interested(id) && !visuals::owners().contains(id) &&
                !appearances.contains({id,false}) && !appearances.contains({id,true});
        }
        try {
            if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id); ref && ref->Get3D1(false)) {
                if (auto* actor = ref->As<RE::Actor>()) {
                    const bool inspect=(reasons & (static_cast<unsigned>(Refresh::load)|static_cast<unsigned>(Refresh::attached)))!=0;
                    const bool transform=reasons!=static_cast<unsigned>(Refresh::load) || body::options().autoTransforms;
                    if (reasons & static_cast<unsigned>(Refresh::load)) character::restoreMappedFace(*actor);
                    if (inspect && config().hooks.bipedAttach) equipment::inspect(*actor,true);
                    if (!onlyBase || matchesBase(*actor)) refreshActor(*actor,transform,inspect);
                    else if (inspect) {
                        if (transform) applyTransforms(*actor,storedAppearance().transformsFor(subject(*actor)));
                        if (config().equipmentVisuals()) visuals::onEquipment(*actor,{});
                    }
                } else if (!onlyBase) visuals::schedule(ref,true);
            }
        } catch (const std::exception& e) {
            SKSE::log::warn("Appearance refresh {:08X}: {}", id, e.what());
        }
    });
}

void requestTransforms(RE::FormID id,std::optional<TransformTarget> target)
{
    // Isolated previews apply transforms synchronously during refresh().
    if (!active || !id || transientPreview(id)) return;
    postGame([id,version=generation.load(),target=std::move(target)] {
        if (version!=generation || !active || transientPreview(id)) return;
        try {
            auto* ref=RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
            if (!ref || ref->IsDeleted()) return;
            auto* actor=ref->As<RE::Actor>();
            if (target) {
                auto* base=ref->GetBaseObject();
                auto* npc=base ? base->As<RE::TESNPC>() : nullptr;
                if (!target->accepts(npc && npc->GetSex()==RE::SEXES::kFemale)) return;
            }
            const auto female=target ? target->female : actor && subject(*actor).female;
            if (actor && !target) equipment::inspect(*actor,false);
            applyTransforms(*ref,storedAppearance().transformsFor({id,female}),target ? &*target : nullptr);
        } catch (const std::exception& e) {
            SKSE::log::warn("Transform refresh {:08X}: {}",id,e.what());
        }
    });
}

migration::TransformMap savedTransforms()
{
    std::scoped_lock guard(stateMutex);
    migration::TransformMap result;
    for (const auto& [key,data]:appearances) {
        if (!data.transforms.empty() && !transient.contains(key.id) && !faceBases.contains(key.id))
            result.emplace(key,data.transforms);
    }
    return result;
}

void restoreTransforms(migration::Snapshot data)
{
    if (data.looks.empty()) return;
    const auto id=data.looks.begin()->first.id;
    std::map<Subject,AppearanceData> incomingTransforms;
    for (bool female:{false,true}) {
        const Subject key{id,female};
        auto it=data.looks.find(key);
        if (it==data.looks.end()) continue;
        skeleton::discard(it->second);
        incomingTransforms.emplace(key,std::move(it->second));
    }
    // Allocate before taking the lock. A registration replaces the two
    // transform lists atomically and preserves every other appearance field.
    {
        std::scoped_lock guard(stateMutex);
        if (transient.contains(id) || faceBases.contains(id)) return;
        cosave::invalidateLooks(lookSizes,id);
        for (bool female:{false,true}) {
            const Subject key{id,female};
            auto it=appearances.find(key);
            if (it==appearances.end()) continue;
            auto row=incomingTransforms.extract(key);
            if (row) it->second.transforms.swap(row.mapped().transforms);
            else it->second.transforms.clear();
        }
        appearances.merge(incomingTransforms);
    }
    services::actorUpdates().AddTransformUpdate(id);
}

void clearTransforms()
{
    std::set<RE::FormID> ids;
    {
        std::scoped_lock lock(stateMutex);
        lookSizes.clear();
        for (auto& [key,data]:appearances) {
            if (!data.transforms.empty()) ids.insert(key.id);
            data.transforms.clear();
        }
    }
    postGame([ids=std::move(ids),version=generation.load()] {
        if (version!=generation) return;
        for (const auto id:ids) releaseTransforms(id);
    });
}

void requestRefresh(RE::FormID id)
{
    enqueueRefresh(id,Refresh::normal);
}

void equipment::requestSkeleton(RE::FormID id,bool onLoad)
{
    enqueueRefresh(id,onLoad ? Refresh::load : Refresh::attached);
}

void installState()
{
    auto* io = SKSE::GetSerializationInterface();
    io->SetUniqueID(persistenceID);
    io->SetRevertCallback(revert);
    io->SetSaveCallback(save);
    io->SetLoadCallback(load);
}

void stateMessage(SKSE::MessagingInterface::Message& message)
{
    switch (message.type) {
    case SKSE::MessagingInterface::kDataLoaded:
        prepareHeadPartLists();
        loadMenuTranslations();
        checkCompatibilityFiles();
        loadFaceAssets();
        installMenuEvents();
        visuals::initialize();
        items::initialize();
        services::initialize();
        if (auto* source = SKSE::GetCameraEventSource()) source->AddEventSink(&events);
        if (auto* source = SKSE::GetNiNodeUpdateEventSource()) source->AddEventSink(&events);
        if (auto* source = RE::ScriptEventSourceHolder::GetSingleton()) {
            source->AddEventSink<RE::TESObjectLoadedEvent>(&events);
            source->AddEventSink<RE::TESEquipEvent>(&events);
            source->AddEventSink<RE::TESUniqueIDChangeEvent>(&items::nativeItems());
            source->AddEventSink<RE::TESSwitchRaceCompleteEvent>(&events);
            source->AddEventSink<RE::TESFormDeleteEvent>(&events);
        }
        break;
    case SKSE::MessagingInterface::kPreLoadGame:
        entry::reset(false);
        cancelLoadedPlayer();
        resetGameTasks();
        items::cache(true,dyes::TextureUse::loading);
        firstCell.cancel();
        services::cancelAttachments();
        incoming = {};
        active = false;
        importedLegacy=false;
        beginQuestRecovery(++generation);
        break;
    case SKSE::MessagingInterface::kNewGame:
    case SKSE::MessagingInterface::kPostLoadGame:
        items::cache(false,dyes::TextureUse::loading);
        if (message.type == SKSE::MessagingInterface::kPostLoadGame && message.data) commitLegacy(true);
        incoming = {};
        finishQuestRecovery(generation.load(),importedLegacy && message.type==SKSE::MessagingInterface::kPostLoadGame && message.data);
        importedLegacy=false;
        if (message.type == SKSE::MessagingInterface::kNewGame || message.data) {
            active = true;
            entry::reset(message.type==SKSE::MessagingInterface::kPostLoadGame);
            services::resumeAttachments();
            if (message.type==SKSE::MessagingInterface::kNewGame) {
                {
                    std::scoped_lock lock(stateMutex);
                    editorOffsets={};
                }
                gameSceneReady(false);
                firstCell.begin();
                SKSE::log::info("New game: waiting for the player's attached cell and 3D");
            } else {
                firstCell.cancel();
                beginLoadedPlayer();
                resumeVisible();
                postGame([version=generation.load()] {
                    if (version==generation) {
                        resumeLoaded();
                        entry::sample();
                    }
                });
            }
        }
        break;
    default: break;
    }
}

}  // namespace orm::plugin
