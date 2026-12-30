#include "Bindings.h"
#include "Configuration.h"
#include "orm/MovieContract.h"
#include <cmath>
#include "Presets.h"
#include "MenuEvents.h"
#include "SculptMenu.h"
#include "Diagnostics.h"

#include <algorithm>
#include <cctype>
#include <exception>
#include <functional>
#include <memory>
#include <string>

namespace orm::plugin {
namespace {

movie::Value classify(const RE::GFxValue& value)
{
    using movie::Value;
    if (value.IsNumber()) return std::isfinite(value.GetNumber()) ? Value::number : Value::invalid;
    if (value.IsString() && value.GetString()) return Value::string;
    if (value.IsBool()) return Value::boolean;
    if (value.IsNull() || value.IsUndefined()) return Value::empty;
    if (value.IsArray()) return Value::array;
    return value.IsObject() ? Value::object : Value::invalid;
}

void resetResult(RE::GFxValue& result,movie::Result kind)
{
    switch (kind) {
    case movie::Result::error: result.SetBoolean(true); break;
    case movie::Result::success: result.SetBoolean(false); break;
    case movie::Result::history: result.SetNumber(-1); break;
    case movie::Result::brush: result.SetNull(); break;
    default: result.SetUndefined(); break;
    }
}

class Handler final : public RE::GFxFunctionHandler {
public:
    Handler(const Binding& binding,const movie::Signature& signature) :
        binding_(binding),signature_(signature) {}

    void Call(Params& input) override
    {
        RE::GFxValue discard;
        auto* result=input.retVal ? input.retVal : &discard;
        resetResult(*result,signature_.result);
        if (!input.movie || (input.argCount && !input.args) ||
            !signature_.accepts(input.argCount,[&](std::size_t i) {return classify(input.args[i]);})) return;

        Params p{result,input.movie,input.thisPtr,input.argsWithThisRef,input.args,
            static_cast<std::uint32_t>(signature_.used(input.argCount)),0,input.userData};
        try {
            // A closed RaceSexMenu movie must never edit its replacement.
            // Stateless inventory and file queries run in their calling movie.
            auto* ui = RE::UI::GetSingleton();
            if (!ui) return;
            const auto menu = ui->GetMenu<RE::RaceSexMenu>();
            if (!binding_.independent && (!menu || menu->uiMovie.get()!=p.movie)) return;
            struct CallData {const Binding& binding; Params& params; RE::RaceSexMenu* target;};
            CallData call{binding_,p,menu.get()};
            diagnostics::run(binding_.name,[](void* ptr) {
                auto& data = *static_cast<CallData*>(ptr);
                if (data.binding.independent) data.binding.independent(data.params);
                else data.binding.invoke(data.params,*data.target);
            },&call,[](const char* name,std::uint32_t code,const char* module,std::uintptr_t rva) noexcept {
                try {
                    SKSE::log::error("Native fault in {}: {:08X} at {}+{:X}",name,code,module,rva);
                } catch (...) {}
            });
        } catch (const std::exception& e) {
            resetResult(*result,signature_.result);
            SKSE::log::error("Menu call {} failed: {}", binding_.name, e.what());
        }
    }

private:
    Binding binding_;
    const movie::Signature& signature_;
};

}  // namespace

void setString(Params& p, RE::GFxValue& object, const char* key, const char* text)
{
    RE::GFxValue value;
    p.movie->CreateString(&value, text);
    object.SetMember(key, value);
}

bool raceMenuMovie(RE::GFxMovieView* movie, RE::GFxValue* root)
{
    const auto* definition = movie ? movie->GetMovieDef() : nullptr;
    const char* url = definition ? definition->GetFileURL() : nullptr;
    if (!url || !root || !root->IsObject()) {
        return false;
    }
    std::string file(url);
    file.erase(0, file.find_last_of("/\\") + 1);
    file = file.substr(0, file.find_first_of(".?#"));
    std::ranges::transform(file, file.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return file == "racesex_menu";
}

bool bindMovie(RE::GFxMovieView* movie, RE::GFxValue* root, std::span<const Binding> bindings)
{
    for (const auto& binding : bindings) {
        RE::GFxValue function;
        const auto* signature=movie::lookup(binding.name);
        if (!signature || signature->arguments.size()!=binding.arity ||
            bool(binding.invoke)==bool(binding.independent)) {
            SKSE::log::error("Invalid Scaleform registration for {}",binding.name);
            return false;
        }
        auto* handler = new Handler(binding,*signature);
        movie->CreateFunction(&function, handler);
        handler->Release();
        if (!root->SetMember(binding.name, function)) {
            SKSE::log::error("Could not bind menu function {}", binding.name);
            return false;
        }
    }
    return true;
}

bool registerCharGen(RE::GFxMovieView* movie, RE::GFxValue* root)
{
    if (!movie || !root || !root->IsObject()) return true;
    root->SetMember("bEnableSculpting",config().sculpting);
    root->SetMember("bEnableHeadExport",config().headExport);
    const Binding queries[] = {
        {"GetModName", 1, {}, getModName},
        {"GetExternalFiles", 2, {}, getExternalFiles},
        {"ExportHead", 1, {}, exportHead},
    };
    if (!bindMovie(movie,root,queries)) return false;
    if (!raceMenuMovie(movie,root)) return true;
    const char* url = movie->GetMovieDef()->GetFileURL();
    SKSE::log::info("Character editor movie identified, starting bindings");
    beginMenu();
    auto presets = newPresetSession();
    const Binding bindings[] = {
        {"GetSliderData", 2, getSliderData},
        {"GetSliderPartData", 1, getSliderPartData},
        {"GetRaceSexCameraPos", 0, getCameraPosition},
        {"GetRaceSexCameraRot", 0, getCameraRotation},
        {"SetRaceSexCameraPos", 1, setCameraPosition},
        {"GetPlayerPosition", 0, getPlayerPosition},
        {"GetPlayerRotation", 0, getPlayerRotation},
        {"SetPlayerRotation", 1, setPlayerRotation},
        {"ReadPreset", 3, std::bind_front(&PresetSession::read, presets)},
        {"SavePreset", 2, std::bind_front(&PresetSession::save, presets)},
        {"LoadPreset", 3, std::bind_front(&PresetSession::load, presets)},
        {"EditorAction", 2, std::bind_front(&PresetSession::action, presets)},
        {"ReloadSliders", 0, std::bind_front(&PresetSession::reload, presets)},
    };
    if (!bindMovie(movie,root,bindings)) return false;
    if (!bindSculpt(movie,root)) return false;
    SKSE::log::info("Bound {} CharGen functions to {}", std::size(bindings)+std::size(queries), url);
    return true;
}

}  // namespace orm::plugin
