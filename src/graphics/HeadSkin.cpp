#include "HeadSkin.h"
#include "orm/Sculpt.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <stdexcept>
#include <vector>

namespace orm::head {
namespace {

using namespace nifly;

void check(bool ok,const char* reason)
{
    if (!ok) throw std::invalid_argument(reason);
}

Vec3 xyz(Vector3 p) {return {p.x,p.y,p.z};}

void validate(const MatTransform& transform)
{
    const sculpt::Basis pose{xyz(transform.ApplyTransformToDiff({1,0,0})),
        xyz(transform.ApplyTransformToDiff({0,1,0})),xyz(transform.ApplyTransformToDiff({0,0,1})),
        xyz(transform.translation)};
    check(pose.valid(),"Invalid FaceGen bone transform");
}

struct Influence {
    std::uint16_t bone{};
    float value{};
};
struct Weights {
    std::array<Influence,4> values{};
    unsigned count{};

    void add(std::uint16_t bone,float weight,std::size_t bones)
    {
        check(weight>=0 && weight<=1.001F,"Invalid FaceGen weight");
        if (!weight) return;
        check(count<values.size() && bone<bones,"Invalid FaceGen bone index");
        for (unsigned i=0;i<count;++i) check(values[i].bone!=bone,"Duplicate FaceGen influence");
        values[count++]={bone,weight};
    }
    void validate() const
    {
        float sum=0;
        for (const auto& entry:values) sum+=entry.value;
        check(std::abs(sum-1.F)<=0.002F,"Non-unit FaceGen weights");
    }
    float weight(std::uint16_t bone) const
    {
        for (const auto& entry:values) if (entry.bone==bone) return entry.value;
        return 0;
    }
    bool matches(const Weights& other) const
    {
        const auto agrees=[](const Weights& a,const Weights& b) {
            for (unsigned i=0;i<a.count;++i) {
                const auto& entry=a.values[i];
                // The packed stream has half precision. The local palette
                // and NiSkinData store floats, sometimes in a different order.
                if (std::abs(entry.value-b.weight(entry.bone))>0.001F) return false;
            }
            return true;
        };
        return agrees(*this,other) && agrees(other,*this);
    }
};

float distance(const Vector3& a,const Vector3& b)
{
    const auto x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
    return std::sqrt(x*x+y*y+z*z);
}

void bounds(NiSkinData::BoneData& bone,const BSTriShape& shape,bool rebuild)
{
    Vector3 lo{1.e9F,1.e9F,1.e9F},hi{-1.e9F,-1.e9F,-1.e9F};
    for (const auto& weight:bone.vertexWeights) {
        const auto p=bone.boneTransform.ApplyTransform(shape.vertData[weight.index].vert);
        check(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z),"Invalid bound vertex");
        lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
        hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        if (!rebuild) check(distance(p,bone.bounds.center)<=bone.bounds.radius+0.001F,
            "Skin bound excludes an edited vertex");
    }
    if (rebuild) {
        if (bone.vertexWeights.empty()) {
            bone.bounds={};
            return;
        }
        const Vector3 center{(lo.x+hi.x)*0.5F,(lo.y+hi.y)*0.5F,(lo.z+hi.z)*0.5F};
        bone.bounds=BoundingSphere(center,distance(center,hi)+0.001F);
    }
}

}  // namespace

void validateTree(nifly::NifFile& file)
{
    // CloneShape recursively visits the template's node hierarchy.
    // Reject cycles, ambiguous parents and excessive nesting before cloning.
    std::set<nifly::NiNode*> seen;
    auto walk=[&](auto&& self,nifly::NiNode* node,unsigned depth)->void {
        check(node && depth<=128 && seen.insert(node).second,"Invalid head node tree");
        for (auto& child:node->childRefs) {
            if (auto* next=file.GetHeader().GetBlock<nifly::NiNode>(child)) self(self,next,depth+1);
        }
    };
    walk(walk,file.GetRootNode(),0);
}

