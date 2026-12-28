#include "orm/Migration.h"

#include "orm/Dyes.h"
#include "orm/MenuData.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

namespace orm::migration {
namespace {

consteval ID tag(const char (&s)[5])
{
    return ID(s[0]) << 24 | ID(s[1]) << 16 | ID(s[2]) << 8 | ID(s[3]);
}

void check(bool ok,const char* reason)
{
    if (!ok) throw std::invalid_argument(reason);
}

struct Input {
    std::span<const std::uint8_t> bytes;
    auto take(std::size_t n)
    {
        check(n <= bytes.size(),"Truncated SKEE record");
        const auto data = bytes.first(n);
        bytes = bytes.subspan(n);
        return data;
    }
    std::uint8_t byte() {return take(1).front();}
    std::uint16_t shortWord()
    {
        const auto d = take(2);
        return static_cast<std::uint16_t>(d[0] | d[1] << 8);
    }
    ID word()
    {
        const auto d = take(4);
        return ID(d[0]) | ID(d[1]) << 8 | ID(d[2]) << 16 | ID(d[3]) << 24;
    }
    std::uint64_t wide()
    {
        const auto low = word();
        return low | std::uint64_t(word()) << 32;
    }
    ID count(std::size_t limit)
    {
        const auto n = word();
        check(n <= limit,"Excessive SKEE collection size");
        return n;
    }
    float number()
    {
        const auto n = std::bit_cast<float>(word());
        check(std::isfinite(n),"Non-finite SKEE value");
        return n;
    }
    std::string text(std::size_t size)
    {
        if (!size) return {};
        auto str = take(size);
        check(std::ranges::find(str,0)==str.end(),"Embedded NUL in SKEE string");
        return {reinterpret_cast<const char*>(str.data()),size};
    }
};

// SKEE serializes a tree using SKSE's flat record stream. A second gender
// or perspective starts at the *end of the preceding leaf*, e.g. OVRV.
// Only require an exhausted payload at the next actual OpenRecord boundary.
class Decoder {
public:
    Decoder(Next next,const Remap& remap) : next_(std::move(next)), remap_(remap) {}
    Snapshot transforms(LookupString lookup)
    {
        external_=std::move(lookup);
        check(advance() && type_==tag("ACTM"),"Missing SKEE transform record");
        registration(type_);
        check(input_.bytes.empty(),"Trailing SKEE transform data");
        return finish();
    }

    const Diagnostics& report() const {return result_;}
    Snapshot decode()
    {
        while (advance()) {
            switch (type_) {
            case tag("STTB"): table(); break;
            case tag("MRST"): face(); break;
            case tag("SCDT"): sculpt(); break;
            case tag("MRPH"): morphs(); break;
            case tag("AOVL"): overlay(); break;
            case tag("ACTM"): case tag("NDEN"): case tag("ACEN"):
            case tag("WPEN"): case tag("SKNR"): registration(type_); break;
            case tag("ITEE"): items(); break;
            case tag("SCPT"): case tag("MRDT"): case tag("MRPV"): case tag("NOTM"):
            case tag("NOEN"): case tag("OVST"): case tag("OVRV"): case tag("AAEN"):
            case tag("AREN"): case tag("WAEN"): case tag("SKND"): case tag("IDAT"):
            case tag("TINT"): case tag("IKVP"):
                throw std::invalid_argument("Orphaned SKEE record");
            default:
                input_.bytes = {};
                ++result_.unknown;
                ++result_.skipped;
            }
        }
        return finish();
    }

private:
    Snapshot finish()
    {
        std::erase_if(result_.looks,[](const auto& row){return row.second.empty();});
        cosave::AppearanceBudget budget;
        for (const auto& [subject,look] : result_.looks) {
            budget.json(serializeAppearance(look).size());
        }
        // body() budgets the wire size. The store checks duplicate triples
        // and the number of distinct actors before replacing its live state.
        return std::move(result_);
    }

