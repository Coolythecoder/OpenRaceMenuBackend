#include "orm/ActorUpdates.h"

#include <algorithm>
#include <memory>
#include <set>

namespace orm {

skee_u32 ActorUpdates::GetVersion() {return kCurrentPluginVersion;}

void ActorUpdates::Revert()
{
    std::scoped_lock guard(queueMutex_);
    ++generation_;
    issued_.clear();
    retired_.clear();
    later_.reset();
    for (auto& group:pending_) group.clear();
}

void ActorUpdates::forget(skee_u32 id)
{
    std::scoped_lock guard(queueMutex_);
    for (auto& group:pending_) group.erase(id);
    if (later_) for (auto& group:later_->pending) group.erase(id);
    for (auto it=issued_.begin();it!=issued_.end();) {
        if (auto batch=it->second.lock()) {
            for (auto& group:batch->pending) group.erase(id);
            ++it;
        } else it=issued_.erase(it);
    }
    if (phase_!=Phase::idle) retired_.insert(id);
}

void ActorUpdates::queue(Update kind,skee_u32 id,bool replay)
{
    if (!id || kind>=Update::count) return;
    std::scoped_lock guard(queueMutex_);
    auto& group=pending_[static_cast<unsigned>(kind)];
    // An explicit request takes priority over an automatic replay.
    if (replay) group.try_emplace(id,Request{true});
    else group.insert_or_assign(id,Request{false});
}

void ActorUpdates::restored(Update kind,skee_u32 id) {queue(kind,id,true);}
void ActorUpdates::AddBodyUpdate(skee_u32 id) {queue(Update::body,id);}
void ActorUpdates::AddTransformUpdate(skee_u32 id) {queue(Update::transform,id);}
void ActorUpdates::AddOverlayUpdate(skee_u32 id) {queue(Update::overlay,id);}
void ActorUpdates::AddNodeOverrideUpdate(skee_u32 id) {queue(Update::node,id);}
void ActorUpdates::AddWeaponOverrideUpdate(skee_u32 id) {queue(Update::weapon,id);}
void ActorUpdates::AddAddonOverrideUpdate(skee_u32 id) {queue(Update::addon,id);}
void ActorUpdates::AddSkinOverrideUpdate(skee_u32 id) {queue(Update::skin,id);}

bool ActorUpdates::RegisterFlushCallback(const char* name,FlushCallback callback)
{
    if (!name || !*name || !callback) return false;
    std::scoped_lock guard(dispatch_);
    if (callbacks_.contains(name)) return false;
    callbacks_.emplace(name,Client{callback,++registered_,std::make_shared<Subscription>()});
    return true;
}

bool ActorUpdates::UnregisterFlushCallback(const char* name)
{
    if (!name) return false;
    std::shared_ptr<Subscription> lease;
    {
        std::scoped_lock guard(dispatch_);
        auto it=callbacks_.find(name);
        if (it==callbacks_.end()) return false;
        lease=it->second.lease;
        lease->live=false;
        callbacks_.erase(it);
    }
    std::scoped_lock finish(lease->call);
    return true;
}

void ActorUpdates::merge(Groups& into,Groups& from)
{
    for (unsigned i=0;i<into.size();++i) {
        into[i].merge(from[i]);
        for (const auto& [id,request]:from[i]) {
            auto& existing=into[i].at(id);
            existing.replay&=request.replay;
            existing.registered=std::max(existing.registered,request.registered);
        }
    }
}

void ActorUpdates::postpone(Batch& batch)
{
    if (!later_) later_.emplace(std::move(batch));
    else {
        merge(later_->pending,batch.pending);
        later_->registered=std::max(later_->registered,batch.registered);
    }
}

void ActorUpdates::poll()
{
    std::shared_ptr<Batch> batch;
    {
        std::scoped_lock guard(queueMutex_);
        if (!later_ || phase_!=Phase::idle) return;
        batch=std::make_shared<Batch>();
        issued_.insert_or_assign(batch.get(),batch);
        *batch=std::move(*later_);
        later_.reset();
    }
    run(*batch,Phase::deferred);
}

ActorUpdates::Counts ActorUpdates::pending()
{
    std::scoped_lock guard(queueMutex_);
    Counts result{};
    auto count=[&](const Groups& groups) {
        for (std::size_t i=0;i<groups.size();++i) result[i]+=groups[i].size();
    };
    count(pending_);
    if (later_) count(later_->pending);
    for (const auto& entry:issued_) {
        auto batch=entry.second.lock();
        if (batch && batch->generation==generation_) count(batch->pending);
    }
    return result;
}

void ActorUpdates::Flush()
{
    auto batch=std::make_shared<Batch>();
    Phase phase;
    {
        std::scoped_lock guard(queueMutex_);
        phase=phase_.load();
        if (phase!=Phase::idle && std::ranges::all_of(pending_,[](auto& group){return group.empty();})) return;
        if (phase!=Phase::deferred) issued_.insert_or_assign(batch.get(),batch);
        pending_.swap(batch->pending);
        batch->generation=generation_.load();
        batch->registered=registered_.load();
        // Registration takes effect at Flush, even when multiple flushes
        // will be combined in the same game pulse.
        for (auto& group:batch->pending)
            for (auto& entry:group) entry.second.registered=batch->registered;
        if (phase==Phase::deferred) {
            postpone(*batch);
            return;
        }
        // Allow a single follow-up task for a direct dispatch. Any further
        // flush from this callback chain waits for a later game pulse.
        if (phase==Phase::direct) phase_=Phase::deferred;
    }
    if (phase==Phase::idle && runtime_.mainThread()) {
        run(*batch,Phase::direct);
        return;
    }
    try {
        runtime_.defer([this,batch] {run(*batch,Phase::deferred);});
    } catch (...) {
        {
            std::scoped_lock guard(queueMutex_);
            issued_.erase(batch.get());
            if (batch->generation==generation_) {
                merge(pending_,batch->pending);
            }
        }
        runtime_.failed("defer",0);
    }
}

void ActorUpdates::run(Batch& batch,Phase phase)
try {
    {
        std::scoped_lock guard(queueMutex_);
        issued_.erase(&batch);
        if (batch.generation!=generation_) return;
        if (phase_!=Phase::idle) {
            postpone(batch);
            return;
        }
        retired_.clear();
        phase_=phase;
    }
    struct Reset {std::atomic<Phase>& flag; ~Reset() {flag=Phase::idle;}} reset{phase_};
    try {runtime_.requestPlayerFace();}
    catch (...) {runtime_.failed("player face",0);}
    struct Delivery {
        skee_u32 id;
        std::uint64_t after,through;
    };
    std::vector<Delivery> deliveries;
    std::map<skee_u32,std::uint64_t> delivered;
    for (unsigned i=0;i<batch.pending.size();++i) {
        for (const auto& [id,request]:batch.pending[i]) {
            {
                std::scoped_lock guard(queueMutex_);
                if (batch.generation!=generation_) return;
                if (retired_.contains(id)) continue;
            }
            try {
                if (!runtime_.apply(static_cast<Update>(i),id,request.replay)) continue;
                // Report each actor at its first successful group visible
                // to this subscriber. An earlier group may have succeeded
                // before a newer callback signed up for a different group.
                auto& previous=delivered[id];
                if (previous<request.registered) {
                    deliveries.push_back({id,previous,request.registered});
                    previous=request.registered;
                }
            } catch (...) {runtime_.failed("apply",id);}
        }
    }

    decltype(callbacks_) clients;
    {
        std::scoped_lock guard(dispatch_);
        clients=callbacks_;
    }
    for (const auto& [name,client]:clients) {
        if (batch.generation!=generation_) return;
        if (client.serial>batch.registered) continue;
        std::scoped_lock turn(invocation_);
        std::scoped_lock invoke(client.lease->call);
        if (!client.lease->live) continue;
        std::vector<skee_u32> copy;
        copy.reserve(delivered.size());
        for (const auto& event:deliveries)
            if (client.serial>event.after && client.serial<=event.through) copy.push_back(event.id);
        {
            std::scoped_lock guard(queueMutex_);
            if (batch.generation!=generation_) return;
            if (!retired_.empty()) std::erase_if(copy,[&](auto id) {return retired_.contains(id);});
        }
        try {client.callback(copy.empty() ? nullptr : copy.data(),static_cast<skee_u32>(copy.size()));}
        catch (...) {runtime_.failed(name.c_str(),0);}
    }
} catch (...) {runtime_.failed("flush",0);}

void ActorUpdates::AddInterface(IAddonAttachmentInterface* target)
{
    if (!target) return;
    std::scoped_lock guard(dispatch_);
    if (std::ranges::any_of(observers_,[&](auto& row) {return row.target==target;})) return;
    observers_.push_back({target,std::make_shared<Subscription>()});
    watching_=true;
}

void ActorUpdates::RemoveInterface(IAddonAttachmentInterface* target)
{
    std::shared_ptr<Subscription> lease;
    {
        std::scoped_lock guard(dispatch_);
        auto it=std::ranges::find(observers_,target,&Observer::target);
        if (it==observers_.end()) return;
        lease=it->lease;
        lease->live=false;
        observers_.erase(it);
        watching_=!observers_.empty();
    }
    std::scoped_lock finish(lease->call);
}

void ActorUpdates::OnAttach(RE::TESObjectREFR* ref,RE::TESObjectARMO* armor,RE::TESObjectARMA* addon,
    RE::NiAVObject* object,bool first,RE::NiNode* skeleton,RE::NiNode* root)
{
    notifyAttachment(ref,armor,addon,object,first,skeleton,root,{});
}

void ActorUpdates::notifyAttachment(RE::TESObjectREFR* ref,RE::TESObjectARMO* armor,RE::TESObjectARMA* addon,
    RE::NiAVObject* object,bool first,RE::NiNode* skeleton,RE::NiNode* root,const std::function<bool()>& current)
{
    // A callback may unregister and re-add its own pointer, acquiring a
    // fresh subscription. Guard the actual listener across that change.
    // Keep the lease for cross-thread removal and lifetime synchronization.
    static thread_local std::array<IAddonAttachmentInterface*,16> active{};
    const auto slot=std::ranges::find(active,nullptr);
    if (slot==active.end()) return;
    const auto version = generation_.load();
    decltype(observers_) clients;
    {
        std::scoped_lock guard(dispatch_);
        clients=observers_;
    }
    for (const auto& item:clients) {
        if (std::ranges::find(active,item.target)!=active.end()) continue;
        std::scoped_lock turn(invocation_);
        if (version != generation_ || (current && !current())) return;
        std::scoped_lock invoke(item.lease->call);
        if (version!=generation_) return;
        if (!item.lease->live) continue;
        struct Reset {
            IAddonAttachmentInterface*& listener;
            ~Reset() {listener=nullptr;}
        } reset{*slot};
        *slot=item.target;
        try {item.target->OnAttach(ref,armor,addon,object,first,skeleton,root);}
        catch (...) {runtime_.failed("attach",0);}
    }
}

}  // namespace orm
