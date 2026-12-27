// SPDX-License-Identifier: GPL-3.0-or-later
#include "obm/Core.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <future>
#include <limits>
#include <mutex>
#include <set>
#include <tuple>

namespace obm {
namespace {
class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {
        if (bytes.size() > Limits::fileBytes) throw Error("Input exceeds 128 MiB limit");
    }
    std::size_t remaining() const noexcept { return bytes_.size()-offset_; }
    std::span<const std::uint8_t> take(std::size_t n) {
        if (n > remaining()) throw Error("Truncated input at byte " + std::to_string(offset_));
        auto s=bytes_.subspan(offset_,n); offset_+=n; return s;
    }
    std::uint8_t u8() { return take(1)[0]; }
    std::uint16_t u16() { auto s=take(2); return static_cast<std::uint16_t>(s[0] | (std::uint16_t(s[1])<<8)); }
    std::int16_t i16() { return std::bit_cast<std::int16_t>(u16()); }
    std::uint32_t u32() { auto s=take(4); return std::uint32_t(s[0])|(std::uint32_t(s[1])<<8)|(std::uint32_t(s[2])<<16)|(std::uint32_t(s[3])<<24); }
    float f32() { auto f=std::bit_cast<float>(u32()); if (!std::isfinite(f)) throw Error("Non-finite float in input"); return f; }
    std::string name() {
        const auto n=u8(); if (!n) throw Error("Empty name in input");
        auto s=take(n); std::string result(s.begin(),s.end());
        if (result.find('\0') != std::string::npos) throw Error("Embedded NUL in name");
        return result;
    }
private:
    std::span<const std::uint8_t> bytes_; std::size_t offset_{};
};
void put32(Bytes& b,std::uint32_t v) { for (unsigned n=0;n<32;n+=8) b.push_back(static_cast<std::uint8_t>(v>>n)); }
void putName(Bytes& b,std::string_view s) {
    if (s.empty() || s.size()>255 || s.find('\0')!=s.npos) throw Error("Invalid name");
    b.push_back(static_cast<std::uint8_t>(s.size())); b.insert(b.end(),s.begin(),s.end());
}
void validateName(FormID actor,std::string_view morph)
{
    if (!actor || morph.empty() || morph.size()>Limits::stringBytes || morph.contains('\0'))
        throw Error("Invalid body morph name");
}
void validateValue(FormID actor,std::string_view morph,std::string_view key,float value) {
    if (!actor || morph.empty() || key.empty() || morph.size()>255 || key.size()>255 ||
        morph.find('\0')!=morph.npos || key.find('\0')!=key.npos || !std::isfinite(value))
        throw Error("Invalid morph value or key");
}
float checked(float v) { if (!std::isfinite(v)) throw Error("Morph arithmetic overflow"); return v; }
float merged(const Keys& keys,Merge mode) {
    if(keys.empty()) return 0;
    float value{};
    for(const auto& [key,weight] : keys) {
        // BodyMorphInterface::Impl_GetBodyMorphs treats equal and negative
        // values as contributions, including the first negative weight.
        value=(mode==Merge::legacy && weight>value) ? weight : value+weight;
    }
    if(mode==Merge::average) value/=static_cast<float>(keys.size());
    return checked(value);
}
float readFloat(const std::uint8_t* p) { float f; std::memcpy(&f,p,4); return f; }
void writeFloat(std::uint8_t* p,float f) { f=checked(f); std::memcpy(p,&f,4); }
std::uint16_t readHalf(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0]|(std::uint16_t(p[1])<<8)); }
void writeHalf(std::uint8_t* p,float f) { auto h=floatToHalf(f); p[0]=static_cast<std::uint8_t>(h); p[1]=static_cast<std::uint8_t>(h>>8); }
}

namespace {
unsigned char folded(unsigned char c) {return c>='A' && c<='Z' ? static_cast<unsigned char>(c+32) : c;}
}
bool NameLess::operator()(std::string_view a,std::string_view b) const noexcept {
    return std::ranges::lexicographical_compare(a,b,std::ranges::less{},folded,folded);
}
bool NameEqual::operator()(std::string_view a,std::string_view b) const noexcept {
    return std::ranges::equal(a,b,std::ranges::equal_to{},folded,folded);
}
std::size_t NameHash::operator()(std::string_view name) const noexcept {
    // Same folded FNV-1a string identity as the pinned StringTable.
    std::uint64_t hash=14695981039346656037ULL;
    for (unsigned char c:name) hash=(hash^folded(c))*1099511628211ULL;
    return static_cast<std::size_t>(hash);
}
// Copying the STL table directly can change mode 2 by reversing the
// iteration order. Reconstruct it just as a save reload would.
Keys::Keys(const Keys& other) : inserted_(other.inserted_) {
    for (const auto& item:inserted_) weights_.emplace(item.key,other.weights_.at(item.key));
}
Keys& Keys::operator=(const Keys& other) {
    if (this!=&other) *this=Keys(other);
    return *this;
}
Keys::Keys(std::initializer_list<Table::value_type> values) {
    for (const auto& [key,weight]:values) emplace(key,weight);
}
std::pair<Keys::Table::iterator,bool> Keys::emplace(const std::string& key,float value,std::string_view original) {
    auto result=weights_.try_emplace(key,value);
    if (result.second) {
        try {inserted_.push_back({key,std::string(original)});}
        catch (...) {weights_.erase(result.first);throw;}
    }
    return result;
}
void Keys::erase(Table::iterator pos) {
    if (weights_.size()>2) {
        Keys next;
        for (const auto& item:inserted_)
            if (item.key!=pos->first) next.emplace(item.key,weights_.at(item.key),item.original);
        *this=std::move(next);
    } else {
        std::erase_if(inserted_,[&](const auto& item){return item.key==pos->first;});
        weights_.erase(pos);
    }
}

