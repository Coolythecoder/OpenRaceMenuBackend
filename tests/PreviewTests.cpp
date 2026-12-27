#include "orm/Preview.h"

#include <array>
#include <cstdlib>
#include <iostream>

namespace {
struct NPC {
    bool dynamic{true};
    int* faceData{};
    int* headParts{};
    int* headRelatedData{};
    int* tintLayers{};
    bool IsDynamicForm() const { return dynamic; }
};

struct Subject {
    NPC* base{};
    bool player{};
    bool cell{};
    bool dynamic{true};
    bool IsDynamicForm() const { return dynamic; }
    bool IsPlayerRef() const { return player; }
    bool GetParentCell() const { return cell; }
    NPC* GetActorBase() const { return base; }
};

void check(bool condition)
{
    if (!condition) {
        std::cerr << "Preview isolation or API check failed\n";
        std::exit(EXIT_FAILURE);
    }
}
}

int main()
{
    using orm::isolatedPreview;
    using API = orm::PreviewAPI;
    API api{sizeof(API), [](void*, const char*, char*, std::uint32_t) noexcept { return true; },
        [](void*) noexcept {}, [](void*) noexcept {}};
    check(API::valid(&api));
    check(!API::valid(nullptr));
    --api.size;
    check(!API::valid(&api));
    ++api.size;
    api.clear = nullptr;
    check(!API::valid(&api));

    NPC privateData{}, character{};
    Subject actor{&privateData}, player{&character, true};
    check(isolatedPreview(&actor, &player));
    check(!isolatedPreview(&actor, static_cast<Subject*>(nullptr)));
    check(!isolatedPreview(static_cast<Subject*>(nullptr), &player));
    check(!isolatedPreview(&player, &player));
    for (auto invalid : std::array{Subject{nullptr}, Subject{&privateData, true},
             Subject{&privateData, false, true}, Subject{&privateData, false, false, false},
             Subject{&character}}) {
        check(!isolatedPreview(&invalid, &player));
    }
    privateData.dynamic = false;
    check(!isolatedPreview(&actor, &player));
    privateData.dynamic = true;
    int object{};
    for (auto member : {&NPC::faceData, &NPC::headParts, &NPC::headRelatedData, &NPC::tintLayers}) {
        privateData.*member = character.*member = &object;
        check(!isolatedPreview(&actor, &player));
        privateData.*member = nullptr;
        check(isolatedPreview(&actor, &player));
    }
}
