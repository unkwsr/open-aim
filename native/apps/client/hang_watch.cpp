#include "hang_watch.hpp"

#include <windows.h>
#include <dbghelp.h>
#include <tlhelp32.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "av/core/log.hpp"

#pragma comment(lib, "dbghelp.lib")

namespace aimval {
namespace {

std::atomic<std::uint64_t> last_beat{0};  // GetTickCount64 of the last pump; 0 = not armed
DWORD window_thread = 0;

constexpr int max_frames = 48;

struct ThreadStack {
    DWORD id{};
    int count{};
    DWORD64 frames[max_frames]{};
};

// Runs with the thread suspended: no allocation, no locks the thread might hold.
int walk(HANDLE thread, DWORD64* out)
{
    CONTEXT context{};
    context.ContextFlags = CONTEXT_FULL;
    if (!GetThreadContext(thread, &context)) return 0;
    int count = 0;
    while (count < max_frames && context.Rip) {
        out[count++] = context.Rip;
        DWORD64 image_base = 0;
        auto* function = RtlLookupFunctionEntry(context.Rip, &image_base, nullptr);
        if (!function) {  // leaf function: the return address is on top of the stack
            if (!context.Rsp) break;
            context.Rip = *reinterpret_cast<DWORD64*>(context.Rsp);
            context.Rsp += 8;
            continue;
        }
        void* handler_data = nullptr;
        DWORD64 establisher = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, context.Rip, function, &context,
                         &handler_data, &establisher, nullptr);
    }
    return count;
}

std::string describe(HANDLE process, DWORD64 address)
{
    char text[600];
    char buffer[sizeof(SYMBOL_INFO) + 256]{};
    auto* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 255;
    DWORD64 displacement = 0;
    IMAGEHLP_MODULE64 module{};
    module.SizeOfStruct = sizeof(module);
    const char* module_name = SymGetModuleInfo64(process, address, &module) ? module.ModuleName : "?";
    if (SymFromAddr(process, address, &displacement, symbol)) {
        IMAGEHLP_LINE64 line{};
        line.SizeOfStruct = sizeof(line);
        DWORD line_offset = 0;
        if (SymGetLineFromAddr64(process, address, &line_offset, &line)) {
            std::snprintf(text, sizeof(text), "%s!%s+0x%llx  (%s:%lu)", module_name, symbol->Name,
                          static_cast<unsigned long long>(displacement), line.FileName,
                          line.LineNumber);
        } else {
            std::snprintf(text, sizeof(text), "%s!%s+0x%llx", module_name, symbol->Name,
                          static_cast<unsigned long long>(displacement));
        }
    } else {
        std::snprintf(text, sizeof(text), "%s+0x%llx", module_name,
                      static_cast<unsigned long long>(address - module.BaseOfImage));
    }
    return text;
}

void report(std::uint64_t stalled_ms)
{
    const DWORD self = GetCurrentThreadId();
    const DWORD pid = GetCurrentProcessId();
    std::vector<ThreadStack> stacks;
    if (HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        snapshot != INVALID_HANDLE_VALUE) {
        THREADENTRY32 entry{sizeof(entry)};
        std::vector<DWORD> ids;
        for (BOOL ok = Thread32First(snapshot, &entry); ok; ok = Thread32Next(snapshot, &entry)) {
            if (entry.th32OwnerProcessID == pid && entry.th32ThreadID != self) {
                ids.push_back(entry.th32ThreadID);
            }
        }
        CloseHandle(snapshot);
        // The window thread first; allocate before suspending anything.
        std::stable_partition(ids.begin(), ids.end(), [](DWORD id) { return id == window_thread; });
        stacks.resize(ids.size());
        for (std::size_t i = 0; i < ids.size(); ++i) {
            stacks[i].id = ids[i];
            HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT |
                                       THREAD_QUERY_INFORMATION, FALSE, ids[i]);
            if (!thread) continue;
            if (SuspendThread(thread) != DWORD(-1)) {
                stacks[i].count = walk(thread, stacks[i].frames);
                ResumeThread(thread);
            }
            CloseHandle(thread);
        }
    }
    const HANDLE process = GetCurrentProcess();
    static bool symbols = false;
    if (!symbols) {
        SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES);
        symbols = SymInitialize(process, nullptr, TRUE) != FALSE;
    }
    std::string text = "hang-watch: window thread " + std::to_string(window_thread) +
                       " has not pumped messages for " + std::to_string(stalled_ms) + " ms\n";
    for (const auto& stack : stacks) {
        if (!stack.count) continue;
        text += "\nthread " + std::to_string(stack.id) +
                (stack.id == window_thread ? " (window thread)" : "") + "\n";
        for (int f = 0; f < stack.count; ++f) {
            text += "  " + describe(process, stack.frames[f]) + "\n";
        }
    }
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring path(exe);
    path.resize(path.find_last_of(L"\\/") + 1);
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t name[64];
    swprintf(name, 64, L"aimval-hang-%04u%02u%02u-%02u%02u%02u.txt", now.wYear, now.wMonth,
             now.wDay, now.wHour, now.wMinute, now.wSecond);
    path += name;
    if (FILE* file = _wfopen(path.c_str(), L"wb")) {
        std::fwrite(text.data(), 1, text.size(), file);
        std::fclose(file);
    }
    av::log(av::LogLevel::error, text);
}

