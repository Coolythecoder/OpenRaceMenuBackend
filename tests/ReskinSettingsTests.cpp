// SPDX-License-Identifier: GPL-3.0-or-later
#include "Settings.h"
#include "../src/companion/SkinIni.h"
#include "orm/PanelTints.h"

#include <chrono>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
using openrm::Settings;
using RGB = std::array<int, 3>;

void check(bool ok, const char* reason)
{
    if (!ok) throw std::runtime_error(reason);
}

struct Fixture {
    const fs::path root = fs::temp_directory_path() /
        ("orm-skin-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const fs::path ini = root / "openrm.ini";
    const fs::path skin = root / "skin.ini";
    Fixture() { check(fs::create_directory(root), "Could not create test folder"); }
    ~Fixture()
    {
        std::error_code ignored;
        fs::remove(ini, ignored);
        fs::remove(skin, ignored);
        fs::remove(root, ignored);
    }
};

void writeFile(const fs::path& path, std::string_view text)
{
    std::ofstream out(path, std::ios::binary);
    out << text;
    out.close();
    check(out.good(), "Could not write test input");
}

std::string contents(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
}  // namespace

int main(int argc,char** argv)
try {
    const Fixture f;
    constexpr auto base = "[BottomBar]\r\nfButtonScale=1.5\r\niWrapWidth=919\r\niRowSpacing=8\r\n"
        "[Text]\r\nbUppercaseTitles=true\r\n[Thumbnails]\r\nsHeadColor=90,91,92\r\n"
        "[Presets]\r\nbShowDate=1\r\nbShowSize=0\r\nsSortBy=date\r\nsDateFormat=relative\r\n";
    writeFile(f.ini, base);
    const auto original = Settings::Load(f.ini);
    check(original.uppercaseTitles && !original.uppercaseTabs && original.diamondSwatches &&
        original.bottomBarButtonScale == 1.5f && original.thumbnailHead == RGB{90,91,92}, "Original settings changed");
    check(!fs::exists(f.skin), "Reading the base created skin.ini");
    if (argc==2) {
        writeFile(f.skin,contents(argv[1]));
        const auto frost=Settings::Load(f.ini);
        check(frost.uppercaseTitles && frost.uppercaseTabs && !frost.diamondSwatches &&
            frost.bottomBarRowSpacing==5 && frost.thumbnailHead==RGB{212,218,224} &&
            frost.thumbnailHair==RGB{34,43,55} && frost.thumbnailBackground==RGB{39,48,60} &&
            frost.presetShowDate && frost.presetSortBy=="date","Frost theme or preset defaults changed");
        orm::menu::PanelTints palette;
        check(orm::skin::read(f.skin,[&](auto section,auto key,auto value) {
            palette.setting(section,key,value);
        }),"Frost panel tints unreadable");
        int count{};
        palette.pending([&](const char*,const auto& rgb) {
            if (rgb[0]<rgb[1] && rgb[1]<rgb[2]) ++count;
            return true;
        });
        check(count==5,"Expected five cool panel colors");
    }

    constexpr auto theme = "\xEF\xBB\xBF[ TeXt ] # header\r\nbUppercaseTitles = fALSe ; comment\r\n"
        "bUppercaseTabs=1\nbUppercaseCategories=TRUE\n[Colors]\nbDiamondSwatches=0\n"
        "[BottomBar]\nfButtonScale=0.5\niRowSpacing=100\niWrapWidth=0\n"
        "[Thumbnails]\nsHeadColor=0, 255, 32\nsHAIRColor=100,101,102 # RGB\nsBackgroundColor=1,2,3\n"
        "[Presets]\nbShowDate=0\nbShowSize=1\nsSortBy=size\nsDateFormat=other\n"
        "[Palette]\nAccent = #FF00aa # other consumer";
    writeFile(f.skin, theme);
    const auto styled = Settings::Load(f.ini);
    check(!styled.uppercaseTitles && styled.uppercaseTabs && styled.uppercaseCategories &&
        !styled.diamondSwatches, "Text or swatch overrides");
    check(styled.bottomBarButtonScale == 0.5f && styled.bottomBarRowSpacing == 100 &&
        styled.bottomBarWrapWidth == 0, "Bottom bar limits");
    check(styled.thumbnailHead == RGB{0,255,32} && styled.thumbnailHair == RGB{100,101,102} &&
        styled.thumbnailBackground == RGB{1,2,3}, "Thumbnail colors");
    check(styled.presetShowDate && !styled.presetShowSize && styled.presetSortBy == "date" &&
        styled.presetDateFormat == "relative", "Theme changed saved preset preferences");
    bool hex = false;
    check(orm::skin::read(f.skin, [&](auto section, auto key, auto value) {
        if (section == "palette" && key == "accent") hex = value == "#FF00aa";
    }) && hex, "Palette color lost its leading hash");
    check(contents(f.ini) == base && contents(f.skin) == theme, "Reading settings changed a file");
    check(Settings::Save(f.ini, "Presets", "bShowSize", "1") && Settings::Load(f.ini).presetShowSize &&
        contents(f.skin) == theme, "Preset save was redirected or ignored");

    writeFile(f.skin, "[Text]\nbUppercaseTitles=maybe\nbUppercaseTabs=1\nbUppercaseTabs=bad\n"
        "[broken\nbUppercaseTitles=0\n[BottomBar]\nfButtonScale=nan\nfButtonScale=2.1\n"
        "iWrapWidth=-1\niWrapWidth=1000001\niRowSpacing=2.5\niRowSpacing=101\n"
        "[Thumbnails]\nsHeadColor=1,2,999\nsHeadColor=1,2,3garbage\n");
    const auto partial = Settings::Load(f.ini);
    check(partial.uppercaseTitles && partial.uppercaseTabs && partial.diamondSwatches &&
        partial.thumbnailHead == original.thumbnailHead && partial.bottomBarButtonScale == 1.5f &&
        partial.bottomBarWrapWidth == 919 && partial.bottomBarRowSpacing == 8, "Invalid overrides replaced valid settings");

    std::string bounded = "[Text]\nbUppercaseTabs=1\n;";
    bounded.resize(64 * 1024, 'x');
    writeFile(f.skin, bounded);
    check(Settings::Load(f.ini).uppercaseTabs, "Exact size limit rejected");
    writeFile(f.skin, bounded + "x");
    check(!Settings::Load(f.ini).uppercaseTabs, "Oversized theme partially applied");
    bounded.back() = '\0';
    writeFile(f.skin, bounded);
    check(!Settings::Load(f.ini).uppercaseTabs, "Binary theme partially applied");
    fs::remove(f.skin);
    const auto restored = Settings::Load(f.ini);
    check(restored.uppercaseTitles && !restored.uppercaseTabs && restored.presetShowSize,
        "Removed theme persisted or preset preference lost");
    std::cout << "Verified optional skin overrides, file limits, removal and preset saves.\n";
    return 0;
} catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 1;
}
