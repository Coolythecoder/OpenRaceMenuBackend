#pragma once

#include "orm/Text.h"

#include <array>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <span>

namespace orm::menu {

// The movie announces its slider generation after SetOptionSliders. An
// earlier menu-open notification may see generation zero and no tint slots.
struct Publication {
    bool delivered{},announced{};
    bool accept(bool fallback,bool rebuild)
    {
        if (fallback && delivered) return false;
        if (!fallback && announced && !rebuild) return false;
        delivered = true;
        if (!fallback) announced = true;
        return true;
    }
};

// Binding a native function to the stock movie succeeds too. Only count a
// menu delivery after every batch was accepted by the installed movie.
struct EditorDelivery {
    enum class Event { none, accepted, rejected };
    Event record(std::string_view method,bool success)
    {
        const unsigned bit=method=="RSM_AddSliders" ? 1U : method=="RSM_AddTints" ? 2U : 0U;
        if (!bit) return Event::none;
        if (success) accepted|=bit;
        else rejected|=bit;
        if (accepted==3 && !confirmed) {
            confirmed=true;
            return Event::accepted;
        }
        if (rejected==3 && !accepted && !warned) {
            warned=true;
            return Event::rejected;
        }
        return Event::none;
    }
    bool unavailable() const {return warned && !accepted;}
private:
    unsigned accepted{},rejected{};
    bool confirmed{},warned{};
};

// BSFixedString can retain the spelling used by an earlier Papyrus client.
// Normalize the event name only. Callback names and texture paths are data.
inline std::string_view eventName(std::string_view raw)
{
    static constexpr std::string_view known[]{
        "RSM_Initialized","RSM_Reinitialized","RSM_SliderChange","RSM_HairColorChange",
        "RSM_TintColorChange","RSM_TintTextureChange","RSM_OverlayTextureChange",
        "RSM_OverlayColorChange","RSM_OverlayGlowColorChange","RSM_RequestTintSave",
        "RSM_RequestTintLoad","RSM_ToggleLight","RSM_RequestSaveClipboard",
        "RSM_RequestLoadClipboard","RSM_ClipboardData","RSM_ClipboardFinished"
    };
    if (raw.size()<5 || raw.size()>80 || raw[3]!='_') return {};
    const auto fold=[](char c){return c>='A' && c<='Z' ? char(c+'a'-'A') : c;};
    for (auto name : known) {
        if (std::ranges::equal(raw,name,std::ranges::equal_to{},fold,fold)) return name;
    }
    return {};
}

inline std::optional<std::uint32_t> color(std::string_view s)
{
    s = trim(s);
    if (s.empty() || s.size() > 11) return {};
    std::int64_t value{};
    const auto [end, err] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (err != std::errc{} || end != s.data() + s.size() || value < INT32_MIN || value > UINT32_MAX) return {};
    return static_cast<std::uint32_t>(value);
}

inline bool texture(std::string_view path)
{
    if (path.empty()) return true;
    if (path.size() <= 4 || path.size() > 1024 || path.find_first_of(":*?\"<>|") != path.npos ||
        path.contains(";;") || lower(path.substr(path.size() - 4)) != ".dds" ||
        std::ranges::any_of(path, [](unsigned char c) { return c < 32; })) return false;
    for (;;) {
        const auto end = path.find_first_of("/\\");
        const auto part = path.substr(0, end);
        if (part.empty() || part.back() == '.' || part.back() == ' ') return false;
        if (end == path.npos) return true;
        path.remove_prefix(end + 1);
    }
}

// The menu compares paths literally. Keep the equipped spelling first,
// then collect distinct paint textures advertised by playable races.
// OpenRaceMenu 1.0.1 requests the restored hair tint only after the first
// stock paint batch. Its zero is a readback, while a later zero is a real
// palette selection. A race/sex rebuild must not re-arm the readback.
struct HairReadback {
    bool pending{};
    void published(bool first,bool stock)
    {
        if (first) pending=stock;
    }
    bool changesPalette(float value)
    {
        const bool read=pending && value==0;
        pending=false;
        return !read;
    }
};

class Warpaints {
public:
    static constexpr std::size_t limit=4096;
    static constexpr std::string_view stock=R"(Actors\Character\Character Assets\TintMasks\MaleHeadWarPaint_01.dds)";
    static constexpr std::string_view labelPrefix="$Male Warpaint 01;;";
    bool hasStock() const {return !rows.empty() && rows.front().starts_with(labelPrefix);}
    bool add(std::string_view path)
    {
        if ((rows.size()>=limit && hasStock()) || path.empty() || !texture(path)) return false;
        const auto key=canonical(path);
        const bool first=key==lower(stock);
        if ((!first && rows.size()>=limit) || !seen.insert(key).second) return false;
        if (first) {
            // The UI reads the current hair tint only on this exact first row.
            // Preserve the equipped masks at the start of a saturated list.
            if (rows.size()>=limit) {
                const auto& last=rows.back();
                seen.erase(canonical(std::string_view(last).substr(last.find(";;")+2)));
                rows.pop_back();
            }
            rows.insert(rows.begin(),std::string(labelPrefix)+std::string(stock));
            return true;
        }
        const auto file=path.substr(path.find_last_of("/\\")+1);
        auto label=std::string(file.substr(0,file.size()-4));
        std::ranges::replace(label,'_',' ');
        for (std::size_t i=1;i<label.size();++i) {
            const auto curr=label[i],prev=label[i-1];
            if ((curr>='A' && curr<='Z' && prev>='a' && prev<='z') ||
                (curr>='0' && curr<='9' && prev>='A' && prev<='z')) {
                label.insert(i,1,' ');
                ++i;
            }
        }
        rows.push_back(std::move(label)+";;"+std::string(path));
        return true;
    }

