#include "installer.hpp"
#include "protocol.hpp"
#include "distribution.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace fs = std::filesystem;
using namespace av::installer;

LRESULT CALLBACK handoff_window(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template<typename Function>
void rejects(Function operation, std::string_view reason = {}) {
    try {
        operation();
    } catch (const std::exception& error) {
        if (std::string_view(error.what()).find(reason) != std::string_view::npos) return;
        throw;
    }
    throw std::runtime_error("Expected failure: " + std::string(reason));
}

std::string read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    require(file.good(), "Cannot open fixture");
    return {std::istreambuf_iterator<char>(file), {}};
}

void coexistence_test(const wchar_t* importer) {
    const auto folder = fs::temp_directory_path() /
        (L"aimval-coexistence-" + std::to_wstring(GetCurrentProcessId()));
    fs::create_directory(folder);
    const auto stand_in = folder / L"VALORANT-Win64-Shipping.exe";
    const auto source = executable();
    try {
        fs::copy_file(source, stand_in);
        std::wstring command = L"\"" + stand_in.wstring() + L"\" --coexistence-stand-in --short";
        STARTUPINFOW startup{sizeof(STARTUPINFOW)};
        PROCESS_INFORMATION child{};
        require(CreateProcessW(stand_in.c_str(), command.data(), nullptr, nullptr, FALSE,
                               CREATE_NO_WINDOW, nullptr, folder.c_str(), &startup, &child),
                "Cannot start the temporary coexistence test executable");
        CloseHandle(child.hThread);
        const std::unique_ptr<void, decltype(&CloseHandle)> process(child.hProcess, CloseHandle);

        Options options;
        options.root = folder / L"install";
        options.server = L"http://192.0.2.1/";
        UpdateControl check;
        rejects([&] { apply_release(options, [](std::wstring, int) {}, &check); },
                "Download requires HTTPS or loopback HTTP");
        require(!check.waiting && WaitForSingleObject(process.get(), 0) == WAIT_TIMEOUT,
                "Manifest check must reach the HTTP client while the game is running");

        options.test = true;
        options.headless = true;
        const auto slot = options.root / L"versions" / L"fixture";
        fs::create_directory(slot);
        fs::copy_file(source, slot / L"aimval.exe");
        std::ofstream(options.root / L"current.json") <<
            R"({"version":"fixture","slot":"fixture","content":"fixture"})";
        play(options);
        require(WaitForSingleObject(process.get(), 0) == WAIT_TIMEOUT,
                "The installed game must start while the stand-in is running");

        UpdateControl automatic;
        require(automatic.pause_for_valorant() && automatic.waiting,
                "A pending download must wait");

        std::wostringstream messages;
        auto* previous = std::wcerr.rdbuf(messages.rdbuf());
        UpdateControl headless;
        const auto headless_paused = headless.pause_for_valorant(true);
        std::wcerr.rdbuf(previous);
        require(headless_paused && messages.str() ==
                    std::wstring(update_wait_message) + L"\nWaiting up to 30 seconds.\n",
                "Headless mode must print the same wait message before the timeout note");

        UpdateControl manual;
        require(manual.pause_for_valorant() && manual.waiting,
                "A pending download or import must offer the override");
        manual.override_wait = true;
        require(!manual.pause_for_valorant() && !manual.waiting,
                "Update now must bypass the wait");
        manual.cancelled = true;
        rejects([&] { manual.pause_for_valorant(); }, "Update cancelled");

        command = L"\"" + std::wstring(importer) + L"\" --all --defer-for-valorant";
        require(CreateProcessW(importer, command.data(), nullptr, nullptr, FALSE,
                               CREATE_NO_WINDOW, nullptr, folder.c_str(), &startup, &child),
                "Cannot start the guarded importer");
        CloseHandle(child.hThread);
        const std::unique_ptr<void, decltype(&CloseHandle)> import_process(child.hProcess, CloseHandle);
        DWORD code{};
        require(WaitForSingleObject(import_process.get(), 3000) == WAIT_OBJECT_0 &&
                GetExitCodeProcess(import_process.get(), &code) && code == 3,
                "The importer must defer before reading its inputs");

        require(WaitForSingleObject(process.get(), 6000) == WAIT_OBJECT_0,
                "Temporary coexistence test executable did not exit");
        Sleep(250);
        require(!automatic.pause_for_valorant() && !automatic.waiting,
                "Automatic updates must resume after the game exits");
    } catch (...) {
        std::error_code ignored;
        fs::remove_all(folder, ignored);
        throw;
    }
    fs::remove_all(folder);
}