TriFile readTri(std::span<const std::uint8_t> bytes) {
    Reader r(bytes); const auto magic=r.take(4);
    const bool packed=std::equal(magic.begin(),magic.end(),"PIRT");
    if (!packed && !std::equal(magic.begin(),magic.end(),"\0IRT"))
        throw Error("Expected packed (PIRT) or legacy uncompressed body TRI; face/big-endian TRI is unsupported");
    TriFile file; file.sourceBytes=bytes.size();
    std::size_t totalDeltas=0, totalMorphs=0;
    auto section=[&](bool isUV,std::uint32_t count) {
        if (count>Limits::shapes) throw Error("Excessive TRI shape count");
        std::set<std::string> seenShapes;
        for (std::uint32_t si=0;si<count;++si) {
            auto shapeName=r.name();
            if (!seenShapes.insert(shapeName).second) throw Error("Duplicate shape in TRI section");
            auto& shape=file.shapes[shapeName];
            if (file.shapes.size()>Limits::shapes) throw Error("Too many combined shapes");
            // Legacy size words are ignored by BodySlide/RaceMenu readers too.
            // Counts and remaining input, never these words, bound every read/allocation.
            // https://github.com/ousnius/BodySlide-and-Outfit-Studio/blob/23116f4239d939d273c1f9a95e543c3e3a15f8df/src/files/TriFile.cpp#L7-L95
            if (!packed) (void)r.u32();
            const auto countMorphs=packed?std::uint32_t(r.u16()):r.u32();
            totalMorphs+=countMorphs;
            if (countMorphs>Limits::morphsPerShape || totalMorphs>Limits::totalMorphs)
                throw Error("Excessive TRI morph count");
            for (std::uint32_t mi=0;mi<countMorphs;++mi) {
                auto morph=r.name();
                if (!packed) (void)r.u32();
                const float scale=packed?r.f32():1.0f;
                const auto countDeltas=packed?std::uint32_t(r.u16()):r.u32();
                if (countDeltas>std::numeric_limits<std::uint16_t>::max())
                    throw Error("TRI morph exceeds supported vertex count");
                totalDeltas+=countDeltas;
                if (totalDeltas>Limits::decodedDeltas) throw Error("Excessive decoded TRI data");
                const auto deltaBytes=packed?(isUV?6u:8u):16u;
                if (countDeltas>r.remaining()/deltaBytes) throw Error("Truncated TRI delta block");
                std::set<std::uint16_t> indices;
                if (!isUV) {
                    auto [it,inserted]=shape.position.emplace(std::move(morph),std::vector<Delta>{});
                    if (!inserted) throw Error("Duplicate position morph");
                    it->second.reserve(countDeltas);
                    for (std::uint32_t di=0;di<countDeltas;++di) {
                        const auto index=packed?std::uint32_t(r.u16()):r.u32();
                        if (index>std::numeric_limits<std::uint16_t>::max())
                            throw Error("TRI vertex index exceeds supported range");
                        Delta d; d.index=static_cast<std::uint16_t>(index);
                        if (!indices.insert(d.index).second) throw Error("Duplicate sparse vertex index");
                        if (packed) {
                            d.value.x=checked(float(r.i16())*scale);
                            d.value.y=checked(float(r.i16())*scale);
                            d.value.z=checked(float(r.i16())*scale);
                        } else {
                            d.value.x=r.f32(); d.value.y=r.f32(); d.value.z=r.f32();
                        }
                        it->second.push_back(d);
                    }
                } else {
                    auto [it,inserted]=shape.uv.emplace(std::move(morph),std::vector<UVDelta>{});
                    if (!inserted) throw Error("Duplicate UV morph");
                    it->second.reserve(countDeltas);
                    for (std::uint32_t di=0;di<countDeltas;++di) {
                        UVDelta d; d.index=r.u16();
                        if (!indices.insert(d.index).second) throw Error("Duplicate sparse UV index");
                        d.value.u=checked(float(r.i16())*scale); d.value.v=checked(float(r.i16())*scale);
                        it->second.push_back(d);
                    }
                }
            }
        }
    };
    section(false,packed?std::uint32_t(r.u16()):r.u32());
    // Older packed writers omit the UV section entirely; newer writers include a u16 count.
    if (packed && r.remaining()) section(true,r.u16());
    if (r.remaining()) throw Error("Trailing bytes after TRI sections");
    return file;
}

const Shape* selectShape(const TriFile& file, std::string_view runtimeName, bool isGeometryRoot) noexcept {
    if (const auto found=file.shapes.find(runtimeName); found!=file.shapes.end()) return &found->second;
    if (isGeometryRoot && file.shapes.size()==1) return &file.shapes.begin()->second;
    // The engine and BodySlide can preserve different casing for a shape.
    // Do not let iteration order choose between two differently cased keys.
    const auto fold=[](char c) {return (c>='A' && c<='Z') ? static_cast<char>(c+('a'-'A')) : c;};
    const Shape* match{};
    for(const auto& [name,shape]:file.shapes) {
        if (name.size()!=runtimeName.size() ||
            !std::ranges::equal(name,runtimeName,std::ranges::equal_to{},fold,fold)) continue;
        if (match) return nullptr;
        match=&shape;
    }
    return match;
}

