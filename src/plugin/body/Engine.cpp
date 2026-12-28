// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted 2026-12-21 from OpenBodyMorph 1.0.0. Uses the public v5 client
// contract and the backend's serialization and lifecycle. No patched OBody.
#include "../GameQueue.h"
#include "../EquipmentView.h"
#include "../EditorEntry.h"
#include "Body.h"
#include "orm/GameTask.h"
#include "orm/Graphics.h"
#include "../Configuration.h"
#include "../SkeletonRuntime.h"
#include "../Services.h"
#include "../Resources.h"
#include "obm/ActorWork.h"
#include "obm/PartitionBinding.h"
#include "obm/ResourceCache.h"
#include "obm/TriBindings.h"
#include "obm/WeightPair.h"
#include "Partition.h"
#include <REX/W32/D3D11.h>
#include <REX/W32/KERNEL32.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <set>

namespace orm::plugin::body {
namespace {
using namespace std::chrono_literals;
namespace log = SKSE::log;
constexpr std::size_t BaselineLimit=128u*1024u*1024u;
constexpr std::size_t CacheLimit=192u*1024u*1024u;
constexpr std::size_t MaxMeshRecords=1024;
constexpr unsigned ActorsPerPump=8;
obm::Store store;
using Callback = IBodyMorphInterface::MorphShapeCallback;
std::mutex callbackMutex;
std::multimap<std::uint64_t, Callback, std::greater<>> callbacks;
std::atomic<bool> providerReady{false};
std::atomic<bool> sessionActive{false};
std::atomic<std::uint64_t> epoch{1};
class ResourceReader : public RE::BSResourceNiBinaryStream {
public:
    using BSResourceNiBinaryStream::BSResourceNiBinaryStream;
    std::uint32_t Read(std::uint8_t* out,std::uint32_t count) {std::uint32_t component=1;return binary_read(out,count,&component);}
};
obm::Bytes readResource(const std::string& path) {
    ResourceReader input(path); if(!input.good()) throw obm::Error("Missing TRI resource: "+path);
    obm::Bytes result; std::array<std::uint8_t,65536> block;
    while(true) {
        const auto got=input.Read(block.data(),static_cast<std::uint32_t>(block.size()));
        if(got>block.size()||result.size()+got>obm::Limits::fileBytes) throw obm::Error("TRI resource exceeds size limit");
        result.insert(result.end(),block.begin(),block.begin()+got);
        if(got<block.size()) break;
    }
    return result;
}
// Iterative traversal: no stack recursion on potentially malformed scene graphs.
std::vector<RE::NiAVObject*> objectsUnder(RE::NiAVObject* root) {
    std::vector<RE::NiAVObject*> out, todo;
    std::set<RE::NiAVObject*> seen;
    if(root) todo.push_back(root);
    while(!todo.empty()) {
        auto* p=todo.back();todo.pop_back();
        if(!p||!seen.insert(p).second) continue;
        if(seen.size()>8192) throw obm::Error("Attachment scene graph too large");
        out.push_back(p);
        if(auto* node=p->AsNode()) for(auto& child:node->children) if(child) todo.push_back(child.get());
    }
    return out;
}
// A separate NiStringExtraData block may exist for each part of the same
// attachment. GetExtraData(name) alone hides duplicate names on one shape.
using Bindings=obm::TriBindings<RE::NiAVObject>;
template<class Failure>
void collectBindings(Bindings& bindings,std::span<RE::NiAVObject* const> objects,
                     std::optional<bool> first,Failure failure)
{
    const RE::BSFixedString key("BODYTRI");
    for (auto* object:objects) {
        std::array<std::string_view,17> declarations;
        std::size_t count{};
        if (!object->extra) continue;
        for (std::uint16_t i=0;i<object->GetExtraDataSize();++i) {
            auto* extra=object->GetExtraDataAt(i);
            if (!extra || extra->GetName()!=key) continue;
            const auto* tag=::netimmerse_cast<RE::NiStringExtraData*>(extra);
            if (!tag || !tag->value || !*tag->value) continue;
            declarations[count++]={tag->value,strnlen(tag->value,1025)};
            if (count==declarations.size()) break;
        }
        if (!count) continue;
        try {
            bindings.bind(object,std::span(declarations).first(count),first,[](const auto& path){
                const auto head=resourcePrefix(path,4);
                return head && (*head=="PIRT" || *head==std::string_view("\0IRT",4));
            });
        } catch (const obm::Error& error) {
            failure(error.what());
        }
    }
    if (bindings.separated()) for (auto* object:objects)
        bindings.inherit(object,object==objects.front() ? nullptr : object->parent);
}

struct MeshRecord {
    RE::NiPointer<RE::BSGeometry> geometry;
    RE::NiPointer<RE::NiSkinInstance> skin;
    RE::NiPointer<RE::NiSkinPartition> published;
    obm::MorphEdit history;
    obm::Bytes lastPositions;
    void* dynamicAddress{};
    DrawCache topology;
    std::size_t memory() const {return history.memory()+lastPositions.capacity()+topology.memory();}
    std::string triPath;
    std::uint64_t revision{};
    std::size_t matched{};
    float baselineRadius{},lastRadius{};
};
struct Report {
    std::size_t shaded{};
    unsigned supported{},updated{},failed{},attachments{},triAttachments{},shapeMatches{},nameMappings{},noSkin{},noActiveMorphs{};
    std::vector<std::string> details;
    template<class F> void detail(F&& message) {if(details.size()<4) details.push_back(message());}
};
struct ReportState {
    std::array<unsigned,9> signature{};
    unsigned changes{};
    bool present{};
    obm::Combined combined;
    obm::MappingCache mappings;
};
std::string diagnosticName(const char* name) {
    if(!name||!*name) return "<unnamed>";
    std::string out;
    for(std::size_t i=0;i<120&&name[i];++i) out.push_back(static_cast<unsigned char>(name[i])<32?'?':name[i]);
    return out;
}

class Engine {
public:
    // Process-lifetime service. SKSE native plugins are not dynamically unloaded.
    static Engine& get(){static auto* instance=new Engine;return *instance;}
    void queue(obm::FormID id,bool notify=true,bool generate=false) {
        if(!id) return;
        pending_.queue(id,notify,generate);
        schedule();
    }
    void cancelPump() {pumpGate_.cancel();}
    void cancelActor(obm::FormID id) {pending_.forget(id);}
    void pulse(bool periodic) {
        if (periodic || !pending_.empty()) schedule(periodic);
    }
    void schedule(bool pulse=false) {
        const auto currentEpoch=epoch.load();
        if(!sessionActive.load()||!providerReady.load()) return;
        pumpGate_.schedule(pulse,[](auto task) {
            postGame(std::move(task));
        },[this,currentEpoch](bool external) {
            if(epoch.load()!=currentEpoch||!sessionActive.load()||!providerReady.load()) return;
            try {pump(external);}catch(const std::exception& e){log::error("Morph pump: {}",e.what());}
            catch(...){log::error("Unexpected C++ exception in morph pump");}
        });
    }
    void reset() {
        cancelPump();
        pending_.clear();
        clearCache();
        // Revert can arrive while CPU work or an external callback is
        // running. Only the game thread can retire active scene references.
        resetPending_=true;
        if (isGameThread()) retireScene();
        else postGame([this]{retireScene();});
    }
    void retireScene() {
        if (applying_ || !resetPending_.exchange(false)) return;
        residents_.clear();
        meshes_.clear();
        baselineBytes_=0;
        cursor_=meshCursor_=0;
        failures_.clear();
        reports_.clear();
    }
    void forget(obm::FormID id, bool deleted=false) {
        if (deleted) cancelActor(id);
        if (id && applying_==id) {retireActor_=true;return;}
        residents_.drop(id);
        releaseRecords(id);
    }
    void formDeleted(obm::FormID id) {
        if (!id) return;
        const auto version=epoch.load();
        cancelActor(id);
        const auto ticket=residents_.retiring(id);
        if (!ticket) return;
        postGame([this,id,version,ticket] {
            if (version==epoch.load() && residents_.claim(id,ticket)) forget(id);
        });
    }
    void releaseRecords(obm::FormID id) {
        auto it=meshes_.find(id);
        if(it!=meshes_.end()){for(auto& [_,r]:it->second) baselineBytes_-=r.memory();meshes_.erase(it);}
        failures_.erase(id);
        reports_.erase(id);
    }
    CacheCounts counts() const {return {cache_.bytes(),cache_.size()};}
    std::uint64_t clearCache() {
        const auto bytes=cache_.clear();
        ++cacheGeneration_;
        return bytes;
    }
    void limit(std::uint64_t bytes) {
        std::scoped_lock lock(cacheMutex_);
        // An absent budget in SKEE retains preloads until ApplyMorphs shrinks
        // its cache. OBody first preloads a TRI and then enumerates names.
        transientCache_=bytes==0;
        cache_.limit(transientCache_ ? CacheLimit : std::min<std::uint64_t>(bytes,1024ULL*1024*1024));
    }
    void request(RE::FormID id, bool immediate) {
        if(!id)return;
        if(immediate && !options().deferred && sessionActive && isGameThread() && !applying_) {
            updateActor(id,true);
        } else queue(id);
    }
    void attachment(RE::TESObjectREFR* actor, RE::NiAVObject* root) {
        // OBody passes a meshless node with a borrowed BODYTRI string during
        // startup. Read it during this call and never retain that node or string.
        const auto objects=objectsUnder(root);
        if (std::ranges::none_of(objects,[](auto* object){return object->AsGeometry()!=nullptr;})) {
            for (auto* object:objects) {
                const auto* tag=::netimmerse_cast<RE::NiStringExtraData*>(object->GetExtraData(RE::BSFixedString("BODYTRI")));
                if (tag && tag->value && *tag->value)
                    (void)tri(obm::normalizeTriPath({tag->value,strnlen(tag->value,1025)}));
            }
            return;
        }
        const auto id=actor->GetFormID();
        if(sessionActive && !options().deferred && isGameThread() && !applying_) {
            updateActor(id,true,root);
        } else {
            const auto current=epoch.load();
            postGame([this,id,current,node=RE::NiPointer<RE::NiAVObject>(root)]{
                if(epoch.load()!=current || !sessionActive)return;
                try { updateActor(id,true,node.get()); }
                catch(const std::exception& error){warnOnce(id,error.what());}
            });
        }
    }
    std::vector<std::string> names() {
        std::set<std::string,obm::NameLess> unique;
        cache_.visit([&](const obm::TriFile& file) {
            for(const auto& [name,shape]:file.shapes) {
                for(const auto& [key,deltas]:shape.position)unique.insert(key);
                for(const auto& [key,deltas]:shape.uv)unique.insert(key);
            }
        });
        return {unique.begin(),unique.end()};
    }
private:
    void pump(bool external) {
        const auto world=epoch.load();
        retireScene();
        checkFirstCell();
        auto* player=RE::PlayerCharacter::GetSingleton();
        auto work=pending_.take(ActorsPerPump,player ? player->GetFormID() : 0);
        if (external) {
            entry::sample();
            services::pollUpdates();
            services::pollAttachments();
            if (config().hooks.bipedAttach) equipment::poll();
            // Poll a bounded round-robin set to catch equipment attachments which become
            // available after TESEquipEvent and already-processed actors whose 3D is rebuilt.
            std::array<obm::FormID,ActorsPerPump> ids{};
            const auto count=store.window(cursor_,ids);
            for(std::size_t i=0;i<count;++i) work.try_emplace(ids[i]);
            if(count) cursor_=ids[count-1];
            // Cycle visible attachments independently. Releasing a baseline after
            // the last key is cleared must not depend on the size of the save.
            auto it=meshes_.upper_bound(meshCursor_);
            for(std::size_t i=0;i<std::min<std::size_t>(ActorsPerPump,meshes_.size());++i) {
                if(it==meshes_.end()) it=meshes_.begin();
                meshCursor_=it->first;
                work.try_emplace(meshCursor_);
                ++it;
            }
        }
        for(auto [id,request]:work) {
            if (epoch!=world || !sessionActive) return;
            try {
                if (request.generate && !store.contains(id)) {
                    auto* actor=RE::TESForm::LookupByID<RE::Actor>(id);
                    if (actor && !actor->IsDeleted()) evaluateTemplates(actor,true);
                }
                updateActor(id,request.notify);
            }
            catch(const std::exception& e){warnOnce(id,std::string("Actor update: ")+e.what());}
        }
    }
    void warnOnce(obm::FormID id,const std::string& error) {
        // A failed transient attachment need not exist in the body store.
        if (failures_.size()>=2048 && !failures_.contains(id)) failures_.erase(failures_.begin());
        if(failures_[id]!=error){failures_[id]=error;log::warn("Actor {:08X}: {}",id,error);}
    }
    std::shared_ptr<const obm::TriFile> tri(const std::string& path) {
        return cache_.get(path,[&] {
            auto value=std::make_shared<obm::TriFile>(obm::readTri(readResource(path)));
            std::size_t cost=sizeof(obm::TriFile);
            for(auto& [n,s]:value->shapes){cost+=n.capacity()+sizeof(obm::Shape)+128;
                for(auto& [m,d]:s.position) cost+=m.capacity()+128+d.capacity()*sizeof(obm::Delta);
                for(auto& [m,d]:s.uv) cost+=m.capacity()+128+d.capacity()*sizeof(obm::UVDelta);}
            log::debug("Loaded body TRI {}: {} shapes",path,value->shapes.size());
            return obm::ResourceCache<obm::TriFile>::Loaded{std::move(value),cost};
        },obm::ResourceCache<obm::TriFile>::Clock::now(),true);
    }
    bool updateMesh(RE::Actor* actor,RE::NiAVObject* root,RE::BSGeometry* geometry,const std::string& path,const obm::Shape& shape,
                    const obm::Combined& snapshot,Report& report) {
        const auto id=actor->GetFormID();
        auto skin=geometry->GetGeometryRuntimeData().skinInstance;
        if(!skin||!skin->skinPartition) {
            ++report.noSkin;
            report.detail([&]{return "No skin partition: "+diagnosticName(geometry->name.c_str());});
            return false;
        }
        auto* renderer=RE::BSGraphics::Renderer::GetSingleton();if(!renderer) throw obm::Error("Renderer is unavailable");
        // Keep publication and all CPU/GPU access on the SKSE game task thread,
        // under the renderer lock followed by the skin-instance lock.
        CriticalLock rendererLock(renderer->GetLock());
        CriticalLock skinLock(skinSection(*skin));
        auto original=skin->skinPartition;
        auto& records=meshes_[id];auto it=records.find(geometry);
        if(it!=records.end()) {
            if(it->second.skin.get()!=skin.get()||it->second.published.get()!=original.get()||it->second.triPath!=path)
                throw obm::Error("Another system replaced a tracked skin partition; refusing to recapture an already-morphed baseline. Rebuild this actor's 3D on the test profile.");
            if(it->second.revision==snapshot.revision){++report.supported;return true;}
        }
        if(it==records.end()&&!obm::affects(shape,snapshot.weights)) {
            ++report.noActiveMorphs; // markers are not geometry morphs
            report.detail([&]{return "No nonzero slider matches: "+diagnosticName(geometry->name.c_str())+"; TRI="+path;});
            return false;
        }
        if (!ownedGeometry(*actor,*geometry,*skin,it!=records.end()))
            throw obm::Error("Skipped detached mesh or skin bound outside this actor");
        const auto streams=streamOf(*original,geometry->AsDynamicTriShape()!=nullptr);
        const auto& stream=streams.format;
        const auto& layout=stream.layout();
        const auto* first=original->partitions[0].buffData;
        const auto expected=stream.packedBytes();
        const PositionBuffer positions(*geometry,stream);
        if (it!=records.end() && (it->second.dynamicAddress!=positions.address || it->second.lastPositions!=positions.bytes))
            throw obm::Error("Dynamic position data changed outside the morph provider");
        if (it==records.end()) {
            for (const auto& [owner,tracked]:meshes_) if (owner!=id) {
                for (const auto& [mesh,binding]:tracked) {
                    if (mesh==geometry || binding.skin==skin || (positions.address && positions.address==binding.dynamicAddress))
                        throw obm::Error("Skipped geometry or skin already bound to a different actor");
                }
            }
        }
        const auto current=stream.join({first->rawVertexData,expected},positions.bytes);
        obm::Bytes recovered;
        bool rebased{};
        const auto& baseline=it==records.end() ? current : recovered;
        const auto world=epoch.load();
        const auto captured=it!=records.end();
        const obm::PartitionBinding binding(*original);
        const auto validate=[&] {
            if (epoch!=world || !sessionActive || retireActor_ || resetPending_ || actor->IsDeleted() ||
                skin->skinPartition!=original || geometry->GetGeometryRuntimeData().skinInstance!=skin ||
                !ownedGeometry(*actor,*geometry,*skin,captured))
                throw obm::Error("Mesh or actor changed before publication");
            binding.verify(*original);
            for (std::uint32_t p=0;p<original->numPartitions;++p) {
                auto* raw=original->partitions[p].buffData->rawVertexData;
                if (p && raw==first->rawVertexData) continue;
                if (!streams.matches(p,current,{raw,expected}))
                    throw obm::Error("Another writer changed the packed vertex data");
            }
        };
        const bool reuse=captured && it->second.topology.matches(*original);
        Indices indices;
        std::vector<std::int32_t> locked;
        bool shadeVertices=false;
        if (options().recalculateNormals && stream.normals() &&
            (!captured || obm::affects(shape,snapshot.weights))) {
            if (auto values=lockedNormals(*geometry,stream)) {
                if (!values->empty()) locked.assign(values->begin(),values->end());
                if (!reuse) indices=readTopology(*original);
                shadeVertices=true;
            }
        }
        const auto& triangles=reuse ? it->second.topology.indices() : indices;
        const auto parallel=options().parallel;
        auto applied=obm::outsideSceneLocks(rendererLock,skinLock,[&] {
            if (captured) recovered=stream.restoreMorph(current,it->second.history,&rebased);
            auto result=obm::deform(baseline,layout,shape,snapshot.weights,parallel);
            if (shadeVertices && !triangles.empty() && result.changedVertices && result.bytes!=baseline)
                report.shaded+=stream.rebuild(result.bytes,triangles,locked);
            return result;
        });
        validate();
        if (captured && applied.bytes==current && (!rebased || !applied.matchedMorphs)) {
            // The input may already be neutral if another writer removed
            // exactly our edit. Release the record on the final key clear.
            if (!positions.publish(*geometry,positions.bytes))
                throw obm::Error("Concurrent dynamic vertex update");
            if (!applied.matchedMorphs && applied.bytes==baseline) {
                auto& radius=geometry->GetModelData().modelBound.radius;
                if (radius==it->second.lastRadius) {
                    radius=it->second.baselineRadius;
                    geometry->UpdateWorldBound();
                }
                baselineBytes_-=it->second.memory();
                records.erase(it);
            } else {
                it->second.revision=snapshot.revision;
                it->second.matched=applied.matchedMorphs;
            }
            ++report.supported;
            return true;
        }
        if (!captured) {
            std::size_t count=0;
            for (auto& [_,rs]:meshes_) count+=rs.size();
            if (count>=MaxMeshRecords) throw obm::Error("Mesh record budget exhausted");
        }
        auto parts=stream.split(applied.bytes);
        auto isolated=privatePartition(original.get(),streams,parts.packed,[&](RE::NiSkinPartition* newPart,const auto& verify) {
            std::vector<Callback> hooks;
            {
                std::scoped_lock lock(callbackMutex);
                for(const auto& [priority,hook]:callbacks) hooks.push_back(hook);
            }
            if(hooks.empty()) return;
            auto* target=newPart->partitions[0].buffData;
            REX::W32::D3D11_BUFFER_DESC desc{};
            target->vertexBuffer->GetDesc(&desc);
            if(desc.byteWidth!=expected) throw obm::Error("Bad callback stream size");
            std::memcpy(target->rawVertexData,parts.packed.data(),expected);
            const auto source=stream.split(baseline);
            RE::NiPointer<RE::NiBinaryExtraData> pristine{RE::NiBinaryExtraData::Create("SHAPEDATA",
                source.packed.data(),static_cast<std::uint32_t>(expected))};
            if(!pristine) throw obm::Error("Could not create callback baseline");
            const auto* data=pristine->data;
            for(auto hook:hooks) {
                obm::outsideSceneLocks(rendererLock,skinLock,[&] {
                    hook(actor,root,geometry,newPart,pristine.get());
                });
                validate();
                verify();
                if (pristine->data!=data || pristine->size!=expected)
                    throw obm::Error("Morph callback replaced baseline storage");
            }
            std::memcpy(parts.packed.data(),target->rawVertexData,expected);
            applied.bytes=stream.join(parts.packed,parts.positions);
        });
        // Track the final bytes, including native callbacks. Do this on
        // private data without the renderer or skin lock, then check the
        // borrowed streams again before changing any scene state.
        auto [changes,displacement]=obm::outsideSceneLocks(rendererLock,skinLock,[&] {
            return std::pair{stream.trackMorph(baseline,applied.bytes),
                stream.displacement(baseline,applied.bytes)};
        });
        validate();
        const bool retiring=!applied.matchedMorphs && changes.empty();
        const auto previous=captured ? it->second.memory() : 0;
        const auto allowance=obm::morphCacheAllowance(BaselineLimit,baselineBytes_,previous,
            retiring ? 0 : changes.memory(),retiring ? 0 : parts.positions.capacity());
        DrawCache refreshed;
        if (!retiring && !reuse && !indices.empty() && indices.capacity()<=allowance/sizeof(std::uint16_t))
            refreshed=DrawCache::capture(*original,std::move(indices),graphics::immutableIndices);
        auto& radius=geometry->GetModelData().modelBound.radius;
        const auto baseRadius=captured && radius==it->second.lastRadius ? it->second.baselineRadius : radius;
        // Reserve bookkeeping before publication. If a dynamic shape changed
        // since capture, discard the prepared buffers without touching it.
        if (!captured) {
            MeshRecord record;
            record.geometry.reset(geometry);
            record.skin=skin;
            record.dynamicAddress=positions.address;
            record.triPath=path;
            it=records.emplace(geometry,std::move(record)).first;
        }
        if (!positions.publish(*geometry,parts.positions)) {
            if (!captured) records.erase(it);
            throw obm::Error("Concurrent dynamic vertex update");
        }
        baselineBytes_-=previous;
        skin->skinPartition=isolated;
        if (std::isfinite(baseRadius+displacement)) radius=baseRadius+displacement;
        if (retiring) {
            records.erase(it);
        } else {
            auto& record=it->second;
            record.published=isolated;
            record.revision=snapshot.revision;
            record.matched=applied.matchedMorphs;
            record.history=std::move(changes);
            record.lastPositions=std::move(parts.positions);
            record.baselineRadius=baseRadius;
            record.lastRadius=radius;
            if (!reuse) record.topology=std::move(refreshed);
            if (record.topology.memory()>allowance || !record.topology.matches(*isolated)) record.topology={};
            baselineBytes_+=record.memory();
        }
        geometry->UpdateWorldBound();
        ++report.supported;++report.updated;return true;
    }
    void updateActor(obm::FormID id,bool notify,RE::NiAVObject* requested=nullptr) {
        if (!options().bodyMorph) return;
        struct Shrink {
            Engine& owner;
            ~Shrink() {
                std::scoped_lock lock(owner.cacheMutex_);
                if (owner.transientCache_) owner.cache_.discardDecoded();
            }
        } shrink{*this};
        if (applying_ || !sessionActive) return;
        retireScene();
        struct Scope {
            Engine& owner;
            ~Scope() {
                const auto actor=std::exchange(owner.applying_,0u);
                if (std::exchange(owner.retireActor_,false)) owner.forget(actor);
                owner.retireScene();
            }
        } scope{*this};
        if (residents_.begin(id)) releaseRecords(id);
        applying_=id;
        const auto world=epoch.load();
        auto* raw=RE::TESForm::LookupByID<RE::Actor>(id);
        if(!raw){forget(id);return;}
        // Acquire a handle-owned reference on the game thread for this task only.
        auto held=raw->GetHandle().get();auto* actor=held.get();
        if(!actor||(!requested&&!actor->Is3DLoaded()&&!actor->Get3D1(false))){forget(id);return;}
        if (!store.contains(id) && !meshes_.contains(id) && !requested) {
            forget(id);
            return;
        }
        if (reports_.size()>=2048 && !reports_.contains(id)) {
            const auto retired=reports_.begin()->first;
            reports_.erase(reports_.begin());
            if (!meshes_.contains(retired)) residents_.drop(retired);
        }
        auto& snapshot=reports_[id].combined;
        store.combine(id,snapshot);
        auto& mappings=reports_[id].mappings;
        mappings.begin(snapshot.revision,cacheGeneration_.load());
        std::set<RE::NiAVObject*> attachments;
        std::set<RE::NiAVObject*> firstRoots,thirdRoots;
        if(requested)attachments.insert(requested);
        for(bool firstPerson:{false,true}) {
            if(firstPerson&&actor!=RE::PlayerCharacter::GetSingleton()) continue;
            auto add=[&](RE::NiAVObject* object) {
                if (requested && requested!=object) return;
                attachments.insert(object);
                if (actor->IsPlayerRef()) (firstPerson ? firstRoots : thirdRoots).insert(object);
            };
            EquipmentView biped(*actor,firstPerson);
            if (biped) for (const auto& object:biped->objects)
                if (biped.accepts(object)) add(object.partClone.get());
            if (auto* root=actor->Get3D1(firstPerson)) {
                auto* holder=root->GetObjectByName("NiAttachments [NiOA]");
                if (auto* node=holder ? holder->AsNode() : nullptr)
                    for (auto& child:node->children) if(localObject(actor,child.get())) add(child.get());
            }
        }
        // A native callback can unequip the next root or detach a child.
        // Keep all roots and the current traversal alive until we recheck ownership.
        using Held=RE::NiPointer<RE::NiAVObject>;
        const std::vector<Held> heldRoots(attachments.begin(),attachments.end());
        std::set<RE::BSGeometry*> seen, handled;
        Report report;report.attachments=static_cast<unsigned>(attachments.size());
        for(const auto& heldRoot:heldRoots) {
            if (retireActor_ || epoch!=world || !sessionActive) return;
            auto* root=heldRoot.get();
            auto objects=objectsUnder(root);
            const std::vector<Held> heldObjects(objects.begin(),objects.end());
            // Preserve existing baselines through transient TRI/mapping failures.
            // Only genuinely detached geometry is removed from the baseline cache.
            for(auto* object:objects) if(auto* g=object->AsGeometry()) seen.insert(g);
            std::optional<bool> first;
            if (!actor->IsPlayerRef()) first=false;
            else if (firstRoots.contains(root)!=thirdRoots.contains(root)) first=firstRoots.contains(root);
            Bindings bindings;
            collectBindings(bindings,objects,first,[&](const char* error){++report.failed;warnOnce(id,error);});
            if (!bindings.size()) continue;
            ++report.triAttachments;
            if (bindings.separated()) report.detail([&]{return "Separate BODYTRI bindings: "+std::to_string(bindings.size());});
            const std::string* current{};
            std::shared_ptr<const obm::TriFile> file;
            for(auto* object:objects) {
                if (retireActor_ || epoch!=world || !sessionActive) return;
                auto* geometry=object->AsGeometry();if(!geometry) continue;
                try {
                    const auto* resolved=bindings.resource(object);
                    if (!resolved) {
                        ++report.failed;
                        warnOnce(id,"No distinct BODYTRI owner for "+diagnosticName(geometry->name.c_str()));
                        continue;
                    }
                    if (current!=resolved) {
                        current=resolved;
                        file.reset();
                    }
                    const auto& path=*resolved;
                    const auto heldName=geometry->name;
                    const auto* shapeName=heldName.c_str();
                    const std::string_view runtimeName=shapeName?shapeName:"";
                    const obm::Shape* shape{};
                    const auto lookup=[&] {
                        if (!file) file=tri(path);
                        shape=obm::selectShape(*file,runtimeName,geometry==root);
                        if (!shape) {
                            report.detail([&]{return "No TRI shape mapping: geometry="+diagnosticName(shapeName)+
                                "; TRI="+path+"; shapes="+std::to_string(file->shapes.size());});
                            return obm::MappingCache::Result{};
                        }
                        const auto alias=!file->shapes.contains(runtimeName);
                        if (alias) report.detail([&]{
                            const auto match=std::ranges::find_if(file->shapes,[&](const auto& row){return &row.second==shape;});
                            return "Mapped TRI name: "+diagnosticName(shapeName)+" -> "+
                                diagnosticName(match->first.c_str())+"; TRI="+path;
                        });
                        return obm::MappingCache::Result{true,obm::affects(*shape,snapshot.weights),alias};
                    };
                    auto match=mappings.get(path,runtimeName,geometry==root,lookup);
                    if (!match.matched || !handled.insert(geometry).second) continue;
                    ++report.shapeMatches;
                    if (match.alias) ++report.nameMappings;
                    const MeshRecord* prior{};
                    if (auto tracked=meshes_.find(id);tracked!=meshes_.end()) {
                        auto record=tracked->second.find(geometry);
                        if (record!=tracked->second.end()) prior=&record->second;
                    }
                    if (!prior && !match.active) {++report.noActiveMorphs;continue;}
                    if (prior && prior->revision==snapshot.revision && prior->triPath==path) {
                        CriticalLock guard(skinSection(*prior->skin));
                        if (geometry->GetGeometryRuntimeData().skinInstance==prior->skin &&
                            prior->skin->skinPartition==prior->published) {++report.supported;continue;}
                    }
                    if (!shape && !lookup().matched) continue;
                    try {updateMesh(actor,root,geometry,path,*shape,snapshot,report);}
                    catch(const std::exception& e){++report.failed;warnOnce(id,diagnosticName(shapeName)+": "+e.what());}
                } catch(const std::exception& e){++report.failed;warnOnce(id,e.what());}
            }
        }
        auto it=meshes_.find(id);
        if(!requested && it!=meshes_.end()) {
            for(auto m=it->second.begin();m!=it->second.end();) {
                if(!seen.contains(m->first)){baselineBytes_-=m->second.memory();m=it->second.erase(m);}else ++m;
            }
            if(it->second.empty()) meshes_.erase(it);
        }
        // Report mesh changes without logging every idle poll or slider event.
        auto& previous=reports_[id];
        const std::array<unsigned,9> signature{report.supported,report.failed,report.triAttachments,report.shapeMatches,
            report.noSkin,report.noActiveMorphs,report.attachments,static_cast<unsigned>(seen.size()),report.nameMappings};
        const bool changed=previous.present&&previous.signature!=signature;
        const bool logRefresh=!notify&&changed&&previous.changes<4;
        if(logRefresh) ++previous.changes;
        const bool show=logRefresh || (!previous.present && (report.updated || report.failed)) ||
            (notify && (!previous.present || report.updated || changed));
        previous.signature=signature;previous.present=true;
        if(show) {
            if (report.shaded) log::info("Actor {:08X}: adjusted shading on {} vertices",id,report.shaded);
            log::info("Actor {:08X}: revision {}, supported {}, GPU updates {}, failures {} ({})",id,snapshot.revision,report.supported,report.updated,report.failed,notify?"request":"attachment refresh");
            log::info("Actor {:08X}: attachments {}, BODYTRI attachments {}, geometries {}, shape matches {}, name mappings {}, no skin {}, no active sliders {}",
                id,report.attachments,report.triAttachments,seen.size(),report.shapeMatches,report.nameMappings,report.noSkin,report.noActiveMorphs);
            for(const auto& detail:report.details) log::info("Actor {:08X}: {}",id,detail);
        }
    }
    obm::ActorWork pending_;
    obm::ActorResidency residents_;
    std::atomic<std::uint64_t> cacheGeneration_{};
    bool transientCache_{};
    std::mutex cacheMutex_;
    std::atomic<bool> resetPending_{};
    obm::FormID applying_{};
    bool retireActor_{};
    tasks::PumpGate pumpGate_;
    std::map<obm::FormID,std::map<RE::BSGeometry*,MeshRecord>> meshes_;
    obm::ResourceCache<obm::TriFile> cache_{CacheLimit,512,512};
    std::map<obm::FormID,std::string> failures_;
    std::map<obm::FormID,ReportState> reports_;
    std::size_t baselineBytes_{};
    obm::FormID cursor_{},meshCursor_{};
};

class Events final : public RE::BSTEventSink<RE::TESEquipEvent>, public RE::BSTEventSink<RE::TESObjectLoadedEvent>,
    public RE::BSTEventSink<RE::TESInitScriptEvent>, public RE::BSTEventSink<RE::TESFormDeleteEvent> {
public:
    RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* e,RE::BSTEventSource<RE::TESEquipEvent>*) override {
        try{if(config().hooks.bipedAttach && e&&e->actor&&sessionActive.load()) Engine::get().queue(e->actor->GetFormID(),false);}catch(...){log::error("Could not queue equip update");}
        return RE::BSEventNotifyControl::kContinue;
    }
    RE::BSEventNotifyControl ProcessEvent(const RE::TESObjectLoadedEvent* e,RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override {
        try {
            if (e && sessionActive.load()) {
                if (store.contains(e->formID)) Engine::get().queue(e->formID,false);
                else if (e->loaded && useBodyGen() && RE::TESForm::LookupByID<RE::Actor>(e->formID))
                    Engine::get().queue(e->formID,false,true);
            }
        } catch(...) {log::error("Could not queue object-load update");}
        return RE::BSEventNotifyControl::kContinue;
    }
    RE::BSEventNotifyControl ProcessEvent(const RE::TESInitScriptEvent* e,RE::BSTEventSource<RE::TESInitScriptEvent>*) override {
        try {
            if (e && sessionActive.load() && useBodyGen() && e->objectInitialized && e->objectInitialized->IsActor()) {
                const auto id=e->objectInitialized->GetFormID();
                if (!store.contains(id)) Engine::get().queue(id,false,true);
            }
        } catch(...) {log::error("Could not queue BodyGen initialization");}
        return RE::BSEventNotifyControl::kContinue;
    }
    RE::BSEventNotifyControl ProcessEvent(const RE::TESFormDeleteEvent* e,RE::BSTEventSource<RE::TESFormDeleteEvent>*) override {
        if(e && e->formID) {
            try {
                store.erase(e->formID);
                Engine::get().formDeleted(e->formID);
            } catch(...) {log::error("Form-delete cleanup failed");}
        }
        return RE::BSEventNotifyControl::kContinue;
    }
} events;



class Pulse final : public RE::BSTEventSink<RE::InputEvent*> {
    using Clock=std::chrono::steady_clock;
    std::atomic<Clock::duration::rep> next{};
public:
    RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const*, RE::BSTEventSource<RE::InputEvent*>*) override
    {
        previewFrame();
        inputGameTasks();
        // Observe the existing input frame, never consume or modify it. Late
        // equipment and recreated skeletons need a bounded retry without a hook.
        const auto now=Clock::now().time_since_epoch();
        auto previous=next.load();
        if(sessionActive) {
            const bool periodic=now.count()>=previous && next.compare_exchange_strong(previous,(now+250ms).count());
            try {Engine::get().pulse(periodic);}
            catch (...) {log::error("Could not schedule actor updates");}
        }
        return RE::BSEventNotifyControl::kContinue;
    }
} pulse;

class Runtime final : public BodyRuntime {
public:
    bool morphsEnabled() const noexcept override {return options().bodyMorph;}
    obm::FormID id(RE::TESObjectREFR* ref) const noexcept override {return ref ? ref->GetFormID() : 0;}
    RE::TESObjectREFR* find(obm::FormID form) override {return RE::TESForm::LookupByID<RE::TESObjectREFR>(form);}
    std::uint64_t world() const noexcept override {return epoch.load();}
    void withReference(RE::TESObjectREFR* actor,const std::function<void()>& visit) override
    {
        const RE::NiPointer<RE::TESObjectREFR> hold{actor};
        if (hold && !hold->IsDeleted()) visit();
    }
    bool current(RE::TESObjectREFR* actor,obm::FormID form) const noexcept override
    {
        return actor && !actor->IsDeleted() && actor->GetFormID()==form;
    }
    void apply(RE::TESObjectREFR* actor,bool immediate) override {Engine::get().request(id(actor),immediate);}
    void weight(RE::TESObjectREFR* actor,bool immediate) override {
        // Reapply current weights from the immutable attachment baseline.
        // Do not trigger a recursive armor reload from an equipment callback.
        Engine::get().request(id(actor),immediate);
    }
    void vertices(RE::TESObjectREFR* actor,RE::NiAVObject* root,bool) override {
        Engine::get().attachment(actor,root);
    }
    void limit(std::uint64_t bytes) override {Engine::get().limit(bytes);}
    std::vector<std::string> names() override {return Engine::get().names();}
    std::uint64_t clearCache() override {return Engine::get().clearCache();}
    void callback(Callback cb,std::uint64_t order) override {
        std::scoped_lock lock(callbackMutex);
        if(std::ranges::none_of(callbacks,[&](const auto& item){return item.second==cb;}))callbacks.emplace(order,cb);
    }
    std::uint32_t evaluate(RE::TESObjectREFR* actor) override {
        // Only BodyGen templates can generate new keys. Never convert an
        // existing OBody assignment into a generated morph.
        return evaluateTemplates(actor);
    }
    void failed(const char* reason) noexcept override {
        static std::atomic<unsigned> rejected{};
        if(rejected.fetch_add(1)<20)log::warn("BodyMorph request rejected: {}",reason);
    }
} runtime;

BodyMorphAPI provider{store,runtime};
BodyMorphAPI obodyProvider{store,runtime,[](RE::TESObjectREFR* actor) noexcept {
    if (sessionActive.load()) previewSnapshot(actor);
}};
} // namespace