void repair_test(const fs::path& fixture, std::wstring_view server) {
    Options options;
    options.root = fixture / L"repair-install";
    options.server = server;
    options.key = L"fixture-access-key";
    const auto versions = options.root / L"versions";
    const auto old = versions / L"repair-fixture";
    const auto active = versions / L"active-fixture";
    const auto content = options.root / L"content" / std::string(40, 'a');
    fs::create_directories(old);
    fs::create_directory(active);
    fs::create_directories(content / L"packs");
    fs::copy_file(executable(), old / L"aimval.exe");
    fs::copy_file(executable(), active / L"aimval.exe");
    std::ofstream(options.root / L".aimval-install") << "AimVal";
    std::ofstream(active / L"aimval_import.exe") << "damaged";
    std::ofstream(old / L"data.txt") << "running version data";
    std::ofstream(content / L"packs" / L"fixture.pack") << "running content";
    std::ofstream(content / L"ready.json") << "{}";
    std::ofstream(options.root / L"current.json")
        << "{\"version\":\"repair-fixture\",\"slot\":\"active-fixture\",\"content\":\""
        << std::string(40, 'a') << "\"}";

    const auto stop = CreateEventW(nullptr, TRUE, FALSE, L"Local\\AimValInstallerRepairFixture");
    require(stop != nullptr, "Cannot create repair fixture event");
    const std::unique_ptr<void, decltype(&CloseHandle)> stop_guard(stop, CloseHandle);
    const auto start_stand_in = [&](const fs::path& exe) {
        std::wstring command = L"\"" + exe.wstring() + L"\" --repair-stand-in";
        STARTUPINFOW startup{sizeof(STARTUPINFOW)};
        PROCESS_INFORMATION child{};
        require(CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
                               CREATE_NO_WINDOW, nullptr, fixture.c_str(), &startup, &child),
                "Cannot start repair fixture");
        CloseHandle(child.hThread);
        return std::unique_ptr<void, decltype(&CloseHandle)>(child.hProcess, CloseHandle);
    };
    const auto process = start_stand_in(old / L"aimval.exe");

    const auto key = read(fixture / L"public");
    const auto apply = [&] { apply_release(options, [](std::wstring, int) {}, nullptr, key); };
    options.repair = true;
    try {
        rejects(apply, "Close AimVal and retry to update installed content.");
        require(installed(options).slot == "active-fixture", "Deferred repair changed the active slot");
        require(read(old / L"data.txt") == "running version data",
                "Repair replaced files in a retained slot with the same version");
        require(read(content / L"packs" / L"fixture.pack") == "running content",
                "Deferred repair touched the running game's packs");

        options.repair = false;
        apply();
        require(read(old / L"data.txt") == "running version data",
                "Cleanup removed files from a running version");
    } catch (...) {
        SetEvent(stop);
        WaitForSingleObject(process.get(), 3000);
        throw;
    }
    SetEvent(stop);
    require(WaitForSingleObject(process.get(), 3000) == WAIT_OBJECT_0,
            "Repair fixture did not exit");
    options.repair = true;
    apply();
    require(!fs::exists(old) && read(content / L"packs" / L"fixture.pack") == "repaired",
            "Repair and cleanup must proceed after AimVal exits");

    const auto valorant_fixture = fixture / L"VALORANT-Win64-Shipping.exe";
    fs::copy_file(executable(), valorant_fixture);
    ResetEvent(stop);
    const auto valorant_process = start_stand_in(valorant_fixture);
    UpdateControl update;
    std::jthread click([&](std::stop_token done) {
        while (!done.stop_requested() && !update.waiting) Sleep(20);
        if (!done.stop_requested()) update.override_wait = true;
    });
    try {
        apply_release(options, [](std::wstring, int) {}, &update, key);
        require(update.override_wait &&
                    read(content / L"packs" / L"fixture.pack") == "forced" &&
                    WaitForSingleObject(valorant_process.get(), 0) == WAIT_TIMEOUT,
                "Update now must start the import while the stand-in is still running");
    } catch (...) {
        SetEvent(stop);
        WaitForSingleObject(valorant_process.get(), 3000);
        throw;
    }
    SetEvent(stop);
    require(WaitForSingleObject(valorant_process.get(), 3000) == WAIT_OBJECT_0,
            "Temporary import wait fixture did not exit");
}

