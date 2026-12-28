#include "orm/HeadFiles.h"
#include "orm/MenuData.h"
#include "orm/Text.h"

#include "NifInput.h"
#include "HeadSkin.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <map>
#include <memory>
#include <numeric>
#include <sstream>
#include <unordered_set>
#include <stdexcept>
#include <unordered_map>

namespace orm::head {
namespace {

using namespace sculpt;
using nifly::NiShape;
using nifly::NifFile;
using nifly::Vector3;
using nifly::MatTransform;
constexpr auto groupName = "BSFaceGenNiNodeSkinned";
constexpr auto headBone = "NPC Head [Head]";

void require(bool ok,const char* reason)
{
    if (!ok) throw std::invalid_argument(reason);
}

using nifio::load;

Vec3 vec(Vector3 p) {return {p.x,p.y,p.z};}
Vector3 point(Vec3 p) {return {p.x,p.y,p.z};}

Basis coordinates(NifFile& file,NiShape* shape)
{
    MatTransform matrix = shape->GetTransformToParent(),global,bone;
    if (file.GetShapeTransformGlobalToSkin(shape,global)) {
        matrix = matrix.ComposeTransforms(global);
        if (file.GetShapeTransformSkinToBone(shape,headBone,bone)) matrix = matrix.ComposeTransforms(bone);
    }
    Basis result{vec(matrix.ApplyTransformToDiff({1,0,0})),vec(matrix.ApplyTransformToDiff({0,1,0})),
        vec(matrix.ApplyTransformToDiff({0,0,1})),vec(matrix.translation)};
    require(result.valid(),"Invalid head transform");
    return result;
}

bool finite(Vec3 p)
{
    return std::abs(p.x) <= 10000 && std::abs(p.y) <= 10000 && std::abs(p.z) <= 10000;
}

// Face order may change when a NIF is partitioned. Vertex identity,
// winding, and the multiplicity of each face must still agree.
std::vector<Triangle> ordered(std::vector<Triangle> faces)
{
    for (auto& t:faces) t=std::min({t,Triangle{t[1],t[2],t[0]},Triangle{t[2],t[0],t[1]}});
    std::ranges::sort(faces);
    return faces;
}

// nifly's clone and conversion helpers select the first stored node.
// Put the declared root there in our private input copy. The library
// remaps child links and skin pointers along with the block permutation.
void prepareRig(NifFile& file)
{
    auto& hdr=file.GetHeader();
    const auto& roots=hdr.GetRootBlockIds();
    require(!file.HasUnknown() && roots.size()==1 && hdr.GetBlock<nifly::NiNode>(roots.front()),
        "Expected a single rigged head root");
    if (const auto index=roots.front()) {
        std::vector<std::uint32_t> order(hdr.GetNumBlocks());
        std::iota(order.begin(),order.end(),0U);
        std::swap(order[0],order[index]);
        hdr.SetBlockOrder(order);
    }
    require(roots.front()==0,"Could not select head root");
    const auto scene=nifio::scene(file,nifio::Roots::all,true);
    std::unordered_set<nifly::NiNode*> reachable;
    std::unordered_map<std::string,unsigned> names;
    for (auto* node:file.GetNodes()) ++names[node->name.get()];
    for (const auto& entry:scene)
        if (auto* node=dynamic_cast<nifly::NiNode*>(entry.object)) reachable.insert(node);
    for (const auto& entry:scene) {
        auto* shape=dynamic_cast<NiShape*>(entry.object);
        if (!shape) continue;
        auto* skin=hdr.GetBlock<nifly::NiSkinInstance>(shape->SkinInstanceRef());
        if (!skin) continue;
        for (const auto& ref:skin->boneRefs) {
            auto* bone=hdr.GetBlock<nifly::NiNode>(ref);
            require(bone && reachable.contains(bone) && names[bone->name.get()]==1,
                "Detached or ambiguous head bone");
        }
    }
}

// Equal vertex and triangle counts don't imply corresponding vertices.
// FaceGen treats a cyclic rotation of a triangle as the same winding.
bool topology(NiShape* shape,const Surface& mesh)
{
    if (!shape || shape->GetNumVertices() != mesh.points.size() ||
        shape->GetNumTriangles() != mesh.triangles.size()) return false;
    std::vector<nifly::Triangle> triangles;
    if (!shape->GetTriangles(triangles) || triangles.size() != mesh.triangles.size()) return false;
    std::vector<Triangle> indexed;
    indexed.reserve(triangles.size());
    for (const auto& t:triangles) indexed.push_back({t.p1,t.p2,t.p3});
    return indexed==mesh.triangles || ordered(std::move(indexed))==ordered(mesh.triangles);
}

// Capture and export must identify the same part. Prefer an exact name,
// then a unique case-insensitive name. Only use geometry as a fallback if
// the template has no such name. An incompatible named shape must block
// a sibling from silently supplying its skin, materials or UVs.
template<class T>
class ShapeChoice {
public:
    explicit ShapeChoice(std::string_view name) : wanted_(name),folded_(lower(name)) {}

