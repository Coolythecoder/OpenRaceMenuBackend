#include "orm/Restore.h"
#include "orm/Skeleton.h"

#include <algorithm>
#include <bit>
#include <limits>
#include <utility>

namespace orm::cosave {
namespace {

using Bytes=std::span<const std::uint8_t>;

ID word(Bytes bytes)
{
    if (bytes.size()<4) throw std::invalid_argument("Short ORMB record");
    return ID(bytes[0]) | (ID(bytes[1])<<8) | (ID(bytes[2])<<16) | (ID(bytes[3])<<24);
}

std::string_view text(Bytes bytes)
{
    return {reinterpret_cast<const char*>(bytes.data()),bytes.size()};
}

}  // namespace

void invalidateLooks(LookSizes& sizes,ID actor)
{
    sizes.erase({actor,false});
    sizes.erase({actor,true});
}

AppearanceProjection::AppearanceProjection(const Looks& looks,const LookSizes& known,
    const Bases& transient,migration::Subject target,const AppearanceData& incoming,
    std::size_t bytes,bool npc,std::optional<migration::Subject> retired)
{
    const migration::Subject other{target.id,!target.female};
    const bool mirror=npc && incoming.overlays.has_value();
    for (const auto& [subject,row]:looks) {
        if (subject==target || subject==retired || (mirror && subject==other) ||
            transient.contains(subject.id) || row.empty()) continue;
        if (auto it=known.find(subject);it!=known.end()) budget_.json(it->second);
        else pending_.emplace(subject,row);
    }
    if (transient.contains(target.id)) return;
    if (mirror) {
        auto& alternate=pending_[other];
        if (const auto it=looks.find(other);it!=looks.end()) alternate=it->second;
        alternate.overlays=incoming.overlays;
    } else if (npc) {
        if (const auto it=looks.find(target);it!=looks.end() && it->second.overlays) {
            auto& retained=pending_[target];
            retained=incoming;
            retained.overlays=it->second.overlays;
            return;
        }
    }
    if (!incoming.empty()) budget_.json(bytes);
}

std::size_t AppearanceProjection::validate() const
{
    auto total=budget_;
    for (const auto& [subject,row]:pending_) total.json(serializeAppearance(row).size());
    return total.used();
}

ViewBytes encodeView(const Position& offsets)
{
    static_assert(sizeof(double)==8 && std::numeric_limits<double>::is_iec559);
    if (!validOffsets(offsets)) throw std::invalid_argument("Invalid VIEW offsets");
    ViewBytes bytes{};
    for (std::size_t i=0;i<offsets.size();++i) {
        auto bits=std::bit_cast<std::uint64_t>(offsets[i]);
        for (unsigned j=0;j<8;++j) bytes[i*8+j]=static_cast<std::uint8_t>(bits>>(8*j));
    }
    return bytes;
}

Position decodeView(Bytes bytes)
{
    validateSize(view,bytes.size());
    Position offsets{};
    for (std::size_t i=0;i<offsets.size();++i) {
        std::uint64_t bits{};
        for (unsigned j=0;j<8;++j) bits|=std::uint64_t(bytes[i*8+j])<<(8*j);
        offsets[i]=std::bit_cast<double>(bits);
    }
    if (!validOffsets(offsets)) throw std::invalid_argument("Invalid VIEW offsets");
    return offsets;
}

void validateSize(ID type,std::size_t size)
{
    switch (type) {
    case view:
        if (size!=ViewBytes{}.size()) throw std::length_error("Invalid VIEW size");
        break;
    case plan:
        if (size!=4) throw std::length_error("Invalid PLAN size");
        break;
    case body: case emptyNames:
        if (size<4 || size>obm::Limits::fileBytes) throw std::length_error("Invalid BODY or BNAM size");
        break;
    case look: case face:
        AppearanceBudget{}.record(size);
        break;
    case item:
        if (!size || size>maxJson) throw std::length_error("Invalid ITEM size");
        break;
    case attachment:
        if (size<4 || size>attachments::maxBytes) throw std::length_error("Invalid ATTA size");
        break;
    default:
        if (size>migration::maxRecord) throw std::length_error("Oversized ORMB extension");
    }
}

bool Transaction::backend(migration::Next next,const Resolve& form)
{
    if (std::exchange(started_,true)) throw std::logic_error("Cannot reuse a restore transaction");
    try {
        if (!next || !form) throw std::invalid_argument("Missing ORMB resolver");
        std::map<ID,ID> remaps;
        const auto resolve=[&](ID old) {
            if (!old) return ID{};
            auto [it,fresh]=remaps.try_emplace(old);
            if (fresh) {
                it->second=form(old);
                if (!it->second) ++counts_.unresolved;
            }
            return it->second;
        };
        migration::Snapshot data;
        AppearanceBudget budget;
        std::optional<ID> expected;
        bool sawBody{},sawNames{},sawJobs{},sawView{};
        attachments::List requests;
        std::set<migration::Subject> saved;
        std::map<ID,bool> kinds;
        std::size_t extensions{};
        while (auto record=next()) {
            const auto [type,version,bytes]=*record;
            counts_.lastType=type;
            counts_.lastVersion=version;
            if (++counts_.records>maxRecords) throw std::length_error("Too many ORMB records");
            validateSize(type,bytes.size());
            if (type!=plan && type!=body && type!=emptyNames && type!=item &&
                type!=attachment && type!=look && type!=face && type!=view) {
                if (bytes.size()>migration::maxInput-extensions) throw std::length_error("Excessive ORMB extensions");
                extensions+=bytes.size();
                ++counts_.unknown;
                ++counts_.skipped;
                continue;
            }
            if (version!=1) {
                ++counts_.unsupported;
                throw std::invalid_argument("Unsupported ORMB record version");
            }
            switch (type) {
            case plan:
                expected=word(bytes);
                if (counts_.records!=1 || *expected<2 || *expected>=maxRecords)
                    throw std::invalid_argument("Invalid ORMB record plan");
                break;
            case view:
                if (std::exchange(sawView,true)) throw std::invalid_argument("Duplicate VIEW");
                offsets_=decodeView(bytes);
                break;
            case body:
                if (std::exchange(sawBody,true)) throw std::invalid_argument("Duplicate BODY");
                data.body=obm::decodeState(bytes);
                for (auto& e:data.body) e.actor=resolve(e.actor);
                counts_.skippedBodyValues=std::erase_if(data.body,[](const auto& e){return !e.actor;});
                break;
            case emptyNames:
                if (std::exchange(sawNames,true)) throw std::invalid_argument("Duplicate BNAM");
                data.emptyNames=obm::decodeEmptyNames(bytes);
                for (auto& e:data.emptyNames) e.actor=resolve(e.actor);
                counts_.missingNames=std::erase_if(data.emptyNames,[](const auto& e){return !e.actor;});
                break;
            case item:
                if (data.items) throw std::invalid_argument("Duplicate ITEM");
                data.items.emplace(text(bytes));
                break;
            case attachment:
                if (std::exchange(sawJobs,true)) throw std::invalid_argument("Duplicate ATTA");
                requests=attachments::decode(text(bytes));
                // Preserve the suspended stack on a missing actor. It must
                // resume with false after the VM is available.
                for (auto& job:requests) job.ref=resolve(job.ref);
                break;
            case look: case face: {
                budget.record(bytes.size());
                const auto old=word(bytes);
                const auto sex=bytes[4];
                if (!old || sex>1 || !saved.insert({old,sex!=0}).second)
                    throw std::invalid_argument("Invalid or duplicate appearance subject");
                auto appearance=parseAppearance(text(bytes.subspan(AppearanceBudget::header)));
                const auto id=resolve(old);
                if (!id) {++counts_.skipped; break;}
                const auto [it,added]=kinds.emplace(id,type==face);
                if (!added && it->second!=(type==face)) throw std::invalid_argument("Conflicting LOOK and FACE");
                if (type==face) bases_.insert(id);
                if (!data.looks.emplace(migration::Subject{id,sex!=0},std::move(appearance)).second)
                    throw std::invalid_argument("Aliased appearance after remap");
                break;
            }
            }
        }
        if (!counts_.records) return false;
        if (!sawBody) throw std::invalid_argument("Missing BODY");
        if (expected && (*expected!=counts_.records-1 || !data.items))
            throw std::invalid_argument("Incomplete planned ORMB section");
        stage(std::move(data),resolve,std::move(requests));
        return true;
    } catch (...) {
        if (!counts_.unsupported) ++counts_.rejected;
        throw;
    }
}

void Transaction::legacy(migration::Snapshot data)
{
    if (std::exchange(started_,true)) throw std::logic_error("Cannot reuse a restore transaction");
    static_cast<migration::Diagnostics&>(counts_)=data;
    try {
        // The SKEE decoder already remapped every ID, including IDAT.
        stage(std::move(data),[](ID id){return id;},{});
    } catch (...) {
        ++counts_.rejected;
        throw;
    }
}

void Transaction::stage(migration::Snapshot data,const Resolve& form,attachments::List requests)
{
    counts_.keys=data.body.size();
    counts_.names=data.emptyNames.size();
    counts_.appearances=data.looks.size();
    counts_.requests=requests.size();
    morphs_.replace(data.body,data.emptyNames);
    looks_.swap(data.looks);
    AppearanceBudget projection;
    for (auto& [actor,appearance]:looks_) {
        for (const auto& node:appearance.transforms) counts_.retiredTransforms+=node.keys.size();
        skeleton::discard(appearance);
        for (const auto& node:appearance.transforms) counts_.retiredTransforms-=node.keys.size();
        // Compact or legacy input can grow on canonical re-encoding.
        // Check the next save before making this transaction visible.
        if (!appearance.empty()) {
            const auto bytes=serializeAppearance(appearance).size();
            projection.json(bytes);
            sizes_.emplace(actor,bytes);
        }
    }
    jobs_.restore(std::move(requests));
    if (data.items) counts_.missingItems+=dyes_.load(*data.items,form);
    ready_=true;
}

void Transaction::publish(Target target)
{
    if (!ready_) throw std::logic_error("Restore was not staged or was already published");
    // Validation, form resolution, callbacks and allocation all precede this
    // point. Failure to acquire a lock leaves every live store unchanged.
    std::scoped_lock guard(target.morphs.mutex_,target.items.lock_,target.jobs.mutex_,target.lock);
    exchange(target);
    ready_=false;
}

void Transaction::exchange(Target target) noexcept
{
    // Keep the live merge mode, callbacks and monotonically advancing IDs.
    // Superseded maps and strings are destroyed after releasing the locks.
    const auto revision=++target.morphs.revision_;
    for (auto& [actor,row]:morphs_.actors_) row.revision=revision;
    target.morphs.actors_.swap(morphs_.actors_);
    std::swap(target.morphs.usage_,morphs_.usage_);
    std::swap(target.items.next_,dyes_.next_);
    target.items.items_.swap(dyes_.items_);
    target.items.ranks_.swap(dyes_.ranks_);
    target.items.dyes_.swap(dyes_.dyes_);
    for (auto& slot:jobs_.slots_) slot.ticket=++target.jobs.serial_;
    target.jobs.slots_.swap(jobs_.slots_);
    target.looks.swap(looks_);
    if (target.sizes) target.sizes->swap(sizes_);
    target.bases.swap(bases_);
    target.sources.swap(sources_);
    target.offsets=offsets_;
}

}  // namespace orm::cosave