IBodyMorphInterface& api(){return provider;}
IBodyMorphInterface& obodyAPI(){return obodyProvider;}
obm::Store& values(){return store;}
CacheCounts cacheCounts(){return Engine::get().counts();}
std::vector<RE::BSFixedString> cachedNames()
{
    std::vector<RE::BSFixedString> result;
    for (const auto& name:Engine::get().names()) result.emplace_back(name.c_str());
    return result;
}

const BodySettings& options() {return config().body;}

void configure()
{
    store.setMerge(options().merge);
    Engine::get().limit(options().cacheBytes.value_or(0));
}

void scheduleLighting(RE::FormID actor, const RE::NiPointer<RE::BSGeometry>& shape,
    std::shared_ptr<FaceLighting>& state, bool restore)
{
    if (!options().faceNormals || !shape || !sessionActive || (restore && !state)) return;
    if (!state) state=std::make_shared<FaceLighting>();
    const auto version=++state->revision;
    postGame([actor,shape,job=state,restore,version,session=epoch.load()] {
        if (!sessionActive || session!=epoch || job->revision!=version) return;
        auto* owner=RE::TESForm::LookupByID<RE::Actor>(actor);
        auto* head=owner ? owner->GetFaceNodeSkinned() : nullptr;
        if (!head || shape->name.empty() || head->GetObjectByName(shape->name)!=shape.get()) return;
        try {
            job->update(*owner,*shape,restore);
        } catch(const std::exception& e) {
            static std::atomic<unsigned> warnings{};
            if (warnings.fetch_add(1)<12) log::warn("Actor {:08X}: skipped face shading ({})",actor,e.what());
        }
    });
}

