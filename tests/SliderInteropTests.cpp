#include "orm/Face.h"
#include "orm/Sliders.h"

#include <nlohmann/json.hpp>
#include <iostream>

namespace {
using Json = nlohmann::json;

struct Value {
    const Json* data{};
    bool IsBool() const { return data && data->is_boolean(); }
    bool IsNumber() const { return data && data->is_number(); }
    bool IsString() const { return data && data->is_string(); }
    bool IsArray() const { return data && data->is_array(); }
    bool IsObject() const { return data && data->is_object(); }
    bool GetBool() const { return data->get<bool>(); }
    double GetNumber() const { return data->get<double>(); }
    const char* GetString() const { return data->get_ref<const std::string&>().c_str(); }
    std::uint32_t GetArraySize() const { return static_cast<std::uint32_t>(data->size()); }
    bool GetElement(std::uint32_t index, Value* dest) const
    {
        if (!IsArray() || index >= data->size()) return false;
        dest->data = &data->at(index);
        return true;
    }
    bool GetMember(const char* key, Value* dest) const
    {
        if (!IsObject() || !data->contains(key)) return false;
        dest->data = &data->at(key);
        return true;
    }
};
}

int main()
try {
    orm::face::Catalog catalog;
    catalog.load("Test.esp", [](std::string_view path) -> std::optional<std::string> {
        if (path.ends_with("races.ini")) return "NordRace = custom.ini";
        if (path.ends_with("custom.ini")) return
            "[Male]\nBrow=8, Preset, Brow, 6\n[Female]\nJaw=8, Slider, Down, Up\nHair=8, HeadPart, 3";
        return {};
    });
    const auto cases = Json::parse(std::cin);
    if (!cases.is_array() || cases.size() < 10) return 1;
    for (const auto& row : cases) {
        const auto callback = orm::addonCallback(Value{&row.at("model")}, row.at("id").get<std::uint32_t>());
        const auto& defs = catalog.sliders("NordRace", row.at("female").get<bool>());
        const auto match = orm::face::sliderInfo(defs, callback);
        const auto expected = row.at("match");
        if (callback != row.at("callback").get<std::string>() || (match.has_value() != !expected.is_null()) ||
            (match && (match->index != expected.at(0).get<std::uint32_t>() ||
                static_cast<unsigned>(match->subType) != expected.at(1).get<std::uint32_t>() ||
                match->partType.value_or(UINT32_MAX) != expected.at(2).get<std::uint32_t>()))) {
            std::cerr << "Unexpected selection in " << row.at("label") << " for " << callback << '\n';
            return 2;
        }
    }
    std::cout << "Verified " << cases.size() << " frontend model queries\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 3;
}
