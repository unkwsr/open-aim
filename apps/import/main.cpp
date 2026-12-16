#include "sources.hpp"
#include "skin_plan.hpp"

#include "av/audio/bank.hpp"
#include "av/core/json.hpp"
#include "av/platform/valorant_running.hpp"

#include <system_error>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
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

int run(int argc, char** argv)
{
    const std::string_view command = argc > 1 ? argv[1] : "";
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
    const bool takes_id = command == "--map" || command == "--viewmodel" || command == "--agent";
    const bool takes_dir = command == "--agent-rig";
    if ((!takes_id && !takes_dir && command != "--all" && command != "--agents" &&
            command != "--verify" && command != "--audio" && command != "--skins" &&
            command != "--sights" && command != "--buddies" && command != "--cloudburst") ||
        (!defer && argc != ((takes_id || takes_dir) ? 3 : 2))) {
        std::cerr << "Usage: aimval_import --all | --map <id> | --viewmodel <id> | "
                     "--skins | --sights | --buddies | --agents | --agent <id> | --agent-rig <dir> | "
                     "--audio | --cloudburst | --verify\n";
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
        import(sources.staged_agent(folder), pack_path(root / "assets-local/content", "agents", "kayo"));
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
        for (const auto& id : agent_ids) {
            require_id(id);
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
        if (!SetPriorityClass(GetCurrentProcess(), PROCESS_MODE_BACKGROUND_BEGIN)) {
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
