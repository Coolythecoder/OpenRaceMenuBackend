#include "StateQueries.h"
#include "GameQueue.h"
#include "Items.h"
#include "orm/InventoryLookup.h"

#include "orm/MovieNumbers.h"
#include <REX/W32/KERNEL32.h>
#include <algorithm>
#include <mutex>

namespace orm::plugin::items {
namespace {

using Value = RE::GFxValue;
using ID = std::uint32_t;

std::optional<ID> integer(const Value& v)
{
    return v.IsNumber() ? movieBits(v.GetNumber()) : std::nullopt;
}

// This token is private to the returned row. No VM object, inventory
// entry or extra data pointer may escape into a queued game task.
using Ticket=dyes::MenuTicket;
std::map<ID,Ticket> tickets;
std::mutex ticketMutex;
ID serial{};

ID remember(RE::Actor& actor,const Worn& item)
{
    std::scoped_lock lock(ticketMutex);
    if (tickets.size()>=8192) tickets.erase(tickets.begin());
    if (!++serial) {tickets.clear();++serial;}
    tickets.emplace(serial,Ticket{actor.GetFormID(),stateGeneration(),
        reinterpret_cast<std::uintptr_t>(item.extra),item.selection()});
    return serial;
}

std::optional<Ticket> ticket(ID value,ID actor,ID base)
{
    std::scoped_lock lock(ticketMutex);
    const auto it=tickets.find(value);
    if (it==tickets.end() || !it->second.current(actor,stateGeneration(),base)) return {};
    return it->second;
}

RE::Actor* subjectFrom(const Params& p)
{
    const auto id = integer(p.args[0]);
    auto* actor=id && *id ? RE::TESForm::LookupByID<RE::Actor>(*id) : nullptr;
    return actor && !actor->IsDeleted() ? actor : nullptr;
}

void identify(Value& row, const Query& q)
{
    row.SetMember("type",static_cast<ID>(q.type));
    row.SetMember("uid",static_cast<ID>(q.uid));
    row.SetMember("owner",double(q.ownerForm));
    row.SetMember("rankId",double(q.rankId));
    row.SetMember("slotMask",double(q.slotMask));
    row.SetMember("weaponSlot",double(q.weaponSlot));
}

void listItems(Params& p)
{
    const auto world=stateGeneration();
    Value frontend;
    const bool dynamicLayers=p.movie->GetVariable(&frontend,"_root.OpenRaceMenu") && frontend.IsObject();
    auto* actor=subjectFrom(p);
    if (!actor || world!=stateGeneration()) return;
    struct Row {
        Query query;
        ID token,form;
        std::string name;
        std::vector<std::pair<ID,ID>> layers;
    };
    std::vector<Row> rows;
    for (const auto& item : inventory(*actor,AppearanceData{.hair=storedAppearance().hair(subject(*actor))},true)) {
        if (item.palette.colors.empty() || !item.extra || !item.base) continue;
        auto* name=item.extra->GetDisplayName(item.base);
        if (!name || !*name) name=item.base->GetName();
        Row out{item.query,remember(*actor,item),item.base->GetFormID(),name && *name ? name : "Equipment",{}};
        out.query.form=nullptr;
        out.query.extraData=nullptr;
        const auto state=item.storedLayers(actor->GetFormID());
        out.layers=item.palette.menuLayers(dynamicLayers,state ? &*state : nullptr);
        if (!out.layers.empty()) rows.push_back(std::move(out));
    }
    // No borrowed inventory storage survives a movie call.
    for (const auto& item:rows) {
        Value row,base,colors;
        p.movie->CreateObject(&row);
        identify(row,item.query);
        row.SetMember("ormSelection",double(item.token));
        row.SetMember("formId",double(item.form));
        setString(p,row,"name",item.name.c_str());
        p.movie->CreateArray(&base);
        p.movie->CreateArray(&colors);
        for (auto [original,color]:item.layers) {
            Value a,b;
            a.SetNumber(original);
            b.SetNumber(color);
            base.PushBack(a);
            colors.PushBack(b);
        }
        row.SetMember("base",base);
        row.SetMember("colors",colors);
        if (!p.retVal->IsArray()) p.movie->CreateArray(p.retVal);
        p.retVal->PushBack(row);
    }
}

void listSupplies(Params& p)
{
    auto* actor=subjectFrom(p);
    auto* changes=actor ? actor->GetInventoryChanges(true) : nullptr;
    if (!changes || !changes->entryList) return;
    struct Supply {ID form;std::int32_t count;std::string name;std::vector<ID> colors;};
    std::vector<Supply> rows;
    dyes::visitSupplies(*changes->entryList,[&](RE::TESBoundObject& form,std::int32_t count) {
        std::vector<ID> effects;
        if (auto* potion=form.As<RE::AlchemyItem>()) {
            for (auto* effect:potion->effects)
                if (effect && effect->baseEffect && !effect->baseEffect->IsDeleted())
                    effects.push_back(effect->baseEffect->GetFormID());
        }
        auto colors=store().supply(form.GetFormID(),effects);
        if (colors.empty()) return;
        const auto* name=form.GetName();
        rows.push_back({form.GetFormID(),count,name ? name : "Dye",std::move(colors)});
    });
    for (const auto& item:rows) {
        Value row,colors,value;
        p.movie->CreateObject(&row);
        row.SetMember("formId",double(item.form));
        row.SetMember("count",item.count);
        setString(p,row,"name",item.name.c_str());
        p.movie->CreateArray(&colors);
        for (auto color:item.colors) {
            value.SetNumber(color);
            colors.PushBack(value);
        }
        row.SetMember("colors",colors);
        if (!p.retVal->IsArray()) p.movie->CreateArray(p.retVal);
        p.retVal->PushBack(row);
    }
}

void apply(RE::Actor& actor,dyes::Selection selection,ID token,
    const std::map<int,std::optional<ID>>& incoming)
{
    auto list=inventory(actor,AppearanceData{.hair=storedAppearance().hair(subject(actor))},true,selection.item.base);
    // Resolve the ticket here, after any earlier queued preview has had
    // a chance to add a UID. Do not capture the old row in the UI task.
    auto saved=token ? ticket(token,actor.GetFormID(),selection.item.base) : std::nullopt;
    if (token && !saved) return;
    Worn* found{};
    for (auto& item:list) {
        if (!selection.matches(item.selection())) continue;
        if (saved && !saved->accepts(reinterpret_cast<std::uintptr_t>(item.extra),item.selection())) continue;
        if (found) return; // An ambiguous slot must not select an arbitrary copy.
        found=&item;
    }
    if (!found) return;
    const auto edits=found->palette.changes(incoming);
    if (edits.empty()) return;
    const bool create=std::ranges::any_of(edits,[](const auto& p){return p.second.has_value();});
    auto q=found->query;
    auto actual=found->selection();
    // An older save can have just ExtraRank. Read or edit an existing
    // verified owner and base without manufacturing a second identity.
    if (q.rankId && !q.uid) {
        const auto current=store().snapshot(q.rankId);
        if (!current || current->id.owner!=actor.GetFormID() || current->id.base!=actual.item.base ||
            !store().setInventoryColors(&actor,q.rankId,current->id,edits)) return;
    } else {
        q.SetDirect(found->base,found->extra);
        const auto rank=store().GetItemUniqueID(&actor,q,create);
        if (!rank || !q.uid || !store().setInventoryColors(&actor,rank,{q.ownerForm,actual.item.base,q.uid},edits)) return;
    }
    if (saved) {
        actual.rank=q.rankId;
        actual.item.uid=q.uid;
        actual.item.owner=q.ownerForm;
        std::scoped_lock lock(ticketMutex);
        if (auto it=tickets.find(token);it!=tickets.end() && it->second.generation==saved->generation)
            it->second.remember(saved->address,actual);
    }
    if (actual.worn) requestRefresh(actor.GetFormID());
    inventoryChanged();
}

void set(Params& p)
{
    const auto world=stateGeneration();
    auto& row = p.args[1];
    if (!row.IsObject()) return;
    std::map<int,std::optional<ID>> incoming;
    auto add = [&](ID i,const Value& v) {
        if (i >= 128) return false;
        auto color = integer(v);
        if (!v.IsNull() && !v.IsUndefined() && !color) return false;
        incoming.emplace(static_cast<int>(i),color);
        return true;
    };
    auto& input = p.args[2];
    if (input.IsNumber()) {
        const auto i = integer(input);
        const Value absent;
        if (!i || !add(*i,p.argCount>3 ? p.args[3] : absent)) return;
    } else {
        if (!input.IsArray()) return;
        const auto count=input.GetArraySize();
        if (count>128) return;
        for (ID i=0;i<count;++i) {
            Value value;
            if (!input.GetElement(i,&value) || !add(i,value)) return;
        }
        if (count!=input.GetArraySize()) return;
    }
    if (incoming.empty()) return;
    bool valid=true;
    const auto member=[&](const char* name) -> ID {
        Value field;
        if (!row.GetMember(name,&field)) return 0;
        auto value=integer(field);
        if (!value) valid=false;
        return value.value_or(0);
    };
    const auto flags=member("type");
    const auto uid=member("uid");
    const auto owner=member("owner");
    const auto rank=member("rankId");
    const auto slots=member("slotMask");
    const auto hand=member("weaponSlot");
    const auto base=member("formId");
    const auto token=member("ormSelection");
    if (!valid || uid>UINT16_MAX || hand>1 || (flags&~7U) ||
        ((flags&Query::kTypeRank) && !rank) || ((flags&Query::kTypeUID) && (!uid || !owner))) return;
    dyes::Selection selection{{owner,base,static_cast<std::uint16_t>(uid)},rank,slots,hand,
        (flags&Query::kTypeSlot)!=0 || slots!=0};
    if (!selection.matches(selection)) return;
    // Resolve the actor only after all movie property reads.
    auto* actor=subjectFrom(p);
    if (!actor || world!=stateGeneration() || (token && !ticket(token,actor->GetFormID(),base))) return;
    if (isGameThread()) {
        apply(*actor,selection,token,incoming);
        return;
    }
    postGame([handle=actor->GetHandle(),generation=world,selection,
        token,incoming=std::move(incoming)] {
        if (generation!=stateGeneration()) return;
        try {
            if (auto target=handle.get();target && !target->IsDeleted()) apply(*target,selection,token,incoming);
        } catch (const std::exception& ex) {
            SKSE::log::warn("Deferred dye change failed: {}",ex.what());
        }
    });
}

}  // namespace

bool registerMenu(RE::GFxMovieView* movie,RE::GFxValue* root)
{
    if (!movie || !root || !root->IsObject()) return true;
    const Binding bindings[] = {
        {"GetDyeableItems",1,{},listItems},
        {"GetDyeItems",1,{},listSupplies},
        {"SetItemDyeColor",4,{},set},
        {"SetItemDyeColors",3,{},set},
    };
    return bindMovie(movie,root,bindings);
}

}  // namespace orm::plugin::items
