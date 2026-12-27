#include "orm/FaceAPI.h"
#include "orm/FaceChannels.h"

namespace orm::face {
namespace {
bool valid(std::string_view name)
{
    return !name.empty() && name.size() <= 255 &&
        std::ranges::none_of(name,[](unsigned char c){return c < 32;});
}
}  // namespace

bool change(MorphValues& values,std::string_view name,float value,bool keepZero)
{
    if (!valid(name) || !(std::abs(value) <= 10000)) return false;
    const auto key=lower(name);
    const auto match=[&](const auto& pair) {return lower(pair.first)==key;};
    if (value==0 && !keepZero) {
        std::erase_if(values,match);
        return true;
    }
    if (values.size()>=8192 && std::ranges::none_of(values,match)) return false;
    // A callback can pass a view into the map itself. Publish the new
    // spelling before removing aliases so the input remains readable.
    auto saved=values.insert_or_assign(std::string(name),value).first;
    std::erase_if(values,[&](const auto& pair) {return &pair!=&*saved && match(pair);});
    return true;
}

void inherit(MorphValues& values,const MorphValues& defaults)
{
    if (defaults.empty()) return;
    if (&values==&defaults) return;
    auto normalized=channels(defaults);
    std::erase_if(values,[&](const auto& entry) {return normalized.contains(lower(entry.first));});
    for (auto it=defaults.rbegin();it!=defaults.rend() && values.size()<8192;++it) {
        if (normalized.erase(lower(it->first)) && it->second!=0) values.insert(*it);
    }
}

float Provider::GetMorphValueByName(RE::TESNPC* npc,const interop::FixedString& name)
try {
    if (npc && valid(name.text)) {
        auto key = lower(name.text);
        const auto values=callbacks_.get(*npc);
        for (auto it=values.rbegin();it!=values.rend();++it)
            if (lower(it->first)==key) return it->second;
    }
    return 0;
} catch (...) {return 0;}

void Provider::SetMorphValue(RE::TESNPC* npc,const interop::FixedString& name,float value)
try {
    if (npc && valid(name.text) && std::abs(value) <= 10000) callbacks_.set(*npc,name.text,value);
} catch (...) {}

void Provider::Revert()
try {callbacks_.reset();} catch (...) {}

}  // namespace orm::face