    bool advance()
    {
        check(input_.bytes.empty(),"Unexpected trailing SKEE payload");
        auto record = next_();
        if (!record) return false;
        check(++result_.records <= maxRecords && record->bytes.size() <= maxRecord &&
            record->bytes.size() <= maxInput-total_,"Excessive SKEE section");
        total_ += record->bytes.size();
        type_ = result_.lastType = record->type;
        version_ = result_.lastVersion = record->version;
        input_.bytes = record->bytes;
        return true;
    }
    void expect(ID type,ID version)
    {
        check(advance() && type_==type,"Missing or mismatched SKEE child record");
        sameVersion(version);
    }
    void sameVersion(ID expected)
    {
        if (version_!=expected) {
            ++result_.unsupported;
            throw std::invalid_argument("Mismatched SKEE child version");
        }
    }
    void version(ID maximum)
    {
        if (!version_ || version_>maximum) {
            ++result_.unsupported;
            throw std::invalid_argument("Unsupported SKEE record version");
        }
    }
    // Count skipped physical records once, including any nested children.
    struct Group {
        Diagnostics& result;
        std::size_t before=result.records-1,skipped=result.skipped;
        bool omit{};
        ~Group() {if (omit) result.skipped=skipped+result.records-before;}
    };
    ID form(ID old)
    {
        if (!old) return 0;
        auto [it,inserted] = ids_.try_emplace(old);
        if (inserted) {
            it->second = remap_.form(old);
            if (!it->second) ++result_.unresolved;
        }
        return it->second;
    }
    ID handle(std::uint64_t old)
    {
        if (!(old >> 32)) return form(static_cast<ID>(old));
        const auto mapped = remap_.handle(old);
        if (!mapped) ++result_.unresolved;
        return mapped;
    }
    std::string asset(std::uint64_t old)
    {
        auto id = handle(old);
        if (!id) return {};
        auto key = remap_.identifier(id);
        if (key.empty()) ++result_.unresolved;
        return key;
    }
    void table()
    {
        version(3);
        check(!tableVersion_,"Duplicate SKEE string table");
        tableVersion_ = version_;
        for (ID i=0,n=input_.count(maxRecords); i<n; ++i) {
            auto text = input_.text(input_.shortWord());
            auto id = version_==3 ? i : input_.word();
            check(strings_.emplace(id,std::move(text)).second,"Duplicate SKEE string ID");
        }
    }
    const std::string& string(ID index)
    {
        if (external_ && !strings_.contains(index)) {
            auto value=external_(index);
            check(value && !value->contains('\0') && value->size()<=1024,"Invalid external SKEE string");
            strings_.emplace(index,std::move(*value));
        }
        const auto it = strings_.find(index);
        check(it!=strings_.end(),"SKEE string ID out of bounds");
        check(it->second.size() <= 1024 && it->second.size() <= maxInput-textBytes_,"Excessive SKEE string expansion");
        textBytes_ += it->second.size();
        return it->second;
    }
    const std::string& string() {return string(input_.word());}
    std::string faceName()
    {
        return version_==1 ? input_.text(input_.shortWord()) : string();
    }
    AppearanceData& player() {return result_.looks[{0x14,remap_.playerFemale}];}

    void face()
    {
        version(2);
        auto& values = player().custom;
        for (auto n=input_.count(8192); n; --n) {
            expect(tag("MRPH"),version_);
            auto name = faceName();
            check(values.emplace(std::move(name),input_.number()).second,"Duplicate player face morph");
        }
    }

    void sculpt()
    {
        version(2);
        auto& meshes = player().sculpt;
        auto n = input_.shortWord();
        check(n<=256,"Excessive SKEE sculpt count");
        for (; n; --n) {
            expect(tag("SCPT"),version_);
            auto [it,added] = meshes.try_emplace(faceName());
            check(added,"Duplicate SKEE sculpt host");
            for (auto k=input_.shortWord(); k; --k) {
                auto i = input_.shortWord();
                const Vec3 xyz{input_.number(),input_.number(),input_.number()};
                check(it->second.offsets.emplace(i,xyz).second,"Duplicate SKEE sculpt vertex");
            }
        }
    }

    void body(ID actor,const std::string& name,const std::string& key,float value)
    {
        check(!name.empty() && !key.empty() && name.size()<=obm::Limits::stringBytes &&
            key.size()<=obm::Limits::stringBytes,"Invalid SKEE body key");
        if (!actor) {
            ++result_.skippedBodyValues;
            return;
        }
        const auto size = sizeof(ID)+sizeof(float)+2+name.size()+key.size();
        check(result_.body.size()+result_.emptyNames.size()<obm::Limits::storedValues && size<=obm::Limits::fileBytes-bodyBytes_,
            "Too much SKEE body data");
        bodyBytes_ += size;
        result_.body.push_back({actor,name,key,value});
    }

