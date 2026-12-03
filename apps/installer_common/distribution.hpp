#pragma once
#include "installer.hpp"

namespace av::installer {
struct Options {
    std::filesystem::path root;
    std::filesystem::path mirror;
    std::wstring server = L"https://bambooz.dev/aimval/";
    std::string channel = "live";
    std::wstring key;
    std::wstring invite;
    std::wstring capture;
    bool test = false;
    bool headless = false;
    bool play = false;
    bool repair = false;
    bool uninstall = false;
    bool desktop = true;
};

struct Installed {
    std::string version;
    std::string slot;
    std::string content;
    std::string notes;
};

using Progress = std::function<void(std::wstring, int)>;
std::wstring wide(std::string_view value);
std::string utf8(std::wstring_view value);
std::filesystem::path executable();
Options arguments(bool setup);
void check_install_root(const std::filesystem::path& root);
Installed installed(const Options& options);
bool apply_release(const Options& options, const Progress& progress);
void play(const Options& options);
void finish_setup(const Options& options);
void open_launcher(const Options& options);
void uninstall(const Options& options);
int run_window(Options options, bool setup);
int distribution_main(bool setup);
}
