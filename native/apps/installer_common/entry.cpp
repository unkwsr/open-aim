#include "distribution.hpp"
#include "protocol.hpp"
#include <nlohmann/json.hpp>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <algorithm>
#include <cwctype>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace av::installer {
namespace fs = std::filesystem;

namespace {
std::wstring quote(std::wstring_view value) {
    return L"\"" + std::wstring(value) + L"\"";
}

fs::path known(REFKNOWNFOLDERID id) {
    PWSTR raw{};
    if (FAILED(SHGetKnownFolderPath(id, 0, nullptr, &raw))) {
        throw std::runtime_error("Cannot locate your Windows user folder.");
    }
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> value(raw, CoTaskMemFree);
    return value.get();
}

void shell_link(const fs::path& path, const fs::path& launcher) {
    IShellLinkW* raw{};
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                               IID_PPV_ARGS(&raw)))) {
        throw std::runtime_error("Cannot create the AimVal shortcut.");
    }
    const auto release = [](auto* ptr) { ptr->Release(); };
    const std::unique_ptr<IShellLinkW, decltype(release)> link(raw, release);
    IPersistFile* file{};
    if (FAILED(link->SetPath(launcher.c_str())) ||
        FAILED(link->SetWorkingDirectory(launcher.parent_path().c_str())) ||
        FAILED(link->QueryInterface(IID_PPV_ARGS(&file)))) {
        throw std::runtime_error("Cannot configure the AimVal shortcut.");
    }
    const std::unique_ptr<IPersistFile, decltype(release)> saved(file, release);
    if (FAILED(saved->Save(path.c_str(), TRUE))) {
        throw std::runtime_error("Cannot save the AimVal shortcut.");
    }
}

constexpr auto uninstall_key = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\AimVal";
constexpr auto protocol_key = L"Software\\Classes\\aimval";

void registry(const std::wstring& path, const wchar_t* name, const std::wstring& value) {
    HKEY key{};
    auto result = RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, 0,
                                 KEY_SET_VALUE, nullptr, &key, nullptr);
    if (result == ERROR_SUCCESS) {
        result = RegSetValueExW(key, name, 0, REG_SZ,
            reinterpret_cast<const BYTE*>(value.c_str()),
            static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(key);
    }
    if (result != ERROR_SUCCESS) {
        throw std::system_error(result, std::system_category(), "Registering AimVal");
    }
}

int launch(const fs::path& path, std::wstring args, bool wait) {
    auto command = quote(path.wstring()) + L" " + args;
    STARTUPINFOW startup{sizeof(STARTUPINFOW)};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(path.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        path.parent_path().c_str(), &startup, &process)) {
        throw std::system_error(GetLastError(), std::system_category(), "Starting AimVal launcher");
    }
    CloseHandle(process.hThread);
    DWORD result = 0;
    if (wait) {
        WaitForSingleObject(process.hProcess, INFINITE);
        GetExitCodeProcess(process.hProcess, &result);
    }
    CloseHandle(process.hProcess);
    return static_cast<int>(result);
}

std::wstring convert_args(const Options& options) {
    std::wstring args;
    if (!options.invite.empty()) args += quote(options.invite);
    if (options.test) {
        args += L" --install-root " + quote(options.root.wstring()) +
                L" --server " + quote(options.server) + L" --no-shell";
        if (!options.mirror.empty()) args += L" --content-mirror " + quote(options.mirror.wstring());
        if (options.headless) args += L" --headless";
    }
    if (options.play) args += L" --play";
    return args;
}
}

std::wstring wide(std::string_view value) {
    if (value.empty()) return {};
    const int size = static_cast<int>(value.size());
    const auto count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                                           size, nullptr, 0);
    if (!count) return L"Invalid UTF-8 text";
    std::wstring text(count, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), size, text.data(), count);
    return text;
}

std::string utf8(std::wstring_view value) {
    if (value.empty()) return {};
    const int size = static_cast<int>(value.size());
    const auto count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                           size, nullptr, 0, nullptr, nullptr);
    if (!count) throw std::runtime_error("Invalid Windows text.");
    std::string text(count, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), size, text.data(),
                        count, nullptr, nullptr);
    return text;
}

fs::path executable() {
    std::wstring path(32768, L'\0');
    const auto length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!length || length == path.size()) throw std::runtime_error("Cannot locate the executable.");
    path.resize(length);
    return path;
}