    void morphs()
    {
        version(3);
        // Some saves have a zero-length MRPH followed by a complete MRDT.
        // It has no recoverable actor ID. Consume and validate the whole child
        // without assigning any of its values to the preceding or next actor.
        ID actor{};
        if (version_==3 && input_.bytes.empty()) ++result_.unresolved;
        else actor=version_==3 ? form(input_.word()) : handle(input_.wide());
        Group actorGroup{result_};
        actorGroup.omit=!actor;
        if (version_==1) {
            expect(tag("MRST"),1);
            for (auto n=input_.count(obm::Limits::morphsPerShape); n; --n) {
                expect(tag("MRPV"),1);
                auto name = input_.text(input_.byte());
                body(actor,name,"RSMLegacy",input_.number());
            }
            return;
        }
        expect(tag("MRDT"),version_);
        for (auto n=input_.count(obm::Limits::totalMorphs); n; --n) {
            const auto& name = string();
            auto k=input_.count(obm::Limits::storedValues);
            if (!k) {
                check(!name.empty() && name.size()<=obm::Limits::stringBytes,"Invalid empty morph name");
                if (!actor) {++result_.missingNames; continue;}
                const auto bytes=5+name.size();
                check(result_.body.size()+result_.emptyNames.size()<obm::Limits::storedValues &&
                    bytes<=obm::Limits::fileBytes-emptyBytes_,"Too many empty SKEE morph names");
                emptyBytes_+=bytes;
                result_.emptyNames.push_back({actor,name});
            }
            for (; k; --k) {
                const auto& key = string();
                body(actor,name,key,input_.number());
            }
        }
    }

    void overlay()
    {
        version(1);
        const auto id = handle(input_.wide());
        if (!id) {++result_.skipped; return;}
        // The original overlay flag is per reference, independent of sex.
        for (bool female : {false,true}) result_.looks[{id,female}].overlays=true;
    }

    Properties properties(ID kind)
    {
        expect(tag("OVST"),version_);
        Properties values;
        for (auto n=input_.count(1024); n; --n) {
            expect(tag("OVRV"),version_);
            Property p;
            p.key=input_.shortWord();
            p.type=input_.byte();
            if (p.key==9 || (p.key>=20 && p.key<=24) || (p.key>=30 && p.key<=32)) {
                const auto index=input_.byte();
                p.index=index==255 ? -1 : index;
            }
            switch (p.type) {
            case 0: break;
            case 1: {
                // The source writes a Papyrus handle, never a transferable pointer.
                const auto key=asset(input_.wide());
                if (p.key!=6 || key.empty()) {
                    ++result_.discardedProperties;
                    ++result_.skipped;
                    continue;
                }
                p.type=2;
                p.data=key;
                break;
            }
            case 2: {
                // RaceMenu 0.4.14 labels its override format v2 even when it
                // writes a 32-bit string ID with STTB v3. Earlier STTB v2
                // writers used IDs too. Our private ACTM v2 stream uses
                // literals with its own v3 table or a caller-supplied lookup.
                const bool indexed=version_>=3 || (version_==2 && (kind!=tag("ACTM") || tableVersion_==2));
                p.data=indexed ? string() : input_.text(input_.shortWord());
                if (p.key==9 && !menu::texture(std::get<std::string>(p.data))) {
                    ++result_.unknown;
                    ++result_.skipped;
                    ++result_.discardedProperties;
                    continue;
                }
                break;
            }
            case 3: p.data=std::bit_cast<std::int32_t>(input_.word()); break;
            case 4: p.data=input_.number(); break;
            case 5: {
                const auto b = input_.byte();
                check(b<=1,"Invalid SKEE boolean");
                p.data=b!=0;
                break;
            }
            default: throw std::invalid_argument("Unknown SKEE property type");
            }
            values.push_back(std::move(p));
        }
        return values;
    }

