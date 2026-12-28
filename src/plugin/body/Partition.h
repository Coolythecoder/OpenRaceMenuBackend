// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "obm/SkinStream.h"
#include "obm/TopologyCache.h"
#include <RE/Skyrim.h>
#include <REX/W32/KERNEL32.h>
#include <atomic>
#include <functional>
#include <memory>

namespace orm::plugin::body {
class CriticalLock {
public:
    explicit CriticalLock(REX::W32::CRITICAL_SECTION& section) : section_(section) { REX::W32::EnterCriticalSection(&section_); }
    ~CriticalLock() {unlock();}
    void lock() noexcept {REX::W32::EnterCriticalSection(&section_);}
    void unlock() noexcept {REX::W32::LeaveCriticalSection(&section_);}
    CriticalLock(const CriticalLock&)=delete;
    CriticalLock& operator=(const CriticalLock&)=delete;
private: REX::W32::CRITICAL_SECTION& section_;
};

// Skyrim VR ends NiSkinInstance at 0x68. It has no per-skin critical
// section at 0x60. Use the renderer section for all partition access on VR,
// including the cached-mesh check that holds no other lock. This is a recursive
// Win32 section. outsideSceneLocks releases and reacquires both entries.
inline auto& skinSection([[maybe_unused]] RE::NiSkinInstance& skin)
{
#ifdef ORM_SKYRIM_VR
    static_assert(sizeof(RE::NiSkinInstance)==0x68);
    auto* renderer=RE::BSGraphics::Renderer::GetSingleton();
    if (!renderer) throw obm::Error("Renderer unavailable for VR skin update");
    return renderer->GetLock();
#else
    return skin.lock;
#endif
}

using Indices = std::vector<std::uint16_t>;
using DrawCache = obm::TopologyCache<REX::W32::ID3D11Buffer>;
obm::PartitionStreams streamOf(const RE::NiSkinPartition& part, bool dynamic);
Indices readTopology(const RE::NiSkinPartition& skin);
std::optional<std::span<const std::int32_t>> lockedNormals(RE::BSGeometry& geometry,const obm::SkinStream& stream);
std::size_t shade(RE::BSGeometry& geometry, const obm::SkinStream& stream,
    obm::Bytes& bytes, const Indices& indices);
RE::NiPointer<RE::NiSkinPartition> privatePartition(RE::NiSkinPartition* original,
    const obm::PartitionStreams& streams, obm::Bytes& bytes,
    const std::function<void(RE::NiSkinPartition*,const std::function<void()>&)>& beforeUpload = {});

bool ownedGeometry(RE::Actor& actor, RE::BSGeometry& geometry, const RE::NiSkinInstance& skin, bool retained=false);

// The caller holds the renderer and skin locks. Only take the spin lock
// during the actual dynamic data snapshots and the final compare-and-commit.
struct PositionBuffer {
    void* address{};
    obm::Bytes bytes;
    PositionBuffer(RE::BSGeometry& shape, const obm::SkinStream& stream);
    bool publish(RE::BSGeometry& shape, std::span<const std::uint8_t> result) const;
};

struct FaceLighting {
    RE::NiPointer<RE::NiSkinPartition> published;
    void* dynamicAddress{};
    DrawCache topology;
    obm::LightingEdit lighting;
    std::atomic<std::uint64_t> revision{};
    void update(RE::Actor& actor, RE::BSGeometry& shape, bool restore);
};
void scheduleLighting(RE::FormID actor, const RE::NiPointer<RE::BSGeometry>& shape,
    std::shared_ptr<FaceLighting>& state, bool restore);
} // namespace orm::plugin::body
