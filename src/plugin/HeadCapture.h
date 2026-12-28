#pragma once

#include "GameTexture.h"
#include "orm/SculptView.h"
#include "orm/HeadFiles.h"

namespace orm::plugin {

// No engine pointers are retained here. Object addresses are opaque
// identity tokens, only compared against a newly enumerated live head.
struct HeadIdentity {
    struct Part {
        RE::FormID id;
        std::string name,model,host;
        std::uintptr_t geometry,positions;
        std::size_t vertices;
        bool operator==(const Part&) const=default;
    };
    RE::FormID actor{},base{},race{};
    bool female{};
    std::uint64_t generation{},preset{};
    std::vector<Part> parts;
    bool operator==(const HeadIdentity&) const=default;
    static HeadIdentity read(RE::Actor& target);
    [[nodiscard]] bool current(RE::Actor& target) const;
};

struct HeadCapture {
    sculpt::Editor editor;
    std::vector<graphics::Paint> paints;
    std::vector<head::Textures> textures;
    std::vector<head::Material> materials;
    std::map<std::string,std::string> templates;
    std::size_t templateBytes{};
    std::optional<sculpt::Index> eyes;
    bool complete{};
    std::vector<TexturePtr> sources;
    TexturePtr faceTint;
    HeadIdentity owner;

    [[nodiscard]] bool current(RE::Actor& target) const;
    bool capture(RE::Actor& target);
    bool captureTint(RE::Actor& target);
    bool publish(RE::Actor& target);
    [[nodiscard]] std::string faceDDS() const;
    [[nodiscard]] std::string encodeNif(std::string tintPath = {}) const;
    bool exportFiles(RE::Actor& target,std::string_view stem) const;
};

}  // namespace orm::plugin
