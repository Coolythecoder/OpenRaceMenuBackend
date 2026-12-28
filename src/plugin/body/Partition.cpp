// SPDX-License-Identifier: GPL-3.0-or-later
#include "Partition.h"
#include "../EquipmentView.h"
#include "obm/PartitionBinding.h"
#include "Body.h"
#include "../Visuals.h"
#include "orm/Graphics.h"
#include <REX/W32/D3D11.h>

#include <algorithm>
#include <bit>
#include <cstring>
#include <set>

namespace orm::plugin::body {

std::uint64_t descBits(const RE::BSGraphics::VertexDesc& desc) {return std::bit_cast<std::uint64_t>(desc);}
obm::PartitionStreams streamOf(const RE::NiSkinPartition& part,bool dynamic) {
    if(!part.numPartitions||part.numPartitions>128||!part.partitions.data()||!part.vertexCount||part.vertexCount>65535)
        throw obm::Error("Unsupported/empty skin partition");
    const auto* b=part.partitions[0].buffData;
    if(!b||!b->rawVertexData||!b->vertexBuffer) throw obm::Error("Skin partition has no CPU/GPU vertex buffer");
    auto descriptor=descBits(b->vertexDesc);
    if (dynamic && !(descriptor & 0xf0ULL)) descriptor|=0x40ULL;
    obm::PartitionStreams streams{obm::SkinStream(descriptor,part.vertexCount)};
    const auto& stream=streams.format;
    if (stream.dynamic()!=dynamic) throw obm::Error("Geometry and partition position layouts disagree");
    const auto expected=stream.packedBytes();
    for(std::uint32_t i=0;i<part.numPartitions;++i) {
        auto* p=part.partitions[i].buffData;
        if(!p||!p->rawVertexData||!p->vertexBuffer||descBits(p->vertexDesc)!=descBits(b->vertexDesc))
            throw obm::Error("Mixed or absent skin-partition layouts");
        REX::W32::D3D11_BUFFER_DESC d{};p->vertexBuffer->GetDesc(&d);
        if(d.byteWidth!=expected||!(d.bindFlags&REX::W32::D3D11_BIND_VERTEX_BUFFER))
            throw obm::Error("Vertex buffer size/layout does not match full partition stream");
        streams.add({b->rawVertexData,expected},{p->rawVertexData,expected});
    }
    return streams;
}

// Both body morphs and weight-paired mesh attachments need an isolated
// partition before either CPU or GPU vertex bytes can be replaced.
RE::NiPointer<RE::NiSkinPartition> privatePartition(RE::NiSkinPartition* original,
    const obm::PartitionStreams& streams, obm::Bytes& bytes,
    const std::function<void(RE::NiSkinPartition*,const std::function<void()>&)>& beforeUpload)
{
    if (!original) throw obm::Error("No source skin partition");
    const obm::PartitionBinding source(*original);
    if (streams.count()!=original->numPartitions || bytes.size()!=streams.format.packedBytes())
        throw obm::Error("Invalid partition data");

    RE::NiPointer<RE::NiObject> copied;
    original->CreateDeepCopy(copied);
    auto* newPart=::netimmerse_cast<RE::NiSkinPartition*>(copied.get());
    if(!newPart||newPart==original||!newPart->partitions.data()||newPart->numPartitions!=original->numPartitions||newPart->vertexCount!=original->vertexCount)
        throw obm::Error("Skin partition deep-copy failed");
    const obm::PartitionBinding isolated(*newPart);
    isolated.requirePrivate(source,bytes.size());
    using Buffer=RE::BSGraphics::TriShape;
    std::vector<std::vector<Buffer*>> batches;
    for(std::uint32_t p=0;p<newPart->numPartitions;++p) {
        auto* b=newPart->partitions[p].buffData;
        const auto group=streams.group(p);
        if (group>=batches.size()) batches.resize(group+1);
        // A shared raw array can only represent a single palette.
        for (std::uint32_t q=0;q<p;++q) {
            if (newPart->partitions[q].buffData->rawVertexData==b->rawVertexData && streams.group(q)!=group)
                throw obm::Error("Skin copy collapsed distinct vertex payloads");
        }
        auto& batch=batches[group];
        if (std::ranges::find(batch,b)!=batch.end()) continue;
        REX::W32::D3D11_BUFFER_DESC desc{};
        b->vertexBuffer->GetDesc(&desc);
        if (desc.byteWidth!=bytes.size()) throw obm::Error("Unexpected size for copied partition");
        batch.push_back(b);
    }

    if (beforeUpload) {
        const auto size=bytes.size();
        const auto verify=[&] {
            if (bytes.size()!=size) throw obm::Error("Morph callback changed upload size");
            source.verify(*original);
            isolated.verify(*newPart);
        };
        beforeUpload(newPart,verify);
        verify();
    }
    // Allocate every replacement before detaching any old COM reference.
    const auto outputs=streams.project(bytes);
    const auto payload=[&](std::size_t group) -> const obm::Bytes& {
        return group ? outputs.at(group-1) : bytes;
    };
    std::vector<std::vector<graphics::VertexBuffer>> replacements;
    replacements.reserve(batches.size());
    for (std::size_t i=0;i<batches.size();++i) {
        const auto& batch=batches[i];
        if (batch.empty()) throw obm::Error("Missing skin upload group");
        auto gpu=graphics::uploadVertices(batch.front()->vertexBuffer,payload(i),batch.size(),
            options().rebind,options().gpuCopy);
        if (gpu.size()!=batch.size()) throw obm::Error("Could not prepare private vertex buffers");
        replacements.push_back(std::move(gpu));
    }
    for (std::size_t i=0;i<batches.size();++i) {
        const auto& data=payload(i);
        for (std::size_t j=0;j<batches[i].size();++j) {
            auto* b=batches[i][j];
            auto* previous=b->vertexBuffer;
            b->vertexBuffer=static_cast<REX::W32::ID3D11Buffer*>(replacements[i][j].detach());
            previous->Release();
            std::memcpy(b->rawVertexData,data.data(),data.size());
        }
    }
    return RE::NiPointer<RE::NiSkinPartition>{newPart};
}

Indices readTopology(const RE::NiSkinPartition& skin)
{
    std::set<REX::W32::ID3D11Buffer*> seen;
    std::size_t count{};
    for (std::uint32_t p=0;p<skin.numPartitions;++p) {
        auto& part=skin.partitions[p];
        if ((part.strips && !part.stripLengths) || !part.triangles || !part.buffData || !part.buffData->indexBuffer ||
            !seen.insert(part.buffData->indexBuffer).second) return {};
        count+=part.triangles*3u;
    }
    if (!count || count>3*1024*1024) return {};
    Indices out;
    out.reserve(count);
    for (std::uint32_t p=0;p<skin.numPartitions;++p) {
        auto& part=skin.partitions[p];
        auto indices=graphics::readIndices(part.buffData->indexBuffer,part.triangles,skin.vertexCount,
            {part.stripLengths,part.strips});
        if (indices.empty()) return {};
        out.insert(out.end(),indices.begin(),indices.end());
    }
    return out;
}

std::optional<std::span<const std::int32_t>> lockedNormals(RE::BSGeometry& geometry,const obm::SkinStream& stream)
{
    std::span<const std::int32_t> locked;
    if (auto* extra=geometry.GetExtraData("LOCKEDNORM")) {
        auto* data=::netimmerse_cast<RE::NiIntegersExtraData*>(extra);
        if (!data || data->size>stream.layout().vertices || (data->size && !data->value)) return {};
        locked={data->value,data->size};
    }
    return locked;
}
std::size_t shade(RE::BSGeometry& geometry,const obm::SkinStream& stream,
    obm::Bytes& bytes,const Indices& indices)
{
    if (indices.empty()) return 0;
    const auto locked=lockedNormals(geometry,stream);
    return locked ? stream.rebuild(bytes,indices,*locked) : 0;
}

bool ownedGeometry(RE::Actor& actor, RE::BSGeometry& geometry, const RE::NiSkinInstance& skin, bool retained)
{
    // Never walk a separately borrowed rootParent pointer. Compare it to the
    // actor's current roots and the parent chain of this retained shape.
    if (!localObject(&actor,&geometry)) return false;
    auto* head = actor.GetFaceNodeSkinned();
    if (!localObject(&actor,head)) head=nullptr;
    for (bool first : {false,true}) {
        if (first && !actor.IsPlayerRef()) break;
        auto* scene = actor.Get3D1(first);
        if (!localObject(&actor,scene)) continue;
        EquipmentView biped(actor,first);
        auto* root = biped ? biped->root : nullptr;
        bool bound = skin.rootParent == scene || (root && skin.rootParent == root) ||
            (!first && head && skin.rootParent == head);
        bool attached = false;
        auto* current = static_cast<RE::NiAVObject*>(&geometry);
        for (unsigned depth=0; current && depth<256; ++depth, current=current->parent) {
            if (current == skin.rootParent) bound=true;
            if (current==scene || current==root || (!first && current==head)) { attached=true; break; }
        }
        // Some current skinned containers have no parent in the scene.
        // Require both a live slot and a skin binding for those shapes.
        if (!attached && (!skin.rootParent || !biped.containsDetached(&geometry))) continue;
        if (bound || (skin.rootParent && scene->GetObjectByName("NPC Root [Root]")==skin.rootParent)) return true;
        // Account for the local reference and the current actor's baseline.
        if (!skin.rootParent && skin.GetRefCount()<=(retained ? 3u : 2u)) return true;
    }
    return false;
}

PositionBuffer::PositionBuffer(RE::BSGeometry& shape, const obm::SkinStream& stream)
{
    if (!stream.dynamic()) return;
    auto* tri = shape.AsDynamicTriShape();
    if (!tri || tri->GetTrishapeRuntimeData().vertexCount != stream.layout().vertices)
        throw obm::Error("Dynamic shape vertex count mismatch");
    bytes.resize(stream.dynamicBytes());
    auto& rt = tri->GetDynamicTrishapeRuntimeData();
    RE::BSSpinLockGuard guard(rt.lock);
    if (!rt.dynamicData || rt.dataSize != bytes.size()) throw obm::Error("Dynamic shape has no complete float4 array");
    address = rt.dynamicData;
    std::memcpy(bytes.data(), address, bytes.size());
}

bool PositionBuffer::publish(RE::BSGeometry& shape, std::span<const std::uint8_t> result) const
{
    if (result.size()!=bytes.size()) return false;
    if (bytes.empty()) return true;
    auto* tri=shape.AsDynamicTriShape();
    if (!tri) return false;
    auto& rt=tri->GetDynamicTrishapeRuntimeData();
    RE::BSSpinLockGuard guard(rt.lock);
    if (address!=rt.dynamicData || rt.dataSize!=bytes.size() ||
        std::memcmp(bytes.data(),address,bytes.size())) return false;
    if (std::memcmp(result.data(),bytes.data(),bytes.size())) std::memcpy(address,result.data(),bytes.size());
    return true;
}

void FaceLighting::update(RE::Actor& actor, RE::BSGeometry& shape, bool restore)
{
    auto* shader=visuals::shader::lighting(&shape);
    if (!shader || shader->material->GetFeature()!=RE::BSShaderMaterial::Feature::kFaceGen) return;
    auto skin=shape.GetGeometryRuntimeData().skinInstance;
    auto* renderer=RE::BSGraphics::Renderer::GetSingleton();
    if (!renderer || !skin || !ownedGeometry(actor,shape,*skin)) return;
    CriticalLock renderLock(renderer->GetLock());
    CriticalLock skinLock(skinSection(*skin));
    auto current=skin->skinPartition;
    if (!current) return;
    const auto streams=streamOf(*current,shape.AsDynamicTriShape()!=nullptr);
    const auto& stream=streams.format;
    if (!stream.normals()) return;
    const PositionBuffer positions(shape,stream);
    if (published!=current || dynamicAddress!=positions.address) {
        // A rebuilt FaceGen partition or a new float4 array has a new owner.
        published.reset();
        dynamicAddress=nullptr;
        topology={};
        lighting={};
    }
    if (restore && !published) return;
    const bool reuse=!restore && topology.matches(*current);
    Indices fresh;
    if (!restore && !reuse) {
        topology={};
        fresh=readTopology(*current);
        if (fresh.empty()) return;
    }
    const auto& indices=reuse ? topology.indices() : fresh;
    auto* data=current->partitions[0].buffData->rawVertexData;
    auto joined=stream.join({data,stream.packedBytes()},positions.bytes);
    obm::LightingEdit next;
    if (restore) {
        // Both static and split layouts can be edited by a different owner.
        // Restore only frames whose last published values remain intact.
        if (!stream.restoreLighting(joined,lighting)) return;
    } else {
        const auto before=joined;
        if (!shade(shape,stream,joined,indices) || before==joined) return;
        next=stream.trackLighting(before,joined,lighting);
    }
    DrawCache refreshed;
    if (!fresh.empty()) refreshed=DrawCache::capture(*current,std::move(fresh),graphics::immutableIndices);
    auto parts=stream.split(joined);
    auto copy=privatePartition(current.get(),streams,parts.packed);
    if (skin->skinPartition!=current || shape.GetGeometryRuntimeData().skinInstance!=skin ||
        !positions.publish(shape,parts.positions)) return;
    skin->skinPartition=copy;
    if (!reuse) topology=std::move(refreshed);
    if (!topology.matches(*copy)) topology={};
    published=restore ? RE::NiPointer<RE::NiSkinPartition>{} : copy;
    dynamicAddress=restore ? nullptr : positions.address;
    lighting=std::move(next);
}

} // namespace orm::plugin::body
