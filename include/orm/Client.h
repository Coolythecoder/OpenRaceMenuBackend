// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include "orm/interop/IPluginInterface.h"
#include "orm/interop/FaceMorphInterface.h"

// Include orm/TintMaskInterface.h as well if you use TintMask. It needs RE types.
namespace orm::interop { class TintMaskInterface; }

namespace orm::api {

// OpenRaceMenuBackend.dll, x64, borrowed pointers. The export suffix versions
// discovery. Each service has its own exact vtable version, including zero.
using Query = IPluginInterface* (*)(const char*, std::uint32_t) noexcept;
inline constexpr char entryPoint[] = "ORM_GetInterface_v1";
inline constexpr wchar_t moduleName[] = L"OpenRaceMenuBackend.dll";

// OpenRaceMenuBackend 1.2.4+. Borrow the record and strings only during the visit.
struct PaintEntry {
    std::uint32_t kind;          // 0..14 face mask (except 6), 256..259 body, hands, feet, face overlay
    std::uint32_t sourceFormID;  // Quest or race
    std::int32_t sex;            // -1 for quest registrations
    std::int32_t tintIndex;      // -1 for quest registrations
    const char* name;
    const char* textures;        // Diffuse path or original pipe-separated texture channels
};

class PaintCatalog : public IPluginInterface {
public:
    using Visitor = bool (*)(void*, const PaintEntry*) noexcept;
    // Optional asynchronous discovery. Call on the game thread outside the editor after load.
    virtual bool Request() noexcept = 0;
    virtual std::uint32_t Revision() noexcept = 0;
    // Return false from the visitor to stop successfully. Copy any data you need to retain.
    virtual bool Visit(void* context, Visitor visitor) noexcept = 0;
};

struct Service {
    const char* name;
    std::uint32_t version;
};
template<class T> inline constexpr Service service{};
template<> inline constexpr Service service<IBodyMorphInterface>{"BodyMorph", 5};
template<> inline constexpr Service service<INiTransformInterface>{"NiTransform", 3};
template<> inline constexpr Service service<IOverrideInterface>{"Override", 2};
template<> inline constexpr Service service<IOverlayInterface>{"Overlay", 2};
template<> inline constexpr Service service<IItemDataInterface>{"ItemData", 3};
template<> inline constexpr Service service<IActorUpdateManager>{"ActorUpdateManager", 2};
template<> inline constexpr Service service<IAttachmentInterface>{"Attachment", 1};
template<> inline constexpr Service service<IFormTagInterface>{"FormTag", 1};
template<> inline constexpr Service service<IPresetInterface>{"Preset", 1};
template<> inline constexpr Service service<ICommandInterface>{"Command", 0};
template<> inline constexpr Service service<interop::FaceMorphs>{"FaceMorph", 2};
template<> inline constexpr Service service<interop::TintMaskInterface>{"TintMask", 0};
template<> inline constexpr Service service<PaintCatalog>{"ORM_PaintCatalog", 1};

class Client {
public:
    constexpr Client() noexcept = default;
    explicit constexpr Client(Query query) noexcept : query_(query) {}
    // A present export does not imply an available service. Check get() too.
    explicit constexpr operator bool() const noexcept { return query_ != nullptr; }

    template<class Interface>
    [[nodiscard]] Interface* get() const noexcept
    {
        constexpr auto key = service<Interface>;
        static_assert(key.name != nullptr, "Unsupported OpenRaceMenuBackend interface");
        if (!query_) return nullptr;
        auto* api = query_(key.name, key.version);
        if (!api || api->GetVersion() != key.version) return nullptr;
        return static_cast<Interface*>(api);
    }

private:
    Query query_{};
};
}  // namespace orm::api
