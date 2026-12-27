// SPDX-License-Identifier: GPL-3.0-or-later
#include "NifInput.h"

#include <unordered_set>

namespace orm::nifio {

void convertLegacy(nifly::NifFile& file,bool headParts)
{
    using namespace nifly;
    auto& header=file.GetHeader();
    if (!header.GetVersion().IsSK() || file.HasUnknown())
        throw std::invalid_argument("Unsupported LE conversion input");

    // OptimizeFor visits *all* stored shapes, including helpers outside
    // the scene. It rewrites partitions in place and indexes a body-part
    // record and a skin partition by the same ordinal in both directions.
    // Check the entire document before allowing the first rewrite.
    std::unordered_set<NiSkinPartition*> seen;
    for (auto* shape:file.GetShapes()) {
        auto* data=header.GetBlock<NiGeometryData>(shape->DataRef());
        if (!data) continue;
        const auto n=data->vertices.size();
        if (n!=data->GetNumVertices() || (!data->vertexColors.empty() && data->vertexColors.size()!=n) ||
            (!data->normals.empty() && data->normals.size()!=n) ||
            (!data->uvSets.empty() && data->uvSets.front().size()!=n))
            throw std::invalid_argument("Incomplete LE vertex arrays");
        std::vector<Triangle> triangles;
        data->GetTriangles(triangles);
        for (auto t:triangles)
            if (t.p1>=n || t.p2>=n || t.p3>=n)
                throw std::invalid_argument("Invalid LE triangle");
        auto* skin=header.GetBlock<NiSkinInstance>(shape->SkinInstanceRef());
        if (!skin) continue;
        auto* parts=header.GetBlock(skin->skinPartitionRef);
        if (!parts || !parts->numPartitions || parts->numPartitions!=parts->partitions.size() ||
            !seen.insert(parts).second)
            throw std::invalid_argument("Incomplete or shared LE skin partitions");
        auto* slots=dynamic_cast<BSDismemberSkinInstance*>(skin);
        if (slots && slots->partitions.size()!=parts->numPartitions)
            throw std::invalid_argument("Mismatched LE body parts and skin partitions");
        for (const auto& part:parts->partitions) {
            if (part.vertexMap.size()!=part.numVertices || part.bones.size()!=part.numBones ||
                (part.hasVertexWeights && part.vertexWeights.size()!=part.numVertices) ||
                (part.hasBoneIndices && part.boneIndices.size()!=part.numVertices))
                throw std::invalid_argument("Incomplete LE partition arrays");
            for (auto v:part.vertexMap)
                if (v>=n) throw std::invalid_argument("Invalid LE vertex map");
            for (auto t:part.triangles)
                if (t.p1>=part.numVertices || t.p2>=part.numVertices || t.p3>=part.numVertices)
                    throw std::invalid_argument("Invalid LE partition triangle");
            for (const auto& strip:part.strips)
                for (auto index:strip)
                    if (index>=part.numVertices) throw std::invalid_argument("Invalid LE partition strip");
        }
    }
    OptOptions options;
    options.targetVersion=NiVersion::getSSE();
    options.headParts=headParts;
    options.removeParallax=false;
    if (file.OptimizeFor(options).versionMismatch)
        throw std::invalid_argument("LE template conversion failed");
}

} // namespace orm::nifio
