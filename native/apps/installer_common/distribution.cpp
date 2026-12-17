#include "distribution.hpp"
#include "av/platform/valorant_running.hpp"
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
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <iostream>
#include <vector>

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

class InstalledFilesLock {
public:
    InstalledFilesLock()
        : handle(CreateMutexW(nullptr, FALSE, L"Local\\AimValInstalledFiles"), CloseHandle) {
        if (!handle) {
            throw std::system_error(GetLastError(), std::system_category(), "Open AimVal files lock");
        }
    }
    ~InstalledFilesLock() { release(); }

    bool acquire(DWORD timeout = INFINITE) {
        const auto result = WaitForSingleObject(handle.get(), timeout);
        if (result == WAIT_TIMEOUT) return false;
        if (result != WAIT_OBJECT_0 && result != WAIT_ABANDONED) {
            throw std::system_error(GetLastError(), std::system_category(), "Lock AimVal files");
        }
        locked = true;
        return true;
    }

    void release() {
        if (locked) ReleaseMutex(handle.get());
        locked = false;
    }

private:
    std::unique_ptr<void, decltype(&CloseHandle)> handle;
    bool locked{};
};

void lock_content(InstalledFilesLock& lock, UpdateControl& update, bool headless,
                  const UpdatePause& pause = {}, const std::atomic<bool>* batch_cancel = nullptr,
                  const std::wstring& client_watch = {}) {
    struct GameWait {
        std::atomic<unsigned>& count;
        bool active{};
        ~GameWait() { if (active) --count; }
    } waiting{update.waiting_for_aimval};
    const wchar_t* client = client_watch.empty() ? L"aimval-engine.exe" : client_watch.c_str();
    const auto started = GetTickCount64();
    for (;;) {
        if (update.cancelled || (batch_cancel && *batch_cancel)) {
            throw std::runtime_error("Update cancelled.");
        }
        if (pause && pause()) {
            Sleep(250);
            continue;
        }
        if (lock.acquire(250)) {
            if (!av::running_executable(client)) return;
            lock.release();
            if (!waiting.active) {
                waiting.active = true;
                if (++waiting.count == 1 && headless) std::wcerr << aimval_wait_message << L'\n';
            }
            Sleep(250);
        }
        if (headless && GetTickCount64() - started >= 30'000) {
            throw std::runtime_error("Update deferred. Close AimVal and try again.");
        }
    }
}

void prepare_staging(const fs::path& staging, const std::vector<File>& files) {
    // Keep reusable files from an interrupted attempt without carrying files from a different build.
    std::map<fs::path, bool> expected;
    for (const auto& file : files) {
        const auto path = staging / file.path;
        expected.emplace(path, false);
        for (auto parent = path.parent_path(); parent != staging; parent = parent.parent_path()) {
            expected.emplace(parent, true);
        }
    }
    fs::create_directory(staging);
    for (fs::recursive_directory_iterator it(staging), end; it != end;) {
        const auto entry = *it;
        const auto match = expected.find(entry.path().lexically_normal());
        const auto type = entry.symlink_status().type();
        if (match != expected.end() && type == (match->second ?
            fs::file_type::directory : fs::file_type::regular)) {
            ++it;
        } else {
            it.disable_recursion_pending();
            ++it;
            fs::remove_all(entry.path());
        }
    }
}

