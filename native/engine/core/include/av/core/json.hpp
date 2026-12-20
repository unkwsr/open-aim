#pragma once

#include <filesystem>
#include <nlohmann/json.hpp>
#include <simdjson.h>

namespace av {

[[nodiscard]] nlohmann::json read_json(const std::filesystem::path& path);

// The element is valid until the parser is destroyed, moved, or used again.
[[nodiscard]] simdjson::simdjson_result<simdjson::dom::element> read_large_json(
    const std::filesystem::path& path, simdjson::dom::parser& parser);

}