    void nodes(ID kind,std::size_t limit,auto&& add)
    {
        for (auto n=input_.count(limit); n; --n) {
            expect(tag("NOEN"),version_);
            auto node = string();
            auto values = properties(kind);
            add(std::move(node),std::move(values));
        }
    }

    void pairTable(auto&& callback)
    {
        unsigned seen{};
        auto count=input_.byte();
        check(count<=2,"Excessive SKEE gender or perspective count");
        for (; count; --count) {
            const auto i=input_.byte();
            check(i<=1 && !(seen & (1U<<i)),"Invalid SKEE gender or perspective");
            seen |= 1U<<i;
            callback(i==1);
        }
    }

    void registration(ID kind)
    {
        version(3);
        const auto actor=handle(input_.wide());
        Group actorGroup{result_};
        actorGroup.omit=!actor;
        pairTable([&](bool female) {
            AppearanceData ignored;
            auto& data = actor ? result_.looks[{actor,female}] : ignored;
            if (kind==tag("NDEN")) {
                nodes(kind,4096,[&](auto node,auto values) {
                    data.overrides.push_back({std::move(node),std::move(values)});
                });
                return;
            }
            const auto gear=[&](bool weapon,bool first,const std::string& item,const std::string& addon) {
                nodes(kind,4096,[&](auto node,auto values) {
                    if (item.empty() || (!weapon && addon.empty())) return;
                    check(data.gear.size()<4096,"Excessive SKEE equipment overrides");
                    data.gear.push_back({item,addon,std::move(node),weapon,first,std::move(values)});
                });
            };
            if (kind==tag("ACEN")) {
                for (auto n=input_.count(4096); n; --n) {
                    expect(tag("AREN"),version_);
                    const auto armor = asset(input_.wide());
                    Group armorGroup{result_};
                    armorGroup.omit=armor.empty();
                    for (auto k=input_.count(4096); k; --k) {
                        expect(tag("AAEN"),version_);
                        const auto addon = asset(input_.wide());
                        Group addonGroup{result_};
                        addonGroup.omit=addon.empty();
                        gear(false,false,armor,addon);
                    }
                }
                return;
            }
            pairTable([&](bool first) {
                for (auto n=input_.count(4096); n; --n) {
                    if (kind==tag("ACTM")) {
                        expect(tag("NOTM"),version_);
                        NodeTransform transform{string(),first,{}};
                        nodes(kind,512,[&](auto key,auto values) {
                            check(transform.keys.emplace(std::move(key),std::move(values)).second,
                                "Duplicate SKEE transform key");
                        });
                        data.transforms.push_back(std::move(transform));
                    } else if (kind==tag("WPEN")) {
                        expect(tag("WAEN"),version_);
                        const auto item=asset(input_.wide());
                        Group weaponGroup{result_};
                        weaponGroup.omit=item.empty();
                        gear(true,first,item,{});
                    } else {
                        expect(tag("SKND"),version_);
                        const auto mask=input_.wide();
                        check(mask<=UINT32_MAX,"Invalid SKEE slot mask");
                        data.skin.push_back({static_cast<ID>(mask),first,properties(kind)});
                    }
                }
            });
        });
    }

    void tint(dyes::Item& item)
    {
        const auto slot=static_cast<std::int32_t>(version_==1 ? 0 : input_.count(8));
        auto n=input_.count(128);
        auto scan=[&](Input in,bool legacyPointer) {
            dyes::Layers layers;
            std::size_t discarded{};
            for (ID i=0; i<n; ++i) {
                const auto index=static_cast<std::int32_t>(in.count(127));
                const auto flags=version_==1 ? 1 : in.byte();
                check(flags && flags<=15,"Invalid SKEE tint field flags");
                dyes::Layer layer;
                if (flags&1) layer.color=in.word();
                if (flags&2) layer.texture=string(in.word());
                if (flags&4) {
                    if (legacyPointer) {
                        // Some v2 writers emitted the bytes of a shared_ptr.
                        // Skip that value without interpreting either address.
                        in.take(16);
                        ++discarded;
                    } else layer.blend=string(in.word());
                }
                if (flags&8) layer.type=in.byte();
                if (!layer.empty()) check(layers.emplace(std::pair{slot,index},std::move(layer)).second,
                    "Repeated SKEE tint mask");
            }
            check(in.bytes.empty(),"Trailing SKEE tint data");
            check(!legacyPointer || discarded,"Invalid SKEE tint payload");
            result_.skippedBlends+=discarded;
            return layers;
        };
        dyes::Layers layers;
        try {
            layers=scan(input_,false);
        } catch (const std::invalid_argument&) {
            if (version_!=2) throw;
            layers=scan(input_,true);
        }
        item.layers.merge(layers);
        check(layers.empty(),"Duplicate SKEE tint layer");
        input_.bytes={};
    }

