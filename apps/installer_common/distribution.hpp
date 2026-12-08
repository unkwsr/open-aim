#pragma once
#include "installer.hpp"
#include <mutex>

namespace av::installer {
struct Options {
    std::filesystem::path root;
    std::filesystem::path mirror;
    std::wstring server = L"https://bambooz.dev/aimval/";
    std::string channel = "live";
    std::wstring key;
    std::wstring dev_access;
    std::wstring invite;
    std::string updates;
    // True for aimval://updates and aimval://updates/<version>. A bare updates link has an
    // empty version but still asks for notes only.
    bool notes_requested = false;
    std::wstring capture;
    bool test = false;
    bool headless = false;
    bool play = false;
    bool repair = false;
    bool uninstall = false;
    bool desktop = true;
    std::wstring coexistence_watch;
    std::wstring client_watch;
};

struct Installed {
    std::string version;
    std::string slot;
    std::string content;
    std::string notes;
};

struct UpdateControl {
    std::atomic<bool> override_wait{};
    std::atomic<bool> cancelled{};
    std::atomic<bool> waiting{};
    std::atomic<unsigned> waiting_for_aimval{};
    std::atomic<bool> shared_import{};
    std::wstring coexistence_watch;

    bool pause_for_valorant(bool headless = false);

private:
    std::mutex scan_mutex;
    unsigned long long next_scan{};
    unsigned long long wait_started{};
    bool game_running{};
};

inline constexpr auto update_wait_message = L"VALORANT is running. Updates wait until it closes.";
inline constexpr auto aimval_wait_message = L"Close AimVal to continue updating.";
inline constexpr auto import_wait_message = L"Play is available after the content import finishes.";
using Progress = std::function<void(std::wstring, int)>;
std::wstring wide(std::string_view value);
std::string utf8(std::wstring_view value);
std::filesystem::path executable();
Options arguments(bool setup);
void check_install_root(const std::filesystem::path& root);
Installed installed(const Options& options);
// Signed notes saved for an installed version, or the current notes when version is empty.
// Returns an empty string when no notes were saved for that exact version.
std::string saved_notes(const Options& options, std::string_view version);
// Encodes the join invite and notes request a second protocol launch hands to the launcher
// window already open for this install folder. Returns an empty string when there is neither.
std::string launcher_request(const Options& options);
// Applies one encoded request. Returns false for an empty or unrecognized payload. When
// join is not null it is set to true for a join invite so the caller can start the game.
bool apply_launcher_request(std::string_view text, Options& options, bool* join = nullptr);
// Request file name from a fixed-width write time, so lexicographic sorting is arrival order.
std::wstring launcher_request_name(unsigned long long write_ticks, unsigned process_id,
                                   unsigned sequence);
// True for a notes-only launch: an updates request with no capture harness. Such a launch
// must not run the update check.
bool notes_only_launch(const Options& options, bool setup);
// Hands a notes or join request to the launcher window already open for this install folder.
// An empty payload is still forwarded: the receiving window raises itself and changes nothing.
bool forward_launcher_request(const Options& options);
// True when a duplicate launcher process must exit and let the open window handle the launch.
// False for headless channel work and uninstall, which keep their own process.
bool hand_off_launcher_request(const Options& options);
struct DevAccessDeniedError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

std::wstring load_dev_access_code(const std::filesystem::path& root);
void save_dev_access_code(const std::filesystem::path& root, std::wstring_view code);
void clear_dev_access_code(const std::filesystem::path& root);
std::wstring_view dev_access_header(const Options& options);

bool apply_release(const Options& options, const Progress& progress,
                   UpdateControl* control = nullptr,
                   std::string_view verification_key = public_key());
void play(const Options& options);
void finish_setup(const Options& options);
void open_launcher(const Options& options);
void uninstall(const Options& options);
bool run_window(Options& options, bool setup, std::string_view verification_key = public_key());
int distribution_main(bool setup);
}
