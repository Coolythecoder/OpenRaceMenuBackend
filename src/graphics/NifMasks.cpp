#include "orm/NifMasks.h"
#include "NifInput.h"
#include <ExtraData.hpp>

namespace orm::dyes {

Masks inspectMasks(std::string_view bytes)
{
    Masks result;
    if (!bytes.contains("MASKT")) return result;
    nifly::NifFile file;
    nifio::load(file,bytes);
    auto& header = file.GetHeader();
    for (auto* shape : nifio::shapes(file)) {
        if (!shape) continue;
        nifly::NiStringsExtraData* paths{};
        nifly::NiIntegersExtraData* colors{};
        nifly::NiFloatsExtraData* alphas{};
        for (auto& ref : shape->extraDataRefs) {
            auto* data = header.GetBlock<nifly::NiExtraData>(ref);
            if (!data) continue;
            auto& name = data->name.get();
            if (name == "MASKT") paths = header.GetBlock<nifly::NiStringsExtraData>(ref);
            else if (name == "MASKC") colors = header.GetBlock<nifly::NiIntegersExtraData>(ref);
            else if (name == "MASKA") alphas = header.GetBlock<nifly::NiFloatsExtraData>(ref);
        }
        if (!paths || paths->stringsData.size()>128) continue;
        for (unsigned i=0; i<paths->stringsData.size(); ++i) {
            std::optional<ID> color;
            std::optional<float> alpha;
            if (colors && i<colors->integersData.size()) color = colors->integersData[i];
            if (alphas && i<alphas->floatsData.size()) alpha = alphas->floatsData[i];
            auto layer = embedded(static_cast<int>(i),paths->stringsData[i].get(),color,alpha);
            if (layer) result.try_emplace(std::pair{0,layer->index},std::move(*layer));
        }
    }
    return result;
}

}  // namespace orm::dyes
