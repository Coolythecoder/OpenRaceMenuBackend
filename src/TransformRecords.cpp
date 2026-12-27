#include "orm/TransformRecords.h"
#include "orm/Skeleton.h"
#include "orm/Text.h"

#include <array>
#include <bit>
#include <cmath>
#include <set>

namespace orm::migration {
namespace {
using Byte=std::uint8_t;

consteval ID tag(const char (&s)[5])
{
    return ID(s[0])<<24 | ID(s[1])<<16 | ID(s[2])<<8 | ID(s[3]);
}

void require(bool ok)
{
    if (!ok) throw std::invalid_argument("Unrepresentable transform registration");
}

// A new child record closes the parent. The next sibling's count or
// perspective byte therefore goes at the tail of the last leaf.
struct Writer {
    ID version;
    std::size_t total{};
    std::vector<OwnedRecord> records;
    std::map<std::string,ID> index;
    std::vector<std::string> names;

    explicit Writer(ID v):version(v)
    {
        require(v>=1 && v<=3);
        records.push_back({tag("STTB"),3,{}});
    }

    void open(ID type)
    {
        require(records.size()<maxRecords);
        records.push_back({type,version,{}});
    }

    void byte(Byte value)
    {
        auto& out=records.back().bytes;
        require(total<maxInput && out.size()<maxRecord);
        out.push_back(value);
        ++total;
    }
    void word(std::uint32_t value,unsigned width=4)
    {
        for (unsigned i=0;i<width;++i) byte(static_cast<Byte>(value>>(8*i)));
    }
    void text(const std::string& value,bool literal=false)
    {
        require(value.size()<=1024 && !value.contains('\0'));
        if (literal) {
            word(static_cast<ID>(value.size()),2);
            for (char c:value) byte(static_cast<Byte>(c));
        } else {
            auto [it,added]=index.try_emplace(value,static_cast<ID>(names.size()));
            if (added) {
                require(names.size()<maxRecords);
                names.push_back(value);
            }
            word(it->second);
        }
    }

    void properties(const Properties& values)
    {
        require(values.size()<=1024);
        open(tag("OVST"));
        word(static_cast<ID>(values.size()));
        std::set<std::pair<ID,int>> seen;
        for (const auto& p:values) {
            require((p.key>=30 && p.key<=33) || p.key==40);
            const bool indexed=p.key<=32;
            require(seen.emplace(p.key,indexed ? p.index : -1).second);
            open(tag("OVRV"));
            word(p.key,2);
            byte(p.type);
            if (indexed) {
                require(p.index>=-1 && p.index<255);
                byte(static_cast<Byte>(p.index));
            }
            switch (p.type) {
            case 0: break;
            case 2: text(std::get<std::string>(p.data),version<3); break;
            case 3: word(std::bit_cast<ID>(std::get<std::int32_t>(p.data))); break;
            case 4: {
                const auto n=std::get<float>(p.data);
                require(std::isfinite(n));
                word(std::bit_cast<ID>(n));
                break;
            }
            case 5: byte(std::get<bool>(p.data)); break;
            default: throw std::invalid_argument("Invalid transform value");
            }
        }
    }

    void group(const std::vector<NodeTransform>& nodes)
    {
        require(nodes.size()<=4096);
        std::array<std::vector<const NodeTransform*>,2> parts;
        for (const auto& node:nodes) parts[node.firstPerson].push_back(&node);
        byte(static_cast<Byte>((!parts[0].empty())+(!parts[1].empty())));
        for (Byte i=0;i<2;++i) {
            if (parts[i].empty()) continue;
            byte(i);
            word(static_cast<ID>(parts[i].size()));
            std::set<std::string> distinct;
            for (const auto* node:parts[i]) {
                require(distinct.insert(lower(node->node)).second && node->keys.size()<=512);
                open(tag("NOTM"));
                text(node->node);
                word(static_cast<ID>(node->keys.size()));
                std::set<std::string> keys;
                for (const auto& name:node->keys.registrationOrder()) {
                    require(keys.insert(lower(name)).second);
                    open(tag("NOEN"));
                    text(name);
                    properties(node->keys.at(name));
                }
            }
        }
    }

    std::vector<OwnedRecord> finish()
    {
        if (records.size()==1) return {};
        std::swap(records.front(),records.back());
        word(static_cast<ID>(names.size()));
        for (const auto& name:names) text(name,true);
        std::swap(records.front(),records.back());
        return std::move(records);
    }
};
}  // namespace

std::vector<OwnedRecord> encodeTransforms(const TransformMap& transforms,ID version)
{
    Writer out(version);
    auto it=transforms.begin();
    cosave::AppearanceBudget budget;
    while (it!=transforms.end()) {
        const auto id=it->first.id;
        require(id!=0);
        std::array<AppearanceData,2> groups;
        while (it!=transforms.end() && it->first.id==id) {
            auto& look=groups[it->first.female];
            look.transforms=it->second;
            skeleton::discard(look);
            if (!look.transforms.empty()) budget.json(serializeAppearance(look).size());
            ++it;
        }
        if (groups[0].transforms.empty() && groups[1].transforms.empty()) continue;
        out.open(tag("ACTM"));
        out.word(id);
        out.word(0);
        out.byte(static_cast<Byte>((!groups[0].transforms.empty())+(!groups[1].transforms.empty())));
        for (Byte i=0;i<2;++i) {
            if (groups[i].transforms.empty()) continue;
            out.byte(i);
            out.group(groups[i].transforms);
        }
    }
    return out.finish();
}

}  // namespace orm::migration