int wmain(int argc, wchar_t** argv) {
    if (argc >= 2 && std::wstring_view(argv[1]) == L"--smoke") return 0;
    if (argc == 2 && std::wstring_view(argv[1]) == L"--repair-stand-in") {
        const auto event = OpenEventW(SYNCHRONIZE, FALSE, L"Local\\AimValInstallerRepairFixture");
        if (!event) return 1;
        const auto result = WaitForSingleObject(event, 15'000);
        CloseHandle(event);
        return result == WAIT_OBJECT_0 ? 0 : 1;
    }
    if (argc >= 2 && std::wstring_view(argv[1]) == L"--all") {
        const auto root = _wgetenv(L"AIMVAL_PACK_ROOT");
        if (!root) return 1;
        std::ofstream pack(fs::path(root) / L"fixture.pack");
        pack << (argc == 2 ? "forced" : "repaired");
        return pack ? 0 : 1;
    }
    if (argc >= 2 && std::wstring_view(argv[1]) == L"--coexistence-stand-in") {
        Sleep(argc == 3 && std::wstring_view(argv[2]) == L"--short" ? 4000 : 60'000);
        return 0;
    }
    if (argc == 3 && std::wstring_view(argv[1]) == L"--test-coexistence") {
        try {
            coexistence_test(argv[2]);
            return 0;
        } catch (const std::exception& error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
    }
    if (argc != 3) return 2;
    try {
        {
            const auto join = parse_aimval_uri(L"aimval://join/ABC123");
            require(join.kind == ProtocolRequest::Kind::join && join.value == "ABC123",
                    "Protocol join");
            require(parse_aimval_uri(L"aimval://join/abc123").kind ==
                        ProtocolRequest::Kind::none, "Protocol join case");
            require(parse_aimval_uri(L"aimval://join/ABC1234").kind ==
                        ProtocolRequest::Kind::none, "Protocol join length");
            const auto updates = parse_aimval_uri(L"aimval://updates/0.1.0-dev.abc123");
            require(updates.kind == ProtocolRequest::Kind::updates &&
                        updates.value == "0.1.0-dev.abc123", "Protocol updates");
            require(parse_aimval_uri(L"AIMVAL://UPDATES").kind ==
                        ProtocolRequest::Kind::updates, "Protocol updates scheme case");
            require(parse_aimval_uri(L"aimval://updates").value.empty(),
                    "Protocol updates without version");
            for (const auto* bad : {L"aimval://updates/", L"aimval://updates/../x",
                     L"aimval://updates/0.1.0?x=1", L"aimval://updates/a/b",
                     L"aimval://other/1", L"https://updates/1", L"aimval://"}) {
                require(parse_aimval_uri(bad).kind == ProtocolRequest::Kind::none,
                        "Protocol rejected link");
            }
            require(valid_version_token("0.1.0+abc") && !valid_version_token("..") &&
                        !valid_version_token("a b"), "Protocol version token");

            LauncherRequest forwarded;
            require(parse_launcher_request(
                        encode_launcher_request("aimval://join/ABC123", "", false),
                        forwarded), "Launcher request join");
            require(forwarded.join && !forwarded.notes &&
                        forwarded.invite == "aimval://join/ABC123",
                    "Launcher request join value");
            LauncherRequest notes;
            require(parse_launcher_request(
                        encode_launcher_request("", "0.1.0-dev.abc123", true), notes),
                    "Launcher request notes");
            require(notes.notes && !notes.join && notes.version == "0.1.0-dev.abc123",
                    "Launcher request notes value");
            LauncherRequest bare;
            require(parse_launcher_request("updates\n", bare) && bare.notes &&
                        bare.version.empty(), "Launcher request bare notes");
            LauncherRequest both;
            require(parse_launcher_request(
                        encode_launcher_request("aimval://join/ABC123", "", true), both) &&
                        both.join && both.notes, "Launcher request both");
            LauncherRequest invalid;
            require(!parse_launcher_request("join aimval://join/abc\n", invalid),
                    "Launcher request invalid join");
            require(!parse_launcher_request("updates ../escape\n", invalid),
                    "Launcher request invalid version");

            Options joined;
            joined.invite = L"aimval://join/ABC123";
            Options applied;
            bool start_game = false;
            require(apply_launcher_request(launcher_request(joined), applied, &start_game),
                    "Forwarded join is applied");
            require(start_game && applied.invite == L"aimval://join/ABC123",
                    "Forwarded join value");
            Options notes_options;
            notes_options.notes_requested = true;
            notes_options.updates = "0.1.0-dev.abc123";
            Options notes_applied;
            require(apply_launcher_request(launcher_request(notes_options), notes_applied),
                    "Forwarded notes is applied");
            require(notes_applied.notes_requested &&
                        notes_applied.updates == "0.1.0-dev.abc123",
                    "Forwarded notes value");
            Options bare_notes;
            bare_notes.notes_requested = true;
            Options bare_applied;
            require(apply_launcher_request(launcher_request(bare_notes), bare_applied) &&
                        bare_applied.notes_requested && bare_applied.updates.empty(),
                    "Forwarded bare notes");

            require(notes_only_launch(notes_options, false), "Notes-only launch");
            notes_options.capture = L"notes";
            require(!notes_only_launch(notes_options, false), "Notes capture is not notes-only");
            require(!notes_only_launch(notes_options, true), "Setup is not notes-only");
            require(!notes_only_launch(Options{}, false), "Play launch is not notes-only");

            require(launcher_request_name(10, 99, 0) < launcher_request_name(11, 1, 0),
                    "Request order uses write time");
            require(launcher_request_name(11, 1, 0) < launcher_request_name(11, 1, 1),
                    "Request order uses sequence");
        }
        // A second plain launch has no payload and must still hand off to the open window,
        // instead of opening another window and running the update check again.
        {
            const auto root = fs::path(argv[1]) / "handoff";
            std::error_code ignored;
            fs::remove_all(root, ignored);
            fs::create_directories(root);
            const auto instance = GetModuleHandleW(nullptr);
            WNDCLASSW style{};
            style.hInstance = instance;
            style.lpszClassName = L"AimValDistribution";
            style.lpfnWndProc = handoff_window;
            RegisterClassW(&style);
            const auto window = CreateWindowExW(0, style.lpszClassName, L"AimVal test",
                WS_OVERLAPPED, 0, 0, 100, 100, nullptr, nullptr, instance, nullptr);
            require(window != nullptr, "Cannot create the launcher handoff window");
            Options plain;
            plain.root = root;
            require(launcher_request(plain).empty(), "Plain launch has no payload");
            require(hand_off_launcher_request(plain),
                    "A second plain launch hands off to the open window");
            std::size_t requests = 0;
            for (fs::directory_iterator it(root), end; it != end; ++it) {
                if (!it->path().filename().wstring().starts_with(L".request-")) continue;
                ++requests;
                require(read(it->path()).empty(), "Forwarded plain launch is empty");
            }
            require(requests == 1, "Plain launch queued one request");
            // The receiving window raises itself; an empty request changes no state.
            Options receiver;
            receiver.invite = L"aimval://join/ABC123";
            receiver.notes_requested = true;
            require(!apply_launcher_request("", receiver) &&
                        receiver.invite == L"aimval://join/ABC123" &&
                        receiver.notes_requested,
                    "An empty request changes no launcher state");
            Options headless;
            headless.headless = true;
            require(!hand_off_launcher_request(headless), "Headless keeps its own process");
            Options remover;
            remover.uninstall = true;
            require(!hand_off_launcher_request(remover), "Uninstall keeps its own process");
            DestroyWindow(window);
        }
        if (std::wstring_view(argv[1]) == L"--verify-release") {
            const fs::path site(argv[2]);
            const auto index = read_channels(read(site / "channels.json"));
            for (const auto& [channel, version] : index) {
                const auto manifest = read_manifest(read(site / channel / "manifest.json"));
                require(manifest.version == version, "Channel version mismatch");
                for (const auto& file : manifest.files) {
                    verify_file(site / "blobs" / file.hash, file);
                }
                if (manifest.launcher) {
                    verify_file(site / "blobs" / manifest.launcher->hash, *manifest.launcher);
                }
                std::cout << channel << ' ' << version << ": " << manifest.files.size()
                          << " game files and " << manifest.content.size() << " upstream entries\n";
            }
            return 0;
        }
        const fs::path root(argv[1]);
        const auto key = read(root / "public");
        const auto envelope = read(root / "manifest");
        const auto manifest = read_manifest(envelope, key);
        require(manifest.version == "0.1.0" && manifest.files.size() == 1, "Invalid manifest");
        require(read_channels(read(root / "channels"), key).at("dev") == manifest.version,
            "Invalid channels");
        if (!public_key().empty() && public_key() == key) {
            require(read_manifest(envelope).version == manifest.version, "Invalid default key");
        }
        rejects([&] { read_manifest(envelope + "!", key); }, "signature rejected");
        rejects([&] { read_manifest(envelope, std::string(64, '0')); }, "signature rejected");
        for (const auto* name :
             {"traversal", "doubleDot", "absolute", "drive", "backslash", "reserved"}) {
            rejects([&] { read_manifest(read(root / name), key); }, "manifest path");
        }

        for (const auto* name : {"driver", "extractor", "tools"}) {
            rejects([&] { read_manifest(read(root / name), key); }, "Disallowed release file");
        }

        const auto partial = root / "payload.part";
        DownloadSession session;
        rejects([&] { session.download(argv[2], L"fixture-access-key", partial); });
        require(fs::file_size(partial) == 65536, "Interrupted download lost its prefix");
        std::uint64_t chunk_sum = 0;
        session.download(argv[2], L"fixture-access-key", partial,
                         [&](std::uint64_t, std::uint64_t delta) { chunk_sum += delta; });
        require(chunk_sum == 65536, "DownloadSession resumed chunk delta sum mismatch");
        verify_file(partial, manifest.files.front());
        const auto& content = manifest.content.front();
        verify_file(partial, content, true);

        const auto paused = root / "paused.part";
        int pause_checks = 0;
        bool began = false;
        session.download(argv[2], L"fixture-access-key", paused,
            [&](std::uint64_t written, std::uint64_t) {
                if (!began && written == 65536) began = true;
            }, nullptr, [&] { return began && ++pause_checks <= 2; });
        require(began && pause_checks > 2, "Download did not wait before resuming");
        verify_file(paused, manifest.files.front());

        auto wrong = manifest.files.front();
        wrong.hash.assign(64, '0');
        rejects([&] { verify_file(partial, wrong); }, "mismatch");

        const auto active = root / "active";
        const auto staging = root / "staged";
        fs::create_directory(active);
        fs::create_directory(staging);
        std::ofstream(active / "old") << "old";
        std::ofstream(staging / "new") << "new";
        rejects([&] { install_directory(staging, active); }, "Rename failed");
        require(read(active / "old") == "old" && read(staging / "new") == "new",
            "Failed version rename changed an existing version");
        install_directory(staging, root / "next");
        const auto pointer = root / "active.json";
        std::ofstream(pointer) << "active";
        rejects([&] { replace_file(staging, pointer); }, "Rename failed");
        require(read(pointer) == "active", "Failed pointer swap changed the old version");
        std::ofstream(staging) << "next";
        replace_file(staging, pointer);
        require(read(pointer) == "next" && read(root / "next" / "new") == "new",
            "Version activation failed");
        std::cout << "Installer signature, path, download, hash and swap checks passed\n";
        const std::wstring_view url = argv[2];
        repair_test(root, url.substr(0, url.find_last_of(L'/') + 1));
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
