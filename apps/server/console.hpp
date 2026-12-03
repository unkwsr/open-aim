#pragma once

#include <string>
#include <vector>

namespace av::server {

class Console {
public:
    std::vector<std::string> read_lines();

private:
    std::string pending_;
    bool discard_ = false;
    bool closed_ = false;
};

} // namespace av::server