void onMessage(SKSE::MessagingInterface::Message& message)
{
    switch(message.type){
    case SKSE::MessagingInterface::kPostLoad:
        providerReady.store(true);
        break;
    case SKSE::MessagingInterface::kInputLoaded:
        if(auto* source=RE::BSInputDeviceManager::GetSingleton())source->AddEventSink(&pulse);
        break;
    case SKSE::MessagingInterface::kDataLoaded:
        installPreviewFrames();
        log::info("Body morphs {}, merge mode {}, scale mode {}",options().bodyMorph,
            static_cast<unsigned>(options().merge),options().scaleMode);
        if(auto* source=RE::ScriptEventSourceHolder::GetSingleton()) {
            source->AddEventSink<RE::TESEquipEvent>(&events);
            source->AddEventSink<RE::TESObjectLoadedEvent>(&events);
            source->AddEventSink<RE::TESInitScriptEvent>(&events);
            source->AddEventSink<RE::TESFormDeleteEvent>(&events);
        }
        // BodyGen assignments are independent of the vertex deformation switch.
        if (options().bodyGen) loadTemplates();
        break;
    case SKSE::MessagingInterface::kPreLoadGame:
        sessionActive.store(false);
        resetPreview();
        ++epoch;
        Engine::get().cancelPump();
        break;
    case SKSE::MessagingInterface::kNewGame:
    case SKSE::MessagingInterface::kPostLoadGame:
        if(message.type==SKSE::MessagingInterface::kNewGame || message.data) {
            sessionActive.store(true);
            Engine::get().schedule();
        }
        break;
    default: break;
    }
}

