#include "StateQueries.h"
#include "Items.h"
#include "Configuration.h"
#include "NativeTints.h"
#include "OverlayScene.h"

#include <atomic>

namespace orm::plugin::items {
namespace {
using Shape=RE::BSGeometry;
using Light=RE::BSLightingShaderProperty;
using ID=RE::FormID;

// The preview belongs to the UI and may be reused for a different item.
// Keep no inventory entry, ExtraDataList or borrowed model pointer across tasks.
struct Edit {
    RE::NiPointer<Shape> shape;
    RE::NiPointer<Light> original, replacement;
};
struct Display {
    RE::NiPointer<RE::NiAVObject> root;
    dyes::Identity selection;
    dyes::Layers layers;
    std::vector<Edit> edits;

    void reset()
    {
        for (auto& edit:edits) {
            auto& property=edit.shape->GetGeometryRuntimeData().shaderProperty;
            if (property==edit.replacement) {
                property=edit.original;
                visuals::shader::setup(*edit.shape);
            }
        }
        edits.clear();
        root.reset();
        layers.clear();
        selection={};
    }

    void show(RE::Actor& player,RE::TESObjectARMO& armor,RE::NiAVObject& model,
        dyes::Identity id,const dyes::Layers& input)
    {
        if (root.get()==&model && selection==id && layers==input &&
            std::ranges::all_of(edits,[](const auto& edit) {
                return edit.shape->GetGeometryRuntimeData().shaderProperty==edit.replacement;
            })) return;
        reset();
        const AppearanceData look{.hair=storedAppearance().hair(subject(player))};
        const auto* path=dyes::tintModel(&armor,static_cast<RE::TESObjectARMA*>(nullptr),false,subject(player).female);
        std::vector<RE::NiPointer<Shape>> shapes;
        RE::BSVisit::TraverseScenegraphGeometries(&model,[&](Shape* shape) {
            if (shape && shapes.size()<256 && !visuals::layers::marked(shape))
                shapes.emplace_back(shape);
            return RE::BSVisit::BSVisitControl::kContinue;
        });
        // Stage every reference before publishing a private material.
        edits.reserve(shapes.size());
        for (auto& shape:shapes) {
            if (auto* owner=shape->GetUserData();owner && owner->IsActor()) continue;
            auto* light=visuals::shader::lighting(shape.get());
            if (!light || !light->material) continue;
            auto masks=geometryMasks(*shape,path);
            if (masks.empty() && input.contains({0,0}) && !visuals::shader::skin(*shape)) {
                dyes::Mask plain;
                plain.type=2;
                plain.argb=0xff808080;
                masks[{0,0}]=plain;
            }
            if (masks.empty()) continue;
            resolveTints(player,look,masks);
            dyes::merge(masks,input);
            std::erase_if(masks,[](const auto& row){return !(row.second.argb>>24);});
            if (masks.empty()) continue;
            const RE::NiPointer<Light> original{light};
            if (!visuals::shader::replace(*shape,*light,{},false)) continue;
            auto* replacement=visuals::shader::lighting(shape.get());
            if (!replacement || !replacement->material || replacement==light) {
                shape->GetGeometryRuntimeData().shaderProperty=original;
                visuals::shader::setup(*shape);
                continue;
            }
            edits.push_back({shape,original,RE::NiPointer<Light>{replacement}});
            if (render(*replacement,masks)) visuals::shader::setup(*shape);
            else {
                shape->GetGeometryRuntimeData().shaderProperty=original;
                visuals::shader::setup(*shape);
                edits.pop_back();
            }
        }
        root.reset(&model);
        selection=id;
        layers=input;
    }
};

std::atomic<unsigned> menus{};
std::atomic<std::uint64_t> next{};
std::atomic<bool> pending{};
constexpr unsigned inventoryBit=1, container=2, barter=4;

// Only UI tasks access these smart pointers. Never destroy engine references
// from the plugin's static destructors after the renderer has gone away.
Display& display()
{
    static auto* state=new Display;
    return *state;
}

template<class Menu>
RE::InventoryEntryData* selected(RE::UI& ui)
{
    auto menu=ui.GetMenu<Menu>();
    if (!menu) return nullptr;
    auto* list=menu->GetRuntimeData().itemList;
    auto* entry=list ? list->GetSelectedItem() : nullptr;
    return entry ? entry->data.objDesc : nullptr;
}

void update()
{
    auto& preview=display();
    const auto open=menus.load();
    auto* ui=RE::UI::GetSingleton();
    if (!ui || !open) return preview.reset();
    auto* manager=RE::Inventory3DManager::GetSingleton();
    auto* player=RE::PlayerCharacter::GetSingleton();
    if (!manager || !player) return preview.reset();
    auto* entry=(open&barter) ? selected<RE::BarterMenu>(*ui) :
        (open&container) ? selected<RE::ContainerMenu>(*ui) : selected<RE::InventoryMenu>(*ui);
    auto* armor=entry && entry->object ? entry->object->As<RE::TESObjectARMO>() : nullptr;
    if (!armor || armor->IsDeleted()) return preview.reset();
    RE::NiPointer<RE::NiAVObject> root;
    for (const auto& model:manager->GetRuntimeData().loadedModels) {
        if (model.itemBase!=armor || !model.spModel) continue;
        if (root && root!=model.spModel) return preview.reset();
        root=model.spModel;
    }
    if (!root) return preview.reset();
    if (auto* owner=root->GetUserData();owner && owner->IsActor()) return preview.reset();
    auto* extra=&manager->originalExtra;
    if (entry->extraLists) {
        RE::ExtraDataList* single{};
        for (auto* row:*entry->extraLists) if (row) {
            if (single) {single=nullptr;break;}
            single=row;
        }
        if (single) extra=single;
    }
    dyes::Identity id{0,armor->GetFormID(),0};
    if (auto* uid=extra->GetByType<RE::ExtraUniqueID>()) {
        id.owner=uid->baseID;
        id.uid=uid->uniqueID;
    }
    auto* rank=extra->GetByType<RE::ExtraRank>();
    const auto legacy=rank && rank->rank>0 ? static_cast<ID>(rank->rank) : 0;
    const auto changes=store().inventoryLayers(id,legacy);
    if (!changes || changes->empty()) return preview.reset();
    preview.show(*player,*armor,*root,id,*changes);
}

void queue()
{
    if (pending.exchange(true)) return;
    SKSE::GetTaskInterface()->AddUITask([] {
        pending=false;
        try {update();}
        catch (const std::exception& e) {
            display().reset();
            SKSE::log::warn("Inventory dye preview skipped: {}",e.what());
        }
    });
}
}  // namespace

void inventoryMenu(const RE::MenuOpenCloseEvent& event)
{
    if (!config().inventoryEnabled()) return;
    if (event.menuName==RE::MainMenu::MENU_NAME && event.opening) {
        if (menus.exchange(0)) queue();
        return;
    }
    const unsigned bit=event.menuName==RE::InventoryMenu::MENU_NAME ? inventoryBit :
        event.menuName==RE::ContainerMenu::MENU_NAME ? container :
        event.menuName==RE::BarterMenu::MENU_NAME ? barter : 0U;
    if (!bit) return;
    if (event.opening) menus.fetch_or(bit);
    else menus.fetch_and(~bit);
    next=0;
    queue();
}

void inventoryChanged()
{
    if (menus.load()) queue();
}

void inventoryPulse(std::uint64_t now)
{
    if (!menus.load() || now<next.load()) return;
    next=now+80;
    queue();
}
}  // namespace orm::plugin::items
