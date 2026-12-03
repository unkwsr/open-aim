#pragma once

#include <string>
#include <string_view>

namespace av::installer {

struct ProtocolRequest {
    enum class Kind { none, join, updates };
    Kind kind{Kind::none};
    std::string value;
};

// Values a second protocol launch hands to the launcher window already open. join is false
// for a notes request, and notes is false for a join request.
struct LauncherRequest {
    bool join{};
    bool notes{};
    std::string invite;
    std::string version;
};

// A bounded token for a version folder name and protocol path segment.
bool valid_version_token(std::string_view value);

// aimval://join/<six uppercase alphanumerics> or aimval://updates[/<version>].
// The scheme is matched without regard to case; everything else fails closed to none.
ProtocolRequest parse_aimval_uri(std::wstring_view uri);

// One line per request: "join aimval://join/CODE" or "updates [version]".
std::string encode_launcher_request(std::string_view invite, std::string_view version,
                                    bool notes);
// Parses an encoded request. Unknown lines are skipped. Returns false when no request is
// recognized.
bool parse_launcher_request(std::string_view text, LauncherRequest& request);

}  // namespace av::installer