std::string normalizeTriPath(std::string_view source) {
    if (source.empty() || source.size()>1024 || source.find('\0')!=source.npos) throw Error("Invalid BODYTRI path");
    std::string s(source); std::replace(s.begin(),s.end(),'\\','/');
    for (auto& c:s) { if (static_cast<unsigned char>(c)<32) throw Error("Control character in path"); if(c>='A'&&c<='Z') c=static_cast<char>(c-'A'+'a'); }
    if (s.front()=='/' || s.find(':')!=s.npos) throw Error("Absolute BODYTRI path rejected");
    std::vector<std::string> parts;
    for (std::size_t i=0;i<=s.size();) {
        auto j=s.find('/',i); if(j==s.npos) j=s.size(); auto part=s.substr(i,j-i);
        if(part=="..") throw Error("BODYTRI traversal rejected");
        if(!part.empty()&&part!=".") parts.push_back(part);
        if(j==s.size()) break;
        i=j+1;
    }
    if(parts.empty()) throw Error("Empty BODYTRI path");
    if(parts.front()=="data") parts.erase(parts.begin());
    if(parts.empty()) throw Error("Missing BODYTRI filename");
    if(parts.front()!="meshes") parts.insert(parts.begin(),"meshes");
    std::string path;
    for(auto& part:parts) { if(!path.empty()) path+='\\'; path+=part; }
    if(!path.ends_with(".tri")) throw Error("BODYTRI path must end in .tri");
    return path;
}

float halfToFloat(std::uint16_t h) noexcept {
    const auto sign=std::uint32_t(h&0x8000u)<<16;
    const auto exponent=(h>>10)&31u; auto mantissa=std::uint32_t(h&1023u);
    std::uint32_t bits;
    if(!exponent) {
        if(!mantissa) bits=sign;
        else { int e=-14; while(!(mantissa&1024u)) { mantissa<<=1; --e; }
            bits=sign|(std::uint32_t(e+127)<<23)|((mantissa&1023u)<<13); }
    } else if(exponent==31u) bits=sign|0x7f800000u|(mantissa<<13);
    else bits=sign|((exponent+112u)<<23)|(mantissa<<13);
    return std::bit_cast<float>(bits);
}
std::uint16_t floatToHalf(float value) {
    if(!std::isfinite(value)||std::abs(value)>65504.0f) throw Error("Half-precision overflow/nonfinite");
    auto bits=std::bit_cast<std::uint32_t>(value);
    auto sign=static_cast<std::uint16_t>((bits>>16)&0x8000u);
    auto e=int((bits>>23)&255u)-127+15; auto m=bits&0x7fffffu;
    if(e<=0) {
        if(e< -10) return sign;
        m|=0x800000u; auto shift=static_cast<unsigned>(14-e);
        auto result=m>>shift, rem=m&((1u<<shift)-1u), halfway=1u<<(shift-1);
        if(rem>halfway || (rem==halfway&&(result&1u))) ++result;
        return static_cast<std::uint16_t>(sign|result);
    }
    auto result=(std::uint32_t(e)<<10)|(m>>13); auto rem=m&8191u;
    if(rem>4096u||(rem==4096u&&(result&1u))) ++result;
    if(result>=0x7c00u) throw Error("Half-precision rounded overflow");
    return static_cast<std::uint16_t>(sign|result);
}

namespace {
// Case folding changes no lengths. Each BODY row has two one-byte
// name lengths, a form ID and a float. BNAM has just an ID and one name.
std::size_t valueBytes(std::string_view morph,std::string_view key) {
    return 10+morph.size()+key.size();
}
std::size_t registrationBytes(std::string_view morph) {return 5+morph.size();}

void addRow(BodyUsage& usage,std::string_view name,const Keys& keys) {
    usage.values+=std::max<std::size_t>(1,keys.size());
    if (keys.empty()) usage.nameBytes+=registrationBytes(name);
    else for (const auto& [key,value]:keys) usage.bodyBytes+=valueBytes(name,key);
}
void subtractRow(BodyUsage& usage,std::string_view name,const Keys& keys) {
    usage.values-=std::max<std::size_t>(1,keys.size());
    if (keys.empty()) usage.nameBytes-=registrationBytes(name);
    else for (const auto& [key,value]:keys) usage.bodyBytes-=valueBytes(name,key);
}
void checkUsage(const BodyUsage& usage) {
    if (usage.values>Limits::storedValues) throw Error("Morph storage capacity exceeded");
    if (usage.bodyBytes>Limits::fileBytes || usage.bodyBytes<BodyUsage::bodyHeader)
        throw Error("Body morphs exceed BODY byte limit");
    if (usage.nameBytes>Limits::fileBytes || usage.nameBytes<BodyUsage::namesHeader)
        throw Error("Empty morph names exceed BNAM byte limit");
}
}

BodyUsage Store::usage() const {
    std::shared_lock lock(mutex_);
    return usage_;
}