Options arguments(bool setup) {
    Options options;
    options.root = setup ? known(FOLDERID_LocalAppData) / L"Programs" / L"AimVal"
                         : executable().parent_path();
    int argc{};
    const std::unique_ptr<wchar_t*, decltype(&LocalFree)>
        argv(CommandLineToArgvW(GetCommandLineW(), &argc), LocalFree);
    if (!argv) throw std::runtime_error("Cannot read command line.");
    const auto values = argv.get();
    const auto is_uri = [](std::wstring_view value) {
        if (value.size() <= 9) return false;
        std::wstring head(value.substr(0, 9));
        std::ranges::transform(head, head.begin(), [](wchar_t character) {
            return static_cast<wchar_t>(std::towlower(character));
        });
        return head == L"aimval://";
    };
    std::string channel;
    for (int i = 1; i < argc; ++i) {
        const std::wstring_view flag = values[i];
        const auto next = [&] {
            if (++i == argc) throw std::runtime_error("Missing command line value.");
            return std::wstring(values[i]);
        };
        if (flag == L"--uninstall" && setup) {
            options.uninstall = true;
        } else if (flag == L"--play" && !setup) {
            options.play = true;
        } else if (!setup && is_uri(flag)) {
            const auto request = parse_aimval_uri(flag);
            if (request.kind == ProtocolRequest::Kind::join) {
                options.invite = std::wstring(L"aimval://join/") +
                                 std::wstring(request.value.begin(), request.value.end());
            } else if (request.kind == ProtocolRequest::Kind::updates) {
                options.updates = request.value;
                options.notes_requested = true;
            } else {
                throw std::runtime_error("The AimVal link is invalid.");
            }
#ifdef AIMVAL_DISTRIBUTION_TEST
        } else if (flag == L"--install-root") {
            options.root = fs::absolute(next()).lexically_normal();
            options.test = true;
        } else if (flag == L"--server") {
            options.server = next();
        } else if (flag == L"--content-mirror") {
            options.mirror = fs::absolute(next());
        } else if (flag == L"--channel") {
            channel = utf8(next());
        } else if (flag == L"--capture-state") {
            options.capture = next();
        } else if (flag == L"--no-shell") {
            options.test = true;
        } else if (flag == L"--headless") {
            options.headless = true;
        } else if (flag == L"--repair") {
            options.repair = true;
#endif
        } else {
            throw std::runtime_error("Unknown AimVal option.");
        }
    }
    if (options.uninstall && !options.test) options.root = executable().parent_path();
#ifdef AIMVAL_DISTRIBUTION_TEST
    const auto sandbox = fs::absolute(AIMVAL_TEST_INSTALL_ROOT).lexically_normal();
    const auto relative = options.root.lexically_relative(sandbox);
    if (!options.test || relative.empty() || *relative.begin() == L".." ||
        options.server.find_first_of(L"?#@") != options.server.npos ||
        !options.server.starts_with(L"http://127.0.0.1:")) {
        throw std::runtime_error("Test builds require the isolated install root and loopback server.");
    }
    if (const wchar_t* watch = _wgetenv(L"AIMVAL_COEXISTENCE_WATCH"); watch && *watch) {
        options.coexistence_watch = watch;
    }
    if (const wchar_t* client = _wgetenv(L"AIMVAL_CLIENT_WATCH"); client && *client) {
        options.client_watch = client;
    }
#endif
    if (!options.server.ends_with(L'/')) options.server += L'/';
    if (!setup && fs::exists(options.root / L"launcher.json")) {
        std::ifstream input(options.root / L"launcher.json");
        const auto cfg = nlohmann::json::parse(input);
        options.channel = cfg.at("channel").get<std::string>();
        options.key = wide(cfg.at("key").get<std::string>());
    }
    if (!setup) {
        options.dev_access = load_dev_access_code(options.root);
    }
    if (!channel.empty()) options.channel = channel;
    if (options.channel != "live" && options.channel != "dev") {
        throw std::runtime_error("Choose the Live or Dev channel.");
    }
    return options;
}

void check_install_root(const fs::path& root) {
    const auto player = fs::weakly_canonical(known(FOLDERID_RoamingAppData) / L"AimVal").wstring();
    for (auto path = fs::weakly_canonical(root); !path.empty(); path = path.parent_path()) {
        const auto name = path.filename();
        if (CompareStringOrdinal(name.c_str(), -1, L"Riot Games", -1, TRUE) == CSTR_EQUAL ||
            CompareStringOrdinal(name.c_str(), -1, L"VALORANT", -1, TRUE) == CSTR_EQUAL) {
            throw std::runtime_error("Choose an install folder outside the Riot game folders.");
        }
        if (CompareStringOrdinal(path.c_str(), -1, player.c_str(), -1, TRUE) == CSTR_EQUAL) {
            throw std::runtime_error("Choose an install folder outside your AimVal player data.");
        }
        if (path == path.root_path()) break;
    }
}

