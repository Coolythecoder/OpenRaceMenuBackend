#pragma once

#include <cstdint>
#include <memory>
#include <unordered_map>

#include "orm/interop/FixedString.h"
#include "orm/interop/IPluginInterface.h"

namespace SKSE {class SerializationInterface;}

namespace orm::interop {

using StringIdMap=std::unordered_map<std::uint32_t,std::shared_ptr<FixedString>>;

// Private slots following the public NiTransform v3 methods. Both use
// SKSE's current serialization callback and the same release CRT as the game.
class TransformInterface : public INiTransformInterface {
public:
    virtual void Save(SKSE::SerializationInterface*,std::uint32_t)=0;
    virtual bool Load(SKSE::SerializationInterface*,std::uint32_t,const StringIdMap&)=0;
};

}  // namespace orm::interop