bool Store::set(FormID actor,std::string_view morph,std::string_view key,float value) {
    validateValue(actor,morph,key,value);
    std::unique_lock lock(mutex_);
    auto ai=actors_.find(actor);
    auto proposed=usage_;
    ++proposed.values;
    proposed.bodyBytes+=valueBytes(morph,key);
    if (ai!=actors_.end()) {
        auto mi=ai->second.morphs.find(morph);
        if (mi!=ai->second.morphs.end()) {
            auto ki=mi->second.find(key);
            if (ki!=mi->second.end()) {
                if (ki->second==value) return false;
                ki->second=value;
                ai->second.revision=++revision_;
                return true;
            }
            if (mi->second.empty()) subtractRow(proposed,mi->first,mi->second);
            checkUsage(proposed);
            mi->second.emplace(std::string(key),value);
            ai->second.revision=++revision_;
            usage_=proposed;
            return true;
        }
    } else if (actors_.size()>=Limits::actors) throw Error("Actor capacity exceeded");
    checkUsage(proposed);
    Keys keys;
    keys.emplace(std::string(key),value);
    if (ai==actors_.end()) {
        Snapshot fresh;
        fresh.morphs.emplace(std::string(morph),std::move(keys));
        ai=actors_.emplace(actor,std::move(fresh)).first;
    } else {
        ai->second.morphs.emplace(std::string(morph),std::move(keys));
    }
    ai->second.revision=++revision_;
    usage_=proposed;
    return true;
}
bool Store::applyKey(FormID actor,const std::string& key,const Values& rows,bool onlyIfEmpty) {
    if (rows.empty()) return false;
    for (const auto& [name,value]:rows) validateValue(actor,name,key,value);
    std::unique_lock lock(mutex_);
    const auto it=actors_.find(actor);
    if (it!=actors_.end() && onlyIfEmpty && !it->second.morphs.empty()) return false;
    if (it==actors_.end() && actors_.size()>=Limits::actors) throw Error("Actor capacity exceeded");
    Morphs mergedRows=it!=actors_.end() ? it->second.morphs : Morphs{};
    auto proposed=usage_;
    for (const auto& [name,value]:rows) {
        auto [mi,fresh]=mergedRows.try_emplace(name);
        auto& keys=mi->second;
        if (!fresh && keys.empty()) subtractRow(proposed,name,keys);
        auto [pos,inserted]=keys.emplace(key,value);
        if (inserted) {
            ++proposed.values;
            proposed.bodyBytes+=valueBytes(name,key);
        } else pos->second=value;
    }
    checkUsage(proposed);
    auto& state=actors_[actor];
    state.morphs.swap(mergedRows);
    state.revision=++revision_;
    usage_=proposed;
    return true;
}
float Store::get(FormID actor,std::string_view morph,std::string_view key) const {
    std::shared_lock lock(mutex_); auto ai=actors_.find(actor); if(ai==actors_.end()) return 0;
    auto mi=ai->second.morphs.find(morph); if(mi==ai->second.morphs.end()) return 0;
    auto ki=mi->second.find(key); return ki==mi->second.end()?0:ki->second;
}
bool Store::has(FormID actor,std::string_view morph,std::string_view key) const {
    std::shared_lock lock(mutex_); auto ai=actors_.find(actor); if(ai==actors_.end()) return false;
    auto mi=ai->second.morphs.find(morph); return mi!=ai->second.morphs.end()&&mi->second.contains(key);
}
bool Store::hasKey(FormID actor,std::string_view key) const {
    std::shared_lock lock(mutex_); auto ai=actors_.find(actor); if(ai==actors_.end()) return false;
    for(auto& [name,keys]:ai->second.morphs) if(keys.contains(key)) return true;
    return false;
}
bool Store::contains(FormID actor) const {
    std::shared_lock lock(mutex_);
    const auto it=actors_.find(actor);
    return it!=actors_.end()&&!it->second.morphs.empty();
}
bool Store::hasName(FormID actor,std::string_view name,bool includeEmpty) const {
    std::shared_lock lock(mutex_);
    const auto it=actors_.find(actor);
    if (it==actors_.end()) return false;
    const auto row=it->second.morphs.find(name);
    return row!=it->second.morphs.end() && (includeEmpty || !row->second.empty());
}
void Store::setMerge(Merge mode) {
    if(mode>Merge::legacy) throw Error("Invalid body morph mode");
    std::unique_lock lock(mutex_);
    if(mode==merge_) return;
    merge_=mode;
    ++revision_;
    for(auto& [id,state]:actors_) state.revision=revision_;
}
float Store::total(FormID actor,std::string_view name) const {
    std::shared_lock lock(mutex_);
    const auto it=actors_.find(actor);
    if (it==actors_.end()) return 0;
    auto named=it->second.morphs.find(name);
    if (named==it->second.morphs.end()) return 0;
    return merged(named->second,merge_);
}
bool Store::combine(FormID actor,Combined& cached) const {
    std::shared_lock lock(mutex_);
    const auto it=actors_.find(actor);
    const auto revision=it!=actors_.end()?it->second.revision:revision_;
    if (cached.actor==actor && cached.revision==revision) return false;
    auto values=it==actors_.end()?Values{}:sum(it->second,merge_);
    cached={actor,revision,std::move(values)};
    return true;
}
void Store::clearMorph(FormID actor, std::string_view morph, std::string_view key) {
    std::unique_lock lock(mutex_);
    auto it=actors_.find(actor);
    if (it==actors_.end()) return;
    auto& state=it->second;
    auto names=state.morphs.find(morph);
    if (names==state.morphs.end()) return;
    auto& keys=names->second;
    auto found=keys.find(key);
    if (found==keys.end()) return;
    auto proposed=usage_;
    proposed.bodyBytes-=valueBytes(morph,key);
    if (keys.size()==1) proposed.nameBytes+=registrationBytes(morph);
    else --proposed.values;
    checkUsage(proposed);
    if (keys.size()==1) keys=Keys{};
    else keys.erase(found);
    state.revision=++revision_;
    usage_=proposed;
}
void Store::clearName(FormID actor, std::string_view morph) {
    std::unique_lock lock(mutex_);
    auto it=actors_.find(actor);
    if (it==actors_.end()) return;
    auto& state=it->second;
    auto found=state.morphs.find(morph);
    if (found==state.morphs.end() || found->second.empty()) return;
    auto proposed=usage_;
    subtractRow(proposed,found->first,found->second);
    ++proposed.values;
    proposed.nameBytes+=registrationBytes(morph);
    checkUsage(proposed);
    found->second=Keys{};
    state.revision=++revision_;
    usage_=proposed;
}
Bytes blendWeight(std::span<const std::uint8_t> low, std::span<const std::uint8_t> high,
    Layout layout, float weight)
{
    const auto step = layout.fullPrecision ? 4u : 2u;
    const auto width = step * 3;
    if (!layout.vertices || layout.vertices > 65535 ||
        layout.stride < width || layout.stride > 256 || layout.positionOffset > layout.stride - width ||
        (layout.hasUV && (layout.uvOffset > layout.stride - 4 ||
            (layout.uvOffset < layout.positionOffset + width && layout.positionOffset < layout.uvOffset + 4))) ||
        low.size() != high.size() || low.size() != std::size_t(layout.vertices)*layout.stride ||
        !(weight >= 0 && weight <= 1)) throw Error("Incompatible weight meshes");
    Bytes result(high.begin(),high.end());
    for (std::size_t i = 0; i < layout.vertices; ++i) {
        for (std::size_t j = 0; j < 3; ++j) {
            const auto offset = i*layout.stride + layout.positionOffset + j*step;
            const auto read = [&](const auto* p) {
                return layout.fullPrecision ? readFloat(p+offset) : halfToFloat(readHalf(p+offset));
            };
            const float a=read(low.data()), b=read(high.data());
            if (!std::isfinite(a) || !std::isfinite(b)) throw Error("Nonfinite mesh position");
            const float value = std::lerp(a,b,weight);
            if (layout.fullPrecision) writeFloat(result.data()+offset,value);
            else writeHalf(result.data()+offset,value);
        }
    }
    return result;
}

