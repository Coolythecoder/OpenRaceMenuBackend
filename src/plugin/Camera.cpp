#include "Bindings.h"
#include "Configuration.h"
#include "State.h"
#include "orm/CameraPanel.h"

namespace orm::plugin {
namespace {

RE::NiPointer<RE::NiAVObject> playerModel()
{
    auto* player = RE::PlayerCharacter::GetSingleton();
    return RE::NiPointer<RE::NiAVObject>{player ? player->Get3D(false) : nullptr};
}

void returnPosition(Params& p, const RE::NiAVObject* node)
{
    if (node) {
        const auto position = node->local.translate;
        p.movie->CreateObject(p.retVal);
        p.retVal->SetMember("x", position.x);
        p.retVal->SetMember("y", position.y);
        p.retVal->SetMember("z", position.z);
    }
}

void returnRotation(Params& p, const RE::NiAVObject* node)
{
    if (node) {
        const auto rotation = node->local.rotate;
        p.movie->CreateArray(p.retVal);
        for (const auto& row : rotation.entry) {
            for (float value : row) {
                p.retVal->PushBack(value);
            }
        }
    }
}

}  // namespace

void getPlayerPosition(Params& p, RE::RaceSexMenu&)
{
    returnPosition(p, playerModel().get());
}

void getPlayerRotation(Params& p, RE::RaceSexMenu&)
{
    returnRotation(p, playerModel().get());
}

#ifdef ORM_SKYRIM_VR
// Camera.as treats an undefined position as unavailable. Keep the native
// bindings so the same movie can load, but never move a tracked camera or
// rotate the player's model underneath the headset and controller poses.
void getCameraPosition(Params& p, RE::RaceSexMenu&) { p.retVal->SetUndefined(); }
void getCameraRotation(Params& p, RE::RaceSexMenu&) { p.retVal->SetUndefined(); }
void setCameraPosition(Params& p, RE::RaceSexMenu&) { p.retVal->SetUndefined(); }
void setPlayerRotation(Params& p, RE::RaceSexMenu&) { p.retVal->SetUndefined(); }
#else
namespace {
using Access=camera::PanelAccess<RE::GFxValue>;

bool makePoint(RE::GFxMovie& movie,RE::GFxValue& object,const Position& p)
{
    movie.CreateObject(&object);
    return object.IsObject() && object.SetMember("x",p[0]) && object.SetMember("y",p[1]) &&
        object.SetMember("z",p[2]);
}

void moveCamera(RE::NiAVObject& node,const Position& position)
{
    node.local.translate=RE::NiPoint3{static_cast<float>(position[0]),
        static_cast<float>(position[1]),static_cast<float>(position[2])};
    RE::NiUpdateData update{};
    node.UpdateWorldData(&update);
}

bool matches(const RE::NiAVObject& node,const camera::Panel& panel)
{
    const auto& p=node.local.translate;
    if (panel.position!=Position{p.x,p.y,p.z}) return false;
    for (std::size_t i=0;i<panel.axes.size();++i)
        if (panel.axes[i]!=node.local.rotate.entry[i/3][i%3]) return false;
    return true;
}

// Camera.capture reads position, then rotation, then resets the panel's
// numbers. Wait for the full capture and resolve the movie anew. A late
// callback must never move a different camera or replace a newer edit.
void restoreView(std::uintptr_t identity,const camera::Request& request,bool beforeRead=false)
{
    auto* ui=RE::UI::GetSingleton();
    if (!ui || !currentEditorView(request)) return;
    const auto menu=ui->GetMenu<RE::RaceSexMenu>();
    if (!menu) return;
    auto movie=menu->uiMovie;
    if (!movie || reinterpret_cast<std::uintptr_t>(static_cast<RE::GFxMovie*>(movie.get()))!=identity) return;
    RE::GFxValue owner;
    Access panel;
    if (!movie->GetVariable(&owner,"_root.OpenRaceMenu") || !panel.read(owner)) return;
    const auto root=menu->GetRuntimeData().camera.cameraRoot;
    if (!root || reinterpret_cast<std::uintptr_t>(root.get())!=request.camera) return;
    const auto& pos=root->local.translate;
    const Position current{pos.x,pos.y,pos.z};
    const auto captured=panel.captureOrigin(request,false);
    const auto next=beforeRead ? request.beforeRead(panel.frame,current,captured) :
        request.restoreAt(panel.frame,current,captured);
    if (!next) return;
    auto observed=panel.frame;
    observed.position=current;
    if (!matches(*root,observed) || menu->uiMovie.get()!=movie.get() ||
        !currentEditorView(request)) return;
    if (!panel.apply(*next,[&](auto& value,const Position& p) {return makePoint(*movie,value,p);})) {
        SKSE::log::warn("Camera panel rejected editor offsets");
        return;
    }
    if (!Access::active(owner) || menu->uiMovie.get()!=movie.get() ||
        menu->GetRuntimeData().camera.cameraRoot.get()!=root.get() || !matches(*root,observed) ||
        !finishEditorView(request)) return;
    if (!request.applied) moveCamera(*root,next->position);
    if (beforeRead && request.applied) return; // the current input will render
    if (!panel.camera.Invoke("render")) SKSE::log::warn("Could not refresh the Camera panel");
    else if (!request.applied) SKSE::log::info("Restored editor camera offsets x={} y={} z={}",
        next->offsets[0],next->offsets[1],next->offsets[2]);
}

void queueView(RE::GFxMovie& movie,std::uintptr_t root)
{
    if (!config().rememberCameraOffsets) return;
    RE::GFxValue owner;
    if (!movie.GetVariable(&owner,"_root.OpenRaceMenu") || !Access::active(owner)) return;
    const auto* tasks=SKSE::GetTaskInterface();
    if (!root || !tasks) return;
    const auto request=captureEditorView(root);
    RE::GFxValue camera;
    if (owner.GetMember("camera",&camera) && camera.IsObject())
        Access::noteCapture(camera,request ? &*request : nullptr);
    if (!request) return;
    tasks->AddUITask([identity=reinterpret_cast<std::uintptr_t>(&movie),ticket=*request] {
        try {
            restoreView(identity,ticket);
        } catch (const std::exception& e) {
            SKSE::log::warn("Editor camera restore failed: {}",e.what());
        }
        retireEditorView(ticket);
    });
}

void rememberView(RE::GFxMovie& movie,RE::RaceSexMenu& menu,RE::NiAVObject& node,
    const RE::GFxValue& input,const Position& previous,const Position& position)
{
    if (!config().rememberCameraOffsets) return;
    RE::GFxValue owner;
    Access panel;
    if (!movie.GetVariable(&owner,"_root.OpenRaceMenu") || !panel.read(owner) || panel.fromRead(input)) return;
    const auto root=reinterpret_cast<std::uintptr_t>(&node);
    auto offsets=camera::edit(panel.frame,position,position==panel.frame.original && panel.newPosition());
    if (!offsets) return;
    const auto request=observeEditorView(root);
    const auto merged=request ? request->beforeEdit(panel.frame,previous,position,panel.enteredAxis(*request),
        panel.captureOrigin(*request,true)) :
        std::nullopt;
    // Never commit the temporarily cleared siblings from an unverified
    // translation. Explicit Reset keeps the original position object.
    if (!merged && request && request->pending && panel.frame.origin!=previous && panel.newPosition()) return;
    if (merged) {
        auto observed=panel.frame;
        observed.position=Access::rendered(position);
        const auto matchesInput=[&] {
            return Access::active(owner) && menu.uiMovie.get()==&movie &&
                menu.GetRuntimeData().camera.cameraRoot.get()==&node && matches(node,observed) &&
                currentEditorView(*request);
        };
        if (!matchesInput()) return;
        if (!panel.apply(*merged,[&](auto& value,const Position& p) {return makePoint(movie,value,p);})) {
            SKSE::log::warn("Could not restore the other camera axes before an edit");
            return;
        }
        if (!matchesInput() || !rememberEditorView(merged->offsets,root,&*request)) return;
        moveCamera(node,merged->position);
        offsets=merged->offsets;
    } else if (!rememberEditorView(*offsets,root,request ? &*request : nullptr)) return;
    if (!merged && position==panel.frame.position &&
        !panel.align([&](auto& value,const Position& p) {return makePoint(movie,value,p);}))
        SKSE::log::warn("Could not synchronize the Camera panel position");
    if (*offsets==Position{}) SKSE::log::info("Editor camera offsets cleared");
    else SKSE::log::info("Changed editor camera offsets x={} y={} z={}",(*offsets)[0],(*offsets)[1],(*offsets)[2]);
}

}  // namespace

void getCameraPosition(Params& p, RE::RaceSexMenu& menu)
{
    if (config().rememberCameraOffsets) {
        const auto root=menu.GetRuntimeData().camera.cameraRoot;
        if (root) if (const auto request=observeEditorView(reinterpret_cast<std::uintptr_t>(root.get()))) {
            try {
                restoreView(reinterpret_cast<std::uintptr_t>(p.movie),*request,true);
            } catch (const std::exception& e) {
                SKSE::log::warn("Camera synchronization failed: {}",e.what());
            }
        }
    }
    returnPosition(p, menu.GetRuntimeData().camera.cameraRoot.get());
    if (config().rememberCameraOffsets && p.retVal->IsObject()) {
        RE::GFxValue owner,camera;
        if (p.movie->GetVariable(&owner,"_root.OpenRaceMenu") && Access::active(owner) &&
            owner.GetMember("camera",&camera) && camera.IsObject()) Access::noteRead(camera,*p.retVal);
    }
}

void getCameraRotation(Params& p, RE::RaceSexMenu& menu)
{
    const auto root=menu.GetRuntimeData().camera.cameraRoot;
    returnRotation(p,root.get());
    if (p.retVal->IsArray()) queueView(*p.movie,reinterpret_cast<std::uintptr_t>(root.get()));
}

void setCameraPosition(Params& p, RE::RaceSexMenu& menu)
{
    const auto& input = p.args[0];
    if (!input.IsObject() || input.IsArray()) {
        return;
    }
    PositionPatch patch{};
    constexpr const char* axes[] = {"x", "y", "z"};
    for (std::size_t i = 0; i < patch.size(); ++i) {
        RE::GFxValue axis;
        if (input.GetMember(axes[i], &axis) && axis.IsNumber()) {
            patch[i] = axis.GetNumber();
        }
    }
    // Read after GetMember, which can call a Scaleform property getter.
    const auto camera = menu.GetRuntimeData().camera.cameraRoot;
    if (!camera) return;
    const auto& current = camera->local.translate;
    const Position previous{current.x,current.y,current.z};
    auto position=previous;
    if (applyPosition(position, patch)) {
        moveCamera(*camera,position);
        if (patch[0] && patch[1] && patch[2]) rememberView(*p.movie,menu,*camera,input,previous,position);
    }
}

void setPlayerRotation(Params& p, RE::RaceSexMenu&)
{
    const auto& input = p.args[0];
    Rotation rotation;
    if (!input.IsArray() || input.GetArraySize() != rotation.size()) {
        return;
    }
    for (std::uint32_t i = 0; i < rotation.size(); ++i) {
        RE::GFxValue value;
        if (!input.GetElement(i, &value) || !value.IsNumber()) {
            return;
        }
        rotation[i] = value.GetNumber();
    }
    // Only rotate the rendered third-person model. Camera.as sends its saved
    // transform on reset and on disposal. Never change the actor's heading.
    const auto model = playerModel();
    if (model && validRotation(rotation)) {
        for (std::size_t i = 0; i < rotation.size(); ++i) {
            model->local.rotate.entry[i / 3][i % 3] = static_cast<float>(rotation[i]);
        }
        RE::NiUpdateData update{};
        model->UpdateWorldData(&update);
    }
}

#endif
}  // namespace orm::plugin
