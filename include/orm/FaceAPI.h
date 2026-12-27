#pragma once

#include "orm/AppearanceData.h"
#include "orm/interop/IPluginInterface.h"
#include "orm/interop/FixedString.h"

#include <functional>

namespace RE { class TESNPC; }

namespace orm::interop {
struct FaceMorphs : IPluginInterface {
    virtual float GetMorphValueByName(RE::TESNPC*,const FixedString&) = 0;
    virtual void SetMorphValue(RE::TESNPC*,const FixedString&,float) = 0;
};
}  // namespace orm::interop

namespace orm::face {

struct Callbacks {
    std::function<MorphValues(RE::TESNPC&)> get;
    std::function<void(RE::TESNPC&,std::string_view,float)> set;
    std::function<void()> reset;
};
class Provider final : public interop::FaceMorphs {
public:
    explicit Provider(Callbacks callbacks) : callbacks_(std::move(callbacks)) {}
    // The original reports its serialization version for this service.
    std::uint32_t GetVersion() override {return 2;}
    void Revert() override;
    float GetMorphValueByName(RE::TESNPC*,const interop::FixedString&) override;
    void SetMorphValue(RE::TESNPC*,const interop::FixedString&,float) override;
private:
    Callbacks callbacks_;
};

bool change(MorphValues&,std::string_view name,float value,bool keepZero = false);
void inherit(MorphValues& values,const MorphValues& defaults);

}  // namespace orm::face
