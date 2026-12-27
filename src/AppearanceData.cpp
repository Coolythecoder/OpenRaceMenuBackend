#include "PresetJson.h"
#include "orm/FaceChannels.h"

#include <algorithm>
#include <bit>

namespace orm {

// A normal unordered_map copy may reorder elements on MSVC. Reinsert in
// wire order so snapshots, saves and the live skeleton agree.
TransformKeys::TransformKeys(const TransformKeys& other) : names_(other.names_)
{
    for (const auto& key:names_) values_.emplace(key,other.values_.at(key));
}

TransformKeys& TransformKeys::operator=(const TransformKeys& other)
{
    if (this!=&other) *this=TransformKeys(other);
    return *this;
}

TransformKeys::TransformKeys(std::initializer_list<Table::value_type> initial)
{
    for (const auto& [name,values]:initial) emplace(name,values);
}

std::pair<TransformKeys::Table::iterator,bool> TransformKeys::emplace(std::string key,Properties values)
{
    auto entry=values_.try_emplace(std::move(key),std::move(values));
    if (entry.second) {
        try {names_.push_back(entry.first->first);}
        catch (...) {values_.erase(entry.first);throw;}
    }
    return entry;
}

void TransformKeys::erase(Table::iterator entry)
{
    // Removing an owner may leave a different bucket count and traversal
    // from a freshly decoded copy of the surviving owners.
    if (values_.size()>2) {
        TransformKeys next;
        for (const auto& key:names_) if (key!=entry->first) next.emplace(key,values_.at(key));
        *this=std::move(next);
    } else {
        std::erase(names_,entry->first);
        values_.erase(entry);
    }
}

const Properties* TransformKeys::scaleOwner() const
{
    // The original uses the highest shared_ptr address. Such addresses
    // cannot survive a load. Keep the existing deterministic tie breaker.
    if (empty()) return nullptr;
    return &at(*std::max_element(names_.begin(),names_.end()));
}

namespace detail {
namespace {

std::string morphName(const Json& value)
{
    auto s = text(value);
    require(s.size() <= 255, "Overlong morph name or key");
    return s;
}

float scalar(const Json& value)
{
    return static_cast<float>(number(value, -10000, 10000));
}

bool firstPerson(const Json& row)
{
    return row.contains("firstPerson") && row.at("firstPerson").get<bool>();
}

Properties properties(const Json& row)
{
    Properties values;
    for (const auto& item : array(row, "values", 1024)) {
        Property p;
        p.key = static_cast<std::uint16_t>(integer(item.at("key"), UINT16_MAX));
        p.type = static_cast<std::uint8_t>(integer(item.at("type"), 5));
        if (item.contains("index")) {
            const auto index = number(item.at("index"), -1, 255);
            require(std::trunc(index) == index, "Fractional property index");
            p.index = static_cast<std::int16_t>(index);
        }
        switch (p.type) {
        case 0:
        case 1:
            require(!item.contains("data") || item.at("data").is_null(), "Object pointers are not preset data");
            break;
        case 2:
            p.data = text(item.at("data"), true);
            if (p.key == 9) checkTexture(std::get<std::string>(p.data));
            break;
        case 3:
            p.data = std::bit_cast<std::int32_t>(integer(item.at("data"), UINT32_MAX, true));
            break;
        case 4:
            p.data = scalar(item.at("data"));
            break;
        case 5:
            p.data = item.at("data").get<bool>();
            break;
        }
        values.push_back(std::move(p));
    }
    return values;
}

Json propertyList(const Properties& values)
{
    Json out = Json::array();
    for (const auto& value : values) {
        Json p{{"key", value.key}, {"type", value.type}, {"index", value.index}};
        std::visit([&](const auto& data) {
            if constexpr (!std::is_same_v<std::decay_t<decltype(data)>, std::monostate>) p["data"] = data;
        }, value.data);
        out.push_back(std::move(p));
    }
    return out;
}

void readMorphs(const Json& morphs, AppearanceData& out,bool preset)
{
    require(morphs.is_object(), "Invalid extended morph data");
    face::PresetChannels imported;
    for (const auto& entry : array(morphs, "custom", 8192)) {
        const auto name = morphName(entry.at("name"));
        const auto value=scalar(entry.at("value"));
        require(preset ? imported.add(out.custom,name,value) : out.custom.emplace(name,value).second,
            "Duplicate custom morph");
    }
    const auto scale = morphs.contains("sculptDivisor") && !morphs.at("sculptDivisor").is_null() ?
        number(morphs.at("sculptDivisor"), -1, 100'000'000) : -1.0;
    const auto point = [scale](const Json& v) {
        const auto value = number(v, INT32_MIN, INT32_MAX) / (scale > 0 ? scale : 1);
        require(std::abs(value) <= 10000, "Invalid sculpt displacement");
        return static_cast<float>(value);
    };
    for (const auto& host : array(morphs, "sculpt", 256)) {
        const auto name = text(host.at("host"));
        SculptHost mesh;
        if (host.contains("vertices")) mesh.vertices = integer(host.at("vertices"), 65536);
        for (const auto& v : array(host, "data", 65536)) {
            require(v.is_array() && v.size() == 4, "Invalid sculpt vertex");
            const auto index = integer(v.at(0), UINT16_MAX);
            require(!mesh.vertices || index < mesh.vertices, "Sculpt vertex outside its host");
            const Vec3 delta{point(v.at(1)), point(v.at(2)), point(v.at(3))};
            require(mesh.offsets.emplace(index, delta).second, "Repeated sculpt vertex");
        }
        require(out.sculpt.emplace(name, std::move(mesh)).second, "Duplicate sculpt host");
    }
}

Json metadata(const Json& root)
{
    Json extras = Json::object();
    for (const auto& [key, value] : root.items()) {
        if (key == "version" || key == "headParts" || key == "tintInfo" || key == "mods" ||
            key == "modNames" || key == "bodyMorphs" || key == "overrides" || key == "skinOverrides" ||
            key == "faceTextures" || key == "transforms" || key == "ormEquipment" || key == "ormOverlays") continue;
        if (key == "morphs" || key == "actor") {
            for (const auto& [name, field] : value.items()) {
                if (key == "actor" && (name == "weight" || name == "hairColor" || name == "headTexture")) continue;
                if (key == "morphs" && (name == "default" || name == "sculpt" ||
                    name == "sculptDivisor" || name == "custom")) continue;
                extras[key][name] = field;
            }
        } else {
            extras[key] = value;
        }
    }
    return extras;
}

}  // namespace

AppearanceData readExtras(const Json& root,bool preset)
{
    require(root.is_object(), "Expected an appearance object");
    AppearanceData out;
    if (root.contains("morphs") && !root.at("morphs").is_null()) readMorphs(root.at("morphs"), out,preset);
    for (const auto& row : array(root, "bodyMorphs", 8192)) {
        const auto name = morphName(row.at("name"));
        const auto& values=array(row, "keys", 4096);
        if (!row.contains("value") && values.empty()) continue;
        auto& keys=out.body[name];
        if (row.contains("value")) keys["RSMLegacy"]=scalar(row.at("value"));
        for (const auto& key:values) {
            keys[morphName(key.at("key"))]=scalar(key.at("value"));
        }
        require(keys.size()<=4096,"Too many owners on one body morph");
    }
    for (const auto& row : array(root, "overrides", 4096)) {
        out.overrides.push_back({text(row.at("node"), true), properties(row)});
    }
    for (const auto& row : array(root, "skinOverrides", 4096)) {
        out.skin.push_back({integer(row.at("slotMask"), UINT32_MAX, true), firstPerson(row), properties(row)});
    }
    if (root.contains("ormOverlays")) out.overlays = root.at("ormOverlays").get<bool>();
    for (const auto& row : array(root, "ormEquipment", 4096)) {
        out.gear.push_back({text(row.at("item")), text(row.at("addon"), true), text(row.at("node"), true),
            row.at("weapon").get<bool>(), firstPerson(row), properties(row)});
    }
    for (const auto& row : array(root, "transforms", 4096)) {
        NodeTransform t{text(row.at("node"), true), firstPerson(row), {}};
        for (const auto& key : array(row, "keys", 512)) {
            require(t.keys.emplace(text(key.at("name"), true), properties(key)).second, "Duplicate transform key");
        }
        if (row.contains("ormKeepEmpty")) t.keepEmpty=row.at("ormKeepEmpty").get<bool>();
        out.transforms.push_back(std::move(t));
    }
    for (const auto& row : array(root, "faceTextures", 16)) {
        auto path = text(row.at("texture"), true);
        checkTexture(path);
        require(out.faceTextures.emplace(integer(row.at("index"), 15), std::move(path)).second,
            "Duplicate face texture");
    }
    const auto unknown = metadata(root);
    if (!unknown.empty()) out.metadata = unknown.dump();
    return out;
}

Json writeExtras(const AppearanceData& data)
{
    Json root = data.metadata.empty() ? Json::object() : metadata(parseJson(data.metadata));
    for (const auto& [name, value] : data.custom) {
        root["morphs"]["custom"].push_back({{"name", name}, {"value", value}});
    }
    // Use RaceMenu's normal integer representation whenever it is lossless.
    // Older unscaled data and exact floating-point editor offsets also exist.
    if (!data.sculpt.empty()) {
        const auto exact = [](float n) {
            return std::isfinite(n) && static_cast<float>(std::round(n * 10000.0) / 10000.0) == n;
        };
        bool scaled = true;
        for (const auto& [name, host] : data.sculpt) {
            for (const auto& [index, v] : host.offsets) {
                require(std::abs(v.x) <= 10000 && std::abs(v.y) <= 10000 && std::abs(v.z) <= 10000,
                    "Invalid editor offset");
                scaled &= exact(v.x) && exact(v.y) && exact(v.z);
            }
        }
        root["morphs"]["sculptDivisor"] = scaled ? 10000 : -1;
        for (const auto& [name, host] : data.sculpt) {
            Json rows = Json::array();
            for (const auto& [i, v] : host.offsets) {
                if (scaled) {
                    rows.push_back({i, std::lround(v.x * 10000.0), std::lround(v.y * 10000.0),
                        std::lround(v.z * 10000.0)});
                } else {
                    rows.push_back({i, v.x, v.y, v.z});
                }
            }
            root["morphs"]["sculpt"].push_back({{"host", name}, {"vertices", host.vertices}, {"data", rows}});
        }
    }
    for (const auto& [name, values] : data.body) {
        Json keys = Json::array();
        values.inOrder([&](const std::string& key,float value) {
            keys.push_back({{"key", key}, {"value", value}});
        });
        root["bodyMorphs"].push_back({{"name", name}, {"keys", keys}});
    }
    for (const auto& row : data.overrides) {
        root["overrides"].push_back({{"node", row.node}, {"values", propertyList(row.values)}});
    }
    for (const auto& row : data.skin) {
        root["skinOverrides"].push_back({{"slotMask", row.slotMask}, {"firstPerson", row.firstPerson},
            {"values", propertyList(row.values)}});
    }
    if (data.overlays) root["ormOverlays"] = *data.overlays;
    for (const auto& row : data.gear) {
        root["ormEquipment"].push_back({{"item", row.item}, {"addon", row.addon}, {"node", row.node},
            {"weapon", row.weapon}, {"firstPerson", row.firstPerson}, {"values", propertyList(row.values)}});
    }
    for (const auto& t : data.transforms) {
        Json keys = Json::array();
        for (const auto& name:t.keys.registrationOrder())
            keys.push_back({{"name", name}, {"values", propertyList(t.keys.at(name))}});
        root["transforms"].push_back({{"node", t.node}, {"firstPerson", t.firstPerson}, {"keys", keys}});
        if (t.keepEmpty) root["transforms"].back()["ormKeepEmpty"]=true;
    }
    for (const auto& [index, path] : data.faceTextures) {
        root["faceTextures"].push_back({{"index", index}, {"texture", path}});
    }
    return root;
}

}  // namespace detail

bool AppearanceData::empty() const
{
    return custom.empty() && sculpt.empty() && body.empty() && overrides.empty() && skin.empty() &&
        gear.empty() && !overlays && transforms.empty() && faceTextures.empty() && !hair && metadata.empty();
}

std::string serializeAppearance(const AppearanceData& data)
{
    auto root = detail::writeExtras(data);
    if (data.hair) root["actor"]["hairColor"] = *data.hair;
    auto bytes = root.dump();
    cosave::AppearanceBudget{}.json(bytes.size());
    if (parseAppearance(bytes) != data) throw std::invalid_argument("Cannot preserve appearance fields");
    return bytes;
}

AppearanceData parseAppearance(std::string_view bytes)
{
    auto root = detail::parseJson(bytes);
    auto data = detail::readExtras(root);
    if (root.contains("actor") && root.at("actor").contains("hairColor")) {
        data.hair = detail::integer(root.at("actor").at("hairColor"), 0xffffff);
    }
    return data;
}

}  // namespace orm
