#include "orm/SkeletonFile.h"
#include "orm/Text.h"

#include "NifInput.h"

namespace orm::skeleton {
Rig readRig(std::string_view bytes)
{
    if (bytes.empty() || bytes.size()>32U*1024*1024) throw std::invalid_argument("Invalid skeleton template size");
    nifly::NifFile file;
    nifio::load(file,bytes,65536);
    Rig rig;
    auto add=[&](nifly::NiAVObject* object) {
        if (!object || object->name.get().empty() || object->name.get().size()>1024) return;
        auto& t=object->transform;
        Local value;
        value.scale=t.scale;
        if (!(std::abs(value.scale)<=10000)) return;
        for (int i=0;i<3;++i) {
            if (!(std::abs(t.translation[i])<=1000000)) return;
            for (int j=0;j<3;++j) {
                if (!(std::abs(t.rotation[i][j])<=10000)) return;
                value.rotation[3*i+j]=t.rotation[i][j];
            }
        }
        value.position={t.translation.x,t.translation.y,t.translation.z};
        if (rig.size()>=32768) throw std::length_error("Skeleton node limit exceeded");
        rig.insert_or_assign(lower(object->name.get()),value);
    };
    // NiTransform visits every declared root. A later reachable name
    // replaces an earlier one in the cache, including on a second root.
    for (const auto& entry:nifio::scene(file)) add(entry.object);
    return rig;
}
} // namespace orm::skeleton
