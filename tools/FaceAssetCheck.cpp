#include "orm/Face.h"
#include "orm/Text.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>

namespace fs = std::filesystem;

std::optional<std::string> bytes(const fs::path& path)
{
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream || stream.tellg() <= 0 || stream.tellg() > 128 * 1024 * 1024) return {};
    std::string data(static_cast<std::size_t>(stream.tellg()), '\0');
    stream.seekg(0);
    if (!stream.read(data.data(), data.size())) return {};
    return data;
}

int main(int argc, char** argv)
{
    using namespace orm::face;
    unsigned parsed{}, failed{}, targets{}, changed{};
    for (int i = 1; i < argc; ++i) {
        fs::path root(argv[i]);
        for (const auto& entry : fs::recursive_directory_iterator(root)) {
            const auto& path = entry.path();
            if (!entry.is_regular_file()) continue;
            if (orm::lower(path.filename().string()) == "races.ini") {
                const auto folder = path.parent_path();
                Catalog catalog;
                catalog.load(folder.filename().string(), [&](auto relative) { return bytes(folder.parent_path() / relative); });
                std::cout << root.filename() << " races " << catalog.raceCount() << ", hosts " << catalog.hostCount()
                          << ", Nord male/female sliders " << catalog.sliders("NordRace", false).size() << "/"
                          << catalog.sliders("NordRace", true).size() << '\n';
                std::set<std::string> found, visited;
                for (const auto& [host, exts] : catalog.hosts()) {
                    for (const auto& ext : exts) {
                        if (!visited.insert(ext).second) continue;
                        auto data = bytes(root / "meshes" / ext);
                        if (!data) continue;
                        const auto tri = parseTri(*data);
                        for (const auto& [key, shape] : tri.shapes) {
                            if (found.contains(key)) continue;
                            std::vector<orm::Vec3> v(tri.vertices);
                            if (tri.add(v, key, 1) && std::ranges::any_of(v, [](auto p) { return p != orm::Vec3{}; })) found.insert(key);
                        }
                    }
                }
                for (bool female : {true, false}) {
                    const auto& sliders = catalog.sliders("NordRace", female);
                    for (const auto& [key, s] : sliders) {
                        for (auto x : {s.minimum(), s.maximum()}) {
                            auto [name, weight] = s.target(x);
                            if (name.empty()) continue;
                            ++targets;
                            if (found.contains(orm::lower(name))) ++changed;
                            else if (targets - changed < 10) std::cerr << "No extension deformation " << name << '\n';
                        }
                    }
                }
            }
            if (orm::lower(path.extension().string()) != ".tri") continue;
            auto data = bytes(path);
            if (!data || !data->starts_with("FRTRI003")) continue;
            try {
                auto tri = parseTri(*data);
                ++parsed;
            } catch (const std::exception& e) {
                if (failed++ < 10) std::cerr << path.filename() << " " << e.what() << '\n';
            }
        }
    }
    std::cout << "TRIs parsed " << parsed << ", rejected " << failed << ", head slider targets with displacement "
              << changed << "/" << targets << '\n';
    return !parsed || failed || (targets && !changed);
}