void reconcileSkin(nifly::NifFile& file,nifly::NiShape& shape,bool rebuild)
{
    using namespace nifly;
    auto& header=file.GetHeader();
    const auto* tri=dynamic_cast<BSTriShape*>(&shape);
    auto* instance=header.GetBlock<NiSkinInstance>(shape.SkinInstanceRef());
    check(tri && instance && tri->IsSkinned() && tri->vertData.size()==tri->GetNumVertices(),
        "Missing skinned vertex stream");
    auto* data=header.GetBlock(instance->dataRef);
    auto* skin=header.GetBlock(instance->skinPartitionRef);
    const auto bones=instance->boneRefs.GetSize();
    const auto count=tri->vertData.size();
    check(count && count<=65535 && bones && bones<=256 && data && data->bones.size()==bones &&
        data->numBones==bones && skin && !skin->partitions.empty() && skin->partitions.size()<=128 &&
        skin->partitions.size()==skin->numPartitions,"Invalid FaceGen skin counts");
    if (const auto* dismember=dynamic_cast<BSDismemberSkinInstance*>(instance))
        check(dismember->partitions.size()==skin->partitions.size(),"Mismatched FaceGen body parts");
    validate(data->skinTransform);
    std::set<std::string> names;
    for (auto& ref:instance->boneRefs) {
        auto* node=header.GetBlock<NiNode>(ref);
        check(node && !node->name.get().empty() && names.insert(node->name.get()).second,
            "Absent or duplicate FaceGen bone");
    }
    check(names.contains("NPC Head [Head]"),"Missing head bone");
    std::vector<Weights> packed(count),palette(count),sparse(count);
    for (std::size_t i=0;i<count;++i) {
        const auto& vertex=tri->vertData[i];
        for (unsigned j=0;j<4;++j) packed[i].add(vertex.weightBones[j],vertex.weights[j],bones);
        packed[i].validate();
    }

    std::size_t triangles=0;
    std::vector<std::size_t> member(count,0);
    std::size_t partition=0;
    for (const auto& part:skin->partitions) {
        ++partition;
        check(part.numStrips==0 && part.numBones>0 && part.numBones<=80 &&
            part.bones.size()==part.numBones && part.hasVertexMap && part.vertexMap.size()==part.numVertices &&
            part.hasVertexWeights && part.vertexWeights.size()==part.numVertices &&
            part.hasBoneIndices && part.boneIndices.size()==part.numVertices && part.numWeightsPerVertex==4 &&
            part.hasFaces && part.trueTriangles.size()==part.numTriangles,"Incomplete FaceGen partition");
        for (auto index:part.bones) check(index<bones,"Invalid partition bone");
        for (unsigned j=0;j<part.numVertices;++j) {
            const auto v=part.vertexMap[j];
            check(v<count && member[v]!=partition,"Invalid FaceGen vertex map");
            member[v]=partition;
            const auto& idx=part.boneIndices[j];
            const auto& weights=part.vertexWeights[j];
            const std::array ids{idx.i1,idx.i2,idx.i3,idx.i4};
            const std::array factors{weights.w1,weights.w2,weights.w3,weights.w4};
            Weights row;
            for (unsigned k=0;k<4;++k) {
                if (factors[k]==0) continue;
                check(ids[k]<part.bones.size(),"Invalid local FaceGen bone");
                row.add(part.bones[ids[k]],factors[k],bones);
            }
            row.validate();
            check(packed[v].matches(row) && (!palette[v].count || palette[v].matches(row)),
                "Conflicting packed and local FaceGen weights");
            palette[v]=row;
        }
        for (const auto& face:part.trueTriangles) {
            for (auto i:{face.p1,face.p2,face.p3})
                check(i<count && member[i]==partition,"Triangle outside FaceGen partition");
        }
        triangles+=part.numTriangles;
    }
    check(triangles==tri->GetNumTriangles(),"FaceGen triangle count mismatch");

    // Rebuild the optional per-bone list from full precision partition
    // weights agreed by the draw stream. Some shipped heads have stale
    // NiSkinData entries even when both render representations agree.
    if (rebuild) {
        data->hasVertWeights=1;
        for (auto& bone:data->bones) bone.vertexWeights.clear();
        for (std::size_t i=0;i<count;++i) {
            const auto& row=palette[i].count ? palette[i] : packed[i];
            for (const auto& entry:row.values) if (entry.value>0)
                data->bones[entry.bone].vertexWeights.emplace_back(static_cast<std::uint16_t>(i),entry.value);
        }
    }
    for (std::uint16_t i=0;i<bones;++i) {
        auto& bone=data->bones[i];
        validate(bone.boneTransform);
        if (rebuild) bone.numVertices=static_cast<std::uint16_t>(bone.vertexWeights.size());
        check(bone.numVertices==bone.vertexWeights.size(),"Truncated FaceGen bone weights");
        for (auto weight:bone.vertexWeights) {
            check(weight.index<count,"Invalid sparse FaceGen vertex");
            sparse[weight.index].add(i,weight.weight,bones);
        }
        bounds(bone,*tri,rebuild);
    }
    for (std::size_t i=0;i<count;++i) {
        sparse[i].validate();
        check(sparse[i].matches(packed[i]),"Serialized FaceGen weights changed");
    }
}

}  // namespace orm::head