// crash-stack-v1: an access violation writes the crashing thread's stack to aimval-crash-<time>.txt.
LONG WINAPI on_crash(EXCEPTION_POINTERS* info)
{
    static std::atomic<bool> once{false};
    if (once.exchange(true)) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT context = *info->ContextRecord;
    DWORD64 frames[max_frames]{};
    int count = 0;
    while (count < max_frames && context.Rip) {
        frames[count++] = context.Rip;
        DWORD64 image_base = 0;
        auto* function = RtlLookupFunctionEntry(context.Rip, &image_base, nullptr);
        if (!function) {
            if (!context.Rsp) break;
            context.Rip = *reinterpret_cast<DWORD64*>(context.Rsp);
            context.Rsp += 8;
            continue;
        }
        void* handler_data = nullptr;
        DWORD64 establisher = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, context.Rip, function, &context,
                         &handler_data, &establisher, nullptr);
    }
    const HANDLE process = GetCurrentProcess();
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES);
    SymInitialize(process, nullptr, TRUE);
    char head[160];
    std::snprintf(head, sizeof(head), "crash: code 0x%08lx on thread %lu\n",
                  info->ExceptionRecord->ExceptionCode, GetCurrentThreadId());
    std::string text = head;
    for (int f = 0; f < count; ++f) text += "  " + describe(process, frames[f]) + "\n";
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring path(exe);
    path.resize(path.find_last_of(L"\\/") + 1);
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t name[64];
    swprintf(name, 64, L"aimval-crash-%04u%02u%02u-%02u%02u%02u.txt", now.wYear, now.wMonth,
             now.wDay, now.wHour, now.wMinute, now.wSecond);
    path += name;
    if (FILE* file = _wfopen(path.c_str(), L"wb")) {
        std::fwrite(text.data(), 1, text.size(), file);
        std::fclose(file);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

}  // namespace

void hang_watch_beat() noexcept
{
    last_beat.store(GetTickCount64(), std::memory_order_relaxed);
}

void hang_watch_start()
{
    SetUnhandledExceptionFilter(on_crash);
    window_thread = GetCurrentThreadId();
    std::thread([] {
        bool reported = false;
        for (;;) {
            Sleep(500);
            const auto beat = last_beat.load(std::memory_order_relaxed);
            if (!beat) continue;
            const auto stalled = GetTickCount64() - beat;
            if (stalled < 3000) {
                reported = false;
            } else if (!reported) {
                reported = true;
                report(stalled);
            }
        }
    }).detach();
}

}  // namespace aimval
