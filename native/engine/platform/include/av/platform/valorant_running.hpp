#pragma once

#include "av/platform/window.hpp"

#include <cstdlib>
#include <tlhelp32.h>

namespace av {

inline const wchar_t* valorant_executable_name()
{
#if defined(AIMVAL_TEST_WATCH_OVERRIDES)
    if (const wchar_t* env = _wgetenv(L"AIMVAL_COEXISTENCE_WATCH"); env && *env) {
        return env;
    }
#endif
    return L"VALORANT-Win64-Shipping.exe";
}

inline bool running_executable(const wchar_t* name, const wchar_t* alternate = nullptr)
{
    const auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W process{};
    process.dwSize = sizeof(process);
    bool running = false;
    for (BOOL found = Process32FirstW(snapshot, &process); found;
         found = Process32NextW(snapshot, &process)) {
        if (_wcsicmp(process.szExeFile, name) == 0 ||
            (alternate && _wcsicmp(process.szExeFile, alternate) == 0)) {
            running = true;
            break;
        }
    }
    CloseHandle(snapshot);
    return running;
}

inline bool valorant_running()
{
    return running_executable(valorant_executable_name());
}

inline constexpr int valorant_import_deferred = 3;

}
