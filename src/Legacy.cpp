#include "orm/Preset.h"
#include "orm/FaceChannels.h"
#include <bit>
#include <algorithm>
#include <stdexcept>

namespace orm {
namespace {

class Reader {
    std::string_view bytes;
public:
    explicit Reader(std::string_view input) : bytes(input) {}
    std::uint32_t take(unsigned size)
    {
        if (size > bytes.size()) throw std::invalid_argument("Truncated .slot value");
        std::uint32_t value{};
        for (unsigned i = 0; i < size; ++i) {
            value |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[i])) << (8 * i);
        }
        bytes.remove_prefix(size);
        return value;
    }
    std::uint32_t u8() { return take(1); }
    std::uint32_t u32() { return take(4); }
    float real() { return std::bit_cast<float>(u32()); }
    std::string str()
    {
        const auto len = take(2);
        if (len > 1024 || len > bytes.size()) throw std::invalid_argument("Invalid .slot string");
        auto s = bytes.substr(0, len);
        bytes.remove_prefix(len);
        if (s.ends_with('\0')) s.remove_suffix(1);
        return std::string(s);
    }
    bool done() const { return bytes.empty(); }
};

}  // namespace

Preset parseLegacyPreset(std::string_view bytes)
{
    Reader input(bytes);
    if (input.u32() != 0x45534B53) throw std::invalid_argument("Invalid .slot signature");
    const auto version = input.u32();
    if (version != 2 && version != 3) throw std::invalid_argument("Unsupported .slot version");
    const auto skse = input.u32();
    const auto runtime = input.u32();
    Preset p;
    for (auto n = input.u8(); n; --n) {
        const auto index = input.u8();
        auto name = input.str();
        if (!p.mods.emplace(index, name).second) throw std::invalid_argument("Duplicate .slot plugin");
        p.modNames.push_back(std::move(name));
    }
    for (auto n = input.u8(); n; --n) {
        p.parts.push_back({input.u8(), input.u32(), {}});
    }
    // Older writers collapsed all light mods to the byte FE. One distinct
    // light prefix is recoverable. Multiple prefixes have lost their names.
    if (auto light=p.mods.find(0xFE);light!=p.mods.end()) {
        std::uint32_t prefix{};
        for (const auto& part:p.parts) if ((part.formId>>24)==0xFE) {
            if (prefix && prefix!=(part.formId>>12))
                throw std::invalid_argument("Ambiguous legacy light plugins");
            prefix=part.formId>>12;
        }
        if (prefix) {
            p.mods.emplace(prefix,light->second);
            p.mods.erase(light);
        }
    }
    p.weight = input.real();
    for (auto n = input.u8(); n; --n) {
        const auto part = input.u8();
        p.presets.push_back(part == 255 ? -1 : static_cast<std::int32_t>(part));
    }
    for (auto n = input.u8(); n; --n) p.morphs.push_back(input.real());
    p.hairColor = input.u32() & 0xFFFFFF;
    for (auto n = input.u8(); n; --n) p.tints.push_back({input.u8(), input.u32(), input.str()});
    face::PresetChannels imported;
    for (auto n = input.u8(); n; --n) {
        const auto name = input.str();
        if (!imported.add(p.extra.custom,name,input.real())) throw std::invalid_argument("Duplicate .slot morph");
    }
    if (version == 3) {
        for (auto n = input.u8(); n; --n) {
            const auto index = input.u8();
            if (!p.extra.faceTextures.emplace(index, input.str()).second) throw std::invalid_argument("Duplicate .slot texture");
        }
    }
    if (!input.done()) throw std::invalid_argument("Trailing .slot bytes");
    // Share the same identifier, bounds and resource checks with JSON imports.
    (void)serializePreset(p, runtime, skse);
    return p;
}

