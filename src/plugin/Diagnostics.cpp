#include "Diagnostics.h"

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <cstring>

namespace orm::diagnostics {
namespace {

int report(const char* operation,EXCEPTION_POINTERS* error,FaultLog log) noexcept
{
    if (!log || !error || !error->ExceptionRecord) return EXCEPTION_CONTINUE_SEARCH;
    const auto& record = *error->ExceptionRecord;
    switch (record.ExceptionCode) {
    case EXCEPTION_ACCESS_VIOLATION:
    case EXCEPTION_IN_PAGE_ERROR:
    case EXCEPTION_ILLEGAL_INSTRUCTION:
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
        break;
    default:
        return EXCEPTION_CONTINUE_SEARCH;
    }
    HMODULE module{};
    char path[MAX_PATH]{};
    const char* name = "unknown module";
    std::uintptr_t offset{};
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        static_cast<const char*>(record.ExceptionAddress),&module)) {
        offset = reinterpret_cast<std::uintptr_t>(record.ExceptionAddress)-reinterpret_cast<std::uintptr_t>(module);
        const auto n = GetModuleFileNameA(module,path,MAX_PATH);
        if (n && n<MAX_PATH) {
            const char* slash = std::strrchr(path,'\\');
            name = slash ? slash+1 : path;
        }
    }
    log(operation,record.ExceptionCode,name,offset);
    return EXCEPTION_CONTINUE_SEARCH;
}

}  // namespace

void run(const char* operation,void (*callback)(void*),void* context,FaultLog log)
{
    __try {
        callback(context);
    } __except(report(operation,GetExceptionInformation(),log)) {
        // The filter always forwards the fault to the next handler.
    }
}

}  // namespace orm::diagnostics
