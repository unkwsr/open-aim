#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace aimval {

// Value of the slot's version.json, or current.json for the same slot, when the executable
// folder is <install root>/versions/<slot>. The argument is the folder that contains
// aimval-engine.exe, matching av::executable_folder(). Returns an empty string for a checkout build
// outside the launcher layout.
std::string running_build_version(const std::filesystem::path& executable_folder);

// aimval://updates or aimval://updates/<version>. An invalid version yields an empty
// string so the caller can leave the button inert instead of creating a bad protocol call.
std::wstring updates_uri(std::string_view version);

// Opens the launcher through the registered aimval:// protocol. The launcher owns updates;
// the game only asks it to show the notes for this build.
bool open_updates_notes(std::string_view version);

}  // namespace aimval
