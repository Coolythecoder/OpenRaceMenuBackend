#pragma once

#include <cstdint>

namespace orm::diagnostics {

using FaultLog = void (*)(const char*,std::uint32_t,const char*,std::uintptr_t) noexcept;
// Report synchronous hardware errors under a menu callback. Does not install
// a global handler, intercept normal C++ exceptions, or resume a faulting call.
void run(const char* operation,void (*callback)(void*),void* context,FaultLog log);

}  // namespace orm::diagnostics
