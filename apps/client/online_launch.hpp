#pragma once

#include "menus.hpp"

#include <optional>
#include <stdexcept>
#include <string_view>

namespace aimval {

struct OnlineLaunch {
    std::wstring lobby;
    std::wstring smoke_role;
    RoomRequest solo{{}, {}, "duels", std::string(rank_ids.front())};
    bool solo_options{};
    std::optional<int> kayo_color;
    std::optional<int> highlight;
    bool kayo_tint{true};
    bool upstream_highlight{false};

    static bool accepts(std::wstring_view flag)
    {
        return flag == L"--lobby" || flag == L"--solo-duel" || flag == L"--duel-smoke" ||
               flag == L"--weapon" || flag == L"--bot-rank" || flag == L"--kayo-color" ||
               flag == L"--highlight";
    }

    void set(std::wstring_view flag, std::wstring_view value)
    {
        if (value.empty() || value.starts_with(L"--")) {
            throw std::runtime_error("Missing online command line value");
        }
        if (flag == L"--lobby") {
            lobby = value;
        } else if (flag == L"--duel-smoke") {
            if (value != L"host" && value != L"guest") {
                throw std::runtime_error("--duel-smoke requires host or guest");
            }
            smoke_role = value;
        } else if (flag == L"--bot-rank") {
            if (value.size() != 1 || value.front() < L'0' ||
                static_cast<std::size_t>(value.front() - L'0') >= rank_ids.size()) {
                throw std::runtime_error("--bot-rank must be 0 (Iron) through 8 (Radiant)");
            }
            solo.bot = rank_ids[value.front() - L'0'];
            solo_options = true;
        } else if (flag == L"--kayo-color") {
            if (value.size() != 1 || value.front() < L'0' || value.front() > L'7') {
                throw std::runtime_error("--kayo-color must be 0 through 7");
            }
            kayo_color = value.front() - L'0';
        } else if (flag == L"--highlight") {
            if (value.size() != 1 || value.front() < L'0' || value.front() > L'3') {
                throw std::runtime_error("--highlight must be 0 through 3");
            }
            highlight = value.front() - L'0';
        } else {
            if (value.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789-_") != value.npos) {
                throw std::runtime_error("Expected a map or weapon id");
            }
            auto& id = flag == L"--solo-duel" ? solo.map : solo.weapon;
            id.clear();
            for (const auto character : value) id.push_back(static_cast<char>(character));
            solo_options |= flag == L"--weapon";
        }
    }

    void validate() const
    {
        if (!smoke_role.empty() && (!lobby.starts_with(L"http://127.0.0.1:") ||
                                    lobby.find_first_of(L"?#@\\") != lobby.npos)) {
            throw std::runtime_error("--duel-smoke requires an explicit loopback --lobby URL");
        }
        if (solo_options && solo.map.empty()) {
            throw std::runtime_error("--weapon and --bot-rank require --solo-duel");
        }
    }
};

inline std::wstring lobby_url(std::wstring_view override_url, const wchar_t* environment_url)
{
    if (!override_url.empty()) return std::wstring(override_url);
    return environment_url && *environment_url ? environment_url : L"https://bambooz.dev/aimval/lobby";
}

}