void finish_setup(const Options& options) {
    if (options.test) return;
    const auto launcher = options.root / L"AimValLauncher.exe";
    const auto remover = options.root / L"AimValUninstall.exe";
    fs::copy_file(executable(), remover, fs::copy_options::overwrite_existing);
    shell_link(known(FOLDERID_Programs) / L"AimVal.lnk", launcher);
    if (options.desktop) shell_link(known(FOLDERID_Desktop) / L"AimVal.lnk", launcher);
    registry(uninstall_key, L"DisplayName", L"AimVal");
    registry(uninstall_key, L"InstallLocation", options.root.wstring());
    registry(uninstall_key, L"DisplayVersion", wide(installed(options).version));
    registry(uninstall_key, L"UninstallString", quote(remover.wstring()) + L" --uninstall");
    registry(protocol_key, nullptr, L"URL:AimVal");
    registry(protocol_key, L"URL Protocol", L"");
    registry(std::wstring(protocol_key) + L"\\shell\\open\\command", nullptr,
             quote(launcher.wstring()) + L" \"%1\"");
}

void uninstall(const Options& options) {
    check_install_root(options.root);
    if (!fs::exists(options.root / L".aimval-install") || installed(options).slot.empty() ||
        (!options.test && executable().filename() != L"AimValUninstall.exe")) {
        throw std::runtime_error("Open AimVal uninstall from Windows Settings.");
    }
    if (!options.test && MessageBoxW(nullptr, L"Remove the AimVal installation?", L"AimVal",
                    MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    const auto root = options.root;
    const auto lock = CreateFileW((root / L".lock").c_str(), GENERIC_WRITE | DELETE, 0, nullptr,
                                  OPEN_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (lock == INVALID_HANDLE_VALUE) {
        throw std::runtime_error("Close other AimVal windows before uninstalling.");
    }
    const auto close = [](void* handle) { CloseHandle(handle); };
    const std::unique_ptr<void, decltype(close)> guard(lock, close);
    // Delete only installer-owned paths. The install folder may contain other user files.
    for (const auto* name : {L"versions", L"content", L"downloads", L"AimValLauncher.exe",
         L"AimValLauncher.old.exe", L"AimValLauncher.new.exe", L"launcher.json",
         L"dev-access.json", L"current.json", L".aimval-install", L".skip-dev-play-check",
         L"manifest.partial", L"played.json", L"logs"}) {
        fs::remove_all(root / name);
    }
    if (options.test) return;
    fs::remove(known(FOLDERID_Programs) / L"AimVal.lnk");
    fs::remove(known(FOLDERID_Desktop) / L"AimVal.lnk");
    RegDeleteTreeW(HKEY_CURRENT_USER, protocol_key);
    RegDeleteTreeW(HKEY_CURRENT_USER, uninstall_key);
    // Win32 permits marking the mapped executable for deletion after its last handle closes.
    const auto exe = CreateFileW(executable().c_str(), DELETE, FILE_SHARE_READ | FILE_SHARE_DELETE,
                                 nullptr, OPEN_EXISTING, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (exe != INVALID_HANDLE_VALUE) CloseHandle(exe);
}

void open_launcher(const Options& options) {
    launch(options.root / L"AimValLauncher.exe", convert_args(options), false);
}

int distribution_main(bool setup) {
    const auto com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Options options;
    int result = 0;
    HANDLE single = nullptr;
    try {
        options = arguments(setup);
        if (!setup && !options.headless && !options.uninstall) {
            std::uint64_t hash = 1469598103934665603ull;
            for (const auto character : options.root.wstring()) {
                hash ^= static_cast<std::uint64_t>(character);
                hash *= 1099511628211ull;
            }
            const auto name = L"Local\\AimValLauncher-" + std::to_wstring(hash);
            single = CreateMutexW(nullptr, TRUE, name.c_str());
            if (single && GetLastError() == ERROR_ALREADY_EXISTS) {
                CloseHandle(single);
                single = nullptr;
                if (hand_off_launcher_request(options)) {
                    if (SUCCEEDED(com)) CoUninitialize();
                    return 0;
                }
            }
        }
        if (options.uninstall) {
            uninstall(options);
        } else if (options.headless) {
            const bool restart = apply_release(options, [](std::wstring, int) {});
            if (restart) {
                result = launch(options.root / L"AimValLauncher.exe", convert_args(options), true);
            }
            else if (options.play) play(options);
        } else if (run_window(options, setup)) {
            // Release the old window's mutex before the replacement can forward to it.
            if (single) CloseHandle(single);
            single = nullptr;
            open_launcher(options);
        }
    } catch (const std::exception& error) {
        if (options.headless) std::wcerr << wide(error.what()) << L'\n';
#ifdef AIMVAL_DISTRIBUTION_TEST
        std::ofstream log(fs::path(AIMVAL_TEST_INSTALL_ROOT) / L"last-error.txt",
                          std::ios::binary | std::ios::trunc);
        log << error.what();
#else
        if (!options.headless) {
            MessageBoxW(nullptr, wide(error.what()).c_str(), L"AimVal", MB_OK | MB_ICONERROR);
        }
#endif
        result = 1;
    }
    if (SUCCEEDED(com)) CoUninitialize();
    if (single) CloseHandle(single);
    return result;
}
}