    void consider(T* part,std::string_view name,bool compatible)
    {
        const int rank=name==wanted_ ? 3 : lower(name)==folded_ ? 2 : 1;
        if (rank<best_ || (rank==1 && !compatible)) return;
        match_=rank>best_ && compatible ? part : nullptr;
        best_=rank;
    }
    T* get() const {return match_;}
private:
    std::string_view wanted_;
    std::string folded_;
    T* match_{};
    int best_{};
};

NiShape* matching(NifFile& source,const Surface& mesh)
{
    ShapeChoice<NiShape> choice(mesh.name);
    for (auto* candidate:nifio::shapes(source,true))
        choice.consider(candidate,candidate->name.get(),topology(candidate,mesh));
    return choice.get();
}

std::string rigIssue(NifFile& file,NiShape* shape)
{
    auto& hdr = file.GetHeader();
    auto* tri = dynamic_cast<nifly::BSTriShape*>(shape);
    if (!tri || !tri->IsSkinned() || tri->vertData.size() != shape->GetNumVertices())
        return "no skinned SSE triangle stream";
    auto* instance = hdr.GetBlock<nifly::NiSkinInstance>(shape->SkinInstanceRef());
    if (!instance || !instance->boneRefs.GetSize()) return "no skin instance or bones";
    auto* skin = hdr.GetBlock(instance->dataRef);
    auto* skinParts = hdr.GetBlock(instance->skinPartitionRef);
    if (!skin || !skinParts || skinParts->partitions.empty() || skin->bones.size()!=instance->boneRefs.GetSize())
        return "incomplete skin, partition or bone table";
    bool hasHead{};
    for (auto& ref : instance->boneRefs) {
        auto* node = hdr.GetBlock<nifly::NiNode>(ref);
        if (!node || node->name.get().empty()) return "missing or unnamed bone";
        if (node->name.get() == headBone) hasHead=true;
    }
    if (!hasHead) return "no NPC Head [Head] bone";
    std::size_t unweighted{};
    for (const auto& vertex : tri->vertData) {
        float sum{};
        for (std::size_t i=0; i<4; ++i) {
            const auto weight = vertex.weights[i];
            if (!std::isfinite(weight) || weight < 0 || (weight > 0 && vertex.weightBones[i] >= skin->bones.size()))
                return "invalid bone weight or index";
            sum += weight;
        }
        if (sum==0) ++unweighted;
        else if (!(sum >= 0.98F && sum <= 1.02F)) return "bone weights do not sum to one";
    }
    if (unweighted) return std::format("Missing bone weights on {} of {} vertices",unweighted,tri->vertData.size());
    return {};
}

nifly::BSLightingShaderProperty* lighting(NifFile& file,NiShape* shape)
{
    auto* light = dynamic_cast<nifly::BSLightingShaderProperty*>(file.GetShader(shape));
    if (!light || !file.GetHeader().GetBlock(light->TextureSetRef())) return nullptr;
    return light;
}

void properties(NifFile& file,NiShape& shape,nifly::BSLightingShaderProperty& shader,const Material& live)
{
    if (live.opacity) {
        require(*live.opacity>=0 && *live.opacity<=1,"Invalid head opacity");
        shader.alpha=*live.opacity;
    }
    if (live.alpha) {
        auto* block=file.GetAlphaProperty(&shape);
        if (!block) {
            file.AssignAlphaProperty(&shape,std::make_unique<nifly::NiAlphaProperty>());
            block=file.GetAlphaProperty(&shape);
        }
        require(block!=nullptr,"Missing export alpha property");
        block->flags=live.alpha->flags;
        block->threshold=live.alpha->threshold;
    }
    if (live.tint) {
        require(finite(*live.tint),"Invalid hair or skin tint");
        if (shader.GetShaderType()==nifly::BSLSP_HAIRTINT) shader.hairTintColor=point(*live.tint);
        if (shader.GetShaderType()==nifly::BSLSP_SKINTINT) shader.skinTintColor=point(*live.tint);
    }
    if (live.specular) {
        const auto& s=*live.specular;
        require(finite(s.color) && std::isfinite(s.strength) && std::isfinite(s.gloss),
            "Invalid head specular settings");
        shader.specularColor=point(s.color);
        shader.specularStrength=s.strength;
        shader.glossiness=s.gloss;
    }
}

NiShape* copyTemplate(NifFile& file,const Surface& mesh,const Source& lookup,bool preserveBind,Binding binding)
{
    const auto fail=[&](std::string_view reason)->NiShape* {
        if (binding==Binding::requireTemplate)
            throw std::invalid_argument(std::format("Cannot export {} from {}. {}",mesh.name,mesh.model,reason));
        return nullptr;
    };
    if (!lookup || mesh.model.empty()) return fail("missing model path or resource provider");
    auto data = lookup(mesh.model);
    if (!data) return fail("template could not be read");
    NifFile source;
    try {
        load(source,*data);
    } catch (const std::invalid_argument& e) {
        return fail(e.what());
    }
    if (source.HasUnknown()) return fail("unsupported NIF blocks");
    prepareRig(source);
    if (source.GetHeader().GetVersion().IsSK()) {
        try {
            nifio::convertLegacy(source,true);
        } catch (const std::invalid_argument& e) {
            return fail(e.what());
        }
    }
    if (!source.GetHeader().GetVersion().IsSSE()) return fail("unsupported NIF version");
    auto* original = matching(source,mesh);
    if (!original) return fail("ambiguous shape or incompatible indexed triangles");
    if (!lighting(source,original)) return fail("missing head lighting material");
    if (auto issue=rigIssue(source,original); !issue.empty()) return fail(issue);
    auto* dest = file.CloneShape(original,mesh.name,&source);
    require(dest != nullptr,"Could not copy head part");
    if (!preserveBind) {
        const auto* skin=file.GetHeader().GetBlock<nifly::NiSkinInstance>(dest->SkinInstanceRef());
        require(skin!=nullptr,"Missing skin on cloned head part");
        for (std::uint32_t i=0;i<skin->boneRefs.GetSize();++i)
            file.SetShapeTransformSkinToBone(dest,i,MatTransform{});
    }
    // Convert only after selecting the output bind policy. Resetting the
    // transform after conversion would move the exported head.
    const auto basis = coordinates(file,dest);
    std::vector<Vector3> local;
    local.reserve(mesh.points.size());
    for (const auto p : mesh.points) local.push_back(point(basis.inverse(p)));
    file.SetVertsForShape(dest,local);
    return dest;
}

NiShape* rigid(NifFile& file,const Mesh& mesh)
{
    // The editor works in head-local space. When no usable bind pose exists
    // a single head weight at each vertex preserves that space. Both the
    // NiSkinData and the packed SSE vertex weights must agree.
    std::vector<Vector3> positions,normals;
    std::vector<nifly::Triangle> triangles;
    std::vector<nifly::Vector2> uv;
    const auto& surface = mesh.surface;
    for (auto p : surface.points) positions.push_back(point(p));
    for (auto n : mesh.normals) normals.push_back(point(n));
    for (auto t : surface.triangles) triangles.emplace_back(t[0],t[1],t[2]);
    for (auto t : surface.uv) uv.emplace_back(t.u,t.v);
    if (uv.empty()) uv.resize(positions.size());
    require(positions.size() <= 65535 && triangles.size() <= 65535,"Head part exceeds SSE partition limits");
    auto& hdr = file.GetHeader();
    auto part = std::make_unique<nifly::BSDynamicTriShape>();
    auto* dst = part.get();
    part->name.get() = surface.name;
    part->Create(hdr.GetVersion(),&positions,&triangles,&uv,&normals);
    auto light = std::make_unique<nifly::BSLightingShaderProperty>(hdr.GetVersion());
    light->TextureSetRef()->index = hdr.AddBlock(std::make_unique<nifly::BSShaderTextureSet>(hdr.GetVersion()));
    light->shaderFlags1 |= nifly::SLSF1_CAST_SHADOWS | nifly::SLSF1_RECEIVE_SHADOWS;
    if (surface.primary) {
        light->SetShaderType(nifly::BSLSP_FACE);
        light->shaderFlags1 |= nifly::SLSF1_FACEGEN_DETAIL_MAP | nifly::SLSF1_MODEL_SPACE_NORMALS;
        part->SetNormals(false);
        part->SetTangents(false);
    }
    light->SetSkinned(true);
    part->ShaderPropertyRef()->index = hdr.AddBlock(std::move(light));
    file.GetRootNode()->childRefs.AddBlockRef(hdr.AddBlock(std::move(part)));
    file.CreateSkinning(dst);
    auto* bone = file.FindBlockByName<nifly::NiNode>(headBone);
    if (!bone) bone = file.AddNode(headBone,MatTransform{});
    require(bone != nullptr,"Missing head bone");
    std::vector<int> bones{static_cast<int>(file.GetBlockID(bone))};
    file.SetShapeBoneIDList(dst,bones);
    file.SetShapeTransformGlobalToSkin(dst,MatTransform{});
    file.SetShapeTransformSkinToBone(dst,0,MatTransform{});
    std::unordered_map<std::uint16_t,float> weights;
    std::vector<std::uint8_t> indices{0};
    std::vector<float> values{1.F};
    for (std::size_t i=0; i<positions.size(); ++i) {
        auto index = static_cast<std::uint16_t>(i);
        weights.emplace(index,1.F);
        file.SetShapeVertWeights(surface.name,index,indices,values);
    }
    file.SetShapeBoneWeights(surface.name,0,weights);
    dst->UpdateBounds();
    auto bounds = dst->GetBounds();
    file.SetShapeBoneBounds(surface.name,0,bounds);
    file.UpdateSkinPartitions(dst);
    auto* skin = hdr.GetBlock<nifly::BSDismemberSkinInstance>(dst->SkinInstanceRef());
    require(skin && !skin->partitions.empty(),"Missing generated head skin partition");
    for (auto& partition : skin->partitions) partition.partID = surface.primary ? 230 : 30;
    return dst;
}

void hierarchy(NifFile& file,const std::string& name)
{
    using Node=nifly::NiNode;
    auto& hdr=file.GetHeader();
    auto* root=file.GetRootNode();
    require(root!=nullptr,"Missing head root");
    validateTree(file);
    const auto rootID=file.GetBlockID(root);
    auto* group=file.FindBlockByName<Node>(groupName);
    require(group!=root && (!group || file.GetParentNode(group)==root),"Invalid skinned head group");
    const auto groupID=group ? file.GetBlockID(group) : hdr.AddBlock(std::make_unique<Node>());
    require(hdr.GetBlock<Node>(groupID)!=nullptr,"Cannot allocate skinned head group");

    // FaceGen remaps each skin's indexed bones to neutral root children.
    // A template may contain non-identity local poses, helper nodes, extra
    // data and controllers that do not belong to the exported skeleton.
    // Keep the name and flags only. Do not alter per-shape skin-to-bone
    // transforms here. That policy was selected before vertex conversion.
    auto skinned=std::make_unique<Node>();
    skinned->name.get()=groupName;
    skinned->flags=0x0e;
    std::map<std::string,std::uint32_t> bones;
    for (auto* shape:nifio::shapes(file,true)) {
        auto* instance=hdr.GetBlock<nifly::NiSkinInstance>(shape->SkinInstanceRef());
        require(instance && instance->boneRefs.GetSize() && instance->boneRefs.GetSize()<=256,
            "Invalid head skin target");
        instance->targetRef.index=groupID;
        skinned->childRefs.AddBlockRef(file.GetBlockID(shape));
        for (auto& ref:instance->boneRefs) {
            auto* bone=hdr.GetBlock<Node>(ref);
            require(bone && ref.index!=rootID && ref.index!=groupID &&
                !bone->name.get().empty() && bone->name.get()!=groupName,"Invalid FaceGen bone attachment");
            auto [it,inserted]=bones.emplace(bone->name.get(),ref.index);
            if (!inserted && ref.index!=it->second) {
                const auto* first=hdr.GetBlock<Node>(it->second);
                require(first && first->flags==bone->flags,"Conflicting FaceGen bone flags");
                ref.index=it->second;
            }
        }
    }

    // Reuse block IDs so all pointers in the partition and skin tables stay
    // valid. Remove the old parent links before pruning unused branches.
    for (auto* node:file.GetNodes()) node->childRefs.Clear();
    auto fade=std::make_unique<nifly::BSFadeNode>();
    fade->name.get()=name;
    fade->flags=0x0e;
    for (const auto& [boneName,id]:bones) {
        auto node=std::make_unique<Node>();
        node->name.get()=boneName;
        node->flags=hdr.GetBlock<Node>(id)->flags;
        require(hdr.ReplaceBlock(id,std::move(node))==id,"Cannot remap FaceGen bone");
        fade->childRefs.AddBlockRef(id);
    }
    fade->childRefs.AddBlockRef(groupID);
    require(hdr.ReplaceBlock(groupID,std::move(skinned))==groupID &&
            hdr.ReplaceBlock(rootID,std::move(fade))==rootID,"Cannot remap FaceGen hierarchy");
    file.DeleteUnreferencedBlocks();
    require(file.GetNodes().size()==bones.size()+2,"Unexpected dependencies on template skeleton nodes");
}

// The stock EyesChild NIF contains four literal bytes in its normal slot.
// nifly prepends a texture directory to relative strings while loading.
// Preserve this exact marker only in the input eye shader's normal slot.
// It is never used for resource reads or accepted as a supplied file path.
constexpr std::string_view eyeNormal="\x08NOR";
bool eyeMarker(const nifly::BSLightingShaderProperty& shader,unsigned slot,std::string_view path)
{
    return slot==1 && shader.GetShaderType()==nifly::BSLSP_EYE &&
        (path==eyeNormal || path=="textures\\\x08NOR");
}

std::string save(NifFile& file,std::string_view tint)
{
    validateTree(file);
    for (auto* shape:file.GetShapes()) {
        reconcileSkin(file,*shape,true);
        if (auto* shader=lighting(file,shape)) {
            std::string path;
            file.GetTextureSlot(shape,path,1);
            if (eyeMarker(*shader,1,path)) {
                path=eyeNormal;
                file.SetTextureSlot(shape,path,1);
            }
        }
    }
    std::ostringstream output{std::ios::binary};
    require(file.Save(output) == 0 && output.good(),"Could not save NIF");
    auto bytes = std::move(output).str();
    NifFile verified;
    require(load(verified,bytes)==bytes.size(),"Unexpected trailing bytes in FaceGen export");
    validateTree(verified);
    auto* root = verified.GetRootNode();
    auto* group = verified.FindBlockByName<nifly::NiNode>(groupName);
    require(dynamic_cast<nifly::BSFadeNode*>(root) && group && verified.GetParentNode(group)==root,
        "Export lost the FaceGen scene hierarchy");
    bool face{};
    for (auto* shape : verified.GetShapes()) {
        require(rigIssue(verified,shape).empty(),"Missing head skin or weights");
        reconcileSkin(verified,*shape,false);
        auto* instance = verified.GetHeader().GetBlock<nifly::NiSkinInstance>(shape->SkinInstanceRef());
        require(instance->targetRef.index==verified.GetBlockID(group) && verified.GetParentNode(shape)==group,
            "Export lost the skin target");
        auto* shader = lighting(verified,shape);
        require(shader && (shader->shaderFlags1 & nifly::SLSF1_SKINNED),"Missing skinned shader");
        for (unsigned i=0;i<9;++i) {
            std::string path;
            verified.GetTextureSlot(shape,path,i);
            require(menu::texture(path) || eyeMarker(*shader,i,path),"Invalid head texture path");
        }
        if (tint.empty()) continue;
        std::string path;
        verified.GetTextureSlot(shape,path,0);
        require(!path.empty() && menu::texture(path),"Missing or invalid head diffuse texture");
        if (shader->GetShaderType() != nifly::BSLSP_FACE) continue;
        face=true;
        verified.GetTextureSlot(shape,path,1);
        require(!path.empty() && menu::texture(path),"Missing or invalid face normal texture");
        verified.GetTextureSlot(shape,path,6);
        require(lower(path)==lower(tint),"Export lost the face tint");
    }
    require(tint.empty() || face,"Export has no FaceGen material");
    return bytes;
}

}  // namespace

namespace {

Imported decode(std::string_view bytes,bool importing)
{
    NifFile file;
    load(file,bytes);
    std::vector<NiShape*> candidates;
    const auto scene=nifio::scene(file,importing ? nifio::Roots::first : nifio::Roots::all,true);
    const bool grouped=importing && std::ranges::any_of(scene,[](const auto& entry) {
        return dynamic_cast<nifly::NiNode*>(entry.object) && entry.object->name.get()==groupName;
    });
    for (const auto& entry:scene) {
        auto* shape=dynamic_cast<NiShape*>(entry.object);
        if (grouped) {
            // The movie counts every visited child of a named group,
            // including helper nodes. Empty references are not visited.
            if (entry.parent && entry.parent->name.get()==groupName) candidates.push_back(shape);
        } else if (shape) candidates.push_back(shape);
    }
    Imported parts;
    std::size_t vertices{},faces{};
    for (Index index=0;index<candidates.size();++index) {
        auto* shape=candidates[index];
        if (!shape || !shape->GetNumVertices() || !shape->GetNumTriangles()) continue;
        vertices += shape->GetNumVertices();
        faces += shape->GetNumTriangles();
        require(parts.size() < Editor::maxMeshes && vertices <= Editor::maxPoints && faces <= Editor::maxTriangles &&
            shape->GetNumVertices() <= 65535,"Head geometry exceeds limits");
        Surface part;
        part.shaderlessTemplate=file.GetShader(shape)==nullptr;
        part.name = shape->name.get();
        if (part.name.empty()) part.name = "Head part "+std::to_string(parts.size()+1);
        require(part.name.size() <= 1024 && !part.name.contains('\0'),"Invalid head part name");
        part.basis = coordinates(file,shape);
        std::vector<Vector3> positions;
        require(file.GetVertsForShape(shape,positions) && positions.size() == shape->GetNumVertices(),
            "Missing head positions");
        for (auto p : positions) {
            auto v = part.basis.transform(vec(p));
            require(finite(v),"Invalid head position");
            part.points.push_back(v);
        }
        std::vector<nifly::Triangle> triangles;
        require(shape->GetTriangles(triangles) && triangles.size() == shape->GetNumTriangles(),"Missing head triangles");
        for (const auto t : triangles) {
            require(t.p1 < positions.size() && t.p2 < positions.size() && t.p3 < positions.size(),"Invalid triangle");
            part.triangles.push_back({t.p1,t.p2,t.p3});
        }
        std::vector<nifly::Vector2> uv;
        if (file.GetUvsForShape(shape,uv) && uv.size() == positions.size()) {
            for (auto t : uv) {
                require(std::isfinite(t.u) && std::isfinite(t.v),"Invalid head UV");
                part.uv.push_back({t.u,t.v});
            }
        }
        parts.emplace(index,std::move(part));
    }
    require(!parts.empty(),"No head meshes found");
    return parts;
}

}  // namespace

std::vector<sculpt::Surface> read(std::string_view bytes)
{
    std::vector<Surface> result;
    for (auto& [_,surface]:decode(bytes,false)) result.push_back(std::move(surface));
    return result;
}

Imported readImport(std::string_view bytes) {return decode(bytes,true);}

bool compatible(const Surface& target,const Surface& incoming)
{
    return !target.points.empty() && target.points.size()==incoming.points.size() &&
        !target.triangles.empty() && target.triangles.size()==incoming.triangles.size() &&
        (target.triangles==incoming.triangles || ordered(target.triangles)==ordered(incoming.triangles));
}

// The face and eyes are separate FaceGen parts. A face-only conversion can
// relocate both sockets while leaving the old eye geometry behind. Test the
// current geometry in shared head space, without relying on filenames, a
// companion preset, or a particular vertex order across different parts.
static bool splitEyes(const Mesh& face,const Mesh& eyes,const Surface* newFace,const Surface* newEyes)
{
    if (bool(newFace)==bool(newEyes)) return false;
    const auto distance2=[](Vec3 a,Vec3 b) {
        const float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
        return x*x+y*y+z*z;
    };
    // Stock and high-poly heads have close contacts with the open edges
    // of the eye mesh. A few coincident points on a custom part do not
    // establish this relationship. Bound work for unusual dense meshes.
    constexpr float contact=0.02F, gap=0.2F;
    if (face.surface.points.size()*std::ranges::count(eyes.boundary,1)>16'000'000) return false;
    std::array<unsigned,2> linked{},separated{};
    std::vector<bool> used(face.surface.points.size());
    for (std::size_t i=0;i<eyes.boundary.size();++i) {
        if (!eyes.boundary[i]) continue;
        const auto eye=eyes.surface.points[i];
        auto best=contact*contact;
        std::size_t index=used.size();
        for (std::size_t j=0;j<used.size();++j) {
            const auto d=distance2(eye,face.surface.points[j]);
            if (d<best) {best=d;index=j;}
        }
        if (index==used.size() || used[index]) continue;
        used[index]=true;
        const auto side=face.plane.distance(eye)<0 ? 0 : 1;
        ++linked[side];
        const auto lid=newFace && !face.masked[index] ? newFace->points[index] : face.surface.points[index];
        const auto ball=newEyes && !eyes.masked[i] ? newEyes->points[i] : eye;
        if (distance2(lid,ball)>gap*gap) ++separated[side];
    }
    // Reject only a substantial split on both sides. Single-corner edits
    // and paired imports retain the exact coordinates chosen by the user.
    for (int side:{0,1})
        if (separated[side]<4 || separated[side]*2<=linked[side]) return false;
    return true;
}

std::expected<std::vector<sculpt::Action>,ImportError> applyImport(Editor& editor,const Imported& parts,
    std::span<const int> selection,std::optional<Index> eyes)
{
    const auto invalid=std::unexpected(ImportError::incompatible);
    if (selection.size()>Editor::maxMeshes) return invalid;
    const auto n=std::min(selection.size(),editor.meshes().size());
    std::array<const Surface*,Editor::maxMeshes> incoming{};
    for (Index i=0;i<n;++i) {
        if (selection[i]==-1) continue;
        if (selection[i]<0) return invalid;
        const auto it=parts.find(static_cast<Index>(selection[i]));
        if (it==parts.end() || !editor.canImport(i,it->second.points) ||
            !compatible(editor.meshes()[i].surface,it->second)) return invalid;
        incoming[i]=&it->second;
    }
    if (eyes && *eyes<editor.meshes().size()) {
        for (Index i=0;i<editor.meshes().size();++i) {
            const auto& mesh=editor.meshes()[i];
            if (mesh.surface.primary && splitEyes(mesh,editor.meshes()[*eyes],incoming[i],incoming[*eyes]))
                return std::unexpected(ImportError::splitEyes);
        }
    }
    std::vector<Action> changes;
    changes.reserve(n);
    for (Index i=0;i<n;++i) {
        if (!incoming[i]) continue;
        if (auto a=editor.importMesh(i,incoming[i]->points)) changes.push_back(*a);
    }
    return changes;
}

std::optional<sculpt::Surface> capture(std::string_view nif,std::string_view name,
    std::size_t vertices,std::span<const Vec3> neutral)
{
    if (!neutral.empty() && vertices && vertices != neutral.size()) return {};
    if (!vertices) vertices = neutral.size();
    auto models = read(nif);
    ShapeChoice<Surface> choice(name);
    for (auto& part:models)
        choice.consider(&part,part.name,!vertices || part.points.size()==vertices);
    auto* match=choice.get();
    if (!match) return {};
    // Keep the template for mirror pairing before applying character-specific
    // face morphs. Both sets of positions use this shape's NIF transform.
    if (!neutral.empty()) match->mirrorReference=match->points;
    for (std::size_t i=0; i<neutral.size(); ++i) {
        const auto p = match->basis.transform(neutral[i]);
        if (!finite(p)) return {};
        match->points[i] = p;
    }
    if (!name.empty()) match->name = name;
    return std::move(*match);
}

std::string encode(const sculpt::Editor& editor,std::span<const Textures> materials,const Source& lookup,
    std::string_view tint,bool exportSkinToBone,Binding binding,std::span<const Material> live)
{
    require(!editor.meshes().empty(),"No head to export");
    require(menu::texture(tint),"Invalid tint path");
    NifFile file;
    file.Create(nifly::NiVersion::getSSE());
    file.GetHeader().SetRootBlockIds({0});
    std::size_t index{};
    for (const auto& mesh : editor.meshes()) {
        const auto& shape = mesh.surface;
        require(!shape.name.empty() && shape.name.size() <= 1024 && !shape.name.contains('\0') &&
            !file.FindBlockByName<NiShape>(shape.name),"Missing or duplicate head part name");
        auto* dst = copyTemplate(file,shape,lookup,exportSkinToBone,binding);
        if (!dst) {
            require(binding==Binding::allowRigid,"Head export requires a valid rigged template");
            dst=rigid(file,mesh);
        }
        require(dst && dst->GetNumVertices() == shape.points.size(),"Missing exported vertices");
        auto* shader = lighting(file,dst);
        require(shader != nullptr,"Missing lighting property");
        shader->SetSkinned(true);
        if (index<live.size()) properties(file,*dst,*shader,live[index]);
        if (index < materials.size()) {
            const auto& textures = materials[index];
            for (unsigned i=0; i<textures.size(); ++i) {
                auto path = textures[i];
                if (path.empty() || !menu::texture(path)) continue;
                file.SetTextureSlot(dst,path,i);
            }
        }
        if (!tint.empty() && shader->GetShaderType()==nifly::BSLSP_FACE) {
            std::string path(tint);
            file.SetTextureSlot(dst,path,6);
        }
        dst->UpdateBounds();
        if (dst->HasNormals()) {
            file.CalcNormalsForShape(dst);
            if (dst->HasTangents()) file.CalcTangentsForShape(dst);
        }
        ++index;
    }
    hierarchy(file,"Head.NIF");
    const auto bytes = save(file,tint);
    // Round trip before the staged pair can replace a player's export.
    const auto verified = read(bytes);
    require(verified.size() == editor.meshes().size(),"Exported head part count changed");
    for (const auto& mesh : editor.meshes()) {
        const auto& expected = mesh.surface;
        auto it = std::ranges::find(verified,expected.name,&Surface::name);
        require(it != verified.end() && it->points.size() == expected.points.size(),"Exported head identity changed");
        for (std::size_t i=0; i<expected.points.size(); ++i) {
            const auto a = it->points[i], b = expected.points[i];
            require(std::abs(a.x-b.x) <= 0.001F && std::abs(a.y-b.y) <= 0.001F && std::abs(a.z-b.z) <= 0.001F,
                "Exported head vertex changed");
        }
    }
    return bytes;
}

std::string forNPC(std::string_view nif,std::string_view tint,std::uint32_t localId)
{
    require(localId && localId<=0xffffff && !tint.empty() && menu::texture(tint),"Invalid NPC face identity");
    const auto parts = read(nif);
    NifFile file;
    load(file,nif);
    prepareRig(file);
    require(!file.HasUnknown() && file.GetHeader().GetVersion().IsSSE() && file.GetShapes().size()==parts.size(),
        "NPC FaceGen requires complete SSE geometry");
    for (auto* shape : file.GetShapes()) {
        auto* shader = lighting(file,shape);
        require(shader && rigIssue(file,shape).empty(),"Unrigged NPC head or missing material");
        if (shader->GetShaderType() != nifly::BSLSP_FACE) continue;
        std::string path(tint);
        file.SetTextureSlot(shape,path,6);
    }
    hierarchy(file,std::format("{:08X}.NIF",localId));
    const auto result = save(file,tint);
    const auto verified = read(result);
    require(verified.size()==parts.size(),"NPC face part count changed");
    for (const auto& part : parts) {
        auto match = std::ranges::find(verified,part.name,&Surface::name);
        require(match!=verified.end() && match->points==part.points && match->triangles==part.triangles,
            "NPC face geometry changed during setup");
    }
    return result;
}

}  // namespace orm::head