    // Race records do not cover every built-in paint. Only supplement
    // missing paths that have a DDS resource in this game session.
    class Files {
        friend class Warpaints;
        std::map<std::string,bool> availability;
    };

    template<class Probe>
    void supplement(Files& files,bool scaleQuest,Probe probe)
    {
        const auto supply=[&](const std::string& name) {
            if (seen.contains(lower(name))) return;
            auto& known=files.availability;
            auto found=known.find(name);
            if (found==known.end()) found=known.emplace(name,probe(name)).first;
            if (found->second) add(name);
        };
        if (rows.size()>=limit) {
            if (!hasStock()) supply(std::string(stock));
            return;
        }
        const auto group=[&](std::string_view base,unsigned count) {
            for (unsigned i=1;i<=count && rows.size()<limit;++i) {
                std::string name=R"(Actors\Character\Character Assets\TintMasks\)";
                name+=base;
                if (i<10) name+='0';
                name+=std::to_string(i)+".dds";
                supply(name);
            }
        };
        // The character menu accepts both male and female masks,
        // including paints that are absent from the player's race.
        for (auto sex : {"MaleHead","FemaleHead"}) {
            group(std::string(sex)+"WarPaint_",10);
            group(std::string(sex)+"NordWarPaint_",5);
        }
        group("ArgonianStripes",6);
        group("FemaleHeadHighElfWarPaint_",4);
        const auto both=[&](std::string_view family,unsigned count) {
            for (auto prefix : {"MaleHead","FemaleHead"}) group(std::string(prefix)+std::string(family),count);
        };
        both("DarkElfWarPaint_",6);
        both("ImperialWarPaint_",5);
        group("KhajiitStripes",4);
        group("KhajiitPaint",4);
        for (auto family : {"OrcWarPaint_","RedguardWarPaint_","WoodElfWarPaint_","BretonWarPaint_"})
            both(family,5);
        both("ForswornTattoo_",4);
        group("MaleHeadBlackBloodTattoo_",2);
        if (scaleQuest) {
            group("BeautyMark_",3);
            group("DragonTattoo_",1);
        }
    }

    std::vector<std::string> rows;
private:
    static std::string canonical(std::string_view path)
    {
        auto key=lower(path);
        std::ranges::replace(key,'/','\\');
        if (key.starts_with("textures\\")) key.erase(0,9);
        return key;
    }
    std::set<std::string> seen;
};

// OpenRaceMenu 1.0.1 keeps its texture list across slider rebuilds and
// compares each incoming path against the entire list. Track successful
// batches per movie, without normalizing spelling or retaining GFx objects.
class WarpaintDelivery {
public:
    void filter(std::vector<std::string>& rows) const
    {
        std::erase_if(rows,[&](const auto& row) {return delivered.contains(row);});
    }
    void accepted(std::span<const std::string> rows)
    {
        for (const auto& row : rows) {
            if (delivered.size()>=Warpaints::limit) break;
            delivered.insert(row);
        }
    }
private:
    std::set<std::string> delivered;
};

struct TintSlot { std::uint32_t type{}, index{}; };
inline std::optional<TintSlot> tintSlot(float address)
{
    if (!(address >= 0 && address < 260000) || std::trunc(address) != address) return {};
    auto n = static_cast<std::uint32_t>(address);
    if (n >= 15000 && n < 256000) return {};
    return TintSlot{n / 1000, n % 1000};
}

// The menu validates text and sends one ordered record per value. Only an
// entire valid sequence can modify the face. Short sequences replace a prefix.
struct Clipboard {
    std::array<float, 23> values{};
    std::size_t count{};
    bool receiving{};
    void begin() { count = 0; receiving = true; }
    void receive(std::string_view key, float value)
    {
        if (!receiving) return;
        const auto index = natural(key);
        if (!index || *index != count || count >= values.size() || !std::isfinite(value) ||
            (count < 19 ? std::abs(value) > 10 : value < -1 || value > 254 || value != std::trunc(value))) {
            receiving = false;
            return;
        }
        values[count++] = value;
    }
    bool finish()
    {
        const bool ok = receiving && count;
        receiving = false;
        return ok;
    }
};

}  // namespace orm::menu