namespace {
class Writer {
public:
    std::string bytes;
    void u8(std::size_t v)
    {
        if (v>255) throw std::invalid_argument(".slot index or count exceeds 255");
        bytes.push_back(static_cast<char>(v));
    }
    void u32(std::uint32_t v)
    {
        for (unsigned i=0;i<4;++i) u8((v>>(8*i))&255);
    }
    void real(float v) {u32(std::bit_cast<std::uint32_t>(v));}
    void str(std::string_view s)
    {
        // The legacy consumer reads strings into a zero-filled MAX_PATH buffer.
        if (s.size()>=260 || s.find('\0')!=s.npos) throw std::invalid_argument("Invalid .slot string");
        u8(s.size()&255);
        u8(s.size()>>8);
        bytes.append(s);
    }
};
}  // namespace

std::string serializeLegacyPreset(const Preset& p,std::uint32_t runtime,std::uint32_t skse)
{
    if (!p.weight) throw std::invalid_argument(".slot requires weight");
    // No stable text identifiers in this format. Reserve the full-plugin
    // bytes first, then assign each light plugin a distinct file-local byte.
    // Keep the low 24 bits for readers that retain the old light index.
    std::map<std::uint32_t,std::string> mods;
    std::map<std::string,std::uint32_t> indices;
    for (const auto& part:p.parts) {
        const auto key=formKey(part,p);
        const auto high=part.formId>>24;
        if (!part.formId || high==0xFF || key.plugin.empty() ||
            ((part.formId&0xFFFFFF)!=key.localId && !(high==0xFE && (part.formId&0xFFF)==key.localId)))
            throw std::invalid_argument("Unrepresentable .slot head part");
        if (high==0xFE) continue;
        if ((mods.contains(high) && mods.at(high)!=key.plugin) ||
            (indices.contains(key.plugin) && indices.at(key.plugin)!=high))
            throw std::invalid_argument("Conflicting .slot source");
        mods[high]=key.plugin;
        indices[key.plugin]=high;
    }
    for (const auto& part:p.parts) {
        if ((part.formId>>24)!=0xFE) continue;
        const auto key=formKey(part,p);
        if (indices.contains(key.plugin)) continue;
        std::uint32_t index=1;
        while (mods.contains(index)) ++index;
        if (index>=0xFE) throw std::invalid_argument("Too many .slot plugins");
        mods[index]=key.plugin;
        indices[key.plugin]=index;
    }

    Writer out;
    out.u32(0x45534B53);
    out.u32(3);
    out.u32(skse);
    out.u32(runtime);
    out.u8(mods.size());
    for (const auto& [id,name]:mods) {
        out.u8(id);
        out.str(name);
    }
    out.u8(p.parts.size());
    for (const auto& part:p.parts) {
        out.u8(part.ordinal);
        out.u32((indices.at(formKey(part,p).plugin)<<24)|(part.formId&0xFFFFFF));
    }
    out.real(*p.weight);
    out.u8(p.presets.size());
    for (auto part:p.presets) {
        if (part < -1 || part>=255) throw std::invalid_argument("Invalid .slot preset");
        out.u8(part<0 ? 255 : static_cast<unsigned>(part));
    }
    out.u8(p.morphs.size());
    for (auto value:p.morphs) out.real(value);
    out.u32(p.hairColor.value_or(0)&0xFFFFFF);
    out.u8(p.tints.size());
    for (const auto& tint:p.tints) {
        out.u8(tint.index);
        out.u32(tint.color);
        out.str(tint.texture);
    }
    out.u8(std::ranges::count_if(p.extra.custom,[](const auto& row) {return row.second!=0;}));
    for (const auto& [name,v]:p.extra.custom) if (v!=0) {
        out.str(name);
        out.real(v);
    }
    out.u8(p.extra.faceTextures.size());
    for (const auto& [index,path]:p.extra.faceTextures) {
        out.u8(index);
        out.str(path);
    }
    (void)parseLegacyPreset(out.bytes);
    return std::move(out.bytes);
}

}  // namespace orm
