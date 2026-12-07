#include "av/sim/playlist.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <stdexcept>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace av::sim {
namespace {
using nlohmann::json;
constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

bool valid_code(std::string_view code)
{
    return code.size() >= 4 && code.size() <= 40 &&
        std::ranges::all_of(code, [](unsigned char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                   (c >= '0' && c <= '9') || c == '_' || c == '-';
        });
}

std::string encode64(std::string_view data)
{
    std::string out;
    unsigned bits = 0;
    int count = 0;
    for (unsigned char c : data) {
        bits = (bits << 8) | c;
        count += 8;
        while (count >= 6) {
            count -= 6;
            out += alphabet[(bits >> count) & 63];
        }
    }
    if (count) out += alphabet[(bits << (6 - count)) & 63];
    while (out.size() % 4) out += '=';
    return out;
}

std::optional<std::string> decode64(std::string_view data)
{
    if (data.size() % 4 == 1) return std::nullopt;
    std::string out;
    unsigned bits = 0;
    int count = 0;
    bool padding = false;
    for (char c : data) {
        if (c == '=') { padding = true; continue; }
        if (padding) return std::nullopt;
        const auto digit = alphabet.find(c);
        if (digit == alphabet.npos) return std::nullopt;
        bits = (bits << 6) | static_cast<unsigned>(digit);
        count += 6;
        if (count >= 8) {
            count -= 8;
            out += static_cast<char>((bits >> count) & 255);
        }
    }
    return out;
}

json items_json(const std::vector<PlaylistItem>& items)
{
    auto result = json::array();
    for (const auto& item : items) result.push_back({{"code", item.code}, {"rounds", item.rounds}});
    return result;
}
}

std::vector<Playlist> load_playlists(const std::filesystem::path& file)
{
    std::vector<Playlist> result;
    try {
        std::ifstream in(file, std::ios::binary);
        const auto all = json::parse(in);
        if (!all.is_array()) throw std::runtime_error("Invalid playlist file");
        for (const auto& p : all) {
            if (!p.is_object()) continue;
            Playlist list;
            list.id = p.value("id", std::string{});
            list.name = p.value("name", std::string{});
            if (list.id.empty() || list.id.size() > 40 ||
                !std::ranges::all_of(list.id, [](unsigned char c) {
                    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                           (c >= '0' && c <= '9') || c == '_' || c == '-';
                })) continue;
            if (p.contains("opts") && p["opts"].is_object()) {
                list.autoNext = p["opts"].value("auto", true);
                list.shuffle = p["opts"].value("shuffle", false);
            }
            if (p.contains("items") && p["items"].is_array()) {
                for (const auto& item : p["items"]) {
                    if (!item.is_object()) continue;
                    auto code = item.value("code", std::string{});
                    if (valid_code(code)) list.items.push_back({std::move(code), std::clamp(item.value("rounds", 1), 1, 9)});
                }
            }
            result.push_back(std::move(list));
        }
    } catch (const std::exception&) {
        if (std::filesystem::exists(file)) throw;
        return {};
    }
    return result;
}

void save_playlists(const std::filesystem::path& file, const std::vector<Playlist>& playlists)
{
    auto all = json::array();
    for (const auto& p : playlists) {
        all.push_back({{"id", p.id}, {"name", p.name}, {"items", items_json(p.items)},
                       {"opts", {{"auto", p.autoNext}, {"shuffle", p.shuffle}}}});
    }
    std::filesystem::create_directories(file.parent_path());
    auto temp = file;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << all.dump(2) << '\n';
        out.close();
        if (!out) throw std::runtime_error("Cannot write playlists");
    }
#ifdef _WIN32
    if (!MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        throw std::runtime_error("Cannot replace playlists");
    }
#else
    std::filesystem::rename(temp, file);
#endif
}

std::string playlist_share_code(const Playlist& playlist)
{
    auto items = json::array();
    for (const auto& item : playlist.items) items.push_back(json::array({item.code, item.rounds}));
    return "PL1." + encode64(json{{"n", playlist.name}, {"d", items}}.dump(-1, ' ', false));
}

std::optional<Playlist> decode_playlist_share_code(std::string_view code)
{
    while (!code.empty() && std::isspace(static_cast<unsigned char>(code.front()))) code.remove_prefix(1);
    while (!code.empty() && std::isspace(static_cast<unsigned char>(code.back()))) code.remove_suffix(1);
    if (code.starts_with("PL1.")) code.remove_prefix(4);
    const auto decoded = decode64(code);
    if (!decoded) return std::nullopt;
    try {
        const auto obj = json::parse(*decoded);
        if (!obj.is_object() || !obj.contains("d") || !obj["d"].is_array()) return std::nullopt;
        Playlist p;
        p.name = obj.value("n", std::string("Shared playlist"));
        if (p.name.empty()) p.name = "Shared playlist";
        std::size_t pos = 0;
        int chars = 0;
        while (pos < p.name.size() && chars < 40) {
            const auto c = static_cast<unsigned char>(p.name[pos]);
            pos += c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
            ++chars;
        }
        if (pos < p.name.size()) p.name.resize(pos);
        for (const auto& item : obj["d"]) {
            if (!item.is_array() || item.empty() || !item[0].is_string()) continue;
            auto drill = item[0].get<std::string>();
            if (!valid_code(drill)) continue;
            const int rounds = item.size() > 1 && item[1].is_number_integer() ? item[1].get<int>() : 1;
            p.items.push_back({std::move(drill), std::clamp(rounds, 1, 9)});
        }
        return p;
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

int playlist_minutes(const Playlist& playlist)
{
    int rounds = 0;
    for (const auto& item : playlist.items) rounds += item.rounds;
    return std::max(1, static_cast<int>(std::round(rounds * 75.0 / 60.0)));
}

std::optional<double> playlist_best(const std::vector<DrillHistory::RunSummary>& runs,
                                    const std::vector<std::string>& codes, bool timed)
{
    std::optional<double> best;
    for (const auto& run : runs) {
        if (std::ranges::find(codes, run.drill) == codes.end()) continue;
        if (timed && run.endReason != "cleared") continue;
        const double value = timed ? run.time : run.score;
        if (!std::isfinite(value)) continue;
        if (!best || (timed ? value < *best : value > *best)) best = value;
    }
    return best;
}

std::vector<PlaylistItem> playlist_queue(const Playlist& playlist, std::mt19937& random)
{
    auto queue = playlist.items;
    if (playlist.shuffle) std::shuffle(queue.begin(), queue.end(), random);
    return queue;
}

bool playlist_advance(const std::vector<PlaylistItem>& queue, std::size_t& index, int& round)
{
    if (index >= queue.size()) return false;
    if (++round >= queue[index].rounds) { round = 0; ++index; }
    return index < queue.size();
}

} // namespace av::sim
