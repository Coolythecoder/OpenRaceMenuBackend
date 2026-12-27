#include "../src/plugin/Diagnostics.h"
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <cstring>
#include <stdexcept>

namespace {
unsigned reports{};
void note(const char* operation,std::uint32_t code,const char* module,std::uintptr_t offset) noexcept
{
    if (std::strcmp(operation,"probe")==0 && code==EXCEPTION_ARRAY_BOUNDS_EXCEEDED &&
        module && *module && offset) ++reports;
}
bool forwarded()
{
    __try {
        orm::diagnostics::run("probe",[](void*) {RaiseException(EXCEPTION_ARRAY_BOUNDS_EXCEEDED,0,0,nullptr);},
            nullptr,note);
    } __except(GetExceptionCode()==EXCEPTION_ARRAY_BOUNDS_EXCEEDED ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return true;
    }
    return false;
}
}  // namespace

int main()
{
    int calls = 0;
    orm::diagnostics::run("ok",[](void* c) {++*static_cast<int*>(c);},&calls,note);
    if (calls!=1 || reports) return 1;
    try {
        orm::diagnostics::run("normal",[](void*) {throw std::runtime_error("test");},nullptr,note);
        return 2;
    } catch (const std::runtime_error&) {}
    if (reports || !forwarded() || reports!=1) return 3;
    return 0;
}
