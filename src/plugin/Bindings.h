#pragma once

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <functional>
#include <span>

namespace orm::plugin {

using Params = RE::GFxFunctionHandler::Params;
extern std::uint32_t skseVersion;
extern bool backendEnabled;

struct Binding {
    const char* name;
    std::uint32_t arity;
    std::function<void(Params&, RE::RaceSexMenu&)> invoke;
    void (*independent)(Params&){};
};
bool raceMenuMovie(RE::GFxMovieView* movie, RE::GFxValue* root);
bool bindMovie(RE::GFxMovieView* movie, RE::GFxValue* root, std::span<const Binding> bindings);
bool registerCharGen(RE::GFxMovieView* movie, RE::GFxValue* root);
void setString(Params& p, RE::GFxValue& object, const char* key, const char* text);

void getSliderData(Params& p, RE::RaceSexMenu& menu);
void getSliderPartData(Params& p, RE::RaceSexMenu& menu);
void getModName(Params& p);
void getCameraPosition(Params& p, RE::RaceSexMenu& menu);
void getCameraRotation(Params& p, RE::RaceSexMenu& menu);
void setCameraPosition(Params& p, RE::RaceSexMenu& menu);
void getPlayerPosition(Params& p, RE::RaceSexMenu& menu);
void getPlayerRotation(Params& p, RE::RaceSexMenu& menu);
void setPlayerRotation(Params& p, RE::RaceSexMenu& menu);
void getExternalFiles(Params& p);

}  // namespace orm::plugin