    void items()
    {
        version(2);
        check(!result_.items,"Duplicate SKEE inventory section");
        std::map<ID,dyes::Item> entries;
        const auto next=input_.word();
        std::set<ID> ranks;
        for (auto n=input_.count(65536); n; --n) {
            expect(tag("IDAT"),version_);
            const auto rank=input_.word();
            dyes::Item item;
            item.id.uid=input_.shortWord();
            // IDAT v1 stored two Papyrus handles. v2 switched to FormIDs.
            item.id.owner=version_==1 ? handle(input_.wide()) : form(input_.word());
            item.id.base=version_==1 ? handle(input_.wide()) : form(input_.word());
            Group itemGroup{result_};
            itemGroup.omit=!item.id.owner || !item.id.base || !rank;
            if (rank) check(rank<next && ranks.insert(rank).second,"Invalid or duplicate SKEE item rank");
            if (!input_.bytes.empty()) {
                const auto ver=version_;
                for (auto k=input_.count(1033); k; --k) {
                    check(advance(),"Missing SKEE inventory child");
                    sameVersion(ver);
                    if (type_==tag("TINT")) tint(item);
                    else if (type_==tag("IKVP")) {
                        const auto& key=string();
                        check(item.values.emplace(key,string()).second,"Duplicate SKEE item attribute");
                    } else throw std::invalid_argument("Invalid SKEE inventory child");
                }
            }
            if (!itemGroup.omit) entries.emplace(rank,std::move(item));
            else ++result_.missingItems;
        }
        auto document=dyes::itemDocument(next,entries,{});
        dyes::Store test({});
        test.load(document,[](ID id){return id;});
        result_.items=std::move(document);
    }

    Next next_;
    LookupString external_;
    const Remap& remap_;
    Input input_;
    ID type_{},version_{};
    ID tableVersion_{};
    std::size_t total_{},textBytes_{},bodyBytes_{12},emptyBytes_{4};
    std::map<ID,std::string> strings_;
    std::map<ID,ID> ids_;
    Snapshot result_;
};

}  // namespace

Snapshot read(Next next,const Remap& remap,Diagnostics* report)
{
    check(next && remap.form && remap.handle && remap.identifier,"Missing SKEE resolver");
    Decoder decoder(std::move(next),remap);
    try {
        auto result=decoder.decode();
        if (report) *report=result;
        return result;
    } catch (...) {
        if (report) {
            *report=decoder.report();
            if (!report->unsupported) ++report->rejected;
        }
        throw;
    }
}

Snapshot readTransforms(Next next,const Remap& remap,LookupString lookup)
{
    check(next && remap.form && remap.handle && remap.identifier && lookup,"Missing transform resolver");
    return Decoder(std::move(next),remap).transforms(std::move(lookup));
}

bool preferOriginal(bool backendHasRecords,bool originalHasRecords) noexcept
{
    return originalHasRecords && !backendHasRecords;
}

void LoadOrder::backend(bool hasRecords)
{
    seenBackend_ = true;
    own_ |= hasRecords;
    if (own_) pending_.reset();
}

void LoadOrder::original(Snapshot snapshot)
{
    if (!wantsOriginal()) return;
    seenOriginal_=true;
    // Unknown also counts unusable property values inside known records.
    // A diagnostic counter must never decide whether to keep recovered data.
    const bool recovered = !snapshot.looks.empty() || !snapshot.body.empty() || !snapshot.emptyNames.empty() || snapshot.items.has_value();
    if (preferOriginal(own_,recovered)) pending_=std::move(snapshot);
}

std::optional<Snapshot> LoadOrder::take(bool endOfLoad)
{
    if ((!seenBackend_ && !endOfLoad) || own_) return {};
    return std::exchange(pending_,std::nullopt);
}

}  // namespace orm::migration
