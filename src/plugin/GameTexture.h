#pragma once

#include "orm/Graphics.h"
#include <RE/Skyrim.h>

namespace orm::plugin {

using TexturePtr = RE::NiPointer<RE::NiSourceTexture>;
TexturePtr sourceTexture(const std::string& path);
TexturePtr faceTintTexture(const std::string& path);

class RenderLock {
public:
    explicit RenderLock(RE::BSGraphics::Renderer& renderer) : RenderLock(renderer.GetLock()) {}
    explicit RenderLock(REX::W32::CRITICAL_SECTION& lock) : lock_(lock)
    {
        REX::W32::EnterCriticalSection(&lock_);
    }
    ~RenderLock() {REX::W32::LeaveCriticalSection(&lock_);}
    RenderLock(const RenderLock&) = delete;
    RenderLock& operator=(const RenderLock&) = delete;
private:
    REX::W32::CRITICAL_SECTION& lock_;
};

}  // namespace orm::plugin
