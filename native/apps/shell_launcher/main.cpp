// one-window-setup-v1 (22 Dec 2026): openVaim.exe of the version without Electron. Shortcuts, the setup and the updater
// know this file, so it stays at the top of the install and only starts resources\native\aimval-engine.exe. The engine
// itself sits under resources\, where the quick updater can replace it.
#include <windows.h>
#include <shellapi.h>

#include <string>
#include <string_view>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    std::wstring folder(32768, L'\0');
    folder.resize(GetModuleFileNameW(nullptr, folder.data(), DWORD(folder.size())));
    folder.resize(folder.find_last_of(L'\\'));
    const auto native = folder + L"\\resources\\native";
    const auto engine = native + L"\\aimval-engine.exe";
    std::wstring command = L"\"" + engine + L"\" --web-app \"" + folder + L"\\resources\\app\"";
    int count = 0;
    if (auto* args = CommandLineToArgvW(GetCommandLineW(), &count)) {
        for (int i = 1; i < count; ++i) {
            const std::wstring_view arg = args[i];
            if (arg.starts_with(L"--port=") && arg.find_first_not_of(L"0123456789", 7) == arg.npos) {
                command += L" --web-core-args " + std::wstring(arg);
            } else if (arg == L"--web-offscreen") command += L" --web-offscreen"; // tests
        }
        LocalFree(args);
    }
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(engine.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, native.c_str(), &startup, &info)) {
        const auto text = L"openVaim could not start its game engine (Windows error " + std::to_wstring(GetLastError()) +
            L").\n\n" + engine + L"\n\nPlease run the openVaim setup again.";
        MessageBoxW(nullptr, text.c_str(), L"openVaim", MB_OK | MB_ICONERROR);
        return 1;
    }
    AllowSetForegroundWindow(info.dwProcessId);
    CloseHandle(info.hThread);
    CloseHandle(info.hProcess);
    return 0;
}
