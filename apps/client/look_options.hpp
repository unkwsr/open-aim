#pragma once

#include <optional>
#include <stdexcept>
#include <string_view>

namespace aimval {

// Agent look flags kept from the former online launch options (KAY/O tint, enemy highlight).
struct LookOptions {
    std::optional<int> kayo_color;
    std::optional<int> highlight;
    bool kayo_tint{true};
    bool upstream_highlight{false};

    static bool accepts(std::wstring_view flag)
    {
        return flag == L"--kayo-color" || flag == L"--highlight";
    }

    void set(std::wstring_view flag, std::wstring_view value)
    {
        if (value.size() != 1) {
            throw std::runtime_error("Expected a single digit after " + std::string(flag.begin(), flag.end()));
        }
        if (flag == L"--kayo-color") {
            if (value.front() < L'0' || value.front() > L'7') {
                throw std::runtime_error("--kayo-color must be 0 through 7");
            }
            kayo_color = value.front() - L'0';
        } else {
            if (value.front() < L'0' || value.front() > L'3') {
                throw std::runtime_error("--highlight must be 0 through 3");
            }
            highlight = value.front() - L'0';
        }
    }
};

}
