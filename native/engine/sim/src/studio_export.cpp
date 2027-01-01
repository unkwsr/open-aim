#include "studio_internal.hpp"

#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <map>
#include <set>
#include <vector>

// Drill export and import. The export follows tools/export-studio-drills.mjs
// @f74986c (the "creator-to-lobby" rules), and the import decompiles a shipped
// scenario back into the Creator model for editing.

namespace av::sim {
namespace studio_detail {
namespace {

// ---------- SHA-256 (FIPS 180-4), used for share codes and scene hashes ----------

class Sha256 {
public:
    Sha256()
    {
        static constexpr std::array<std::uint32_t, 64> k{0x428a2f98, 0x71374491, 0xb5c0fbcf,
            0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
            0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1,
            0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351,
            0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb,
            0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819,
            0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5,
            0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814,
            0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        for (std::size_t i = 0; i < k.size(); ++i) {
            constants_[i] = k[i];
        }
    }

    void update(const std::uint8_t* data, std::size_t size)
    {
        total_ += size;
        while (size > 0) {
            const std::size_t take = std::min(size, block_.size() - block_size_);
            std::copy(data, data + take, block_.begin() + static_cast<std::ptrdiff_t>(block_size_));
            block_size_ += take;
            data += take;
            size -= take;
            if (block_size_ == block_.size()) {
                transform(block_.data());
                block_size_ = 0;
            }
        }
    }

    std::array<std::uint8_t, 32> finish()
    {
        const std::uint64_t bits = total_ * 8;
        block_[block_size_++] = 0x80;
        if (block_size_ > 56) {
            std::fill(block_.begin() + static_cast<std::ptrdiff_t>(block_size_), block_.end(), 0);
            transform(block_.data());
            block_size_ = 0;
        }
        std::fill(block_.begin() + static_cast<std::ptrdiff_t>(block_size_), block_.begin() + 56, 0);
        for (int i = 0; i < 8; ++i) {
            block_[63 - i] = static_cast<std::uint8_t>(bits >> (i * 8));
        }
        transform(block_.data());
        std::array<std::uint8_t, 32> out{};
        for (std::size_t i = 0; i < 8; ++i) {
            out[i * 4] = static_cast<std::uint8_t>(state_[i] >> 24);
            out[i * 4 + 1] = static_cast<std::uint8_t>(state_[i] >> 16);
            out[i * 4 + 2] = static_cast<std::uint8_t>(state_[i] >> 8);
            out[i * 4 + 3] = static_cast<std::uint8_t>(state_[i]);
        }
        return out;
    }

private:
    static std::uint32_t rotate(std::uint32_t value, int bits)
    {
        return (value >> bits) | (value << (32 - bits));
    }

    void transform(const std::uint8_t* block)
    {
        std::array<std::uint32_t, 64> w{};
        for (int i = 0; i < 16; ++i) {
            w[static_cast<std::size_t>(i)] = (static_cast<std::uint32_t>(block[i * 4]) << 24)
                | (static_cast<std::uint32_t>(block[i * 4 + 1]) << 16)
                | (static_cast<std::uint32_t>(block[i * 4 + 2]) << 8)
                | static_cast<std::uint32_t>(block[i * 4 + 3]);
        }
        for (std::size_t i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotate(w[i - 15], 7) ^ rotate(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotate(w[i - 2], 17) ^ rotate(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        auto a = state_[0];
        auto b = state_[1];
        auto c = state_[2];
        auto d = state_[3];
        auto e = state_[4];
        auto f = state_[5];
        auto g = state_[6];
        auto h = state_[7];
        for (std::size_t i = 0; i < 64; ++i) {
            const std::uint32_t s1 = rotate(e, 6) ^ rotate(e, 11) ^ rotate(e, 25);
            const std::uint32_t ch = (e & f) ^ (~e & g);
            const std::uint32_t temp1 = h + s1 + ch + constants_[i] + w[i];
            const std::uint32_t s0 = rotate(a, 2) ^ rotate(a, 13) ^ rotate(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t temp2 = s0 + maj;
            h = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }
        state_[0] += a;
        state_[1] += b;
        state_[2] += c;
        state_[3] += d;
        state_[4] += e;
        state_[5] += f;
        state_[6] += g;
        state_[7] += h;
    }

    std::array<std::uint32_t, 64> constants_{};
    std::array<std::uint32_t, 8> state_{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::array<std::uint8_t, 64> block_{};
    std::size_t block_size_{};
    std::uint64_t total_{};
};

std::string hex(const std::array<std::uint8_t, 32>& value)
{
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(value.size() * 2);
    for (const auto byte : value) {
        out.push_back(digits[byte >> 4]);
        out.push_back(digits[byte & 0x0f]);
    }
    return out;
}

std::string sha256_hex16(std::string_view text)
{
    Sha256 hash;
    hash.update(reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
    return hex(hash.finish()).substr(0, 16);
}

std::string now_text()
{
    const auto now = std::chrono::system_clock::now();
    const std::time_t seconds = std::chrono::system_clock::to_time_t(now);
    std::tm parts{};
#if defined(_WIN32)
    gmtime_s(&parts, &seconds);
#else
    gmtime_r(&seconds, &parts);
#endif
    char buffer[32]{};
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &parts);
    return buffer;
}

std::string trim(std::string value)
{
    const auto not_space = [](unsigned char ch) { return !std::isspace(ch); };
    const auto begin = std::find_if(value.begin(), value.end(), not_space);
    const auto end = std::find_if(value.rbegin(), value.rend(), not_space).base();
    return begin < end ? std::string(begin, end) : std::string();
}

std::string collapse_space(std::string_view value)
{
    std::string out;
    bool space = false;
    for (const char ch : value) {
        if (std::isspace(static_cast<unsigned char>(ch))) {
            space = true;
            continue;
        }
        if (space && !out.empty()) {
            out.push_back(' ');
        }
        space = false;
        out.push_back(ch);
    }
    return out;
}

std::vector<const json*> bot_items(const json& drill)
{
    std::vector<const json*> bots;
    for (const auto& item : drill["items"]) {
        if (text(item, "kind") == "bot") {
            bots.push_back(&item);
        }
    }
    return bots;
}

std::string dot_size_from_radius(double radius)
{
    return radius < 0.15 ? "small" : radius > 0.26 ? "large" : "medium";
}

struct BotGroup {
    std::string id;
    json actors = json::array();
    bool keep_look = false;
    bool keep_weapon = false;
    bool crouchable = false;
    bool pool = false;
};

const json* find_item(const json& drill, const std::string& id)
{
    for (const auto& item : drill["items"]) {
        if (text(item, "id") == id) {
            return &item;
        }
    }
    return nullptr;
}

std::string map_name(const std::string& id)
{
    static const std::map<std::string, std::string> names{{"ascent", "Ascent"},
        {"bonsai", "Split"}, {"duality", "Bind"}, {"foxtrot", "Breeze"}, {"infinity", "Abyss"},
        {"jam", "Lotus"}, {"juliett", "Sunset"}, {"pitt", "Pearl"}, {"plummet", "Summit"},
        {"port", "Icebox"}, {"rook", "Corrode"}, {"triad", "Haven"}, {"range", "Range"}};
    const auto found = names.find(id);
    return found != names.end() ? found->second : id;
}

std::string slug(std::string value)
{
    value = to_lower(std::move(value));
    std::string out;
    bool dash = false;
    for (const char ch : value) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) {
            out.push_back(ch);
            dash = false;
        } else if (!dash && !out.empty()) {
            out.push_back('-');
            dash = true;
        }
    }
    while (!out.empty() && out.back() == '-') {
        out.pop_back();
    }
    return out.empty() ? "drill" : out;
}

} // namespace

nlohmann::json export_scenario_impl(const StudioDrill& source, std::uint64_t seed,
                                   const StudioFloor& floor_at, const StudioLevels* levels)
{
    // Port: tools/export-studio-drills.mjs @f74986c.
    StudioDrill drill = source;
    const auto bots = bot_items(drill);
    if (bots.empty()) {
        throw std::runtime_error("Creator export needs at least one bot");
    }
    const bool trades = std::any_of(bots.begin(), bots.end(),
        [](const json* bot) { return !text(*bot, "tradeOf").empty(); });
    const bool single = bots.size() == 1;
    const std::size_t pre_aim_min = 10;
    const bool pre_aim = !trades && bots.size() >= pre_aim_min;
    if (!trades && !single) {
        for (auto& item : drill["items"]) {
            if (text(item, "kind") == "bot") {
                item["back"] = false;
            }
        }
    }
    std::string type;
    json doc = compile_doc_json(drill, seed, type, floor_at, levels);
    // Game check equivalent: the same parser the client uses must accept it.
    (void)parse_scene_doc(doc, std::string("creator-export"));

    // Which actor belongs to which bot, by the item name at the front of the
    // actor name ("Holder 3", "Holder 3 ..." for spot variants).
    std::vector<std::pair<std::string, const json*>> named;
    for (const auto* bot : bots) {
        named.emplace_back(item_name(drill, *bot), bot);
    }
    std::sort(named.begin(), named.end(),
        [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
    const auto bot_of_actor = [&](const json& actor) -> const json* {
        const auto actor_name = text(actor, "name");
        for (const auto& [name, bot] : named) {
            if (actor_name == name
                || (actor_name.size() > name.size()
                    && actor_name.compare(0, name.size(), name) == 0
                    && (actor_name[name.size()] == ' '
                        || actor_name.compare(name.size(), 2, "A\xc2\xb7") == 0))) {
                return bot;
            }
        }
        return nullptr;
    };
    // Wave dispatchers name their actors "Holder 0" upstream (the item is a
    // detached copy), so match those through the dispatcher and spawner ids:
    // dispatcher-<n> / spawner-<n> point at the n-th drill item.
    std::map<std::string, const json*> owner_by_actor;
    {
        std::map<long, const json*> item_at;
        long number = 0;
        for (const auto& item : drill["items"]) {
            item_at[++number] = &item;
        }
        const auto index_of = [](const std::string& id, std::string_view prefix) -> long {
            if (id.rfind(prefix, 0) != 0) {
                return -1;
            }
            try {
                return std::stol(id.substr(prefix.size()));
            } catch (const std::exception&) {
                return -1;
            }
        };
        for (const auto& spawner : doc["spawners"]) {
            const auto found = item_at.find(index_of(text(spawner, "id"), "spawner-"));
            if (found != item_at.end() && text(*found->second, "kind") == "bot") {
                owner_by_actor[text(spawner, "actorTemplateId")] = found->second;
            }
        }
        if (doc.contains("dispatchers")) {
            for (const auto& dispatcher : doc["dispatchers"]) {
                const auto found = item_at.find(index_of(text(dispatcher, "id"), "dispatcher-"));
                if (found == item_at.end() || text(*found->second, "kind") != "bot") {
                    continue;
                }
                for (const auto& route : dispatcher.value("routes", json::array())) {
                    owner_by_actor[text(route, "templateId")] = found->second;
                }
            }
        }
    }
    std::vector<BotGroup> order;
    std::map<std::string, std::size_t> group_index;
    std::size_t unmatched = 0;
    for (const auto& actor : doc["actors"]) {
        if (!actor.contains("body") || text(actor["body"], "shape") != "humanoid") {
            continue;
        }
        const json* bot = bot_of_actor(actor);
        if (!bot) {
            const auto owner = owner_by_actor.find(text(actor, "id"));
            if (owner != owner_by_actor.end()) {
                bot = owner->second;
            }
        }
        if (!bot) {
            ++unmatched;
            continue;
        }
        const auto id = text(*bot, "id");
        auto found = group_index.find(id);
        if (found == group_index.end()) {
            const auto flash = bot->contains("flash") && (*bot)["flash"].is_object()
                && flag((*bot)["flash"], "on", false);
            const bool sniper = text(*bot, "weapon") == "operator"
                || text(*bot, "weapon") == "tourdeforce"
                || text(*bot, "weapon") == "marshal" || text(*bot, "weapon") == "outlaw";
            BotGroup group;
            group.id = id;
            group.keep_look = flash;
            group.keep_weapon = sniper;
            group.crouchable = pre_aim && text(*bot, "move") == "still" && !flash
                && !flag(*bot, "crouchRandom", false);
            group_index[id] = order.size();
            order.push_back(std::move(group));
            found = group_index.find(id);
        }
        order[found->second].actors.push_back(text(actor, "id"));
    }
    if (unmatched > 0) {
        throw std::runtime_error("Creator export: " + std::to_string(unmatched)
            + " actors did not match a bot");
    }

    long turn_limit = 0;
    if (!trades && !single && doc.contains("dispatchers")) {
        for (auto& dispatcher : doc["dispatchers"]) {
            std::set<std::string> owners;
            for (const auto& route : dispatcher["routes"]) {
                const std::string template_id = text(route, "templateId");
                const json* owner = nullptr;
                for (const auto& actor : doc["actors"]) {
                    if (text(actor, "id") == template_id) {
                        owner = bot_of_actor(actor);
                        break;
                    }
                }
                owners.insert(owner ? text(*owner, "id") : template_id);
            }
            if (owners.size() > 1 && !dispatcher.contains("total")) {
                dispatcher["total"] = static_cast<long>(owners.size());
                turn_limit = static_cast<long>(owners.size());
                for (auto& route : dispatcher["routes"]) {
                    if (route.contains("group")) {
                        continue;
                    }
                    const std::string template_id = text(route, "templateId");
                    for (const auto& actor : doc["actors"]) {
                        if (text(actor, "id") == template_id) {
                            if (const json* owner = bot_of_actor(actor)) {
                                route["group"] = "bot-" + text(*owner, "id");
                            }
                            break;
                        }
                    }
                }
            }
        }
    }

    json pick;
    if (pre_aim) {
        json pool = json::array();
        for (const auto& spawner : doc["spawners"]) {
            const json* owner = nullptr;
            for (const auto& actor : doc["actors"]) {
                if (text(actor, "id") == text(spawner, "actorTemplateId")) {
                    owner = bot_of_actor(actor);
                    break;
                }
            }
            if (!owner) {
                continue;
            }
            const bool flash = owner->contains("flash") && (*owner)["flash"].is_object()
                && flag((*owner)["flash"], "on", false);
            if (!flash) {
                pool.push_back(text(spawner, "id"));
            }
        }
        if (pool.size() >= 4) {
            const long count = static_cast<long>(std::max(1.0,
                js_round(static_cast<double>(pool.size()) * 2.0 / 3.0)));
            pick = json{{"pool", pool}, {"count", count}};
            doc["rules"]["spawnerPick"] = pick;
            for (const auto& spawner_id : pool) {
                for (const auto& spawner : doc["spawners"]) {
                    if (text(spawner, "id") != spawner_id.get<std::string>()) {
                        continue;
                    }
                    for (const auto& actor : doc["actors"]) {
                        if (text(actor, "id") == text(spawner, "actorTemplateId")) {
                            if (const json* owner = bot_of_actor(actor)) {
                                for (auto& group : order) {
                                    if (group.id == text(*owner, "id")) {
                                        group.pool = true;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    long crouchable = 0;
    for (const auto& group : order) {
        if (group.crouchable) {
            ++crouchable;
        }
    }
    double in_play = 1.0;
    if (!pick.is_null()) {
        long not_pool = 0;
        for (const auto& group : order) {
            if (!group.pool) {
                ++not_pool;
            }
        }
        in_play = static_cast<double>(pick["count"].get<long>() + not_pool)
            / static_cast<double>(order.size());
    }
    json crouch;
    if (pre_aim) {
        const double value = std::min(std::ceil(static_cast<double>(crouchable) / 2.0),
            js_round(5.5 / std::max(0.1, in_play)));
        crouch = static_cast<long>(value);
    }

    const std::string share_seed = [&] {
        auto code = text(source, "shareCode");
        if (code.empty()) {
            code = text(source, "code");
        }
        if (code.empty()) {
            code = sha256_hex16("aimval-creator:" + text(source, "name") + ":"
                + text(source, "place", "range"));
        }
        return code;
    }();
    // An imported drill already carries the exported lobby code. Reusing it keeps
    // the sceneKey stable across import and export instead of hashing it again.
    const bool imported_code = !text(source, "shareCode").empty()
        || !text(source, "code").empty();
    const std::string code = imported_code ? share_seed
                                           : sha256_hex16("creator-to-lobby:" + share_seed);
    const std::string scene_text = doc.dump();
    const std::string create_time = text(source, "createTime", now_text());
    const std::string update_time = now_text();
    const bool shoots = std::any_of(bots.begin(), bots.end(),
        [](const json* bot) { return text(*bot, "shoots", "off") != "off"; });
    std::string summary;
    if (!pick.is_null()) {
        summary = std::to_string(pick["count"].get<long>()) + " of "
            + std::to_string(pick["pool"].size()) + " spots each round, new spots every round.";
    } else if (trades) {
        summary = "Trades: kill one and the next swings in.";
    } else if (single) {
        summary = "One enemy, comes back after each kill.";
    } else {
        summary = std::to_string(bots.size()) + " bots, each one once.";
    }
    summary += shoots ? " Bots shoot back." : " Bots don't shoot.";
    std::string description;
    const auto note = trim(collapse_space(text(source, "note")));
    if (!note.empty()) {
        // An imported drill's note is the scene's description, already written
        // by the exporter that shipped it. Keep it verbatim, even when the
        // compiled bots now summarize differently (some shipped texts are
        // stale, e.g. "4 bots" on a 27 bot drill), so import and export reach a
        // fixed point on the first pass.
        const bool generated = note.size() >= summary.size()
            && note.compare(note.size() - summary.size(), summary.size(), summary) == 0;
        if (imported_code || generated) {
            description = note;
        } else {
            description = note.substr(0, 160) + " " + summary;
        }
    } else {
        description = summary;
    }
    const auto name = trim(text(source, "name", "My drill"));
    const auto place = text(source, "place", "range");
    const auto doc_bytes = static_cast<long>(scene_text.size());
    const auto par_seconds = doc["rules"].contains("moment")
        ? doc["rules"]["moment"].value("parSeconds", 0.0)
        : -1.0;
    json item{{"createTime", create_time}, {"description", description},
        {"docBytes", doc_bytes}, {"featured", false},
        {"mapId", place == "range" ? json(nullptr) : json(place)}, {"name", name},
        {"playCount", 0}, {"sceneKey", "set-" + code}, {"shareCode", code}, {"sort", 1},
        {"status", 1}, {"type", type}, {"updateTime", update_time}};
    if (par_seconds >= 0) {
        item["parSeconds"] = par_seconds;
    }
    json plan_list = json::array();
    for (const auto& group : order) {
        json entry{{"actors", group.actors}};
        if (group.keep_look) {
            entry["keepLook"] = true;
        }
        if (group.keep_weapon) {
            entry["keepWeapon"] = true;
        }
        if (group.crouchable) {
            entry["crouchable"] = true;
        }
        plan_list.push_back(entry);
    }
    json shuffle{{"groups", plan_list}};
    if (!crouch.is_null()) {
        shuffle["crouch"] = crouch;
    }
    json scene{{"authorNickname", "AimVal"}, {"authorUid", "creator"},
        {"blockCount", doc["blocks"].size()}, {"createTime", create_time},
        {"description", description}, {"docBytes", doc_bytes}, {"name", name},
        {"playCount", 0}, {"sceneHash", sha256_hex16(scene_text)}, {"sceneKey", item["sceneKey"]},
        {"schemaVersion", 2}, {"shareCode", code}, {"updateTime", update_time},
        {"aimShuffle", shuffle}, {"doc", doc}};
    return json{{"item", item}, {"scene", scene}};
}

std::string export_file_name_impl(const StudioDrill& drill)
{
    // Port: tools/export-studio-drills.mjs @f74986c file naming.
    const auto place = text(drill, "place", "range");
    const auto label = map_name(place);
    std::string name = trim(text(drill, "name", "My drill"));
    if (name.size() >= label.size()) {
        bool matches = true;
        for (std::size_t i = 0; i < label.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(name[i]))
                != std::tolower(static_cast<unsigned char>(label[i]))) {
                matches = false;
                break;
            }
        }
        if (matches && (name.size() == label.size()
                || !std::isalnum(static_cast<unsigned char>(name[label.size()])))) {
            name = name.substr(label.size());
            name = trim(name);
        }
    }
    if (name.empty()) {
        name = "drill";
    }
    return "creator-" + slug(label) + "-" + slug(name) + ".json";
}

StudioDrill import_drill_impl(const DrillFile& file)
{
    StudioDrill drill = new_drill(file.doc.environment.map.value_or("range"));
    drill["name"] = file.item.name;
    drill["note"] = file.item.description;
    if (!file.item.shareCode.empty()) {
        drill["code"] = file.item.shareCode;
        drill["shareCode"] = file.item.shareCode;
    }
    if (!file.item.createTime.empty()) {
        drill["createTime"] = file.item.createTime;
    }
    if (file.doc.environment.studioArenaSize) {
        drill["arenaSize"] = *file.doc.environment.studioArenaSize;
    }
    if (!file.doc.environment.map) {
        const auto block_surface = [](const SceneBlock& block) -> std::string {
            if (block.surfaceStyle && block.surfaceStyle->starts_with("crates")) {
                return "crates";
            }
            if (block.surfaceStyle && block.surfaceStyle->starts_with("industrial")) {
                return "industrial";
            }
            if (block.surface) {
                return *block.surface == "plain" ? "plain" : "tile";
            }
            return "plain";
        };
        const SceneBlock* ground = nullptr;
        const SceneBlock* wall = nullptr;
        for (const auto& block : file.doc.blocks) {
            if (block.id == "ground") {
                ground = &block;
            } else if (!wall && block.id.starts_with("arena-")) {
                wall = &block;
            }
        }
        if (ground) {
            const double x0 = ground->position.x - ground->size.x / 2.0;
            const double x1 = ground->position.x + ground->size.x / 2.0;
            const double z0 = ground->position.z - ground->size.z / 2.0;
            const double z1 = ground->position.z + ground->size.z / 2.0;
            if (std::abs(x0 + x1) > 1e-6 || std::abs(z0 + z1) > 1e-6
                || std::abs(ground->size.x - ground->size.z) > 1e-6) {
                drill["arena"] = json{{"x0", x0}, {"x1", x1}, {"z0", z0}, {"z1", z1}};
            } else {
                drill["arenaSize"] = ground->size.x;
            }
            drill["floorSurface"] = block_surface(*ground);
            if (ground->surfaceScale) {
                drill["floorTileScale"] = *ground->surfaceScale;
            }
        }
        if (wall) {
            drill["arenaWallHeight"] = wall->size.y;
            const auto wall_surf = block_surface(*wall);
            drill["wallSurface"] = wall_surf;
            if (wall->surfaceScale && wall_surf != "crates") {
                drill["wallTileScale"] = *wall->surfaceScale;
            }
        }
        const auto& sky = file.doc.environment.skyColor;
        if (sky == "#c1c5cb" || sky == "#a4bac4"
            || (ground && (ground->color == "#c6c8cc" || ground->surfaceStyle == "crates-floor"))) {
            drill["arenaTheme"] = "light";
        }
    }
    drill["start"] = json{{"x", file.doc.playerSpawn.position.x},
        {"y", file.doc.playerSpawn.position.y}, {"z", file.doc.playerSpawn.position.z},
        {"facing", deg(file.doc.playerSpawn.yaw)}};
    if (!file.doc.playerSpawns.empty()) {
        json spots = json::array();
        for (const auto& spawn : file.doc.playerSpawns) {
            spots.push_back(json{{"x", spawn.position.x}, {"y", spawn.position.y},
                {"z", spawn.position.z}, {"facing", deg(spawn.yaw)}});
        }
        drill["start"]["spots"] = spots;
    }
    json round{{"goal", file.doc.rules.scoring == "tracking" ? "track"
                        : file.doc.rules.moment.has_value()     ? "clear"
                                                                 : "score"},
        {"time", static_cast<long>(js_round(file.doc.rules.duration))}, {"par", 0},
        {"weapon", file.doc.rules.weapon}, {"auto", file.doc.rules.fireMode == "hold"},
        {"move", file.doc.rules.playerMovable}, {"die", file.doc.rules.playerDeath.has_value()},
        {"ammo", file.doc.rules.limitedAmmo.value_or(false)}, {"order", "together"},
        {"atOnce", 1}, {"gap", 1}};
    if (file.doc.rules.moment && file.doc.rules.moment->parSeconds) {
        round["par"] = *file.doc.rules.moment->parSeconds;
    }
    bool partial_heal = false;
    if (file.doc.rules.healOnKill.value_or(false)) {
        round["heal"] = true;
        if (const auto amount = file.doc.rules.extras.find("healAmount");
            amount != file.doc.rules.extras.end() && amount->is_number()) {
            const double ha = amount->get<double>();
            round["healHp"] = ha;
            partial_heal = ha > 0.0 && ha < 100.0;
        }
    }
    if (file.doc.rules.shieldOnKill.has_value()) {
        round["shield"] = *file.doc.rules.shieldOnKill;
        if (*file.doc.rules.shieldOnKill && file.doc.rules.shieldAmount.has_value()) {
            round["shieldAmt"] = *file.doc.rules.shieldAmount;
        }
    } else if (file.doc.rules.healOnKill.value_or(false)) {
        round["shield"] = !partial_heal;
    }
    if (file.doc.extras.contains("dispatchers") && file.doc.extras["dispatchers"].is_array()
        && !file.doc.extras["dispatchers"].empty()) {
        const auto& dispatcher = file.doc.extras["dispatchers"][0];
        round["order"] = text(dispatcher, "order") == "sequence" ? "inOrder" : "random";
        round["atOnce"] = std::max(1L, static_cast<long>(number(dispatcher, "maxAlive", 1.0)));
        if (dispatcher.contains("interval") && dispatcher["interval"].is_array()
            && dispatcher["interval"].size() == 2) {
            round["gap"] = dispatcher["interval"][0];
        }
    }
    drill["round"] = round;
    drill["items"] = json::array();

    const auto is_arena_block = [&](const SceneBlock& block) {
        return file.doc.environment.map.has_value() == false
            && (block.id == "ground" || block.id.starts_with("arena-"));
    };
    // A compiled block's color comes from its surface (drill.js surfaceFor), not
    // from the item's color. Recover the surface so the palette and the
    // industrial tile style survive a re-export; without this an industrial
    // #48606d block came back as the default #202024 wall color.
    const auto keep_surface = [](const SceneBlock& block, json& item) {
        if (block.surfaceStyle && block.surfaceStyle->starts_with("crates")) {
            item["surface"] = "crates";
        } else if (block.surfaceStyle && block.surfaceStyle->starts_with("industrial")) {
            item["surface"] = "industrial";
        } else if (block.surface) {
            item["surface"] = *block.surface == "plain" ? "plain" : "tile";
        }
        if (block.surfaceScale) {
            item["surfaceScale"] = *block.surfaceScale;
        }
        if (!block.color.empty()) {
            item["surfaceColor"] = block.color;
        }
    };
    for (const auto& block : file.doc.blocks) {
        if (is_arena_block(block)) {
            continue;
        }
        // Floor paint and arrows (floor-marks-v1: no collision at all) are many thin pieces each. AimTrainer puts them
        // together again (app/studio-rebuild.mjs); one invisible block per piece was neither paint nor editable.
        if (!block.collidable && block.bulletCollidable.value_or(true) == false) {
            continue;
        }
        if (block.id.starts_with("wall-")) {
            json wall{{"id", studio_new_id("wall")}, {"kind", "wall"},
                {"x", block.position.x}, {"y", block.position.y - block.size.y / 2.0},
                {"z", block.position.z}, {"length", block.size.x},
                {"height", block.size.y}, {"turn", deg(block.rotationY)},
                {"color", block.color}};
            if (std::abs(block.size.z - 0.3) > 1e-6) {
                wall["depth"] = block.size.z;
            }
            if (block.bulletCollidable.value_or(true) == false) {
                wall["invisible"] = true;
            } else {
                keep_surface(block, wall);
            }
            drill["items"].push_back(wall);
            continue;
        }
        std::string shape = "box";
        switch (block.shape) {
        case BlockShape::box: shape = "box"; break;
        case BlockShape::ramp: shape = "ramp"; break;
        case BlockShape::stairs: shape = "stairs"; break;
        case BlockShape::cylinder: shape = "pillar"; break;
        case BlockShape::hollow: shape = "room"; break;
        case BlockShape::opening:
            shape = block.hole && block.hole->width / std::max(0.05, block.size.x) > 0.55
                ? "window" : "door";
            break;
        default: shape = "box"; break;
        }
        json item{{"id", studio_new_id("blk")}, {"kind", "block"}, {"shape", shape},
            {"x", block.position.x}, {"y", block.position.y - block.size.y / 2.0},
            {"z", block.position.z}, {"w", block.size.x}, {"d", block.size.z},
            {"h", block.size.y}, {"lift", 0}, {"turn", deg(block.rotationY)},
            {"color", block.color}, {"open", "front"}};
        // recover-drills-v1 (19 Dec 2026): the Studio puts a block back on the floor; on the arena its height is "lift".
        if (!file.doc.environment.map) {
            item["lift"] = std::max(0.0, item["y"].get<double>());
            item["y"] = 0.0;
        }
        if (!block.openFaces.empty()) {
            const auto& face = block.openFaces.front();
            item["open"] = face == "pz" ? "front" : face == "nz" ? "back"
                : face == "nx" ? "left" : "right";
        }
        if (block.bulletCollidable.value_or(true) == false) {
            item["invisible"] = true;
        } else {
            keep_surface(block, item);
        }
        drill["items"].push_back(item);
    }
    if (file.doc.extras.contains("props") && file.doc.extras["props"].is_array()) {
        for (const auto& prop : file.doc.extras["props"]) {
            if (text(prop, "kind") != "smoke") {
                continue;
            }
            const std::string agent = text(prop, "agent", "omen") == "cypher" ? "cypher" : "omen";
            json smoke{{"id", studio_new_id("smoke")}, {"kind", "smoke"},
                {"x", number(prop["position"], "x", 0.0)},
                {"y", number(prop["position"], "y", 0.0)},
                {"z", number(prop["position"], "z", 0.0)}, {"agent", agent},
                {"at", number(prop, "at", 0.0)}, {"height", 0},
                {"life", number(prop, "life", 0.0)}};
            smoke["agent"] = text(prop, "agent", "omen");
            if (!file.doc.environment.map) {
                smoke["height"] = std::max(0.0, smoke["y"].get<double>());
                smoke["y"] = 0.0;
            }
            drill["items"].push_back(smoke);
        }
    }

    const auto actor_by_id = [&](const std::string& id) -> const SceneActor* {
        for (const auto& actor : file.doc.actors) {
            if (actor.id == id) {
                return &actor;
            }
        }
        return nullptr;
    };
    const auto behavior_named = [](const SceneActor& actor, std::string_view kind) -> const Behavior* {
        for (const auto& behavior : actor.behaviors) {
            if (to_string(behavior.kind) == kind) {
                return &behavior;
            }
        }
        return nullptr;
    };
    // Which Studio type an actor was. A Baiter (baiter-v1) keeps the type it moves like, so that is read from what it does.
    const auto move_of = [&](const SceneActor& actor) -> std::string {
        if (const auto* behavior = behavior_named(actor, "path")) {
            if (const auto* path = behavior->as<PathBehavior>(); path && path->extras.contains("arc")) return "orbit";
        }
        const auto& name = actor.name;
        if (name.starts_with("Baiter") || name.starts_with("Dot")) {
            if (behavior_named(actor, "strafe")) {
                return "strafe";
            }
            if (const auto* cross = behavior_named(actor, "cross")) {
                const auto* data = cross->as<CrossBehavior>();
                // Back to its cover at the end: a peeker.
                return data && data->waypoints.size() > 2
                        && std::hypot(data->waypoints.front().x - data->waypoints.back().x,
                               data->waypoints.front().z - data->waypoints.back().z) < 0.02
                    ? "peek" : "cross";
            }
            if (behavior_named(actor, "path")) {
                return "patrol";
            }
            if (const auto* replay = behavior_named(actor, "replay")) {
                const auto* data = replay->as<ReplayBehavior>();
                return data && data->live == 1 ? "mirror" : data && data->live == 2 ? "hunter" : "copycat";
            }
            return "still";
        }
        std::string move = "still";
        if (actor.name.starts_with("Strafer")) {
            move = "strafe";
        } else if (actor.name.starts_with("Peeker")) {
            move = "peek";
        } else if (actor.name.starts_with("Runner")) {
            move = "cross";
        } else if (actor.name.starts_with("Rusher")) {
            move = "patrol";
        } else if (actor.name.starts_with("Copycat")) {
            move = "copycat";
        } else if (actor.name.starts_with("Mirror")) {
            move = "mirror";
        } else if (actor.name.starts_with("Hunter")) {
            move = "hunter";
        } else if (const auto* replay = behavior_named(actor, "replay")) {
            if (const auto* data = replay->as<ReplayBehavior>(); data) {
                if (data->live == 1) {
                    move = "mirror";
                } else if (data->live == 2) {
                    move = "hunter";
                }
            }
        }
        return move;
    };
    // recover-drills-v1 (19 Dec 2026): strafe width, speed and style, the time a peeker stays out and how wide it
    // strafes there, jumps. Without these a drill opened with the Studio's defaults instead.
    const auto peek_width = [&](const SceneActor& actor) -> std::optional<double> {
        const auto* cross = behavior_named(actor, "cross");
        const auto* path = behavior_named(actor, "path");
        const auto* c = cross ? cross->as<CrossBehavior>() : nullptr;
        const auto* p = path ? path->as<PathBehavior>() : nullptr;
        if (!c && !p) {
            return std::nullopt;
        }
        const auto& points = c ? c->waypoints : p->waypoints;
        const std::size_t spot = c && !c->flashStops.empty() ? 2 : 1;
        // cover, spot, steps... and (a cross) cover again
        if (points.size() <= spot + (c ? 2u : 1u)) {
            return std::nullopt;
        }
        // The first step is 0.7 m for the normal 1.4 m width (drill.js PEEK_JIGGLE / PEEK_WIDTH).
        return round2(std::hypot(points[spot + 1].x - points[spot].x, points[spot + 1].z - points[spot].z) * 2.0);
    };
    // drill.js peekSteps adds steps until the time in the open is used up, so the steps say: longer than `first`,
    // at most `second` seconds. Nothing for a peeker that only holds (its pause is the exact time).
    const auto open_time = [&](const SceneActor& actor) -> std::optional<std::pair<double, double>> {
        if (!peek_width(actor)) {
            return std::nullopt;
        }
        const auto* cross = behavior_named(actor, "cross");
        const auto* path = behavior_named(actor, "path");
        const auto* c = cross ? cross->as<CrossBehavior>() : nullptr;
        const auto* p = path ? path->as<PathBehavior>() : nullptr;
        const auto& points = c ? c->waypoints : p->waypoints;
        const std::size_t spot = c && !c->flashStops.empty() ? 2 : 1;
        const std::size_t end = points.size() - (c ? 1u : 0u);
        const double speed = std::max(0.1, c ? c->speed : p->speed);
        double open = 0.1;
        double before = 0.1;
        for (std::size_t i = spot + 1; i < end; ++i) {
            static constexpr double waits[] = {0.15, 0.25, 0.2};
            before = open;
            open += std::hypot(points[i].x - points[i - 1].x, points[i].z - points[i - 1].z) / speed + 0.23
                + waits[(i - spot - 1) % 3];
        }
        return std::pair{before, open};
    };
    // A time like the Studio's slider gives (0.1 s steps); 1.2 s is its default.
    const auto wait_between = [](double over, double up_to) {
        if (over < 1.2 && 1.2 <= up_to) {
            return 1.2;
        }
        const double tenth = std::floor((over + up_to) * 5.0 + 0.5) / 10.0;
        return std::max(0.3, tenth > over && tenth <= up_to ? tenth : round2((over + up_to) / 2.0));
    };
    const auto keep_motion = [&](const SceneActor& actor, json& bot) {
        const double fallback = text(bot, "weapon").empty() ? 1.25 : 1.0;
        const auto keep_speed = [&](double speed) {
            const double scale = std::clamp(speed / 5.4, 0.75, 3.0);
            if (std::abs(scale - fallback) > 1e-9) {
                bot["speedScale"] = scale;
            }
        };
        if (const auto* strafe = behavior_named(actor, "strafe")) {
            if (const auto* data = strafe->as<StrafeBehavior>()) {
                bot["width"] = data->travel.max;
                keep_speed(data->speed.max);
                if (data->turn) {
                    bot["unpredictable"] = "custom";
                    bot["adTurn"] = json::array({data->turn->min, data->turn->max});
                    if (data->dwell) {
                        bot["adPause"] = json::array({data->dwell->min, data->dwell->max});
                    }
                } else if (data->burst) {
                    bot["unpredictable"] = "duel";
                } else {
                    bot["unpredictable"] = data->tap.has_value();
                }
            }
        }
        if (const auto* jump = behavior_named(actor, "jump")) {
            if (const auto* data = jump->as<JumpBehavior>()) {
                bot["jump"] = true;
                bot["jumpMin"] = data->interval.min;
                bot["jumpMax"] = data->interval.max;
                bot["jumpHeight"] = data->height;
            }
        }
        const auto* cross = behavior_named(actor, "cross");
        const auto* path = behavior_named(actor, "path");
        const auto* c = cross ? cross->as<CrossBehavior>() : nullptr;
        const auto* p = path ? path->as<PathBehavior>() : nullptr;
        if (!c && !p) {
            return;
        }
        const auto& points = c ? c->waypoints : p->waypoints;
        const auto& pauses = c ? c->pauses : p->pauses;
        if (p && p->extras.contains("arc") && !points.empty()) {
            const auto& arc = p->extras.at("arc");
            bot["orbitRadius"] = arc.value("radius", 4.0);
            bot["orbitArc"] = arc.value("degrees", 360.0);
            bot["orbitStart"] = arc.value("start", 0.0);
            bot["orbitClockwise"] = arc.value("direction", 1.0) > 0;
            bot["orbitFacing"] = arc.value("facing", "player");
            bot["x"] = points.front().x; bot["y"] = points.front().y; bot["z"] = points.front().z;
            bot.erase("route");
            return;
        }
        const auto pause_at = [&](std::size_t index) {
            for (const auto& pause : pauses) {
                if (static_cast<std::size_t>(pause.at) == index) {
                    return pause.wait;
                }
            }
            return 0.0;
        };
        if (text(bot, "move") != "peek") {
            if (bot.contains("route") && bot["route"].is_array() && bot["route"].size() == points.size()) {
                for (std::size_t i = 0; i < points.size(); ++i) {
                    bot["route"][i]["wait"] = pause_at(i);
                }
            }
            return;
        }
        const auto& routeExtras = c ? c->extras : p->extras;
        if (routeExtras.contains("peekCombat")) {
            bot["peekShootChance"] = std::clamp(
                routeExtras.at("peekCombat").value("firstShotChance", 0.5) * 100.0, 0.0, 100.0);
        }
        const std::size_t spot = c && !c->flashStops.empty() ? 2 : 1;
        if (points.size() <= spot) {
            return;
        }
        if (!c) {
            bot["coverWait"] = pause_at(0);
        }
        const auto width = peek_width(actor);
        bot["peekStrafe"] = width.has_value();
        if (!width) {
            bot["wait"] = pause_at(spot);
            return;
        }
        bot["peekWidth"] = *width;
        const auto [over, up_to] = *open_time(actor);
        bot["wait"] = wait_between(over, up_to);
    };
    const auto make_bot = [&](const SceneActor& actor, const json& at) -> json {
        const bool dot = actor.body.shape == BodyShape::sphere
            && actor.name.starts_with("Dot");
        const std::string move = move_of(actor);
        json bot = dot ? new_dot(ScenePoint{at.value("x", 0.0), at.value("y", 0.0), at.value("z", 0.0)})
                       : new_bot(move, ScenePoint{at.value("x", 0.0), at.value("y", 0.0),
                                            at.value("z", 0.0)});
        if (dot) {
            bot["move"] = move;
        }
        // How it comes back; a route or a dispatcher below has the last word.
        if (const auto* again = behavior_named(actor, "respawn")) {
            if (const auto* respawn = again->as<RespawnBehavior>()) {
                bot["back"] = respawn->respawns();
                if (respawn->respawns()) {
                    bot["backAfter"] = respawn->delay.min;
                }
            }
        }
        bot["look"] = actor.body.look.value_or("phoenix");
        bot["weapon"] = actor.body.weapon.value_or("");
        bot["crouch"] = actor.body.motion == "crouch";
        if (dot) {
            bot["dotHp"] = actor.health.value_or(1.0);
        } else {
            bot["hp"] = actor.health.value_or(150.0);
        }
        if (actor.leaveAfter && *actor.leaveAfter > 0.0) {
            bot["leaveAfter"] = *actor.leaveAfter;
        }
        if (actor.hitSlow.value_or(false)) {
            bot["hitSlow"] = true;
        }
        if (actor.studioCrouch) {
            bot["crouchRandom"] = true;
            bot["crouchStill"] = actor.studioCrouch->still;
            bot["crouchMin"] = actor.studioCrouch->duration.min;
            bot["crouchMax"] = actor.studioCrouch->duration.max;
            bot["crouchGapMin"] = actor.studioCrouch->interval.min;
            bot["crouchGapMax"] = actor.studioCrouch->interval.max;
        }
        if (dot) {
            bot["dotSize"] = dot_size_from_radius(actor.body.radius.value_or(0.2));
            bot["dotHeight"] = std::max(0.2, at.value("y", 0.0) - at.value("floor", 0.0));
            // On the arena a dot's height is its dotHeight above the floor, not the place it stands.
            if (!file.doc.environment.map) {
                bot["dotHeight"] = std::max(0.2, at.value("top", at.value("y", 0.0)));
                bot["y"] = 0.0;
            } else {
                // A map: 1.6 m (the usual height) above some floor; the Studio finds that floor (landRebuilt).
                bot["dotHeight"] = 1.6;
                bot["y"] = at.value("top", at.value("y", 0.0)) - 1.6;
            }
            const auto color = to_lower(actor.color);
            const bool hex = color.size() == 7 && color.front() == '#'
                && std::all_of(color.begin() + 1, color.end(),
                    [](unsigned char ch) { return std::isxdigit(ch) != 0; });
            std::string default_target =
                text(drill, "arenaTheme", "charcoal") == "light" ? "#000000" : "#ffffff";
            if (drill.contains("arenaColors") && drill["arenaColors"].is_object()
                && drill["arenaColors"].contains("target")
                && drill["arenaColors"]["target"].is_string()) {
                default_target = to_lower(drill["arenaColors"]["target"].get<std::string>());
            }
            if (hex && color != default_target) {
                bot["dotColor"] = color;
            }
        }
        // shooter rank from the reaction and error
        if (const auto* shooter = behavior_named(actor, "shooter")) {
            if (const auto* data = shooter->as<ShooterBehavior>()) {
                struct Pair {
                    const char* id;
                    double error;
                };
                static constexpr Pair pairs[] = {{"iron", 9}, {"bronze", 7}, {"silver", 5.5},
                    {"gold", 4.5}, {"platinum", 3.5}, {"diamond", 2.8},
                    {"ascendant", 2.2}, {"immortal", 1.6}, {"radiant", 1.1}};
                const char* best = "gold";
                double best_gap = 1e9;
                for (const auto& pair : pairs) {
                    const double gap = std::abs(pair.error - data->aimErrorDeg);
                    if (gap < best_gap) {
                        best_gap = gap;
                        best = pair.id;
                    }
                }
                bot["shoots"] = best;
            }
        }
        // route from path or cross
        if (const auto* cross = behavior_named(actor, "cross")) {
            if (const auto* data = cross->as<CrossBehavior>(); data && !data->waypoints.empty()) {
                json route = json::array();
                if (move == "peek") {
                    // A peeker's route is [cover, spot]; the cross waypoints add the
                    // A-D strafe after the spot (and the 20% flash point before it),
                    // so keep only the two Creator points. (drill.js plan @f74986c)
                    const std::size_t spot = data->flashStops.empty() ? 1 : 2;
                    route.push_back(json{{"x", data->waypoints.front().x},
                        {"y", data->waypoints.front().y}, {"z", data->waypoints.front().z},
                        {"wait", 0}});
                    const auto& at = data->waypoints.size() > spot
                        ? data->waypoints[spot]
                        : data->waypoints.back();
                    route.push_back(json{{"x", at.x}, {"y", at.y}, {"z", at.z}, {"wait", 0}});
                } else {
                    for (const auto& point : data->waypoints) {
                        route.push_back(json{{"x", point.x}, {"y", point.y}, {"z", point.z},
                            {"wait", 0}});
                    }
                }
                if (!route.empty()) {
                    bot["route"] = route;
                    bot["x"] = route[0]["x"];
                    bot["y"] = route[0]["y"];
                    bot["z"] = route[0]["z"];
                }
                bot["speed"] = "run";
                // speedScale null means the Creator default (1.25 unarmed, 1.0 with
                // a weapon); keep null for it so a second import sees the same field.
                const double scale = std::max(0.75, std::min(3.0, data->speed / 5.4));
                const double fallback = bot["weapon"].get<std::string>().empty() ? 1.25 : 1.0;
                if (std::abs(scale - fallback) > 1e-9) {
                    bot["speedScale"] = scale;
                }
                bot["backAfter"] = data->killDelay ? data->killDelay->min : 1.5;
                bot["back"] = data->respawn;
                if (!data->flashStops.empty()) {
                    const auto& stop = data->flashStops.front();
                    bot["flash"]["on"] = true;
                    bot["flash"]["agent"] = stop.agent.value_or("phoenix");
                    bot["flash"]["curve"] = stop.curve.value_or("right");
                    if (text(stop.extras, "throw") == "under") {
                        bot["flash"]["throw"] = "under"; // KAY/O
                    }
                    if (stop.normal && stop.normal->y > 0.5) {
                        bot["flash"]["bounce"] = "floor"; // Yoru
                    }
                    bot["flash"]["wait"] = stop.wait;
                    bot["flash"]["target"] = json{{"x", stop.target.x}, {"z", stop.target.z}};
                    const auto index = static_cast<std::size_t>(stop.at);
                    if (index < data->waypoints.size()) {
                        bot["flash"]["height"] = round2(stop.target.y - data->waypoints[index].y);
                    }
                }
            }
        } else if (const auto* path = behavior_named(actor, "path")) {
            if (const auto* data = path->as<PathBehavior>()) {
                json route = json::array();
                // A peeker's path is [cover, spot, A-D strafe steps...] (drill.js
                // plan). The Creator keeps [cover, spot] and regenerates the
                // strafe from peekWidth, so a shipped 49 point route must not
                // shrink to the 4 points the export happens to write.
                const std::size_t count = move == "peek"
                    ? std::min<std::size_t>(2, data->waypoints.size())
                    : data->waypoints.size();
                for (std::size_t i = 0; i < count; ++i) {
                    const auto& point = data->waypoints[i];
                    route.push_back(json{{"x", point.x}, {"y", point.y}, {"z", point.z},
                        {"wait", 0}});
                }
                if (!route.empty()) {
                    bot["route"] = route;
                    bot["x"] = route[0]["x"];
                    bot["y"] = route[0]["y"];
                    bot["z"] = route[0]["z"];
                }
                const double scale = std::max(0.75, std::min(3.0, data->speed / 5.4));
                const double fallback = bot["weapon"].get<std::string>().empty() ? 1.25 : 1.0;
                if (std::abs(scale - fallback) > 1e-9) {
                    bot["speedScale"] = scale;
                }
                // A looping path carries its respawn in its own behavior, not in
                // the cross one: mode never means the bot does not come back.
                if (const auto* again = behavior_named(actor, "respawn")) {
                    if (const auto* respawn = again->as<RespawnBehavior>()) {
                        bot["back"] = respawn->respawns();
                        if (respawn->respawns()) {
                            bot["backAfter"] = respawn->delay.min;
                        }
                    }
                }
            }
        }
        // mirror or copycat replay behavior
        if (const auto* replay = behavior_named(actor, "replay")) {
            if (const auto* data = replay->as<ReplayBehavior>(); data && data->live == 1) {
                bot["mirrorSide"] = data->side.value_or(1.0) < 0.0 ? "flip" : "same";
                bot["mirrorDepth"] = data->depth.value_or(-1.0) > 0.0 ? "away" : "toward";
                bot["mirrorDelay"] = data->lag.value_or(0.0);
                bot["mirrorReach"] = data->reach.value_or(1.0);
                if (const auto* again = behavior_named(actor, "respawn")) {
                    if (const auto* respawn = again->as<RespawnBehavior>()) {
                        bot["back"] = respawn->respawns();
                        if (respawn->respawns()) {
                            bot["backAfter"] = respawn->delay.min;
                        }
                    }
                }
            } else if (const auto* data = replay->as<ReplayBehavior>();
                       data && data->live == 2) {
                auto pt2_arr = [](const std::vector<ScenePoint2>& pts) {
                    json arr = json::array();
                    for (const auto& pt : pts) {
                        arr.push_back(json{{"x", pt.x}, {"z", pt.z}});
                    }
                    return arr;
                };
                if (data->hv == 2 && data->adTurn) {
                    // ad-custom-v1: the Hunter's A-D timing is read back too (outside hv==2 it is ignored).
                    bot["hunterAdCustom"] = true;
                    bot["adTurn"] = json::array({data->adTurn->min, data->adTurn->max});
                    if (data->adPause) {
                        bot["adPause"] = json::array({data->adPause->min, data->adPause->max});
                    }
                }
                if (data->runSpeed) {
                    const double scale = std::max(0.75, std::min(3.0, *data->runSpeed / 5.4));
                    const double fallback = bot["weapon"].get<std::string>().empty() ? 1.25 : 1.0;
                    if (std::abs(scale - fallback) > 1e-9) {
                        bot["speedScale"] = scale;
                    }
                }
                if (data->hv == 2) {
                    bot["hunterV"] = 2;
                    bot["hunterDots"] = pt2_arr(data->dots);
                    bot["hunterVias"] = pt2_arr(data->vias);
                    if (!data->moves.empty()) {
                        bot["hunterMoves"] = data->moves;
                    }
                    if (!data->after.empty()) {
                        bot["hunterAfter"] = data->after;
                    }
                    if (!data->fights.empty()) {
                        bot["hunterFights"] = data->fights;
                    }
                    if (data->chaos) {
                        bot["hunterChaos"] = static_cast<long>(js_round(*data->chaos * 100.0));
                    }
                } else {
                    bot["hunterV"] = 1;
                    if (data->holdRange) {
                        bot["hunterHold"] = *data->holdRange;
                    }
                    if (data->jiggle) {
                        bot["hunterJiggle"] = *data->jiggle;
                    }
                    if (data->fight == 3) {
                        bot["hunterFight"] = "rush";
                    } else if (data->fight == 2) {
                        bot["hunterFight"] = "peek";
                        if (data->peekDist) {
                            bot["hunterPeek"] = *data->peekDist;
                        }
                        if (data->peekA && data->peekB) {
                            const double f = file.doc.playerSpawn.yaw;
                            const double dx = -std::sin(f);
                            const double dz = -std::cos(f);
                            const double pd = data->peekDist.value_or(5.0);
                            const double cx = file.doc.playerSpawn.position.x + dx * pd;
                            const double cz = file.doc.playerSpawn.position.z + dz * pd;
                            const double def_ax = round2(cx + dz * 6.0);
                            const double def_az = round2(cz - dx * 6.0);
                            const double def_bx = round2(cx - dz * 6.0);
                            const double def_bz = round2(cz + dx * 6.0);
                            const bool matches_default =
                                (std::abs(data->peekA->x - def_ax) < 0.02
                                    && std::abs(data->peekA->z - def_az) < 0.02
                                    && std::abs(data->peekB->x - def_bx) < 0.02
                                    && std::abs(data->peekB->z - def_bz) < 0.02)
                                || (std::abs(data->peekA->x - def_bx) < 0.02
                                    && std::abs(data->peekA->z - def_bz) < 0.02
                                    && std::abs(data->peekB->x - def_ax) < 0.02
                                    && std::abs(data->peekB->z - def_az) < 0.02);
                            if (!matches_default) {
                                bot["hunterLine"] = json{
                                    {"a", json{{"x", data->peekA->x}, {"z", data->peekA->z}}},
                                    {"b", json{{"x", data->peekB->x}, {"z", data->peekB->z}}}};
                            }
                        }
                        if (data->jigglePeek) {
                            bot["hunterJiggle2"] = *data->jigglePeek;
                        }
                    } else if (data->fight == 1) {
                        bot["hunterFight"] = true;
                    } else {
                        bot["hunterFight"] = false;
                    }
                    if (data->pose) {
                        bot["hunterPose"] = *data->pose;
                    }
                    if (data->stopAt) {
                        bot["hunterStop"] =
                            json{{"x", data->stopAt->x}, {"z", data->stopAt->z}};
                    }
                }
                if (const auto* again = behavior_named(actor, "respawn")) {
                    if (const auto* respawn = again->as<RespawnBehavior>()) {
                        bot["back"] = respawn->respawns();
                        if (respawn->respawns()) {
                            bot["backAfter"] = respawn->delay.min;
                        }
                    }
                }
            } else if (const auto* data = replay->as<ReplayBehavior>()) {
                const double bx = bot.value("x", 0.0);
                const double by = bot.value("y", 0.0);
                const double bz = bot.value("z", 0.0);
                const auto& start = file.doc.playerSpawn.position;
                const double dx = start.x - bx;
                const double dz = start.z - bz;
                const double length = std::hypot(dx, dz) > 0.0 ? std::hypot(dx, dz) : 1.0;
                const Vec2 toward{dx / length, dz / length};
                const Vec2 side{-toward.z, toward.x};
                const auto track_points = [&](const std::vector<double>& source) {
                    std::vector<double> out;
                    for (std::size_t i = 0; i + 6 <= source.size(); i += 6) {
                        const double ox = source[i] - bx;
                        const double oz = source[i + 2] - bz;
                        out.push_back(round2(ox * side.x + oz * side.z));
                        out.push_back(round2(source[i + 1] - by));
                        out.push_back(round2(ox * toward.x + oz * toward.z));
                        out.push_back(source[i + 3]);
                        out.push_back(source[i + 4]);
                        out.push_back(source[i + 5]);
                    }
                    return out;
                };
                auto points = track_points(data->frames);
                // The scene stores world positions rounded to 2 decimals and the
                // track is relative to the bot, so the reverse can land on a
                // rounding tie. Re-export the fixed point of that round trip, so a
                // second import and export keeps the same numbers. The walk can
                // take more than a few steps when a coordinate sits just inside a
                // 0.01 m boundary (icebox-hold-site needs 20), so allow plenty.
                for (int pass = 0; pass < 128; ++pass) {
                    std::vector<double> rebuilt(points.size());
                    for (std::size_t i = 0; i + 6 <= points.size(); i += 6) {
                        rebuilt[i] = round2(bx + side.x * points[i] + toward.x * points[i + 2]);
                        rebuilt[i + 1] = round2(by + points[i + 1]);
                        rebuilt[i + 2] = round2(bz + side.z * points[i] + toward.z * points[i + 2]);
                        rebuilt[i + 3] = points[i + 3];
                        rebuilt[i + 4] = points[i + 4];
                        rebuilt[i + 5] = points[i + 5];
                    }
                    auto next = track_points(rebuilt);
                    if (next == points) {
                        break;
                    }
                    points = std::move(next);
                }
                json p = json::array();
                for (const double value : points) {
                    p.push_back(value);
                }
                json track{{"hz", data->hz},
                    {"secs", round2((p.size() / 6 - 1) / std::max(1.0, data->hz))},
                    {"p", p}};
                bot["track"] = track;
                bot["playback"] = data->playback;
                bot["fireWhen"] = data->fireWhen;
                bot["replaySpeed"] = data->speed.value_or(1.0);
                bot["randomStart"] = data->randomStart;
            }
        }
        if (actor.name.starts_with("Baiter")) {
            bot["bait"] = true;
        }
        keep_motion(actor, bot);
        return bot;
    };

    const auto cross_cover = [&](const SceneActor& actor) {
        struct Cover {
            ScenePoint cover;
            ScenePoint spot;
        };
        std::optional<Cover> cover;
        if (const auto* cross = behavior_named(actor, "cross")) {
            if (const auto* data = cross->as<CrossBehavior>(); data && !data->waypoints.empty()) {
                Cover found{data->waypoints.front(), data->waypoints.front()};
                if (data->waypoints.size() > 1) {
                    // A peeker's route is [cover, peek spot, strafe steps...]; with
                    // a flash, waypoint 1 is the 20% throw point and the spot is
                    // waypoint 2. Taking the farthest waypoint instead picks the
                    // end of the A-D strafe, half a peek width past the spot.
                    // (drill.js plan @f74986c)
                    if (move_of(actor) == "peek") {
                        const std::size_t index = data->flashStops.empty() ? 1 : 2;
                        if (data->waypoints.size() > index) {
                            found.spot = data->waypoints[index];
                        } else {
                            found.spot = data->waypoints.back();
                        }
                    } else {
                        double reach = 0.0;
                        for (const auto& point : data->waypoints) {
                            const double gap =
                                std::hypot(point.x - found.cover.x, point.z - found.cover.z);
                            if (gap > reach) {
                                reach = gap;
                                found.spot = point;
                            }
                        }
                    }
                }
                cover = found;
            }
        }
        return cover;
    };

    const auto cross_route = [&](const SceneActor& actor) {
        json route = json::array();
        std::vector<ScenePoint> points;
        if (const auto* cross = behavior_named(actor, "cross")) {
            if (const auto* data = cross->as<CrossBehavior>()) {
                points = data->waypoints;
            }
        } else if (const auto* path = behavior_named(actor, "path")) {
            if (const auto* data = path->as<PathBehavior>()) {
                points = data->waypoints;
            }
        }
        for (const auto& point : points) {
            route.push_back(json{{"x", point.x}, {"y", point.y}, {"z", point.z}, {"wait", 0}});
        }
        return route;
    };

    const auto cross_strafes = [&](const SceneActor& actor) {
        if (const auto* cross = behavior_named(actor, "cross")) {
            if (const auto* data = cross->as<CrossBehavior>()) {
                // A hold is [cover, spot, cover], or [cover, 20%, spot, cover]
                // with a flash. Anything longer adds at least one A-D step.
                const std::size_t hold = data->flashStops.empty() ? 3 : 4;
                return data->waypoints.size() > hold;
            }
        }
        return false;
    };

    const auto route_at = [&](const json& route, const SceneActor& actor) {
        if (route.contains("at") && route["at"].is_object()) {
            return json{{"x", number(route["at"], "x", 0.0)},
                {"y", number(route["at"], "y", 0.0)}, {"z", number(route["at"], "z", 0.0)},
                {"floor", number(route["at"], "y", 0.0)}};
        }
        if (const auto cover = cross_cover(actor)) {
            return json{{"x", cover->cover.x}, {"y", cover->cover.y}, {"z", cover->cover.z},
                {"floor", cover->cover.y}};
        }
        if (const auto* replay = behavior_named(actor, "replay")) {
            if (const auto* data = replay->as<ReplayBehavior>(); data && data->frames.size() >= 3) {
                return json{{"x", data->frames[0]}, {"y", data->frames[1] - 0.3},
                    {"z", data->frames[2]}, {"floor", data->frames[1] - 0.3}};
            }
        }
        if (const auto* path = behavior_named(actor, "path")) {
            if (const auto* data = path->as<PathBehavior>(); data && !data->waypoints.empty()) {
                const auto& first = data->waypoints.front();
                return json{{"x", first.x}, {"y", first.y}, {"z", first.z}, {"floor", first.y}};
            }
        }
        return json{{"x", 0.0}, {"y", 0.0}, {"z", 0.0}, {"floor", 0.0}};
    };

    // Actors a spawner or dispatcher owns, so a trade can find the bot it waits for.
    std::map<std::string, std::string> actor_bot;
    std::vector<json> trade_waiting;
    std::vector<json> crosshair_waiting;

    auto add_bot = [&](json bot, const std::vector<const SceneActor*>& members) {
        actor_bot[members.front()->id] = bot["id"].get<std::string>();
        for (const auto* member : members) {
            actor_bot[member->id] = bot["id"].get<std::string>();
        }
        drill["items"].push_back(std::move(bot));
        return drill["items"].size() - 1;
    };

    constexpr double pi = 3.14159265358979323846;
    // People and dots (dot-bots-v1); target zones are read from their spawner.
    const auto is_bot = [](const SceneActor& actor) {
        return !actor.name.starts_with("Targets")
            && (actor.body.shape == BodyShape::humanoid || actor.name.starts_with("Dot"));
    };
    const auto record_trigger = [&](std::size_t index, const CrosshairTrigger& ct, const char* mode) {
        crosshair_waiting.push_back(json{{"index", index}, {"targets", ct.targets}, {"mode", mode},
            {"zone", ct.zone == CrosshairZone::head ? "head" : ct.zone == CrosshairZone::body ? "body" : "any"},
            {"coneDeg", ct.coneDeg}, {"requireSight", ct.requireSight}, {"dwell", ct.dwell.min},
            {"delay", ct.delay.min}, {"resetOnLeave", ct.resetOnLeave}, {"repeatable", ct.repeatable},
            {"holdShooter", ct.holdShooter}});
    };
    // A direction set in the Studio (the bot does not turn to the player); actors face the other way around.
    const auto keep_facing = [pi](json& bot, double rotation) {
        const auto move = text(bot, "move");
        const char* field = move == "peek" ? "peekFacing" : move == "still" || move == "strafe" ? "facing" : nullptr;
        if (field) {
            bot[field] = std::round(std::remainder(rotation * 180.0 / pi - 180.0, 360.0));
        }
    };

    for (const auto& spawner : file.doc.spawners) {
        const SceneActor* actor = actor_by_id(spawner.actorTemplateId);
        if (!actor) {
            continue;
        }
        if (actor->name.starts_with("Targets")) {
            const auto radius = actor->body.radius.value_or(actor->body.headSize);
            json targets = new_targets(ScenePoint{spawner.position.x, spawner.position.y,
                spawner.position.z});
            targets["x"] = spawner.position.x;
            targets["y"] = spawner.position.y - 1.6;
            if (!file.doc.environment.map) {
                targets["y"] = 0.0;
                targets["lift"] = spawner.position.y;
            }
            targets["vanish"] = 0;
            if (const auto* decay = behavior_named(*actor, "decay")) {
                if (const auto* data = decay->as<DecayBehavior>()) {
                    targets["vanish"] = data->lifetime;
                }
            }
            if (const auto* sway = behavior_named(*actor, "sway")) {
                if (const auto* data = sway->as<SwayBehavior>()) {
                    targets["motion"] = data->amplitude.x > 0.8 ? "fast" : "drift";
                }
            }
            if (actor->health.value_or(1.0) > 1.0) {
                targets["dotHp"] = *actor->health;
            }
            targets["z"] = spawner.position.z;
            targets["width"] = spawner.size.x;
            targets["height"] = spawner.size.y;
            targets["count"] = spawner.maxAlive;
            targets["size"] = dot_size_from_radius(radius);
            drill["items"].push_back(targets);
            continue;
        }
        // A ground snapped spawner sits 0.3 m above the floor (the game drops
        // the bot). A copycat's spawner keeps the recording's own height, so its
        // position is the bot's y and subtracting 0.3 there moved every track up
        // one 0.3 m step per pass.
        const bool dot = actor->body.shape == BodyShape::sphere && actor->name.starts_with("Dot");
        const double feet = round2(spawner.position.y
            - (dot ? 0.2 : spawner.groundSnap.value_or(true) ? 0.3 : 0.0));
        const json at = json{{"x", spawner.position.x}, {"y", feet},
            {"z", spawner.position.z}, {"floor", feet}, {"top", spawner.position.y}};
        json bot = make_bot(*actor, at);
        if (spawner.faceTarget == false && spawner.rotationY) {
            keep_facing(bot, *spawner.rotationY);
        }
        // The compiler clamps a spawner's delay to 0.05 s (drill.js 1358), so an
        // imported 0.05 is the Creator default 0; keep it 0 on both passes.
        const double delay = spawner.spawnDelay.min;
        bot["delay"] = delay <= 0.05 + 1e-9 ? 0.0 : delay;
        if (spawner.trigger) {
            bot["trigger"] = json{{"a", point2_json(spawner.trigger->ax, spawner.trigger->az)},
                {"b", point2_json(spawner.trigger->bx, spawner.trigger->bz)}};
        }
        if (spawner.size.x > 0 || spawner.size.z > 0) {
            bot["zone"] = json{{"on", true}, {"w", spawner.size.x}, {"d", spawner.size.z},
                {"turn", 0}};
            if (spawner.faceTarget.value_or(true) && spawner.rotationY) {
                // The zone's own turn is what is left after facing the player (drill.js ZONE_TURN_SIGN).
                const auto& you = file.doc.playerSpawn.position;
                const double facing = std::atan2(spawner.position.x - you.x, spawner.position.z - you.z) + pi;
                bot["zone"]["turn"] = std::round(std::remainder(facing - *spawner.rotationY, 2.0 * pi) * 180.0 / pi);
            }
        }
        const auto index = add_bot(std::move(bot), {actor});
        if (!spawner.afterKill.empty()) {
            json waiting{{"index", index}, {"after", spawner.afterKill},
                {"min", spawner.spawnDelay.min}, {"max", spawner.spawnDelay.max}};
            if (spawner.afterKillFirst) {
                waiting["first"] = json::array({spawner.afterKillFirst->min,
                    spawner.afterKillFirst->max});
            }
            trade_waiting.push_back(std::move(waiting));
        }
        if (spawner.crosshairTrigger) {
            record_trigger(index, *spawner.crosshairTrigger, "spawn");
        } else if (actor->crosshairTrigger) {
            record_trigger(index, *actor->crosshairTrigger, "hold");
        }
    }

    // Upstream gives a bot with random spots (or a random strafe-or-hold peek)
    // its own dispatcher. Import one bot per dispatcher with the route points as
    // its spots, so recompiling keeps that dispatcher instead of merging every
    // actor into one shared queue. A shared "One at a time" queue is imported
    // one bot per route, with the round order and gap from the dispatcher.
    const json* shared = nullptr;
    const auto has_spawners = !file.doc.spawners.empty();
    if (file.doc.extras.contains("dispatchers") && file.doc.extras["dispatchers"].is_array()) {
        for (const auto& dispatcher : file.doc.extras["dispatchers"]) {
            if (!dispatcher.contains("routes") || !dispatcher["routes"].is_array()) {
                continue;
            }
            std::vector<const SceneActor*> actors;
            std::set<std::string> names;
            for (const auto& route : dispatcher["routes"]) {
                const SceneActor* actor = actor_by_id(text(route, "templateId"));
                if (!actor || !is_bot(*actor)) {
                    continue;
                }
                actors.push_back(actor);
                names.insert(actor->name);
            }
            if (actors.empty()) {
                continue;
            }
            const bool is_shared = text(dispatcher, "name") == "One at a time";
            const bool per_bot = names.size() == 1;
            if (is_shared && per_bot) {
                if (shared) {
                    throw std::runtime_error(
                        "Creator import: more than one shared dispatch queue is not represented");
                }
                shared = &dispatcher;
            }
            if (!per_bot) {
                if (shared) {
                    throw std::runtime_error(
                        "Creator import: more than one shared dispatch queue is not represented");
                }
                if (has_spawners) {
                    throw std::runtime_error(
                        "Creator import: a scene with both spawners and a shared queue is not represented");
                }
                if (dispatcher.contains("afterKill") && !dispatcher["afterKill"].empty()) {
                    throw std::runtime_error(
                        "Creator import: a shared queue with trades is not represented");
                }
                shared = &dispatcher;
                for (const auto& route : dispatcher["routes"]) {
                    const SceneActor* actor = actor_by_id(text(route, "templateId"));
                    if (!actor || !is_bot(*actor)) {
                        continue;
                    }
                    json bot = make_bot(*actor, route_at(route, *actor));
                    if (flag(route, "fixed", false)) {
                        keep_facing(bot, number(route, "rotationY", 0.0));
                    }
                    const auto index = add_bot(std::move(bot), {actor});
                    if (actor->crosshairTrigger) {
                        record_trigger(index, *actor->crosshairTrigger, "hold");
                    }
                }
                continue;
            }
            if (number(dispatcher, "maxAlive", 1.0) > 1.0) {
                throw std::runtime_error(
                    "Creator import: a per-bot dispatcher with several alive is not represented");
            }
            const SceneActor* base = actors.front();
            for (const auto* actor : actors) {
                const auto* cross = behavior_named(*actor, "cross");
                const auto* data = cross ? cross->as<CrossBehavior>() : nullptr;
                if (data && !data->flashStops.empty()) {
                    base = actor;
                    break;
                }
            }
            const std::string move = move_of(*base);
            const bool dot = base->body.shape == BodyShape::sphere;
            json bot = make_bot(*base, route_at(dispatcher["routes"].front(), *base));
            // keep_motion reads the width from this one first; the loop below takes the widest.
            // One spot per place the bot shows up. A peeker's two modes (strafe
            // and hold) share a cover and a peek spot: merge them back into
            // peekStrafe = "random".
            struct Spot {
                json point;
                std::size_t strafes = 0;
                std::size_t holds = 0;
                std::size_t flashes = 0;
                std::size_t no_flashes = 0;
            };
            std::vector<Spot> spots;
            std::optional<double> held; // exact time out, from a version that only holds
            double over = 0.0;
            double up_to = 1e9;
            const auto spot_key = [](const json& point) {
                std::string key;
                for (const auto* field : {"x", "z", "y"}) {
                    key += std::to_string(std::llround(point.value(field, 0.0) * 1000.0)) + ",";
                }
                if (point.contains("route") && point["route"].is_array()) {
                    for (const auto& leg : point["route"]) {
                        key += std::to_string(std::llround(leg.value("x", 0.0) * 1000.0)) + ":"
                            + std::to_string(std::llround(leg.value("z", 0.0) * 1000.0)) + ";";
                    }
                }
                return key;
            };
            std::map<std::string, std::size_t> spot_index;
            for (const auto& route : dispatcher["routes"]) {
                const SceneActor* actor = actor_by_id(text(route, "templateId"));
                if (!actor) {
                    continue;
                }
                const json at = route_at(route, *actor);
                const ScenePoint where{at.value("x", 0.0), at.value("y", 0.0),
                    at.value("z", 0.0)};
                json point{{"x", where.x}, {"y", where.y}, {"z", where.z}};
                if (move == "peek") {
                    if (const auto cover = cross_cover(*actor)) {
                        point["x"] = cover->cover.x;
                        point["y"] = cover->cover.y;
                        point["z"] = cover->cover.z;
                        point["route"] = json::array({json{{"x", cover->cover.x},
                                                               {"y", cover->cover.y},
                                                               {"z", cover->cover.z}},
                            json{{"x", cover->spot.x}, {"y", cover->spot.y},
                                {"z", cover->spot.z}}});
                    }
                } else if (move == "cross" || move == "patrol") {
                    // A runner or rusher keeps its whole run on every extra spot,
                    // otherwise compile drops the spot (bot_spots needs a route).
                    const json run = cross_route(*actor);
                    if (run.size() >= 2) {
                        point["route"] = run;
                        point["x"] = run[0]["x"];
                        point["y"] = run[0]["y"];
                        point["z"] = run[0]["z"];
                    }
                }
                if (dot) {
                    point["dotHeight"] = file.doc.environment.map ? 1.6 : std::max(0.2, where.y);
                    if (file.doc.environment.map) {
                        point["y"] = where.y - 1.6;
                    }
                    if (!file.doc.environment.map) {
                        point["y"] = 0.0;
                    }
                }
                if (move == "peek") {
                    if (const auto width = peek_width(*actor)) {
                        // Its time out and its width, from a version that strafes.
                        if (!bot["peekStrafe"].get<bool>()) {
                            json strafing = bot;
                            keep_motion(*actor, strafing);
                            bot["peekWidth"] = strafing["peekWidth"];
                            bot["peekStrafe"] = true;
                        }
                        if (std::abs(*width - bot["peekWidth"].get<double>()) > 0.021) {
                            point["peekWidth"] = *width;
                        }
                        const auto [from, to] = *open_time(*actor);
                        over = std::max(over, from);
                        up_to = std::min(up_to, to);
                    } else {
                        json holding = make_bot(*actor, at);
                        held = holding["wait"].get<double>();
                    }
                } else if (move == "strafe") {
                    // A spot next to a wall strafes less wide; the bot keeps the widest one.
                    json wide = bot;
                    keep_motion(*actor, wide);
                    if (wide["width"].get<double>() > bot["width"].get<double>()) {
                        bot["width"] = wide["width"];
                    }
                }
                // Versions of one spot share a route group. Two spots can be at the very same place, so the place only
                // tells them apart when there are no groups.
                const auto key = route.contains("group") ? "group " + route["group"].dump() : spot_key(point);
                const bool strafe = move == "peek" && cross_strafes(*actor);
                const auto* cross = behavior_named(*actor, "cross");
                const auto* cross_data = cross ? cross->as<CrossBehavior>() : nullptr;
                const bool flashes = cross_data && !cross_data->flashStops.empty();
                const auto found = spot_index.find(key);
                if (found == spot_index.end()) {
                    spot_index[key] = spots.size();
                    spots.push_back({point, strafe ? 1u : 0u, strafe ? 0u : 1u,
                        flashes ? 1u : 0u, flashes ? 0u : 1u});
                } else {
                    Spot& spot = spots[found->second];
                    flashes ? ++spot.flashes : ++spot.no_flashes;
                    if (strafe) {
                        ++spot.strafes;
                    } else {
                        ++spot.holds;
                    }
                }
            }
            if (spots.empty()) {
                continue;
            }
            if (move == "peek" && held) {
                bot["wait"] = *held;
            } else if (move == "peek" && up_to < 1e8 && over < up_to) {
                bot["wait"] = wait_between(over, up_to);
            }
            if (move == "still" || move == "strafe") {
                bot["x"] = spots.front().point["x"];
                bot["y"] = spots.front().point["y"];
                bot["z"] = spots.front().point["z"];
            } else if (spots.front().point.contains("route")) {
                bot["route"] = spots.front().point["route"];
                bot["x"] = spots.front().point["route"][0]["x"];
                bot["y"] = spots.front().point["route"][0]["y"];
                bot["z"] = spots.front().point["route"][0]["z"];
            }
            if (flag(dispatcher, "faceTarget", true) == false) {
                keep_facing(bot, number(dispatcher["routes"].front(), "rotationY", 0.0));
            }
            for (std::size_t i = 1; i < spots.size(); ++i) {
                bot["spots"].push_back(spots[i].point);
            }
            if (move == "peek") {
                bool strafes = false;
                bool holds = false;
                for (const auto& spot : spots) {
                    strafes = strafes || spot.strafes > 0;
                    holds = holds || spot.holds > 0;
                }
                const auto& first = spots.front();
                if (first.flashes && first.no_flashes) {
                    // Any 5 % step (flash-chance-slider-v1).
                    const auto chance = std::lround(20.0 * static_cast<double>(first.flashes)
                        / static_cast<double>(first.flashes + first.no_flashes)) * 5;
                    bot["flash"]["chance"] = chance;
                }
                if (strafes && holds) {
                    bool mixed = false;
                    for (const auto& spot : spots) {
                        mixed = mixed || spot.strafes == 0 || spot.holds == 0;
                    }
                    if (mixed) {
                        throw std::runtime_error(
                            "Creator import: a peeker mixes strafe and hold spots, which one "
                            "peekStrafe setting cannot represent");
                    }
                    bot["peekStrafe"] = "random";
                } else if (holds) {
                    bot["peekStrafe"] = false;
                } else {
                    bot["peekStrafe"] = true;
                }
            }
            const double lo = dispatcher.contains("interval") && dispatcher["interval"].is_array()
                    && dispatcher["interval"].size() == 2
                ? dispatcher["interval"][0].get<double>()
                : 0.0;
            const double hi = dispatcher.contains("interval") && dispatcher["interval"].is_array()
                    && dispatcher["interval"].size() == 2
                ? dispatcher["interval"][1].get<double>()
                : lo;
            if (move == "peek") {
                bot["coverWait"] = std::max(0.2, lo);
                bot["randomWait"] = std::clamp(hi - lo, 0.0, 10.0);
            } else {
                bot["backAfter"] = std::max(0.0, lo);
            }
            if (dispatcher.contains("killDelay") && dispatcher["killDelay"].is_array()
                && dispatcher["killDelay"].size() == 2) {
                bot["backAfter"] = dispatcher["killDelay"][0];
            }
            // total = 1 means "shows up once" (a clear round or back off); a
            // missing total keeps coming back.
            bot["back"] = !(dispatcher.contains("total")
                && number(dispatcher, "total", 1.0) <= 1.0);
            if (dispatcher.contains("trigger") && dispatcher["trigger"].is_object()) {
                const auto& trigger = dispatcher["trigger"];
                bot["trigger"] = json{{"a", point2_json(number(trigger["a"], "x", 0.0),
                                            number(trigger["a"], "z", 0.0))},
                    {"b", point2_json(number(trigger["b"], "x", 0.0),
                        number(trigger["b"], "z", 0.0))}};
                if (dispatcher.contains("spawnDelay") && dispatcher["spawnDelay"].is_array()
                    && dispatcher["spawnDelay"].size() == 2) {
                    const double delay = dispatcher["spawnDelay"][0].get<double>();
                    bot["delay"] = delay <= 0.05 + 1e-9 ? 0.0 : delay;
                }
            }
            if (flag(dispatcher, "wave", false)) {
                // The wave plan says when it comes; AimTrainer turns doc.waves back into the Studio's waves with this id.
                bot["importWave"] = text(dispatcher, "id");
                bot["coverWait"] = 1.0;
                bot["backAfter"] = 1.5;
            }
            const auto index = add_bot(std::move(bot), actors);
            if (base->crosshairTrigger) {
                record_trigger(index, *base->crosshairTrigger, "hold");
            }
            if (dispatcher.contains("afterKill") && dispatcher["afterKill"].is_array()
                && !dispatcher["afterKill"].empty()) {
                json waiting{{"index", index}, {"after", dispatcher["afterKill"]}};
                if (dispatcher.contains("spawnDelay") && dispatcher["spawnDelay"].is_array()
                    && dispatcher["spawnDelay"].size() == 2) {
                    waiting["min"] = dispatcher["spawnDelay"][0];
                    waiting["max"] = dispatcher["spawnDelay"][1];
                }
                if (dispatcher.contains("afterKillFirst")) {
                    waiting["first"] = dispatcher["afterKillFirst"];
                }
                trade_waiting.push_back(std::move(waiting));
            }
        }
    }

    // A trade waits for one bot: resolve every actor id in afterKill to its bot.
    for (const auto& waiting : trade_waiting) {
        std::set<std::string> targets;
        for (const auto& id : waiting["after"]) {
            if (!id.is_string()) {
                continue;
            }
            const auto found = actor_bot.find(id.get<std::string>());
            if (found != actor_bot.end()) {
                targets.insert(found->second);
            }
        }
        auto& item = drill["items"][waiting["index"].get<std::size_t>()];
        if (targets.size() != 1 || *targets.begin() == item["id"].get<std::string>()) {
            throw std::runtime_error(
                "Creator import: a trade does not resolve to exactly one other bot");
        }
        item["tradeOf"] = *targets.begin();
        item["tradeMin"] = waiting.contains("min") ? waiting["min"] : json(0.3);
        item["tradeMax"] = waiting.contains("max") ? waiting["max"] : json(1.0);
        if (waiting.contains("first")) {
            const auto& first = waiting["first"];
            item["tradeStart"] = true;
            if (first.is_array() && first.size() == 2) {
                item["tradeStartMin"] = first[0];
                item["tradeStartMax"] = first[1];
            }
        }
    }

    for (const auto& cw : crosshair_waiting) {
        std::set<std::string> targets;
        for (const auto& id : cw["targets"]) {
            if (!id.is_string()) {
                continue;
            }
            const auto found = actor_bot.find(id.get<std::string>());
            if (found != actor_bot.end()) {
                targets.insert(found->second);
            }
        }
        auto& item = drill["items"][cw["index"].get<std::size_t>()];
        if (targets.size() == 1 && *targets.begin() != item["id"].get<std::string>()) {
            item["crosshairTrigger"] = json{
                {"target", *targets.begin()},
                {"mode", cw["mode"]},
                {"zone", cw["zone"]},
                {"coneDeg", cw["coneDeg"]},
                {"requireSight", cw["requireSight"]},
                {"dwell", cw["dwell"]},
                {"delay", cw["delay"]},
                {"resetOnLeave", cw["resetOnLeave"]},
                {"repeatable", cw["repeatable"]},
                {"holdShooter", cw["holdShooter"]}};
        }
    }

    if (shared != nullptr) {
        round["order"] = text(*shared, "order") == "sequence" ? "inOrder" : "random";
        round["atOnce"] = std::max(1L, static_cast<long>(number(*shared, "maxAlive", 1.0)));
        if (shared->contains("interval") && (*shared)["interval"].is_array()
            && (*shared)["interval"].size() == 2) {
            round["gap"] = (*shared)["interval"][0];
        }
    } else {
        round["order"] = "together";
        round["atOnce"] = 1;
        round["gap"] = 1;
    }
    drill["round"] = round;
    normalize(drill);
    return drill;
}

} // namespace studio_detail

nlohmann::json export_scenario(const StudioDrill& drill, std::uint64_t seed)
{
    return studio_detail::export_scenario_impl(drill, seed);
}

nlohmann::json export_scenario(const StudioDrill& drill, std::uint64_t seed,
                               const StudioFloor& floor_at, const StudioLevels& levels)
{
    return studio_detail::export_scenario_impl(drill, seed, floor_at,
                                                levels.at ? &levels : nullptr);
}

std::string export_file_name(const StudioDrill& drill)
{
    return studio_detail::export_file_name_impl(drill);
}

StudioDrill import_drill(const DrillFile& drill)
{
    return studio_detail::import_drill_impl(drill);
}

bool is_creator_draft(const nlohmann::json& file)
{
    if (!file.is_object()) {
        return false;
    }
    if (file.contains("drill") && file["drill"].is_object()) {
        return true;
    }
    return file.contains("items") && file["items"].is_array() && file.contains("start")
        && file.contains("round");
}

StudioDrill import_creator_draft(const nlohmann::json& draft)
{
    if (!is_creator_draft(draft)) {
        throw std::runtime_error("not a Creator drill or { item, drill } draft");
    }
    StudioDrill drill = draft.contains("drill") ? draft["drill"] : draft;
    if (!drill.contains("items") || !drill["items"].is_array()) {
        throw std::runtime_error("Creator draft has no items array");
    }
    if (!drill.contains("round") || !drill["round"].is_object()) {
        drill["round"] = nlohmann::json{{"goal", "score"}, {"time", 60},
            {"weapon", "vandal"}};
    }
    if (!drill.contains("start") || !drill["start"].is_object()) {
        drill["start"] = nlohmann::json{{"x", 0}, {"y", 0}, {"z", 8}, {"facing", 0}};
    }
    normalize(drill);
    return drill;
}

nlohmann::json export_creator_draft(const StudioDrill& drill)
{
    nlohmann::json item;
    try {
        const auto exported = studio_detail::export_scenario_impl(drill, 1);
        item = exported.at("item");
    } catch (const std::exception&) {
        // A draft may still have no bots or no buildable blocks; keep the saved
        // draft usable and let the next export raise the real error.
        item = nlohmann::json{{"createTime", drill.value("createTime", std::string())},
            {"description", ""}, {"docBytes", 0}, {"featured", false},
            {"mapId", studio_detail::text(drill, "place", "range") == "range"
                    ? nlohmann::json(nullptr)
                    : nlohmann::json(studio_detail::text(drill, "place", "range"))},
            {"name", studio_detail::text(drill, "name", "My drill")}, {"playCount", 0},
            {"sceneKey", ""}, {"shareCode", ""}, {"sort", 1}, {"status", 1},
            {"type", "basic"}, {"updateTime", std::string()}};
    }
    return nlohmann::json{{"item", item}, {"drill", drill}};
}

} // namespace av::sim
