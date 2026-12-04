#include "distribution.hpp"
#include "protocol.hpp"
#include <nlohmann/json.hpp>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cwchar>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace av::installer {
namespace fs = std::filesystem;
using Json = nlohmann::json;

namespace {
std::string read(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot read " + utf8(path.wstring()));
    return {std::istreambuf_iterator<char>(input), {}};
}

void write(const fs::path& path, const Json& json) {
    auto staged = path;
    staged += L".tmp";
    std::ofstream output(staged, std::ios::binary | std::ios::trunc);
    output << json.dump();
    output.close();
    if (!output) throw std::runtime_error("Cannot write " + utf8(path.wstring()));
    replace_file(staged, path);
}

struct InstallLock {
    HANDLE handle;
    explicit InstallLock(const fs::path& root)
        : handle(CreateFileW((root / L".lock").c_str(), GENERIC_WRITE, 0, nullptr,
                             OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)) {
        if (handle == INVALID_HANDLE_VALUE) {
            throw std::runtime_error("Install folder is busy or read-only. Close other AimVal windows and retry.");
        }
    }
    ~InstallLock() { CloseHandle(handle); }
};

void prepare_root(const fs::path& root) {
    fs::create_directories(root);
    const auto marker = root / L".aimval-install";
    if (!fs::exists(marker)) {
        for (const auto& entry : fs::directory_iterator(root)) {
            if (entry.path().filename() != L".lock") {
                throw std::runtime_error("Choose an empty install folder.");
            }
        }
        write(marker, "AimVal");
    }
}

bool component(const std::string& value) {
    return !value.empty() && value.back() != '.' && !value.starts_with('.') &&
        value.find("..") == value.npos &&
        value.find_first_not_of(
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._+-") == value.npos;
}

std::wstring encoded(std::string_view path) {
    std::wstring result;
    constexpr wchar_t hex[] = L"0123456789ABCDEF";
    for (unsigned char c : path) {
        if (std::isalnum(c) || c == '/' || c == '.' || c == '_' || c == '-') {
            result += static_cast<wchar_t>(c);
        } else {
            result += L'%';
            result += hex[c >> 4];
            result += hex[c & 15];
        }
    }
    return result;
}

bool matches(const fs::path& path, const File& file, bool blob = false) {
    try {
        verify_file(path, file, blob);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

void obtain(const Options& options, const File& file, const fs::path& target,
            const Progress& progress, const fs::path& reuse = {},
            std::string_view commit = {}) {
    const bool blob = !commit.empty();
    if (matches(target, file, blob)) return;
    fs::create_directories(target.parent_path());
    const auto cache = options.root / L"downloads";
    fs::create_directories(cache);
    const auto complete = cache / file.hash;
    const auto partial = cache / (file.hash + ".partial");
    if (!reuse.empty() && matches(reuse, file, blob)) {
        fs::copy_file(reuse, target, fs::copy_options::overwrite_existing);
        verify_file(target, file, blob);
        return;
    }
    if (!matches(complete, file, blob)) {
        if (blob && !options.mirror.empty()) {
            fs::copy_file(options.mirror / file.path, partial, fs::copy_options::overwrite_existing);
        } else if (!matches(partial, file, blob)) {
            std::error_code error;
            if (fs::file_size(partial, error) >= file.size && !error) fs::remove(partial);
            const auto url = blob
                ? L"https://raw.githubusercontent.com/unkwsr/open-aim/" + wide(commit) +
                    L"/" + encoded(file.path)
                : options.server + L"blobs/" + wide(file.hash);
            download(url, blob ? L"" : options.key, partial, [&](std::uint64_t bytes) {
                progress(L"Downloading " + wide(file.path),
                         file.size ? static_cast<int>(100.0 * bytes / file.size) : 100);
            });
        }
        if (!matches(partial, file, blob)) {
            fs::remove(partial);
            throw std::runtime_error("Hash mismatch for " + file.path + ". Retry the download.");
        }
        replace_file(partial, complete);
    }
    fs::copy_file(complete, target, fs::copy_options::overwrite_existing);
    verify_file(target, file, blob);
    fs::remove(complete);
}

Manifest fetch(const Options& options) {
    const auto partial = options.root / L"manifest.partial";
    const auto get = [&](std::wstring_view name) {
        fs::remove(partial);
        download(options.server + std::wstring(name), options.key, partial);
        auto bytes = read(partial);
        fs::remove(partial);
        return bytes;
    };
    for (int attempt = 0; attempt != 3; ++attempt) {
        const auto channels = read_channels(get(L"channels.json"));
        const auto version = channels.find(options.channel);
        if (version == channels.end()) {
            throw std::runtime_error("This channel has no published build. Select another channel.");
        }
        auto manifest = read_manifest(get(wide(options.channel) + L"/manifest.json"));
        if (manifest.version == version->second) return manifest;
    }
    throw std::runtime_error("The channel is being published. Retry in a moment.");
}

DWORD start(const fs::path& exe, const std::wstring& args, bool wait,
            const fs::path& content, const fs::path& log = {}) {
    auto command = L"\"" + exe.wstring() + L"\" " + args;
    STARTUPINFOW startup{sizeof(STARTUPINFOW)};
    PROCESS_INFORMATION process{};
    const std::unique_ptr<void, decltype(&CloseHandle)> output(
        log.empty() ? nullptr : [&] {
            SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
            const auto handle = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                            &attributes, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                                            nullptr);
            if (handle == INVALID_HANDLE_VALUE) {
                throw std::system_error(GetLastError(), std::system_category(),
                                        "Could not open the content import log");
            }
            return handle;
        }(), CloseHandle);
    if (output) {
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdOutput = output.get();
        startup.hStdError = output.get();
    }
    if (!content.empty()) {
        SetEnvironmentVariableW(L"AIMVAL_UPSTREAM", (content / L"upstream").c_str());
        SetEnvironmentVariableW(L"AIMVAL_PACK_ROOT", (content / L"packs").c_str());
    }
    const auto created = CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, !!output,
                                        CREATE_NO_WINDOW, nullptr, exe.parent_path().c_str(),
                                        &startup, &process);
    if (!created) {
        throw std::system_error(GetLastError(), std::system_category(),
                                "Could not start " + utf8(exe.filename().wstring()));
    }
    CloseHandle(process.hThread);
    DWORD result = process.dwProcessId;
    if (wait) {
        WaitForSingleObject(process.hProcess, INFINITE);
        GetExitCodeProcess(process.hProcess, &result);
    }
    CloseHandle(process.hProcess);
    return result;
}

void collect_packs(const fs::path& version, const fs::path& shared) {
    // Older importers write content beside the version instead of reading AIMVAL_PACK_ROOT.
    const auto local = version / L"content";
    if (!fs::is_directory(local)) return;
    for (const auto& entry : fs::recursive_directory_iterator(local)) {
        if (!entry.is_regular_file() || entry.path().extension() != L".pack") continue;
        const auto target = shared / entry.path().lexically_relative(local);
        fs::create_directories(target.parent_path());
        auto staged = target;
        staged += L".import";
        fs::copy_file(entry.path(), staged, fs::copy_options::overwrite_existing);
        replace_file(staged, target);
    }
}
}

Installed installed(const Options& options) {
    const auto path = options.root / L"current.json";
    if (!fs::exists(path)) return {};
    const auto json = Json::parse(read(path));
    Installed state{json.at("version"), json.at("slot"), json.at("content"),
                    json.value("notes", std::string{})};
    if (!component(state.version) || !component(state.slot) || !component(state.content)) {
        throw std::runtime_error("Invalid current.json. Run AimVal Setup to repair the install.");
    }
    return state;
}

bool apply_release(const Options& options, const Progress& progress) {
    check_install_root(options.root);
    fs::create_directories(options.root);
    InstallLock lock(options.root);
    prepare_root(options.root);
    const auto old = installed(options);
    const auto versions = options.root / L"versions";
    fs::create_directories(versions);
    const auto old_dir = versions / old.slot;
    progress(L"Checking for updates", -1);
    const auto manifest = fetch(options);
    if (!component(manifest.version) || !manifest.launcher || !std::ranges::any_of(manifest.files,
        [](const File& file) { return file.path == "aimval.exe"; })) {
        throw std::runtime_error("The signed release is missing the launcher or game.");
    }

    auto slot = manifest.version;
    auto target = versions / slot;
    if (old.version == manifest.version && !old.slot.empty()) {
        slot = old.slot;
        target = old_dir;
    }
    const auto valid = [&] {
        if (!fs::is_regular_file(target / L"aimval.exe")) return false;
        return std::ranges::all_of(manifest.files, [&](const File& file) {
            return matches(target / file.path, file);
        });
    };
    if ((options.repair || old.version != manifest.version || !fs::exists(target / "aimval.exe"))
        && !valid()) {
        if (slot == old.slot) {
            slot = slot == manifest.version ? manifest.version + "-repair" : manifest.version;
            target = versions / slot;
        }
        const auto staging = versions / L".staging";
        fs::remove_all(staging);
        fs::create_directory(staging);
        for (const auto& file : manifest.files) {
            try {
                obtain(options, file, staging / file.path, progress,
                       old.slot.empty() ? fs::path{} : old_dir / file.path);
            } catch (const std::exception& error) {
                throw std::runtime_error(file.path + ": " + error.what());
            }
        }
        fs::remove_all(target);
        install_directory(staging, target);
    }

    const auto content = options.root / L"content" / manifest.upstream_commit;
    const auto ready = content / L"ready.json";
    Json inputs = Json::object();
    for (const auto& file : manifest.content) {
        inputs[file.path] = file.hash;
    }
    if (options.repair || !fs::exists(ready) || Json::parse(read(ready), nullptr, false) != inputs) {
        for (const auto& file : manifest.content) {
            try {
                obtain(options, file, content / L"upstream" / file.path, progress,
                       old.content.empty() ? fs::path{} :
                         options.root / L"content" / old.content / L"upstream" / file.path,
                       manifest.upstream_commit);
            } catch (const std::exception& error) {
                throw std::runtime_error(file.path + ": " + error.what());
            }
        }
        fs::create_directories(content / L"packs");
        progress(L"Importing content", -1);
        const auto importer = target / L"aimval_import.exe";
        if (!fs::is_regular_file(importer)) {
            throw std::runtime_error("The signed release is missing aimval_import.exe.");
        }
        if (!options.test || !manifest.content.empty()) {
            const auto log = options.root / L"logs" / L"content-import.log";
            fs::create_directories(log.parent_path());
            const auto code = start(importer, L"--all", true, content, log);
            if (code != 0) {
                std::istringstream output(read(log));
                std::string line;
                while (std::getline(output, line)) {
                    if (line.starts_with("aimval_import: ")) {
                        throw std::runtime_error(line);
                    }
                }
                throw std::runtime_error("Content import exited with code " +
                    std::to_string(code) + ". See logs/content-import.log.");
            }
            collect_packs(target, content / L"packs");
        }
        write(ready, inputs);
    }

    const auto launcher = options.root / L"AimValLauncher.exe";
    const auto next = options.root / L"AimValLauncher.new.exe";
    const auto previous = options.root / L"AimValLauncher.old.exe";
    const bool self = executable() == launcher;
    bool restart = false;
    if (!matches(launcher, *manifest.launcher)) {
        obtain(options, *manifest.launcher, next, progress);
        if (self) replace_file(launcher, previous);
        try {
            replace_file(next, launcher);
        } catch (...) {
            if (self) replace_file(previous, launcher);
            throw;
        }
        restart = self;
    }

    Json settings{{"channel", options.channel}, {"key", utf8(options.key)}};
#ifdef AIMVAL_DISTRIBUTION_TEST
    settings["testBuild"] = AIMVAL_LOCAL_REVISION;
#endif
    write(options.root / L"launcher.json", settings);
    std::string keep;
    const auto current = options.root / L"current.json";
    if (old.version != manifest.version) keep = old.slot;
    else if (fs::exists(current)) {
        keep = Json::parse(read(current)).value("previous", std::string{});
    }
    write(target / L"version.json", {{"version", manifest.version}});
    write(current, {{"version", manifest.version}, {"slot", slot}, {"previous", keep},
          {"content", manifest.upstream_commit}, {"notes", manifest.notes}});
    try {
        // Notes are auxiliary: a cache write failure must not fail a verified update.
        const auto notes = options.root / L"notes";
        fs::create_directories(notes);
        write(notes / (manifest.version + ".json"),
              {{"version", manifest.version}, {"notes", manifest.notes}});
    } catch (const std::exception&) {
        // The version match against current.json still serves notes for the active build.
    }
    std::error_code scan;
    for (fs::directory_iterator it(versions, scan), end; !scan && it != end; it.increment(scan)) {
        const auto& entry = *it;
        const auto name = entry.path().filename().string();
        if (component(name) && name != slot && name != keep) {
            std::error_code error;
            fs::remove_all(entry.path(), error);
        }
    }
    if (!restart && self) {
        std::error_code error;
        fs::remove(previous, error);
    }
    return restart;
}

void play(const Options& options) {
    const auto state = installed(options);
    if (state.slot.empty()) throw std::runtime_error("Install AimVal before pressing Play.");
    std::wstring args;
    if (options.test) args = L"--smoke --monitor secondary --no-capture --frames 30";
    if (!options.invite.empty()) {
        args += L" --join " + options.invite.substr(std::wstring_view(L"aimval://join/").size());
    }
    const auto content = options.root / L"content" / state.content;
    const auto result = start(options.root / L"versions" / state.slot / L"aimval.exe",
                              args, options.test && options.headless, content);
    if (options.test && options.headless && result != 0) {
        throw std::runtime_error("Game smoke run failed with exit " + std::to_string(result));
    }
#ifdef AIMVAL_DISTRIBUTION_TEST
    if (options.headless) {
        write(options.root / L"played.json", {{"version", state.version}, {"slot", state.slot}});
    }
#endif
}

std::string saved_notes(const Options& options, std::string_view version) {
    const auto state = installed(options);
    if (version.empty()) return state.notes;
    if (!component(std::string(version))) return {};
    const auto path = options.root / L"notes" / (std::string(version) + ".json");
    if (fs::exists(path)) {
        try {
            return Json::parse(read(path)).at("notes").get<std::string>();
        } catch (const std::exception&) {
            // Treat an unreadable cached note as missing, never as current notes.
        }
    }
    if (state.version == version) return state.notes;
    return {};
}

std::string launcher_request(const Options& options)
{
    return encode_launcher_request(utf8(options.invite), options.updates,
                                   options.notes_requested);
}

bool apply_launcher_request(std::string_view text, Options& options, bool* join)
{
    LauncherRequest request;
    if (!parse_launcher_request(text, request)) return false;
    if (request.join) {
        options.invite = std::wstring(request.invite.begin(), request.invite.end());
        if (join) *join = true;
    }
    if (request.notes) {
        options.updates = request.version;
        options.notes_requested = true;
    }
    return true;
}

std::wstring launcher_request_name(unsigned long long write_ticks, unsigned process_id,
                                   unsigned sequence)
{
    wchar_t ordered[32]{};
    std::swprintf(ordered, std::size(ordered), L"%020llu", write_ticks);
    return L".request-" + std::wstring(ordered) + L"-" + std::to_wstring(process_id) +
           L"-" + std::to_wstring(sequence) + L".txt";
}

bool notes_only_launch(const Options& options, bool setup)
{
    return !setup && options.notes_requested && options.capture.empty();
}

bool forward_launcher_request(const Options& options) {
    try {
        static std::atomic<unsigned> sequence{0};
        // An empty payload still forwards. The receiving window raises itself and changes no
        // state, so a second plain launch never opens a second window or runs apply_release.
        const auto text = launcher_request(options);
        FILETIME clock{};
        GetSystemTimeAsFileTime(&clock);
        const auto stamp = (static_cast<unsigned long long>(clock.dwHighDateTime) << 32) |
                           clock.dwLowDateTime;
        // A unique file per launch keeps two protocol requests from overwriting each other.
        const auto request = options.root /
            launcher_request_name(stamp, GetCurrentProcessId(), sequence.fetch_add(1));
        std::ofstream output(request, std::ios::binary | std::ios::trunc);
        output << text;
        output.close();
        if (!output) return false;
        const auto message = RegisterWindowMessageW(L"AimValLauncherRequest");
        for (int attempt = 0; attempt < 20; ++attempt) {
            const auto window = FindWindowW(L"AimValDistribution", nullptr);
            if (window && PostMessageW(window, message, 0, 0)) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    } catch (const std::exception&) {
        // Fall through to a normal window rather than losing the request.
    }
    return false;
}

bool hand_off_launcher_request(const Options& options)
{
    // Headless channel work and uninstall keep running in their own process. Every other
    // duplicate launch, including a plain one with no invite or notes, hands off to the open
    // window instead of opening another window and checking for updates again.
    if (options.headless || options.uninstall) return false;
    return forward_launcher_request(options);
}
}
