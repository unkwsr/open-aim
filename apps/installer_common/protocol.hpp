#pragma once

#include <string>
#include <string_view>

namespace av::installer {

struct ProtocolRequest {
    enum class Kind { none, join, updates };
    Kind kind{Kind::none};
    std::string value;
};

// A bounded token for a version folder name and protocol path segment.
bool valid_version_token(std::string_view value);

// aimval://join/<six uppercase alphanumerics> or aimval://updates[/<version>].
// The scheme is matched without regard to case; everything else fails closed to none.
ProtocolRequest parse_aimval_uri(std::wstring_view uri);

}  // namespace av::installer
