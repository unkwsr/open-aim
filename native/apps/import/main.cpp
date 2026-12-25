#include "sources.hpp"
#include "skin_plan.hpp"

#include "av/audio/bank.hpp"
#include "av/core/json.hpp"
#include "av/platform/valorant_running.hpp"

#include <fcntl.h>
#include <io.h>
#include <xxhash.h>

#include <cstdio>
#include <memory>
#include <system_error>
#include <vector>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <format>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string_view>

namespace {

namespace assets = av::assets;
namespace fs = std::filesystem;
using av::import::Inputs;
using av::import::Sources;
using nlohmann::json;
using Clock = std::chrono::steady_clock;

struct ImportDeferred {};

bool valid_id(std::string_view id)
{
    return av::import::valid_id(id);
}

fs::path find_data_root()
{
    auto path = fs::current_path();
    while (!fs::is_regular_file(path / "data" / "maps.json")) {
        auto parent = path.parent_path();
        if (parent == path || parent.empty()) {
            throw std::runtime_error("cannot find data/maps.json above the working directory");
        }
        path = std::move(parent);
    }
    return path;
}

fs::path pack_path(const fs::path& root, std::string_view kind, const std::string& id)
{
    if (!valid_id(id)) {
        throw std::runtime_error("invalid asset ID " + id);
    }
    return root / kind / (id + ".pack");
}

json read_report(const fs::path& path)
{
    return fs::is_regular_file(path) ? av::read_json(path) : json::object();
}

void write_report(const fs::path& path, const json& report)
{
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << report.dump(2) << '\n';
    output.close();
    if (!output) {
        throw std::runtime_error("cannot write " + path.string());
    }
}

void describe(json& row, assets::SceneCounts counts, const fs::path& path, std::uint64_t key)
{
    if (!row.contains("source_key") || row["source_key"] != key) {
        row = {{"source_key", key}, {"import_ms", nullptr}};
    }
    row["meshes"] = counts.meshes;
    row["nodes"] = counts.nodes;
    row["primitives"] = counts.primitives;
    row["materials"] = counts.materials;
    row["pack_bytes"] = fs::file_size(path);
}

void import(const Inputs& inputs, const fs::path& path, json* row = nullptr)
{
    const auto start = Clock::now();
    const auto key = inputs.key();
    if (assets::pack_is_current(path, key)) {
        if (row && inputs.glb &&
            (!row->contains("source_key") || row->at("source_key") != key)) {
            describe(*row, inputs.expected_scene_counts(), path, key);
        }
        std::cout << "Cached " << path.filename().string() << std::endl;
        return;
    }

    auto pack = inputs.build(key);
    if (inputs.key() != key) {
        throw std::runtime_error("source changed during import of " + path.filename().string());
    }
    assets::write_pack(path, pack);
    const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    if (row) {
        describe(*row, pack.scene.counts(), path, key);
        (*row)["import_ms"] = elapsed;
        (*row)["verified"] = false;
    }
    std::cout << "Imported " << path.filename().string() << " in "
              << static_cast<std::uint64_t>(elapsed) << " ms" << std::endl;
}

// Puts the effects in <folder> (<id>.vfx.json, <id>.vfx.bin and their pictures) into a finished
// skin pack, so new effects do not need the raw model and clips again.
void add_effects(const Sources& sources, const fs::path& source, const fs::path& folder,
                 const std::string& id, const fs::path& target, bool keep_pictures)
{
    auto pack = assets::read_skin_pack(source);
    // Pictures the effects share with the pack (the sight frame's) need not be in the folder again. The effects' own
    // pictures must be, or a missing one would go unnoticed, unless the caller only changes part of them (knives).
    const auto own_picture = [&](const std::string& name) {
        return name.starts_with("aim-viewmodel/" + id + "-fx-");
    };
    std::set<std::string> known;
    for (const auto& image : pack.images) {
        if (keep_pictures || !own_picture(image.name)) known.insert(image.name);
    }
    const auto inputs = sources.effects(folder, id, known);
    auto extra = inputs.build(inputs.key());
    // What the new description still uses and the folder does not bring stays.
    std::string used;
    if (keep_pictures) {
        std::ifstream input(folder / (id + ".vfx.json"), std::ios::binary);
        used.assign(std::istreambuf_iterator<char>(input), {});
    }
    const auto kept = [&](const std::string& name) {
        return keep_pictures && used.find('"' + fs::path(name).filename().string() + '"') != std::string::npos &&
            std::ranges::none_of(extra.images, [&](const auto& image) { return image.name == name; });
    };
    const auto old = [&](const auto& entry) {
        return entry.name.starts_with("aim-viewmodel/" + id + ".vfx.") ||
            (own_picture(entry.name) && !kept(entry.name)) ||
            // A picture made again under its old name (kill effects): readers take the first one they find.
            std::ranges::any_of(extra.images, [&](const auto& image) { return image.name == entry.name; });
    };
    std::erase_if(pack.blobs, old);
    std::erase_if(pack.images, old);
    std::ranges::move(extra.blobs, std::back_inserter(pack.blobs));
    std::ranges::move(extra.images, std::back_inserter(pack.images));
    pack.source_key ^= inputs.key();
    fs::create_directories(target.parent_path());
    assets::write_pack(target, pack);
}

// The model description and effects of a finished skin pack as files, for rebuilding only its effects.
void effect_files(const fs::path& source, const fs::path& folder, const std::string& id)
{
    const auto pack = assets::read_skin_pack(source);
    fs::create_directories(folder);
    bool found = false;
    for (const auto* extension : {".json", ".vfx.json", ".vfx.bin"}) {
        const auto name = "aim-viewmodel/" + id + extension;
        const auto blob = std::ranges::find(pack.blobs, name, &assets::PackedBlob::name);
        if (blob == pack.blobs.end()) continue;
        found = true;
        std::ofstream output(folder / (id + extension), std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char*>(blob->bytes.data()),
                     static_cast<std::streamsize>(blob->bytes.size()));
        output.close();
        if (!output) throw std::runtime_error("cannot write " + (folder / (id + extension)).string());
    }
    if (!found) throw std::runtime_error(source.string() + " holds no " + id);
}

std::set<std::string> pack_ids(const fs::path& folder)
{
    std::set<std::string> ids;
    if (fs::is_directory(folder)) {
        for (const auto& file : fs::directory_iterator(folder)) {
            if (file.is_regular_file() && file.path().extension() == ".pack") {
                ids.insert(file.path().stem().string());
            }
        }
    }
    return ids;
}

void verify(const Inputs& inputs, const fs::path& path, json* row = nullptr)
{
    const auto pack = assets::read_pack(path);
    if (pack.source_key != inputs.key()) {
        throw std::runtime_error(path.string() + ": source hash changed");
    }
    if (inputs.glb) {
        const auto counts = pack.scene.counts();
        if (counts != inputs.expected_scene_counts()) {
            throw std::runtime_error(path.string() + ": scene counts differ from the import sources");
        }
        describe(*row, counts, path, pack.source_key);
        (*row)["verified"] = true;
    }

    for (const auto& file : inputs.files) {
        const auto name_matches = [&](const auto& entry) { return entry.name == file.name; };
        const bool present = file.usage ? std::ranges::any_of(pack.images, name_matches)
                                        : std::ranges::any_of(pack.blobs, name_matches);
        if (!present) {
            throw std::runtime_error(path.string() + ": missing pack entry " + file.name);
        }
    }
    for (const auto& blob : inputs.generated) {
        const auto entry = std::ranges::find(pack.blobs, blob.name, &assets::PackedBlob::name);
        if (entry == pack.blobs.end() || entry->bytes != blob.bytes) {
            throw std::runtime_error(path.string() + ": generated entry differs " + blob.name);
        }
    }
    std::cout << "Verified " << path.filename().string() << std::endl;
}

void require_id(const std::string& id)
{
    if (!valid_id(id)) {
        throw std::runtime_error("invalid asset ID " + id);
    }
}

void import_sights(const fs::path& packs, const Sources& sources, const auto& checkpoint)
{
    std::size_t imported = 0;
    for (const auto& id : sources.sights()) {
        checkpoint();
        require_id(id);
        import(sources.sight(id), pack_path(packs, "sights", id));
        ++imported;
    }
    std::cout << "Sight packs: " << imported << " processed\n";
}

void import_buddies(const fs::path& packs, const Sources& sources, const auto& checkpoint)
{
    std::size_t imported = 0;
    for (const auto& id : sources.buddies()) {
        checkpoint();
        require_id(id);
        import(sources.buddy(id), pack_path(packs, "buddies", id));
        ++imported;
    }
    std::cout << "Buddy packs: " << imported << " processed\n";
}

void import_audio(const fs::path& root, const fs::path& packs, const auto& checkpoint)
{
    const av::audio::Bank bank(root);
    auto references = bank.references();
    references.push_back("aim-audio/arcane/manifest.json");
    references.push_back("aim-audio/primordium-vandal/timelines.json");
    for (const auto& manifest : av::audio::Bank::melee_manifests()) {
        references.push_back(manifest);
    }
    unsigned copied = 0;
    for (const auto& reference : references) {
        checkpoint();
        const fs::path relative(reference);
        if (relative.has_root_path() || relative != relative.lexically_normal() ||
            (*relative.begin() != "media" && *relative.begin() != "aim-audio")) {
            throw std::runtime_error("Invalid audio reference: " + reference);
        }
        const auto source = bank.resolve(reference);
        if (!source) {
            std::cout << "Audio source unavailable: " << reference << '\n';
            continue;
        }
        const auto destination = packs / "audio" / relative;
        fs::create_directories(destination.parent_path());
        if ((reference.starts_with("aim-audio/jett/") ||
             reference.starts_with("aim-audio/neon/")) && fs::exists(destination)) {
            continue;
        }
        if (*source == destination) {
            continue;
        }
        if (fs::is_regular_file(destination) &&
            fs::file_size(*source) == fs::file_size(destination) &&
            assets::read_asset_bytes(*source) == assets::read_asset_bytes(destination)) {
            continue;
        }
        const bool ability = reference.starts_with("aim-audio/jett/") ||
                             reference.starts_with("aim-audio/neon/");
        if (fs::copy_file(*source, destination, ability ? fs::copy_options::skip_existing
                                                       : fs::copy_options::overwrite_existing)) {
            ++copied;
        }
    }
    std::cout << "Imported " << copied << " audio files\n";
}

void import_cloudburst(const fs::path& root, const fs::path& packs)
{
    const av::audio::Bank bank(root);
    const auto layers = av::FileLayers::from_content(root);
    for (const auto* name : {"equip-smoke", "smoke-throw", "smoke-flight", "smoke-form", "smoke-loop"}) {
        const std::string path = std::string("aim-audio/jett/") + name + ".wav";
        const auto destination = packs / "audio" / path;
        if (fs::exists(destination)) continue;
        const auto source = bank.resolve(path);
        if (!source) throw std::runtime_error("Missing Cloudburst audio: " + path);
        fs::create_directories(destination.parent_path());
        fs::copy_file(*source, destination, fs::copy_options::skip_existing);
    }
    for (const auto* name : {"puff", "wind"}) {
        const std::string path = std::string("local/jett-smoke/") + name + ".png";
        const auto destination = packs / "effects" / path;
        if (fs::exists(destination)) continue;
        const auto source = layers.resolve(path);
        if (!source) throw std::runtime_error("Missing Cloudburst texture: " + path);
        fs::create_directories(destination.parent_path());
        fs::copy_file(*source, destination, fs::copy_options::skip_existing);
    }
}

bool import_registry_skins(const fs::path& root, const fs::path& packs, const Sources& sources,
                           const auto& checkpoint)
{
    const auto plan = av::import::plan_registry_skins(root, packs);
    std::size_t imported = 0;
    std::size_t skipped = 0;
    for (const auto& family : plan.families) {
        for (const auto& variant : family.variants) {
            checkpoint();
            require_id(variant.id);
            if (!variant.sources_available) {
                if (variant.pack_exists) {
                    ++imported;
                    std::cout << "Skin pack ready: " << variant.id << '\n';
                } else {
                    ++skipped;
                    std::cout << "Skin sources unavailable: " << variant.id << '\n';
                }
                continue;
            }
            import(sources.viewmodel(variant.id), pack_path(packs, "viewmodels", variant.id));
            if (sources.has_skin3p(variant.id)) {
                import(sources.skin3p(variant.id),
                       pack_path(packs, "agents", "weapon-" + variant.id));
            }
            ++imported;
        }
    }
    std::cout << "Registry skins: " << imported << " processed, " << skipped << " unavailable\n";
    return imported > 0;
}

// small-packs-v1: --shrink <out folder> <level> <pack...>: the packs again, as small as they get without changing a
// byte of what is in them (assets::shrink_pack). The first pack is the base of the others, so give the colors and
// levels of one skin together, or one pack. Prints "<name> <size before> <size after>" for each.
int shrink(int argc, char** argv)
{
    const fs::path out(argv[2]);
    const int level = std::stoi(argv[3]);
    fs::create_directories(out);
    fs::path base;
    av::assets::ShrinkCache cache;
    int failed = 0;
    for (int i = 4; i < argc; ++i) {
        const fs::path from(argv[i]);
        const auto to = out / from.filename();
        try {
            const auto before = fs::file_size(from), after = assets::shrink_pack(from, to, base, level, &cache);
            if (base.empty()) base = to;
            std::cout << from.filename().string() << ' ' << before << ' ' << after << std::endl;
        } catch (const std::exception& error) {
            ++failed;
            std::cerr << "FAILED " << from.filename().string() << ": " << error.what() << std::endl;
        }
    }
    return failed ? 1 : 0;
}

// shrink-as-v1: --shrink-as <out folder> <level> <pack>=<id>...: like --shrink, but each pack is written under <id>, its
// own names renamed: the files aim-viewmodel/<stem>.* and <stem>-*, and every "<stem>" in its json (skin.id, picture
// names), so a skin keeps the id the engine's built-in rules and the saved choices use. The first pack is the base.
void rename_pack(av::assets::Pack& pack, const std::string& from, const std::string& to)
{
    const auto rename = [&](std::string& name) {
        const auto prefix = std::string("aim-viewmodel/") + from;
        if (name.starts_with(prefix) && name.size() > prefix.size() &&
            (name[prefix.size()] == '.' || name[prefix.size()] == '-'))
            name = "aim-viewmodel/" + to + name.substr(prefix.size());
    };
    for (auto& blob : pack.blobs) {
        rename(blob.name);
        if (!blob.name.ends_with(".json")) continue;
        std::string text(reinterpret_cast<const char*>(blob.bytes.data()), blob.bytes.size());
        std::string out;
        out.reserve(text.size());
        for (std::size_t at = 0; at < text.size();) {
            const bool opens = at > 0 && (text[at - 1] == '"' || text[at - 1] == '/');
            const auto end = at + from.size();
            if (opens && text.compare(at, from.size(), from) == 0 && end < text.size() &&
                (text[end] == '"' || text[end] == '.' || text[end] == '-')) {
                out += to;
                at = end;
            } else {
                out += text[at++];
            }
        }
        blob.bytes.assign(reinterpret_cast<const std::byte*>(out.data()),
                          reinterpret_cast<const std::byte*>(out.data()) + out.size());
    }
    for (auto& image : pack.images) rename(image.name);
}

int shrink_as(int argc, char** argv)
{
    const fs::path out(argv[2]);
    const int level = std::stoi(argv[3]);
    fs::create_directories(out);
    fs::path base;
    av::assets::ShrinkCache cache;
    int failed = 0;
    for (int i = 4; i < argc; ++i) {
        const std::string arg(argv[i]);
        const auto eq = arg.rfind('=');
        if (eq == std::string::npos || eq + 1 == arg.size()) {
            ++failed;
            std::cerr << "FAILED " << arg << ": expected <pack>=<id>" << std::endl;
            continue;
        }
        const fs::path from(arg.substr(0, eq));
        const auto id = arg.substr(eq + 1);
        const auto to = out / (id + ".pack");
        auto plain = out / (id + ".plain");
        try {
            auto pack = av::assets::read_pack(from);
            rename_pack(pack, from.stem().string(), id);
            av::assets::write_pack(plain, pack);
            const auto after = av::assets::shrink_pack(plain, to, base, level, &cache);
            if (base.empty()) base = to;
            std::cout << from.filename().string() << " -> " << to.filename().string() << ' ' << after << std::endl;
        } catch (const std::exception& error) {
            ++failed;
            std::cerr << "FAILED " << arg << ": " << error.what() << std::endl;
        }
        std::error_code ignored;
        fs::remove(plain, ignored);
    }
    return failed ? 1 : 0;
}

// --hash: the XXH3 of what comes in, as 16 hexadecimal digits.
int hash_input()
{
    if (_setmode(_fileno(stdin), _O_BINARY) == -1) throw std::runtime_error("cannot read the input as bytes");
    const std::unique_ptr<XXH3_state_t, decltype(&XXH3_freeState)> state{XXH3_createState(), &XXH3_freeState};
    if (!state || XXH3_64bits_reset(state.get()) == XXH_ERROR) throw std::runtime_error("cannot start the hash");
    std::vector<char> part(1U << 20U);
    for (std::size_t n = 0; (n = std::fread(part.data(), 1, part.size(), stdin)) > 0;)
        XXH3_64bits_update(state.get(), part.data(), n);
    if (std::ferror(stdin)) throw std::runtime_error("the input broke off");
    std::cout << std::format("{:016x}", XXH3_64bits_digest(state.get()));
    return 0;
}

int run(int argc, char** argv)
{
    const std::string_view command = argc > 1 ? argv[1] : "";
    if (command == "--hash" && argc == 2) return hash_input();
    if (command == "--shrink" && argc > 4) return shrink(argc, argv);
    if (command == "--shrink-as" && argc > 4) return shrink_as(argc, argv);
    const bool defer = (command == "--all" || command == "--skins") && argc == 3 &&
        std::string_view(argv[2]) == "--defer-for-valorant";
    auto next_scan = Clock::time_point::min();
    const auto checkpoint = [&] {
        const auto now = Clock::now();
        if (defer && now >= next_scan) {
            if (av::valorant_running()) throw ImportDeferred{};
            next_scan = now + std::chrono::milliseconds(250);
        }
    };
    const bool takes_id = command == "--map" || command == "--viewmodel" || command == "--agent" ||
        command == "--finisher";
    const bool takes_dir = command == "--agent-rig";
    if (command == "--add-effects" &&
        (argc == 6 || (argc == 7 && std::string_view(argv[6]) == "--keep-pictures"))) {
        require_id(argv[4]);
        add_effects(Sources(find_data_root()), argv[2], argv[3], argv[4], argv[5], argc == 7);
        return 0;
    }
    if (command == "--effect-files" && argc == 5) {
        require_id(argv[4]);
        effect_files(argv[2], argv[3], argv[4]);
        return 0;
    }
    if ((!takes_id && !takes_dir && command != "--all" && command != "--agents" &&
            command != "--verify" && command != "--audio" && command != "--skins" &&
            command != "--sights" && command != "--buddies" && command != "--finishers" && command != "--cloudburst") ||
        (!defer && argc != ((takes_id || takes_dir) ? 3 : 2) && !(takes_dir && argc == 4))) {
        std::cerr << "Usage: aimval_import --all | --map <id> | --viewmodel <id> | "
                     "--skins | --sights | --buddies | --finishers | --finisher <id> | --agents | --agent <id> | "
                     "--agent-rig <dir> [id] | --audio | --cloudburst | --verify | "
                     "--add-effects <skin pack> <folder> <id> <new pack> [--keep-pictures] | "
                     "--effect-files <skin pack> <folder> <id>\n";
        return 2;
    }

    checkpoint();
    const auto root = find_data_root();
    const auto packs = av::pack_root(root);
    const Sources sources(root);
    if (command == "--sights") {
        import_sights(packs, sources, checkpoint);
        return 0;
    }
    if (command == "--buddies") {
        import_buddies(packs, sources, checkpoint);
        return 0;
    }
    if (command == "--finishers" || command == "--finisher") {
        const auto ids = command == "--finisher" ? std::set<std::string>{argv[2]} : sources.finishers();
        for (const auto& id : ids) {
            checkpoint();
            require_id(id);
            import(sources.finisher(id), pack_path(packs, "finishers", id));
        }
        std::cout << "Finisher packs: " << ids.size() << " processed\n";
        return 0;
    }
    if (command == "--cloudburst") {
        import_cloudburst(root, packs);
        return 0;
    }
    if (command == "--audio") {
        import_audio(root, packs, checkpoint);
        return 0;
    }
    if (command == "--agent-rig") {
        const fs::path folder(argv[2]);
        const std::string id = argc > 3 ? argv[3] : "kayo";
        require_id(id);
        if (id == "rig" || id == "default" || id.starts_with("weapon-")) {
            throw std::runtime_error("--agent-rig cannot replace the shared pack " + id);
        }
        import(sources.staged_agent(folder), pack_path(root / "assets-local/content", "agents", id));
        return 0;
    }
    if (command == "--skins") {
        if (import_registry_skins(root, packs, sources, checkpoint)) {
            import_sights(packs, sources, checkpoint);
            import_buddies(packs, sources, checkpoint);
            import_audio(root, packs, checkpoint);
        }
        return 0;
    }
    if (command == "--agent" || command == "--agents" || command == "--all") {
        if (command == "--agent") {
            require_id(argv[2]);
        }
        const auto ids = command == "--agent" ? std::set<std::string>{"default", "rig", argv[2]}
                                                : sources.agents();
        if (command == "--agents" && ids.empty()) {
            throw std::runtime_error("Agent bundle is missing; check AIMVAL_UPSTREAM");
        }
        for (const auto& id : ids) {
            checkpoint();
            require_id(id);
            import(sources.agent(id), pack_path(packs, "agents", id));
        }
        if (command != "--all") {
            return 0;
        }
    }
    if (command == "--viewmodel") {
        const std::string id(argv[2]);
        require_id(id);
        import(sources.viewmodel(id), pack_path(packs, "viewmodels", id));
        import_sights(packs, sources, checkpoint);
        import_buddies(packs, sources, checkpoint);
        return 0;
    }

    const auto stats_path = packs == root / "content"
        ? root / "build" / "validation" / "m2-import.json"
        : packs / "import-report.json";
    auto report = read_report(stats_path);
    report["pack_version"] = assets::pack_version;
    auto& maps = report["maps"];

    if (command == "--map") {
        const std::string id(argv[2]);
        require_id(id);
        import(sources.map(id), pack_path(packs, "maps", id), &maps[id]);
    } else if (command == "--all") {
        import_audio(root, packs, checkpoint);
        import_cloudburst(root, packs);
        const auto viewmodel_catalog = root / "data" / "viewmodels.json";
        const auto viewmodels = fs::is_regular_file(viewmodel_catalog)
            ? av::read_json(viewmodel_catalog).get<std::set<std::string>>()
            : sources.viewmodels();
        if (viewmodels.empty()) {
            throw std::runtime_error("viewmodel catalog is empty");
        }
        for (const auto& id : viewmodels) {
            checkpoint();
            require_id(id);
            import(sources.viewmodel(id), pack_path(packs, "viewmodels", id));
        }
        (void)import_registry_skins(root, packs, sources, checkpoint);
        import_sights(packs, sources, checkpoint);
        import_buddies(packs, sources, checkpoint);
        const auto catalog = av::read_json(root / "data" / "maps.json");
        for (const auto& [id, map] : catalog.at("maps").items()) {
            checkpoint();
            require_id(id);
            import(sources.map(id), pack_path(packs, "maps", id), &maps[id]);
        }
    } else {
        const auto map_ids = pack_ids(packs / "maps");
        const auto model_ids = pack_ids(packs / "viewmodels");
        const auto agent_ids = pack_ids(packs / "agents");
        const auto sight_ids = pack_ids(packs / "sights");
        if (map_ids.empty() && model_ids.empty() && agent_ids.empty() &&
            sight_ids.empty()) {
            throw std::runtime_error("no packs to verify, run aimval_import --all");
        }
        for (const auto& id : map_ids) {
            require_id(id);
            verify(sources.map(id), pack_path(packs, "maps", id), &maps[id]);
        }
        for (const auto& id : model_ids) {
            require_id(id);
            verify(sources.viewmodel(id), pack_path(packs, "viewmodels", id));
        }
        const auto upstream_agents = sources.agents();
        for (const auto& id : agent_ids) {
            require_id(id);
            if (id == "hush" && !upstream_agents.contains(id)) {
                continue; // Extracted on this PC with --agent-rig; upstream has no source for it.
            }
            const auto skin = id.starts_with("weapon-") ? id.substr(7) : std::string{};
            if (!skin.empty() && sources.has_skin3p(skin)) {
                verify(sources.skin3p(skin), pack_path(packs, "agents", id));
            } else {
                verify(sources.agent(id), pack_path(packs, "agents", id));
            }
        }
        for (const auto& id : sight_ids) {
            require_id(id);
            verify(sources.sight(id), pack_path(packs, "sights", id));
        }
        std::cout << "Verified " << map_ids.size() << " maps and " << model_ids.size()
                  << " viewmodels and " << agent_ids.size() << " agent packs and "
                  << sight_ids.size() << " sight packs\n";
    }
    checkpoint();
    write_report(stats_path, report);
    return 0;
}

}

int main(int argc, char** argv)
{
    try {
        // Background mode also limits the disk to a trickle. A long conversion with the game closed may turn it off.
        if (!std::getenv("AIMVAL_IMPORT_FULL_SPEED") &&
            !SetPriorityClass(GetCurrentProcess(), PROCESS_MODE_BACKGROUND_BEGIN)) {
            throw std::system_error(GetLastError(), std::system_category(),
                                    "Set import background mode");
        }
        return run(argc, argv);
    } catch (const ImportDeferred&) {
        std::cerr << "Content import deferred while VALORANT is running.\n";
        return av::valorant_import_deferred;
    } catch (const std::exception& error) {
        std::cerr << "aimval_import: " << error.what() << '\n';
        return 1;
    }
}
