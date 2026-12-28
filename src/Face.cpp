#include "orm/Face.h"
#include "orm/FaceChannels.h"
#include "orm/HeadParts.h"
#include "orm/Text.h"

#include <bit>
#include <cstring>
#include <iterator>
#include <stdexcept>

namespace orm::face {
namespace {

constexpr std::string_view base = "actors\\character\\facegenmorphs\\";
bool safe(std::string_view path, std::string_view suffix)
{
    if (path.empty() || path.size() > 512 || path.find_first_of(":*?\"<>|") != path.npos ||
        !lower(path).ends_with(suffix) || path.contains(";;")) return false;
    for (auto part : split(path, '\\')) if (part.empty() || part.ends_with('.')) return false;
    return true;
}

std::pair<std::string_view, std::vector<std::string_view>> assignment(std::string_view line)
{
    const auto equal = line.find('=');
    if (equal == line.npos) return {};
    auto values = line.substr(equal + 1);
    values = values.substr(0, values.find_first_of(";#"));
    return {trim(line.substr(0, equal)), split(values, ',')};
}

std::array<Sliders, 2> parseSliders(std::string_view bytes, bool extended)
{
    std::array<Sliders, 2> maps;
    unsigned sex{};
    eachLine(bytes, [&](std::string_view line) {
        if (line.front() == '[') {
            const auto tag = lower(line);
            sex = tag.starts_with("[female]") ? 1U : tag.starts_with("[male]") ? 0U : 2U;
            return;
        }
        const auto [name, fields] = assignment(line);
        if (sex > 1 || name.empty() || name.size() > 240 || name.contains(";;") || fields.size() < 3 ||
            maps[sex].size() >= 8192) return;
        Slider s;
        s.name = name;
        s.category = fields[0] == "-1" ? 512U : natural(fields[0]).value_or(0);
        if (s.category < 4 || s.category > 1024 || !std::has_single_bit(s.category)) return;
        const auto type = lower(fields[1]);
        if (!extended && type != "headpart") return;
        if (type == "headpart") {
            s.kind = Slider::Kind::headPart;
            const auto partType = natural(fields[2]);
            if (!partType || *partType > maxSliderType) return;
            s.count = *partType;
        } else if (fields.size() >= 4 && type == "preset") {
            s.kind = Slider::Kind::preset;
            s.positive = fields[2];
            s.count = std::min(255U, natural(fields[3]).value_or(0));
            if (!s.count || s.positive.empty()) return;
        } else if (fields.size() >= 4 && type == "slider") {
            if (lower(fields[2]) != "none") s.negative = fields[2];
            if (lower(fields[3]) != "none") s.positive = fields[3];
            if (s.negative.empty() && s.positive.empty()) return;
        } else return;
        if (s.negative.size() <= 255 && s.positive.size() <= 255) {
            maps[sex].insert_or_assign(lower(name), std::move(s));
        }
    });
    return maps;
}

class Cursor {
public:
    explicit Cursor(std::string_view data) : data_(data) {}
    std::string_view take(std::size_t size)
    {
        if (size > data_.size()) throw std::invalid_argument("Truncated face TRI");
        const auto result = data_.substr(0, size);
        data_.remove_prefix(size);
        return result;
    }
    template<class T> T get()
    {
        T t{};
        std::memcpy(&t, take(sizeof(T)).data(), sizeof(T));
        return t;
    }
private:
    std::string_view data_;
};

}  // namespace

std::string pathKey(std::string_view path)
{
    auto key = lower(trim(path));
    std::ranges::replace(key, '/', '\\');
    if (key.starts_with("meshes\\")) key.erase(0, 7);
    return key;
}

std::optional<SliderInfo> sliderInfo(const Sliders& definitions, std::string_view callback)
{
    if (!callback.starts_with(callbackPrefix)) return {};
    const auto name = callback.substr(callbackPrefix.size());
    if (name.empty() || name.size() > 240) return {};
    const auto it = definitions.find(lower(name));
    if (it == definitions.end()) return {};
    const auto ordinal = static_cast<std::uint32_t>(std::distance(definitions.begin(), it));
    SliderInfo info{morphIndexBase + ordinal, it->second.kind, std::nullopt};
    if (info.subType == Slider::Kind::headPart) info.partType = it->second.count;
    return info;
}

void Catalog::load(std::string_view plugin, const Reader& read, CatalogOptions options)
{
    const auto folder = std::string(plugin) + "\\";
    if (auto ini = options.extendedMorphs && options.morphExtensions ? read(folder + "morphs.ini") : std::nullopt) {
        eachLine(*ini, [&](std::string_view line) {
            const auto [key, fields] = assignment(line);
            if (lower(key) != "extension" || fields.size() < 2 || extensions_.size() >= 65536) return;
            const auto host = pathKey(fields.front());
            if (!safe(host, ".tri")) return;
            auto& list = extensions_[host];
            for (std::size_t i = 1; i < fields.size() && list.size() < 256; ++i) {
                auto file = pathKey(fields[i]);
                if (file.starts_with(':')) file.erase(0, 1);
                else if (!file.starts_with(base)) file = std::string(base) + "morphs\\" + file;
                if (safe(file, ".tri") && std::ranges::find(list, file) == list.end()) list.push_back(std::move(file));
            }
        });
    }
    auto ini = read(folder + "races.ini");
    if (!ini) return;
    std::map<std::string, std::array<Sliders, 2>> cache;
    eachLine(*ini, [&](std::string_view line) {
        const auto [race, files] = assignment(line);
        if (race.empty() || race.size() > 255 || files.empty() || races_.size() >= 8192) return;
        auto& dest = races_[lower(race)];
        for (auto file : files) {
            auto path = file.starts_with(':') ? pathKey(file.substr(1)) : folder + pathKey(file);
            if (!safe(path, ".ini") || (cache.size() >= 512 && !cache.contains(path))) continue;
            auto [it, first] = cache.try_emplace(path);
            if (first) if (auto text = read(path)) it->second = parseSliders(*text, options.extendedMorphs);
            for (unsigned sex = 0; sex <= 1; ++sex) {
                for (const auto& [name, slider] : it->second[sex]) {
                    if (dest[sex].size() < 8192) dest[sex].insert_or_assign(name, slider);
                }
            }
        }
    });
}

bool Catalog::inherit(std::string_view race,std::string_view source,bool female)
{
    if (race.empty() || lower(race)==lower(source) || races_.size()>=8192) return false;
    const auto& models=sliders(source,female);
    if (models.empty()) return false;
    auto& dest=races_[lower(race)][female ? 1 : 0];
    const auto before=dest.size();
    for (const auto& [key,slider] : models) {
        if (dest.size()>=8192) break;
        dest.try_emplace(key,slider);
    }
    return dest.size()>before;
}

bool Catalog::bindHost(std::string_view host,std::string_view source,std::uint32_t vertices,std::uint32_t sourceVertices)
{
    if (!vertices || vertices!=sourceVertices || vertices>65535 || extensions_.size()>=8192) return false;
    const auto name=pathKey(host);
    if (extensions_.contains(name) || !safe(name,".tri")) return false;
    const auto& models=extensions(source);
    return !models.empty() && extensions_.emplace(name,models).second;
}

const Sliders& Catalog::sliders(std::string_view race, bool female) const
{
    static const Sliders empty;
    const auto it = races_.find(lower(race));
    return it == races_.end() ? empty : it->second[female ? 1 : 0];
}

const std::vector<std::string>& Catalog::extensions(std::string_view host) const
{
    static const std::vector<std::string> empty;
    const auto it = extensions_.find(pathKey(host));
    return it == extensions_.end() ? empty : it->second;
}

float Slider::minimum(float multiplier) const { return kind==Kind::headPart ? -1.F : negative.empty() ? 0.F : -multiplier; }
float Slider::maximum(float multiplier) const
{
    if (kind == Kind::preset) return static_cast<float>(count);
    return positive.empty() ? 0.0F : multiplier;
}
float Slider::step(float interval) const { return kind == Kind::continuous ? interval : 1.0F; }

std::pair<std::string, float> Slider::target(float value) const
{
    if (value == 0 || !std::isfinite(value) || kind == Kind::headPart) return {};
    if (kind == Kind::preset) {
        if (value < 1 || value > static_cast<float>(count) || std::trunc(value) != value) return {};
        return {positive + std::to_string(static_cast<unsigned>(value)), 1.0F};
    }
    return {value < 0 ? negative : positive, std::min(std::abs(value), 10.0F)};
}

MorphValues weights(const Sliders& sliders, const MorphValues& custom)
{
    MorphValues result;
    for (const auto& [key, value] : channels(custom)) {
        const auto it = sliders.find(key);
        if (it != sliders.end()) {
            auto [name, factor] = it->second.target(value);
            if (!name.empty() && factor) result[lower(name)] += factor;
        }
    }
    return result;
}

Tri parseTri(std::string_view bytes)
{
    static_assert(std::endian::native == std::endian::little && sizeof(Delta) == 6);
    Cursor input(bytes);
    if (input.take(8) != "FRTRI003") throw std::invalid_argument("Invalid face TRI signature");
    const auto h = input.get<std::array<std::uint32_t, 14>>();
    const std::size_t vertices = h[0], tris = h[1], quads = h[2], uv = h[5], morphs = h[7];
    if (!vertices || vertices > 65535 || tris + quads > 1'000'000 || uv > 1'000'000 || morphs > 8192 ||
        vertices * morphs > 16'777'216 || h[9] > 1'000'000) {
        throw std::invalid_argument("Unsupported face TRI dimensions");
    }
    input.take((vertices + h[9]) * 12);
    const auto indices = (tris * 3 + quads * 4) * 4;
    input.take(indices);
    if (uv) input.take(uv * 8 + indices);
    Tri tri{h[0], {}};
    for (std::size_t i = 0; i < morphs; ++i) {
        const auto n = input.get<std::uint32_t>();
        if (!n || n > 1024) throw std::invalid_argument("Invalid TRI shape name");
        auto name = input.take(n);
        if (name.back() == '\0') name.remove_suffix(1);
        if (name.empty() || name.contains('\0')) throw std::invalid_argument("Malformed TRI shape name");
        auto scale = input.get<float>();
        if (!std::isfinite(scale) || std::abs(scale) > 100) throw std::invalid_argument("Invalid TRI scale");
        const auto deltas = input.take(vertices * sizeof(Delta));
        auto [it, added] = tri.shapes.try_emplace(lower(name));
        if (!added) continue;
        it->second.scale = scale;
        it->second.deltas.resize(vertices);
        std::memcpy(it->second.deltas.data(), deltas.data(), deltas.size());
    }
    return tri;
}

bool Tri::add(std::span<Vec3> output, std::string_view name, float value) const
{
    if (vertices != output.size() || !std::isfinite(value) || std::abs(value) > 100) return false;
    const auto it = shapes.find(lower(name));
    if (it == shapes.end() || it->second.deltas.size() != vertices) return false;
    const float scale = it->second.scale * value;
    for (std::size_t i = 0; i < vertices; ++i) {
        const auto& d = it->second.deltas[i];
        output[i].x += d.x * scale;
        output[i].y += d.y * scale;
        output[i].z += d.z * scale;
    }
    return true;
}

const SculptHost* findSculpt(const AppearanceData& data, std::string_view host)
{
    const auto id = pathKey(host);
    for (const auto& [path, sculpt] : data.sculpt) if (pathKey(path) == id) return &sculpt;
    return nullptr;
}

bool addSculpt(std::span<Vec3> output, const SculptHost& sculpt)
{
    if ((sculpt.vertices && sculpt.vertices != output.size()) ||
        (!sculpt.offsets.empty() && sculpt.offsets.rbegin()->first >= output.size())) return false;
    for (const auto& [i, d] : sculpt.offsets) {
        output[i].x += d.x;
        output[i].y += d.y;
        output[i].z += d.z;
    }
    return true;
}

}  // namespace orm::face
