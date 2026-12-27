// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#include <cstdlib>
#include <cstdio>
#include <initializer_list>
#endif

namespace test_support {
// The test executable and DLL can have distinct static debug runtimes.
// Report failures in CTest output instead of blocking a run on a modal.
inline void stderrReports()
{
#if defined(_MSC_VER) && defined(_DEBUG)
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0,_WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    _CrtSetReportHook([](int type,char* message,int*) -> int {
        // Directing an assertion to a file can otherwise allow a zero
        // process exit. Fail this test after emitting the diagnostic.
        if (type==_CRT_ASSERT || type==_CRT_ERROR) {
            std::fputs(message ? message : "Debug runtime failure.\n",stderr);
            std::fflush(stderr);
            std::_Exit(97);
        }
        return 0;
    });
    for (const auto type : {_CRT_ERROR,_CRT_ASSERT}) {
        _CrtSetReportMode(type,_CRTDBG_MODE_FILE);
        _CrtSetReportFile(type,_CRTDBG_FILE_STDERR);
    }
#endif
}
} // namespace test_support
