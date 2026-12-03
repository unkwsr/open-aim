#include "av/core/json.hpp"

#include <fstream>

namespace av {

nlohmann::json read_json(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::filesystem::filesystem_error(
            "Cannot open JSON file", path, std::make_error_code(std::io_errc::stream));
    }
    return nlohmann::json::parse(file);
}

simdjson::simdjson_result<simdjson::dom::element> read_large_json(
    const std::filesystem::path& path, simdjson::dom::parser& parser)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto length = static_cast<std::streamoff>(file.tellg());
    if (length < 0 || !file.seekg(0)) {
        return simdjson::IO_ERROR;
    }
    if (static_cast<std::uintmax_t>(length) > simdjson::SIMDJSON_MAXSIZE_BYTES) {
        return simdjson::CAPACITY;
    }
    simdjson::padded_string bytes(static_cast<std::size_t>(length));
    if (!bytes.data()) {
        return simdjson::MEMALLOC;
    }
    if (!file.read(bytes.data(), length)) {
        return simdjson::IO_ERROR;
    }
    return parser.parse(bytes);
}

}
