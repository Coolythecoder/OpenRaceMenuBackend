#pragma once

#include "Bindings.h"

namespace orm::plugin {

void exportHead(Params& p);
bool bindSculpt(RE::GFxMovieView* movie,RE::GFxValue* root);

}  // namespace orm::plugin