void prepare_root(const fs::path& root) {
    fs::create_directories(root);
    const auto marker = root / L".aimval-install";
    if (!fs::exists(marker)) {
        for (const auto& entry : fs::directory_iterator(root)) {
            const auto name = entry.path().filename();
            if (name != L".lock" && name != L"dev-access.json") {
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

struct BatchProgress {
    const Progress& callback;
    std::uint64_t total_bytes{};
    std::atomic<std::uint64_t> completed_bytes{0};
    std::atomic<std::uint64_t> network_bytes{0};
    std::mutex mutex;
    std::wstring label{L"Downloading"};
    std::chrono::steady_clock::time_point last_ui{};
    std::chrono::steady_clock::time_point speed_at{std::chrono::steady_clock::now()};
    std::uint64_t speed_bytes{0};
    double mb_per_sec{0.0};

    void set_label(std::wstring text) {
        {
            std::lock_guard lock(mutex);
            label = std::move(text);
        }
        emit(true);
    }

    void emit(bool force = false) {
        std::wstring text;
        int percent = 100;
        {
            std::lock_guard lock(mutex);
            const auto now = std::chrono::steady_clock::now();
            if (!force && last_ui != std::chrono::steady_clock::time_point{} &&
                now - last_ui < std::chrono::milliseconds(120)) {
                return;
            }
            last_ui = now;
            const auto done = std::min(completed_bytes.load(std::memory_order_relaxed), total_bytes);
            const auto net = network_bytes.load(std::memory_order_relaxed);
            const double elapsed = std::chrono::duration<double>(now - speed_at).count();
            if (elapsed >= 0.4) {
                const double instant = static_cast<double>(net - speed_bytes) / (1024.0 * 1024.0) / elapsed;
                mb_per_sec = mb_per_sec > 0.0 ? (mb_per_sec * 0.6 + instant * 0.4) : instant;
                speed_at = now;
                speed_bytes = net;
            }
            percent = total_bytes ? static_cast<int>(std::min<std::uint64_t>(100, (done * 100) / total_bytes)) : 100;
            const double done_mb = static_cast<double>(done) / (1024.0 * 1024.0);
            const double total_mb = static_cast<double>(total_bytes) / (1024.0 * 1024.0);
            wchar_t buffer[160]{};
            if (net > 0 && mb_per_sec >= 0.05) {
                std::swprintf(buffer, std::size(buffer), L"%ls %d%% (%.1f / %.1f MB, %.1f MB/s)",
                              label.c_str(), percent, done_mb, total_mb, mb_per_sec);
            } else if (total_bytes > 0) {
                std::swprintf(buffer, std::size(buffer), L"%ls %d%% (%.1f / %.1f MB)",
                              label.c_str(), percent, done_mb, total_mb);
            } else {
                std::swprintf(buffer, std::size(buffer), L"%ls %d%%", label.c_str(), percent);
            }
            text = buffer;
        }
        callback(text, percent);
    }
};

struct DownloadItem {
    const File* file{};
    fs::path target;
    fs::path reuse;
    std::string_view commit;
    bool shared_content{};
};

void obtain_one(const Options& options, DownloadSession& session, const DownloadItem& item,
                BatchProgress& batch, const std::atomic<bool>& cancel, const UpdatePause& pause,
                UpdateControl& update, bool headless) {
    const auto& file = *item.file;
    const bool blob = !item.commit.empty();
    std::uint64_t accounted = 0;
    auto credit = [&](std::uint64_t target_bytes) {
        const auto capped = std::min(target_bytes, file.size);
        if (capped > accounted) {
            batch.completed_bytes.fetch_add(capped - accounted, std::memory_order_relaxed);
            accounted = capped;
        }
    };
    if (matches(item.target, file, blob)) {
        credit(file.size);
        batch.emit();
        return;
    }
    const auto install_copy = [&](const fs::path& source) {
        std::optional<InstalledFilesLock> lock;
        if (item.shared_content) {
            lock.emplace();
            lock_content(*lock, update, headless, {}, &cancel);
        }
        fs::copy_file(source, item.target, fs::copy_options::overwrite_existing);
    };
    const auto cache = options.root / L"downloads";
    const auto complete = cache / file.hash;
    const auto partial = cache / (file.hash + ".partial");
    if (!item.reuse.empty() && matches(item.reuse, file, blob)) {
        install_copy(item.reuse);
        verify_file(item.target, file, blob);
        credit(file.size);
        batch.emit();
        return;
    }
    if (!matches(complete, file, blob)) {
        if (blob && !options.mirror.empty()) {
            fs::copy_file(options.mirror / file.path, partial, fs::copy_options::overwrite_existing);
        } else if (!matches(partial, file, blob)) {
            std::error_code error;
            if (fs::file_size(partial, error) >= file.size && !error) fs::remove(partial);
            const auto url = blob
                ? L"https://raw.githubusercontent.com/unkwsr/open-aim/" + wide(item.commit) +
                    L"/" + encoded(file.path)
                : options.server + L"blobs/" + wide(file.hash);
            session.download(url, blob ? L"" : options.key, partial,
                             [&](std::uint64_t written, std::uint64_t delta) {
                                 batch.network_bytes.fetch_add(delta, std::memory_order_relaxed);
                                 credit(written);
                                 batch.emit();
                             },
                             &cancel, pause, blob ? std::wstring_view{} : dev_access_header(options));
        }
        if (!matches(partial, file, blob)) {
            fs::remove(partial);
            throw std::runtime_error("Hash mismatch for " + file.path + ". Retry the download.");
        }
        replace_file(partial, complete);
    }
    install_copy(complete);
    verify_file(item.target, file, blob);
    credit(file.size);
    batch.emit();
}

void obtain_batch(const Options& options, const std::vector<DownloadItem>& items,
                  BatchProgress& batch, const UpdatePause& pause, UpdateControl& update,
                  bool headless) {
    if (items.empty()) return;
    fs::create_directories(options.root / L"downloads");
    std::map<std::string_view, std::vector<const DownloadItem*>> by_hash;
    for (const auto& item : items) {
        fs::create_directories(item.target.parent_path());
        by_hash[item.file->hash].push_back(&item);
    }
    std::vector<const std::vector<const DownloadItem*>*> groups;
    groups.reserve(by_hash.size());
    for (const auto& [hash, group] : by_hash) groups.push_back(&group);
    const std::size_t workers = std::min<std::size_t>(8, groups.size());
    std::atomic<std::size_t> next{0};
    std::atomic<bool> cancel{false};
    std::mutex error_mutex;
    std::exception_ptr first_error;

    auto run = [&] {
        try {
            DownloadSession session;
            for (;;) {
                if (cancel.load(std::memory_order_relaxed)) break;
                const auto index = next.fetch_add(1, std::memory_order_relaxed);
                if (index >= groups.size()) break;
                const auto& group = *groups[index];
                for (const auto* item : group) {
                    if (cancel.load(std::memory_order_relaxed)) return;
                    try {
                        if (update.cancelled) throw std::runtime_error("Update cancelled.");
                        obtain_one(options, session, *item, batch, cancel, pause, update, headless);
                    } catch (const HttpAccessDenied&) {
                        throw;
                    } catch (const std::exception& error) {
                        throw std::runtime_error(item->file->path + ": " + error.what());
                    }
                }
                std::error_code ignored;
                fs::remove(options.root / L"downloads" / group.front()->file->hash, ignored);
            }
        } catch (...) {
            std::lock_guard lock(error_mutex);
            if (!first_error) first_error = std::current_exception();
            cancel.store(true, std::memory_order_relaxed);
        }
    };

    std::vector<std::jthread> threads;
    threads.reserve(workers);
    for (std::size_t i = 0; i < workers; ++i) threads.emplace_back(run);
    for (auto& thread : threads) thread.join();
    batch.emit(true);
    if (first_error) std::rethrow_exception(first_error);
}

void obtain(const Options& options, const File& file, const fs::path& target,
            const Progress& progress, const UpdatePause& pause, UpdateControl& update,
            bool headless) {
    BatchProgress batch{progress, file.size};
    batch.label = L"Downloading " + wide(file.path);
    DownloadSession session;
    std::atomic<bool> cancel{false};
    fs::create_directories(options.root / L"downloads");
    fs::create_directories(target.parent_path());
    obtain_one(options, session, DownloadItem{&file, target, {}, {}},
               batch, cancel, pause, update, headless);
    std::error_code ignored;
    fs::remove(options.root / L"downloads" / file.hash, ignored);
    batch.emit(true);
}

Manifest fetch(const Options& options, const UpdatePause& pause, std::string_view key) {
    const auto partial = options.root / L"manifest.partial";
    const auto get = [&](std::wstring_view name) {
        fs::remove(partial);
        DownloadSession session;
        session.download(options.server + std::wstring(name), options.key, partial, {}, nullptr,
                         pause, dev_access_header(options));
        auto bytes = read(partial);
        fs::remove(partial);
        return bytes;
    };
    for (int attempt = 0; attempt != 3; ++attempt) {
        const auto channels = read_channels(get(L"channels.json"), key);
        const auto version = channels.find(options.channel);
        if (version == channels.end()) {
            throw std::runtime_error("This channel has no published build. Select another channel.");
        }
        auto manifest = read_manifest(get(wide(options.channel) + L"/manifest.json"), key);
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
    BOOL created{};
    DWORD launch_error{};
    {
        // Play can start the installed game while the update worker starts its importer.
        static std::mutex launch_mutex;
        const std::scoped_lock lock(launch_mutex);
        if (!content.empty()) {
            SetEnvironmentVariableW(L"AIMVAL_UPSTREAM", (content / L"upstream").c_str());
            SetEnvironmentVariableW(L"AIMVAL_PACK_ROOT", (content / L"packs").c_str());
        }
        created = CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, !!output,
                                 CREATE_NO_WINDOW, nullptr, exe.parent_path().c_str(),
                                 &startup, &process);
        if (!created) launch_error = GetLastError();
    }
    if (!created) {
        throw std::system_error(launch_error, std::system_category(),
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

bool UpdateControl::pause_for_valorant(bool headless) {
    if (cancelled) throw std::runtime_error("Update cancelled.");
    const std::scoped_lock lock(scan_mutex);
    if (override_wait) {
        waiting = false;
        return false;
    }
    const auto now = GetTickCount64();
    if (now >= next_scan) {
        const wchar_t* watched = coexistence_watch.empty() ?
            av::valorant_executable_name() : coexistence_watch.c_str();
        game_running = av::running_executable(watched);
        next_scan = now + 250;
    }
    waiting = game_running;
    if (headless && game_running) {
        if (!wait_started) {
            std::wcerr << update_wait_message << L"\nWaiting up to 30 seconds.\n";
            wait_started = now;
        }
        if (now - wait_started >= 30'000) {
            throw std::runtime_error("Update deferred. Close VALORANT and try again.");
        }
    } else {
        wait_started = 0;
    }
    return game_running;
}

std::wstring load_dev_access_code(const fs::path& root) {
    const auto path = root / L"dev-access.json";
    if (!fs::exists(path)) return {};
    try {
        const auto json = Json::parse(read(path));
        const auto code = json.value("code", std::string{});
        if (code.empty() || code.find_first_of("\r\n") != code.npos || code.find('\0') != code.npos) {
            return {};
        }
        return wide(code);
    } catch (const std::exception&) {
        return {};
    }
}

void save_dev_access_code(const fs::path& root, std::wstring_view code) {
    if (code.empty() || code.find_first_of(L"\r\n") != code.npos ||
        code.find(L'\0') != code.npos) {
        throw std::runtime_error("Invalid dev access code.");
    }
    fs::create_directories(root);
    write(root / L"dev-access.json", Json{{"code", utf8(code)}});
}

void clear_dev_access_code(const fs::path& root) {
    std::error_code ignored;
    fs::remove(root / L"dev-access.json", ignored);
}

std::wstring_view dev_access_header(const Options& options) {
    return options.channel == "dev" ? std::wstring_view(options.dev_access) : std::wstring_view{};
}

bool apply_release(const Options& options, const Progress& progress, UpdateControl* control,
                   std::string_view verification_key) {
    try {
    UpdateControl headless;
    auto& update = control ? *control : headless;
    if (update.coexistence_watch.empty() && !options.coexistence_watch.empty()) {
        update.coexistence_watch = options.coexistence_watch;
    }
    struct ResetActivity {
        UpdateControl& update;
        ~ResetActivity() {
            update.waiting = false;
            update.shared_import = false;
        }
    } reset{update};
    const bool unattended = !control;
    const UpdatePause cancel_only = [&] {
        if (update.cancelled) throw std::runtime_error("Update cancelled.");
        return false;
    };
    const UpdatePause pause = [&] { return update.pause_for_valorant(unattended); };
    check_install_root(options.root);
    fs::create_directories(options.root);
    InstallLock lock(options.root);
    prepare_root(options.root);
    const auto old = installed(options);
    const auto versions = options.root / L"versions";
    fs::create_directories(versions);
    const auto old_dir = versions / old.slot;
    progress(L"Checking for updates", -1);
    const auto manifest = fetch(options, cancel_only, verification_key);
    if (!component(manifest.version) || !manifest.launcher || !std::ranges::any_of(manifest.files,
        [](const File& file) { return file.path == "aimval-engine.exe"; })) {
        throw std::runtime_error("The signed release is missing the launcher or game.");
    }

    auto slot = manifest.version;
    auto target = versions / slot;
    if (old.version == manifest.version && !old.slot.empty()) {
        slot = old.slot;
        target = old_dir;
    }
    const auto valid = [&] {
        if (!fs::is_regular_file(target / L"aimval-engine.exe")) return false;
        return std::ranges::all_of(manifest.files, [&](const File& file) {
            return matches(target / file.path, file);
        });
    };
    const bool need_build = (options.repair || old.version != manifest.version ||
                             !fs::exists(target / "aimval-engine.exe")) && !valid();
    const auto content = options.root / L"content" / manifest.upstream_commit;
    const auto ready = content / L"ready.json";
    // A previous attempt can leave files in this folder without making the content playable.
    const bool shared_content = old.content == manifest.upstream_commit || fs::exists(ready);
    Json inputs = Json::object();
    for (const auto& file : manifest.content) {
        inputs[file.path] = file.hash;
    }
    for (const auto& file : manifest.files) {
        if (file.path.starts_with("data/overrides/") ||
            file.path == "data/skins/registry.json" || file.path == "data/viewmodels.json") {
            inputs[file.path] = file.hash;
        }
    }
    const bool need_content = options.repair || !fs::exists(ready) ||
        Json::parse(read(ready), nullptr, false) != inputs;

    std::uint64_t total_bytes = 0;
    const auto staging = versions / L".staging";
    if (need_build) {
        for (const auto& file : manifest.files) total_bytes += file.size;
    }
    if (need_content) {
        for (const auto& file : manifest.content) total_bytes += file.size;
    }
    BatchProgress batch{progress, total_bytes};

    if (need_build) {
        // A retained slot can still be serving a game started before a channel switch.
        for (unsigned suffix = 1; slot == old.slot || fs::exists(target); ++suffix) {
            slot = manifest.version + "-repair-" + std::to_string(suffix);
            target = versions / slot;
        }
        prepare_staging(staging, manifest.files);
        std::vector<DownloadItem> items;
        items.reserve(manifest.files.size());
        for (const auto& file : manifest.files) {
            items.push_back(DownloadItem{
                &file,
                staging / file.path,
                old.slot.empty() ? fs::path{} : old_dir / file.path,
                {},
            });
        }
        batch.set_label(L"Downloading AimVal");
        obtain_batch(options, items, batch, pause, update, unattended);
        update.waiting = false;
    }

    if (need_content) {
        std::vector<DownloadItem> items;
        items.reserve(manifest.content.size());
        for (const auto& file : manifest.content) {
            items.push_back(DownloadItem{
                &file,
                content / L"upstream" / file.path,
                old.content.empty() ? fs::path{} :
                    options.root / L"content" / old.content / L"upstream" / file.path,
                manifest.upstream_commit,
                shared_content,
            });
        }
        batch.set_label(L"Downloading content");
        obtain_batch(options, items, batch, pause, update, unattended);
        update.waiting = false;
    }

    const auto launcher = options.root / L"AimValLauncher.exe";
    const auto next = options.root / L"AimValLauncher.new.exe";
    const auto previous = options.root / L"AimValLauncher.old.exe";
    const bool self = executable() == launcher;
    const bool replace_launcher = !matches(launcher, *manifest.launcher);
    if (replace_launcher) {
        obtain(options, *manifest.launcher, next, progress, pause, update, unattended);
        update.waiting = false;
    }
    cancel_only();

    if (need_content) {
        fs::create_directories(content / L"packs");
        const auto& import_dir = need_build ? staging : target;
        const auto importer = import_dir / L"aimval_import.exe";
        if (!fs::is_regular_file(importer)) {
            throw std::runtime_error("The signed release is missing aimval_import.exe.");
        }
        if (!options.test || !manifest.content.empty()) {
            const auto log = options.root / L"logs" / L"content-import.log";
            fs::create_directories(log.parent_path());
            // The importer exits between files and reuses the packs it already completed.
            for (;;) {
                std::optional<InstalledFilesLock> import_guard;
                if (shared_content || !need_build) {
                    import_guard.emplace();
                    lock_content(*import_guard, update, unattended, pause, nullptr, options.client_watch);
                } else {
                    while (pause()) Sleep(250);
                }
                update.shared_import = import_guard.has_value();
                progress(L"Importing content", -1);
                const bool defer = !update.override_wait;
                const auto code = start(importer,
                    defer ? L"--all --defer-for-valorant" : L"--all",
                    true, content, log);
                cancel_only();
                if (defer && code == av::valorant_import_deferred) {
                    update.shared_import = false;
                    continue;
                }
                if (code == 0) {
                    collect_packs(import_dir, content / L"packs");
                    write(ready, inputs);
                    update.shared_import = false;
                    break;
                }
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
        } else {
            write(ready, inputs);
        }
    }
    cancel_only();
    progress(L"Installing update", -1);
    if (need_build) install_directory(staging, target);

    const bool restart = replace_launcher && self;
    if (replace_launcher) {
        if (self) replace_file(launcher, previous);
        try {
            replace_file(next, launcher);
        } catch (...) {
            if (self) replace_file(previous, launcher);
            throw;
        }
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
    if (need_build || !fs::exists(target / L"version.json")) {
        write(target / L"version.json", {{"version", manifest.version}});
    }
    bool can_prune;
    {
        InstalledFilesLock launch_guard;
        launch_guard.acquire();
        write(current, {{"version", manifest.version}, {"slot", slot}, {"previous", keep},
              {"content", manifest.upstream_commit}, {"notes", manifest.notes}});
        // After the switch Play can only start the slot we are keeping.
        const wchar_t* client = options.client_watch.empty() ? L"aimval-engine.exe" : options.client_watch.c_str();
        can_prune = !av::running_executable(client);
    }
    try {
        // Notes are auxiliary: a cache write failure must not fail a verified update.
        const auto notes = options.root / L"notes";
        fs::create_directories(notes);
        write(notes / (manifest.version + ".json"),
              {{"version", manifest.version}, {"notes", manifest.notes}});
    } catch (const std::exception&) {
        // The version match against current.json still serves notes for the active build.
    }
    if (can_prune) {
        std::error_code scan;
        for (fs::directory_iterator it(versions, scan), end; !scan && it != end; it.increment(scan)) {
            const auto& entry = *it;
            const auto name = entry.path().filename().string();
            if (component(name) && _stricmp(name.c_str(), slot.c_str()) != 0 &&
                _stricmp(name.c_str(), keep.c_str()) != 0) {
                std::error_code error;
                fs::remove_all(entry.path(), error);
            }
        }
    }
    if (!restart && self) {
        std::error_code error;
        fs::remove(previous, error);
    }
    return restart;
    } catch (const HttpAccessDenied& denied) {
        if (options.channel == "dev" && denied.status == 403) {
            clear_dev_access_code(options.root);
            const auto settings_path = options.root / L"launcher.json";
            if (fs::exists(settings_path)) {
                try {
                    auto settings = Json::parse(read(settings_path));
                    settings["channel"] = "live";
                    write(settings_path, settings);
                } catch (const std::exception&) {
                }
            }
            throw DevAccessDeniedError("Access code changed. Enter the new code.");
        }
        throw;
    }
}

void play(const Options& options) {
    InstalledFilesLock launch_guard;
    if (!launch_guard.acquire(250)) throw std::runtime_error(utf8(import_wait_message));
    const auto state = installed(options);
    if (state.slot.empty()) throw std::runtime_error("Install AimVal before pressing Play.");
    std::wstring args;
    bool wait = options.test && options.headless;
    if (options.test) args = L"--smoke --monitor secondary --no-capture --frames 30";
#ifdef AIMVAL_DISTRIBUTION_TEST
    if (options.test && options.headless) {
        if (const auto* value = _wgetenv(L"AIMVAL_INSTALL_DUEL_ROLE"); value && *value) {
            const std::wstring_view role(value);
            const auto* lobby = _wgetenv(L"AIMVAL_LOBBY_URL");
            if ((role != L"host" && role != L"guest") || !lobby ||
                std::wstring_view(lobby).find_first_of(L" \\\"\t\r\n") != std::wstring_view::npos) {
                throw std::runtime_error("Invalid installed Duel smoke arguments.");
            }
            args = L"--monitor secondary --no-capture --fps-cap 60 --duel-smoke ";
            args += role;
            args += L" --lobby ";
            args += lobby;
            // The other launcher must acquire the same lock while this client runs.
            wait = false;
        }
    }
#endif
    if (!options.invite.empty()) {
        args += L" --join " + options.invite.substr(std::wstring_view(L"aimval://join/").size());
    }
    const auto content = options.root / L"content" / state.content;
    const auto result = start(options.root / L"versions" / state.slot / L"aimval-engine.exe",
                              args, wait, content);
    if (wait && result != 0) {
        throw std::runtime_error("Game smoke run failed with exit " + std::to_string(result));
    }
#ifdef AIMVAL_DISTRIBUTION_TEST
    if (options.headless) {
        Json played{{"version", state.version}, {"slot", state.slot}};
        if (!wait) played["pid"] = result;
        write(options.root / L"played.json", played);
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
