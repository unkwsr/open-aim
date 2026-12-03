#pragma once

#include <source_location>
#include <string_view>

namespace av {

[[noreturn]] void assertion_failed(
    std::string_view expression, std::string_view message, std::source_location location);

}

#ifdef NDEBUG
#define AV_ASSERT(condition, message) static_cast<void>(0)
#else
#define AV_ASSERT(condition, message)                                                    \
    ((condition) ? static_cast<void>(0)                                                  \
                 : ::av::assertion_failed(#condition, (message),                        \
                                          ::std::source_location::current()))
#endif