BodyUsage Store::projectActor(FormID actor,Morphs& morphs,bool keepOtherKeys) const {
    if (!actor) throw Error("Missing actor");
    std::set<std::string,NameLess> owners;
    for (const auto& [name,keys]:morphs) {
        if (keys.empty()) throw Error("Empty morph keys");
        keys.forSave(name,[&](const auto& spelling,const auto& key,float value) {
            validateValue(actor,name,key,value);
            if (!NameEqual{}(spelling,name)) throw Error("Invalid morph spelling alias");
            if (keepOtherKeys) owners.insert(key);
        });
    }
    auto proposed=usage_;
    const auto it=actors_.find(actor);
    if (it!=actors_.end()) {
        for (const auto& [name,keys]:it->second.morphs) {
            subtractRow(proposed,name,keys);
            if (!keepOtherKeys) continue;
            if (keys.empty()) morphs.try_emplace(name);
            // Import entire key groups. Unmentioned mods keep their keys
            // and zero markers. Never mutate the live actor while merging.
            keys.forSave(name,[&](const auto& spelling,const auto& key,float value) {
                if (owners.contains(key)) return;
                auto row=morphs.try_emplace(name).first;
                const auto alias=row->first==spelling ? std::string_view{} : std::string_view(spelling);
                row->second.emplace(key,value,alias);
            });
        }
    } else if (actors_.size()>=Limits::actors) {
        throw Error("Actor capacity exceeded");
    }
    for (const auto& [name,keys]:morphs) addRow(proposed,name,keys);
    checkUsage(proposed);
    return proposed;
}
void Store::checkActor(FormID actor,Morphs morphs,bool keepOtherKeys) const {
    std::shared_lock lock(mutex_);
    (void)projectActor(actor,morphs,keepOtherKeys);
}
void Store::replaceActor(FormID actor,Morphs morphs,bool keepOtherKeys) {
    std::unique_lock lock(mutex_);
    const auto proposed=projectActor(actor,morphs,keepOtherKeys);
    auto& state=actors_[actor];
    state.morphs.swap(morphs);
    state.revision=++revision_;
    usage_=proposed;
}
void Store::clearKey(FormID actor,std::string_view key) {
    std::unique_lock lock(mutex_);
    auto ai=actors_.find(actor);
    if (ai==actors_.end()) return;
    auto& state=ai->second;
    if (std::ranges::none_of(state.morphs,[&](const auto& row){return row.second.contains(key);})) return;
    // The last owner of several names can move all of them to BNAM.
    // Stage the entire removal before spending any of that record's space.
    auto proposed=usage_;
    auto retained=state.morphs;
    for (auto& [name,keys]:retained) {
        auto ki=keys.find(key);
        if (ki==keys.end()) continue;
        proposed.bodyBytes-=valueBytes(name,key);
        if (keys.size()==1) {
            proposed.nameBytes+=registrationBytes(name);
            keys=Keys{};
        } else {
            keys.erase(ki);
            --proposed.values;
        }
    }
    checkUsage(proposed);
    state.morphs.swap(retained);
    state.revision=++revision_;
    usage_=proposed;
}
void Store::erase(FormID actor) {
    std::unique_lock lock(mutex_);
    auto it=actors_.find(actor);
    if (it==actors_.end()) return;
    for (const auto& [name,keys]:it->second.morphs) subtractRow(usage_,name,keys);
    actors_.erase(it);
    ++revision_;
}
void Store::clear() {
    std::unique_lock lock(mutex_);
    actors_.clear();
    usage_={};
    ++revision_;
}
Snapshot Store::snapshot(FormID actor,bool includeEmpty) const {
    std::shared_lock lock(mutex_); auto it=actors_.find(actor);
    Snapshot result=it==actors_.end()?Snapshot{{},revision_}:it->second;
    if (!includeEmpty) std::erase_if(result.morphs,[](auto& row) {return row.second.empty();});
    return result;
}
BodyCounts Store::counts(bool includeStrings) const {
    std::shared_lock lock(mutex_);
    BodyCounts result{actors_.size(),0,0,usage_};
    if (includeStrings) for (const auto& entry:actors_) {
        for (const auto& [name,keys]:entry.second.morphs) {
            result.strings+=1+keys.size();
            result.stringBytes+=name.size();
            for (const auto& key:keys) result.stringBytes+=key.first.size();
        }
    }
    return result;
}
std::vector<std::string> Store::strings() const {
    std::shared_lock lock(mutex_);
    std::vector<std::string> out;
    out.reserve(usage_.values);
    for (const auto& [id,state]:actors_) {
        for (const auto& [name,keys]:state.morphs) {
            out.push_back(name);
            for (const auto& [owner,weight]:keys) out.push_back(owner);
        }
    }
    return out;
}
std::vector<FormID> Store::actors() const {
    std::shared_lock lock(mutex_); std::vector<FormID> out; out.reserve(actors_.size());
    for(auto& [id,_]:actors_) out.push_back(id);
    return out;
}
std::size_t Store::window(FormID after,std::span<FormID> ids) const {
    std::shared_lock lock(mutex_);
    const auto count=std::min(ids.size(),actors_.size());
    auto it=actors_.upper_bound(after);
    for (std::size_t i=0;i<count;++i) {
        if (it==actors_.end()) it=actors_.begin();
        ids[i]=it->first;
        ++it;
    }
    return count;
}
std::vector<Entry> Store::entries(std::vector<EmptyName>* empty) const {
    std::shared_lock lock(mutex_);
    std::vector<Entry> out;
    out.reserve(std::min(usage_.values,(usage_.bodyBytes-BodyUsage::bodyHeader)/12));
    if (empty) empty->clear();
    for(auto& [id,state]:actors_) {
        // Older saves sorted by the original spelling. A newly appended
        // owner of "Hips" can follow one spelled "hips". Sorting those
        // rows by spelling would change the registration order and hence
        // the mode 2 result after reload. Keep the folded map order for
        // this actor only if the legacy sort would reorder a single name.
        const auto first=out.size();
        bool legacyOrder=true;
        if (empty) for (const auto& [name,keys]:state.morphs) {
            if (keys.empty()) empty->push_back({id,name});
        }
        for (const auto& [name,keys]:state.morphs) {
            const auto group=out.size();
            keys.forSave(name,[&](const auto& spelling,const auto& key,float value) {
                if (out.size()!=group && spelling<out.back().morph) legacyOrder=false;
                out.push_back({id,spelling,key,value});
            });
        }
        if (legacyOrder) std::ranges::stable_sort(std::span(out).subspan(first),{},&Entry::morph);
    }
    return out;
}
void Store::replace(const std::vector<Entry>& entries,std::span<const EmptyName> empty) {
    if(entries.size()>Limits::storedValues || empty.size()>Limits::storedValues-entries.size()) throw Error("Too many persisted morph values");
    BodyUsage proposed;
    proposed.values=entries.size()+empty.size();
    std::map<FormID,Snapshot> parsed;
    for(auto& e:entries) {
        validateValue(e.actor,e.morph,e.key,e.value);
        proposed.bodyBytes+=valueBytes(e.morph,e.key);
        checkUsage(proposed);
        if(parsed.size()>=Limits::actors&&!parsed.contains(e.actor)) throw Error("Too many persisted actors");
        auto row=parsed[e.actor].morphs.try_emplace(e.morph).first;
        // Older backend records can contain 'Hips' and 'hips' from different
        // owner keys. Native name matching folds them but the wire spelling
        // for each key must survive an unedited load and save.
        const std::string_view alias=row->first==e.morph ? std::string_view{} : std::string_view(e.morph);
        if(!row->second.emplace(e.key,e.value,alias).second) throw Error("Duplicate persisted morph key");
    }
    for (const auto& row:empty) {
        validateName(row.actor,row.morph);
        proposed.nameBytes+=registrationBytes(row.morph);
        checkUsage(proposed);
        if (parsed.size()>=Limits::actors && !parsed.contains(row.actor)) throw Error("Too many persisted actors");
        if (!parsed[row.actor].morphs.try_emplace(row.morph).second) throw Error("Duplicate or populated empty morph name");
    }
    std::unique_lock lock(mutex_); ++revision_;
    for(auto& [_,state]:parsed) state.revision=revision_;
    actors_.swap(parsed); usage_=proposed;
}
Values Store::sum(const Snapshot& state,Merge mode) {
    Values out;
    for(auto& [name,keys]:state.morphs) if (!keys.empty()) out[name]=merged(keys,mode);
    return out;
}
Bytes encodeEmptyNames(std::span<const EmptyName> empty)
{
    if (empty.size()>Limits::storedValues) throw Error("Too many empty body morph names");
    Bytes out;
    put32(out,static_cast<std::uint32_t>(empty.size()));
    for (const auto& row:empty) {
        validateName(row.actor,row.morph);
        put32(out,row.actor);
        putName(out,row.morph);
        if (out.size()>Limits::fileBytes) throw Error("Too many bytes in body morph names");
    }
    return out;
}
std::vector<EmptyName> decodeEmptyNames(std::span<const std::uint8_t> bytes)
{
    Reader in(bytes);
    const auto count=in.u32();
    if (count>Limits::storedValues || count>in.remaining()/6) throw Error("Invalid body name count");
    std::vector<EmptyName> out;
    out.reserve(count);
    for (std::uint32_t i=0;i<count;++i) {
        EmptyName name{in.u32(),in.name()};
        validateName(name.actor,name.morph);
        out.push_back(std::move(name));
    }
    if (in.remaining()) throw Error("Trailing body name bytes");
    return out;
}

