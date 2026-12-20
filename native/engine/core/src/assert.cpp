#include "av/core/assert.hpp"
#include "av/core/log.hpp"

#include <cstdlib>
#include <string>

namespace av {

void assertion_failed(
    std::string_view expression, std::string_view message, std::source_location location)
{
    auto detail = std::string(location.file_name()) + ":" + std::to_string(location.line());
    detail += ": assertion '";
    detail += expression;
    detail += "' failed: ";
    detail += message;
    log(LogLevel::error, detail);
    std::abort();
}

}
