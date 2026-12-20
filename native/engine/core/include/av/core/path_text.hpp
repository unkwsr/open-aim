#pragma once

#include <cstdlib>
#include <filesystem>
#include <string>

namespace av {

// odd-pcs-v1 (19 Dec 2026): a path as UTF-8 text for messages, keys and JSON. path::string() uses the PC's old code
// page and throws "No mapping for the Unicode character exists in the target multi-byte code page" for letters it
// does not have, which closed the engine. Never throws. Do not turn the result back into a path.
[[nodiscard]] inline std::string path_text(const std::filesystem::path& path)
{
    try {
        const auto text = path.u8string();
        return {text.begin(), text.end()};
    } catch (...) { // a file name Windows allows but that is no valid Unicode
        std::string text;
        for (const auto c : path.native()) text.push_back(c > 0 && c < 128 ? static_cast<char>(c) : '?');
        return text;
    }
}

// A folder or file named by an environment variable, with any letter in it. Empty when unset.
[[nodiscard]] inline std::filesystem::path env_path(const char* name)
{
#ifdef _WIN32
    const std::wstring wide(name, name + std::char_traits<char>::length(name)); // keys here are ASCII
    const auto* value = _wgetenv(wide.c_str());
#else
    const auto* value = std::getenv(name);
#endif
    return value ? std::filesystem::path(value) : std::filesystem::path();
}

}