Bytes encodeState(const std::vector<Entry>& entries) {
    if(entries.size()>Limits::storedValues) throw Error("State too large");
    Bytes b{'O','B','M','1'}; put32(b,1); put32(b,static_cast<std::uint32_t>(entries.size()));
    std::set<std::tuple<FormID,std::string,std::string>> seen;
    for(auto& e:entries) {
        validateValue(e.actor,e.morph,e.key,e.value);
        if(!seen.emplace(e.actor,e.morph,e.key).second) throw Error("Duplicate state key");
        put32(b,e.actor); putName(b,e.morph); putName(b,e.key); put32(b,std::bit_cast<std::uint32_t>(e.value));
        if(b.size()>Limits::fileBytes) throw Error("Encoded state too large");
    }
    return b;
}
std::vector<Entry> decodeState(std::span<const std::uint8_t> bytes) {
    Reader r(bytes); auto m=r.take(4);
    if(!std::equal(m.begin(),m.end(),"OBM1")||r.u32()!=1) throw Error("Unsupported morph state version");
    auto n=r.u32(); if(n>Limits::storedValues||std::size_t(n)>r.remaining()/12u) throw Error("Invalid state count");
    std::vector<Entry> out; out.reserve(n); std::set<std::tuple<FormID,std::string,std::string>> seen;
    for(std::uint32_t i=0;i<n;++i) {
        Entry e; e.actor=r.u32(); e.morph=r.name(); e.key=r.name(); e.value=r.f32();
        validateValue(e.actor,e.morph,e.key,e.value);
        if(!seen.emplace(e.actor,e.morph,e.key).second) throw Error("Duplicate state key");
        out.push_back(std::move(e));
    }
    if(r.remaining()) throw Error("Trailing bytes in morph state");
    return out;
}
Layout skyrimSELayout(std::uint64_t descriptor,std::uint32_t vertices) {
    constexpr std::uint64_t vertexFlag=1u, uvFlag=2u, skinnedFlag=64u;
    const auto flags=descriptor>>44;
    if((flags&(vertexFlag|skinnedFlag))!=(vertexFlag|skinnedFlag))
        throw Error("Not a skinned position stream");
    if(!vertices||vertices>65535) throw Error("Unsupported skin vertex count");
    if(descriptor&0xf0u) throw Error("Dynamic position streams are unsupported");
    Layout layout;
    layout.vertices=vertices;
    layout.stride=static_cast<std::uint32_t>(descriptor&15u)*4u;
    // Runtime SSE positions occupy a 16-byte block; VF_FULLPREC is not authoritative.
    layout.fullPrecision=true;
    layout.hasUV=(flags&uvFlag)!=0;
    if(layout.stride<16) throw Error("Skin stream is too small for float32 positions");
    if(layout.hasUV) {
        layout.uvOffset=static_cast<std::uint32_t>((descriptor>>6)&0x3cu);
        if(layout.uvOffset<16) throw Error("UV attribute overlaps the float32 position block");
        if(layout.uvOffset>layout.stride||4u>layout.stride-layout.uvOffset)
            throw Error("UV attribute exceeds skin vertex stride");
    }
    return layout;
}
bool affects(const Shape& shape,const Values& weights) {
    for (const auto& [name,weight] : weights) {
        if (weight!=0 && (shape.position.contains(name) || shape.uv.contains(name))) return true;
    }
    return false;
}
Applied deform(std::span<const std::uint8_t> baseline,const Layout& l,const Shape& shape,const Values& weights,bool parallel) {
    const auto positionBytes=l.fullPrecision?12u:6u;
    if(!l.vertices||l.vertices>65535||!l.stride||l.stride>256||l.positionOffset>l.stride||
       positionBytes>l.stride-l.positionOffset||
       (l.hasUV&&(l.uvOffset>l.stride||4u>l.stride-l.uvOffset))) throw Error("Unsupported vertex layout");
    if(l.hasUV && l.positionOffset < l.uvOffset+4 && l.uvOffset < l.positionOffset+positionBytes)
        throw Error("Overlapping position and UV attributes");
    if(baseline.size()!=std::size_t(l.vertices)*l.stride) throw Error("Vertex byte count mismatch");
    // Look up the requested sliders instead of scanning every morph in the TRI.
    // Both maps are ordered by name, preserving the previous accumulation order.
    struct ActiveMorph {
        float weight;
        const std::vector<Delta>* position;
        const std::vector<UVDelta>* uv;
    };
    std::vector<ActiveMorph> active;
    bool changePositions=false, changeUV=false;
    for(const auto& [name,weight]:weights) {
        if(weight==0) continue;
        const auto position=shape.position.find(name);
        const auto uv=shape.uv.find(name);
        if(position==shape.position.end()&&uv==shape.uv.end()) continue;
        const auto w=checked(weight);
        if(uv!=shape.uv.end()&&!l.hasUV) throw Error("Active TRI UV morph but mesh has no UV attribute");
        const auto* p=position==shape.position.end()?nullptr:&position->second;
        const auto* u=uv==shape.uv.end()?nullptr:&uv->second;
        active.push_back({w,p,u});
        changePositions=changePositions||(p&&!p->empty());
        changeUV=changeUV||(u&&!u->empty());
    }
    Applied out; out.bytes.assign(baseline.begin(),baseline.end());
    out.matchedMorphs=active.size();
    std::vector<Vec3> positions; std::vector<Vec2> uv;
    if(changePositions) positions.resize(l.vertices);
    if(changeUV) uv.resize(l.vertices);
    // Validate all baseline attributes even when no slider affects them, but
    // allocate working storage and re-encode only attributes that can change.
    // Partition by destination vertex. Each worker visits morphs in the
    // same order, including duplicate sparse indices. Only private bytes
    // and immutable decoded inputs cross this boundary.
    auto work=[&](std::size_t first,std::size_t last) {
        std::size_t changed=0;
        for(std::size_t i=first;i<last;++i) {
            auto p=baseline.data()+i*l.stride+l.positionOffset;
            Vec3 position;
            if(l.fullPrecision) position={readFloat(p),readFloat(p+4),readFloat(p+8)};
            else position={halfToFloat(readHalf(p)),halfToFloat(readHalf(p+2)),halfToFloat(readHalf(p+4))};
            if(!std::isfinite(position.x)||!std::isfinite(position.y)||!std::isfinite(position.z))
                throw Error("Non-finite baseline position at vertex "+std::to_string(i));
            if(changePositions) positions[i]=position;
            if(l.hasUV) {
                p=baseline.data()+i*l.stride+l.uvOffset;
                const Vec2 value{halfToFloat(readHalf(p)),halfToFloat(readHalf(p+2))};
                if(!std::isfinite(value.u)||!std::isfinite(value.v))
                    throw Error("Non-finite baseline UV at vertex "+std::to_string(i));
                if(changeUV) uv[i]=value;
            }
        }
        for(const auto& morph:active) {
            const auto w=morph.weight;
            if(morph.position) for(const auto& d:*morph.position) {
                if(d.index>=l.vertices) throw Error("TRI position index exceeds target mesh vertex count");
                if(d.index<first || d.index>=last) continue;
                auto& p=positions[d.index]; p.x=checked(p.x+checked(d.value.x*w)); p.y=checked(p.y+checked(d.value.y*w)); p.z=checked(p.z+checked(d.value.z*w));
                ++changed;
            }
            if(morph.uv) for(const auto& d:*morph.uv) {
                if(d.index>=l.vertices) throw Error("TRI UV index exceeds target mesh vertex count");
                if(d.index<first || d.index>=last) continue;
                auto& p=uv[d.index]; p.u=checked(p.u+checked(d.value.u*w)); p.v=checked(p.v+checked(d.value.v*w)); ++changed;
            }
        }
        for(std::size_t i=first;i<last;++i) {
            if(changePositions) {
                auto p=out.bytes.data()+i*l.stride+l.positionOffset; const auto v=positions[i];
                if(l.fullPrecision) {writeFloat(p,v.x);writeFloat(p+4,v.y);writeFloat(p+8,v.z);}
                else {writeHalf(p,v.x);writeHalf(p+2,v.y);writeHalf(p+4,v.z);}
            }
            if(changeUV) {auto p=out.bytes.data()+i*l.stride+l.uvOffset;writeHalf(p,uv[i].u);writeHalf(p+2,uv[i].v);}
        }
        return changed;
    };
    std::future<std::size_t> upper;
    const auto mid=l.vertices/2;
    if (parallel && l.vertices>=8192 && !active.empty()) {
        try {upper=std::async(std::launch::async,work,mid,l.vertices);}
        catch (const std::system_error&) {}  // Serial fallback on worker exhaustion.
    }
    if (upper.valid()) {
        out.changedVertices=work(0,mid);
        out.changedVertices+=upper.get();
    } else out.changedVertices=work(0,l.vertices);
    return out;
}
}
