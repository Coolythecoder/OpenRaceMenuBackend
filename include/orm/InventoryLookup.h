// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "orm/Dyes.h"

namespace orm::dyes {

// An OpenRaceMenu row can start as an anonymous worn item. After the
// first preview creates an identity, every further edit must match it.
// The address is only a comparison token, never a pointer to dereference.
struct MenuTicket {
    ID actor{};
    std::uint64_t generation{};
    std::uintptr_t address{};
    Selection listed;

    bool current(ID caller,std::uint64_t world,ID base) const
    {
        return actor && actor==caller && generation==world && base && listed.item.base==base;
    }
    bool accepts(std::uintptr_t extra,const Selection& item) const
    {
        return address && address==extra && listed.matches(item);
    }
    bool remember(std::uintptr_t extra,const Selection& item)
    {
        if (!accepts(extra,item) || !item.rank) return false;
        listed=item;
        return true;
    }
};

// Use the ordered inventory changes visited by the reference dye list.
// A base-container total can include entries that were never supplied.
template<class Entries,class Emit>
void visitSupplies(Entries& entries,Emit emit)
{
    for (auto* entry:entries) {
        if (!entry || entry->countDelta<=0 || !entry->object || entry->object->IsDeleted()) continue;
        emit(*entry->object,entry->countDelta);
    }
}

// References are borrowed only during this inventory traversal. Hold the
// selected extra list locally until all entries have been checked. Callers
// must never create an ExtraUniqueID while looking for a match.
class InventoryLookup {
    using Query=IItemDataInterface::Identifier;
public:
    InventoryLookup(const Store& store,const Query& filter) : store_(store),filter_(filter) {}

    bool accepts(bool armor,ID slots,bool left,bool right) const
    {
        if (!(filter_.type&Query::kTypeSlot))
            return (filter_.type&(Query::kTypeRank|Query::kTypeUID))!=0;
        if (armor) return (left || right) && (slots&filter_.slotMask)!=0;
        if (filter_.slotMask) return false;
        return filter_.weaponSlot==Query::kHandSlot_Left ? left :
            filter_.weaponSlot==Query::kHandSlot_Right && right;
    }
    bool consider(RE::TESForm* form,RE::ExtraDataList* extra,Identity live,ID tag)
    {
        if (ambiguous_) return false;
        auto candidate=filter_;
        if (!form || !extra || !store_.selectInventory(live,tag,candidate)) return true;
        if (item_.owner) {
            ambiguous_=form!=chosen_.form || extra!=chosen_.extraData || live!=item_ || chosen_.rankId!=candidate.rankId;
            return !ambiguous_;
        }
        item_=live;
        chosen_=candidate;
        chosen_.SetDirect(form,extra);
        return true;
    }
    Identity finish(Query& result) const
    {
        if (ambiguous_ || !item_.owner) return {};
        result=chosen_;
        return item_;
    }

private:
    const Store& store_;
    Query filter_,chosen_;
    Identity item_{};
    bool ambiguous_{};
};
} // namespace orm::dyes