void reset()
{
    sessionActive.store(false);
    resetPreview();
    ++epoch;
    store.clear();
    Engine::get().reset();
}

void refresh(RE::Actor& actor)
{
    Engine::get().request(actor.GetFormID(),true);
}

void resumeVisible(RE::Actor& actor)
{
    const auto id=actor.GetFormID();
    if (store.contains(id)) {
        if (actor.Get3D1(false)) Engine::get().queue(id,false);
    } else if (useBodyGen()) Engine::get().queue(id,false,true);
}

void blendAttachment(RE::BSGeometry& low,RE::BSGeometry& originalHigh,RE::BSGeometry& high,float weight)
{
    auto a=low.GetGeometryRuntimeData().skinInstance;
    auto b=high.GetGeometryRuntimeData().skinInstance;
    if (!a || !b || weight==1) return; // Unskinned attachments keep the supplied high model.
    auto* renderer=RE::BSGraphics::Renderer::GetSingleton();
    if (!renderer || a==b || !a->skinPartition || !b->skinPartition)
        throw obm::Error("Incomplete attachment weight partitions");
    CriticalLock renderLock(renderer->GetLock());
    // The low model and high template are resources, never write targets.
    // Take separate snapshots so unrelated skin locks cannot block each other.
    struct Input {
        obm::SkinStream format;
        obm::Bytes vertices;
        Indices indices;
        const void* dynamic;
    };
    const auto source=[&] {
        CriticalLock lowLock(skinSection(*a));
        const auto part=a->skinPartition;
        if (!part) throw obm::Error("Missing low weight partition");
        const auto format=streamOf(*part,low.AsDynamicTriShape()!=nullptr).format;
        const PositionBuffer positions(low,format);
        auto bytes=format.join({part->partitions[0].buffData->rawVertexData,format.packedBytes()},positions.bytes);
        return Input{format,std::move(bytes),readTopology(*part),positions.address};
    }();

    CriticalLock highLock(skinSection(*b));
    const auto part=b->skinPartition;
    if (!part) throw obm::Error("Missing high weight partition");
    const auto streams=streamOf(*part,high.AsDynamicTriShape()!=nullptr);
    const auto& output=streams.format;
    if (!source.format.weightCompatible(output))
        throw obm::WeightMismatch("Different vertex layout or count");
    const PositionBuffer positions(high,output);
    if (output.dynamic()) {
        const PositionBuffer donor(originalHigh,output);
        if (positions.bytes!=donor.bytes ||
            !obm::privatePositions(positions.address,donor.address,source.dynamic,positions.bytes.size()))
            throw obm::Error("Shared or invalid dynamic attachment positions");
    }
    const auto input=output.join({part->partitions[0].buffData->rawVertexData,output.packedBytes()},positions.bytes);
    const auto indices=readTopology(*part);
    const obm::PartitionBinding binding(*part);
    std::vector<std::int32_t> locked;
    bool shadeVertices=false;
    if (options().recalculateNormals && output.normals()) {
        if (auto values=lockedNormals(high,output)) {
            if (!values->empty()) locked.assign(values->begin(),values->end());
            shadeVertices=true;
        }
    }
    auto [parts,expand]=obm::outsideSceneLocks(renderLock,highLock,[&] {
        auto result=obm::blendPair({source.format,source.vertices,source.indices},{output,input,indices},weight);
        if (shadeVertices) output.rebuild(result.vertices,indices,locked);
        return std::pair{output.split(result.vertices),output.displacement(input,result.vertices)};
    });
    if (high.GetGeometryRuntimeData().skinInstance!=b || b->skinPartition!=part || high.parent)
        throw obm::Error("Attachment changed before weight publication");
    binding.verify(*part);
    for (std::uint32_t i=0;i<part->numPartitions;++i) {
        const auto* data=part->partitions[i].buffData;
        if (!streams.matches(i,input,{data->rawVertexData,output.packedBytes()}))
            throw obm::Error("Attachment vertices changed during weight blending");
    }
    auto copy=privatePartition(part.get(),streams,parts.packed);
    if (b->skinPartition!=part || !positions.publish(high,parts.positions))
        throw obm::Error("Attachment positions changed before publication");
    b->skinPartition=copy;
    auto& radius=high.GetModelData().modelBound.radius;
    if (std::isfinite(radius+expand)) radius+=expand;
    high.UpdateWorldBound();
}

void forget(RE::FormID actor)
{
    store.erase(actor);
    Engine::get().forget(actor,true);
}

void replace(RE::Actor& actor,const BodyMorphs& body,bool keepOtherKeys)
{
    store.replaceActor(actor.GetFormID(),body,keepOtherKeys);
}

BodyMorphs capture(RE::FormID actor)
{
    return store.snapshot(actor).morphs;
}

} // namespace orm::plugin::body
