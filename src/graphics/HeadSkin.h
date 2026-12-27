#pragma once

#include <NifFile.hpp>

namespace orm::head {

void validateTree(nifly::NifFile& file);
// Rebuild only in the private output document. The verification pass checks
// the serialized copy without correcting any differences.
void reconcileSkin(nifly::NifFile& file,nifly::NiShape& shape,bool rebuild);

}  // namespace orm::head
