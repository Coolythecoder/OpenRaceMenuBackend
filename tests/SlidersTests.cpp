#include "orm/Sliders.h"
#include "orm/MenuLabels.h"

#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {

void check(bool ok, const char* message)
{
    if (!ok) {
        throw std::runtime_error(message);
    }
}

struct Race {
    std::vector<int> sliders;
};

struct Menu {
    std::vector<Race> sliderData[2];
    std::uint64_t unk188 = 0;
};

void testSelection()
{
    Menu data;
    check(!orm::nativeSlider(data, 0, 0), "No loaded races");
    data.sliderData[0] = {Race{{10, 11}}, Race{{20}}};
    data.sliderData[1] = {Race{{30}}, Race{{40}}};
    check(orm::nativeSlider(data, 0, 1) == &data.sliderData[0][0].sliders[1], "Slider ID");
    check(orm::nativeSlider(data, 1, 0) == &data.sliderData[1][0].sliders[0], "Sex selection");
    for (double id : {-1.0, 0.25, 2.0, 4294967296.0, std::numeric_limits<double>::infinity(),
             std::numeric_limits<double>::quiet_NaN()}) {
        check(!orm::nativeSlider(data, 0, id), "Invalid slider ID");
    }
    check(!orm::nativeSlider(data, 2, 0), "Unknown sex");
    data.unk188 = 1;
    check(orm::nativeSlider(data, 0, 0) == &data.sliderData[0][1].sliders[0], "Race changed");
    check(!orm::nativeSlider(data, 0, 1), "Retired slider");
    data.unk188 = 1ULL << 32;
    check(!orm::nativeSlider(data, 0, 0), "Race index must be checked before narrowing");
    check(orm::unsignedId(0xFEABC123u) == 0xFEABC123u, "Light plugin FormID");
    for (const std::uint32_t id:{0x80000000u,0xFD000001u,0xFEABC123u,0xFFFFFFFFu}) {
        const double signedValue=double(id)-4294967296.0;
        check(orm::movieBits(id)==id && orm::movieBits(signedValue)==id && !orm::unsignedId(signedValue),
            "Packed FormID or color must survive AS2 bitwise operations");
    }
    for (double n:{-2147483649.0,4294967296.0,-0.5,0.125,std::numeric_limits<double>::infinity(),
             std::numeric_limits<double>::quiet_NaN()})
        check(!orm::movieBits(n),"Invalid packed number");
}

void testAddonRows()
{
    // 78 native rows followed by two foreign add-ons and a custom face row.
    check(orm::addonRow(1002, 1003, 81) == 80, "Custom ID independent of native count");
    check(orm::addonRow(1000, 1003, 81) == 78, "First add-on after vanilla data");
    check(!orm::addonRow(1002, 1000, 79), "Race change retired old ID");
    check(!orm::addonRow(999, 1003, 81) && !orm::addonRow(1003, 1003, 81) &&
        !orm::addonRow(1000, 1003, 2) && !orm::addonRow(1000, 1000.1, 81) &&
        !orm::addonRow(1000.5, 1003, 81), "Invalid ID or incomplete add-on list");
    int a = 0, b = 1, def = 2;
    const std::array<int*, 3> parts{&a, nullptr, &b};
    check(orm::selectHeadPart<int>(parts, -1, &b, &def) == &def, "Reset to the race's default");
    check(!orm::selectHeadPart<int>(parts, -1, &b, nullptr) &&
        !orm::selectHeadPart<int>(parts, -1, nullptr, &def), "Cannot reset missing or undefined part");
    check(orm::selectHeadPart<int>(parts, 2, nullptr, &def) == &b, "Select existing slot");
    for (double invalid : {-2., -0.5, 0.2, 1., 3., std::numeric_limits<double>::quiet_NaN()}) {
        check(!orm::selectHeadPart<int>(parts, invalid, &b, &def), "Bad slot never selects default");
    }
    check(orm::partLabel("Hair01", "hair01", true) == "Hair01", "Fold editor IDs");
}

void testCatalog()
{
    const int a = 20, b = 10;
    const std::array<const int*, 4> slots{nullptr, &a, nullptr, &b};
    std::vector<std::pair<std::uint32_t, int>> rows;
    orm::visitParts(slots, [&](std::uint32_t index, int value) { rows.emplace_back(index, value); });
    check(rows == decltype(rows){{1, 20}, {3, 10}}, "Preserve native slot indices and order");
    check(orm::partLabel("", "Hair01") == "Hair01", "Editor ID fallback");
    check(orm::partLabel("Hair01", "Hair01") == "Hair01", "Avoid duplicate label");
    check(orm::partLabel("Braid", "Hair01",true)=="Braid <font size='14' color='#666666'>[Hair01]</font>",
        "Scaleform detail markup");
    check(orm::partLabel("Braid", "Hair01") == "Braid [Hair01]", "Disambiguate parts");
}

}  // namespace

int main()
try {
    using orm::menu::displayLabel;
    using orm::menu::displayRow;
    const auto known=[](std::string_view key) { return key == "$Face"; };
    check(displayLabel("Face",true,known)=="$Face", "retain installed translation");
    check(displayLabel("$Face",true,known)=="$Face", "avoid a doubled marker");
    check(displayLabel("Nose width",true,known)=="Nose width", "missing native label");
    check(displayRow("$Nose;;8;;ORM.Face.$Nose;;-1;;1",false,known)=="Nose;;8;;ORM.Face.$Nose;;-1;;1",
        "only strip a missing visible label, never the callback");
    check(displayRow("$tag;;$Eyes;;0",true,known)=="$tag;;Eyes;;0", "category key preserved");
    check(displayRow("tag;;$Face;;0",true,known)=="tag;;$Face;;0", "localized category");
    check(displayRow("$Paint;;folder/$a.dds",false,known)=="Paint;;folder/$a.dds", "paint path preserved");
    check(displayRow("$malformed",false,known)=="$malformed", "reject no rows during label lookup");
    check(displayRow("",true,known).empty(), "empty array slots");
    testSelection();
    testAddonRows();
    testCatalog();
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
