#include "PresetActor.h"

// No verified SE or VR ABI for the independent browser actor and its renderer
// exit queue. Keep the document reader, race/sex choices and player import
// active, and let the normal preview error path finish each request.
namespace openrm::presets {
namespace {
constexpr auto unavailable = "3D preset preview unavailable on @legacy_runtime@";
}

void PreviewActor::Initialize()
{
    SKSE::log::info("3D preset preview disabled for @legacy_runtime@");
}
void PreviewActor::Detach() {}
void PreviewActor::PinForExit() {}
void PreviewActor::ReleaseForLoad() {}
void PreviewActor::ClearAppearance() {}

bool PreviewActor::Load(const std::string&, const std::string&, Context, std::string& error)
{
    error = unavailable;
    return false;
}

bool PreviewActor::BuildStep(RE::NiPointer<RE::NiAVObject>& model, std::string& error)
{
    model.reset();
    error = unavailable;
    return true;  // true means complete, false would schedule another frame
}
}
