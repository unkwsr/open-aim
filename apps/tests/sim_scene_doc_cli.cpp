#include "av/core/json.hpp"
#include "av/sim/scene_doc.hpp"
#include "av/sim/studio.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

// Small CLI over the scene doc loader, used by tools/drills/summary.mjs.
//   aimval_drills --summary <scenarios dir>
//   aimval_drills --dump <drill file>...

namespace {

namespace fs = std::filesystem;

int usage()
{
    std::cerr << "usage: aimval_drills --summary <scenarios dir>\n"
                 "       aimval_drills --dump <drill file>...\n"
                 "       aimval_drills --studio-compile <creator drill json>\n"
                 "       aimval_drills --studio-export <creator drill json> <out json>\n"
                 "       aimval_drills --studio-draft <creator drill json> <out json>\n"
                 "       aimval_drills --studio-import <scenario or draft json> <out drill json>\n";
    return 2;
}

std::vector<fs::path> drill_files(const fs::path& directory)
{
    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(directory)) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

} // namespace

int main(int argc, char** argv)
{
    std::vector<std::string> arguments(argv + 1, argv + argc);
    if (arguments.size() < 2) {
        return usage();
    }
    const std::string mode = arguments.front();
    nlohmann::json output;
    try {
        if (mode == "--summary") {
            const fs::path directory = arguments[1];
            if (!fs::is_directory(directory)) {
                std::cerr << "not a directory: " << directory.string() << '\n';
                return 1;
            }
            output = nlohmann::json::array();
            for (const auto& file : drill_files(directory)) {
                const auto drill = av::sim::load_drill(file);
                output.push_back(av::sim::summary_json(drill));
            }
        } else if (mode == "--dump") {
            output = nlohmann::json::array();
            for (std::size_t i = 1; i < arguments.size(); ++i) {
                const auto drill = av::sim::load_drill(arguments[i]);
                output.push_back(av::sim::to_json(drill));
            }
        } else if (mode == "--studio-compile" && arguments.size() == 2) {
            const auto drill = av::read_json(arguments[1]);
            output = av::sim::to_json(av::sim::compile(drill).doc);
        } else if (mode == "--studio-export" && arguments.size() == 3) {
            const auto drill = av::read_json(arguments[1]);
            const auto exported = av::sim::export_scenario(drill);
            std::ofstream file(arguments[2], std::ios::binary | std::ios::trunc);
            file << exported.dump(1);
            if (!file) {
                throw std::runtime_error("cannot write " + arguments[2]);
            }
            output = exported;
        } else if (mode == "--studio-import" && arguments.size() == 3) {
            const auto file = av::read_json(arguments[1]);
            av::sim::StudioDrill drill;
            if (av::sim::is_creator_draft(file)) {
                drill = av::sim::import_creator_draft(file);
            } else {
                drill = av::sim::import_drill(av::sim::load_drill(arguments[1]));
            }
            std::ofstream out(arguments[2], std::ios::binary | std::ios::trunc);
            out << drill.dump(1);
            if (!out) {
                throw std::runtime_error("cannot write " + arguments[2]);
            }
            output = drill;
        } else if (mode == "--studio-draft" && arguments.size() == 3) {
            const auto drill = av::read_json(arguments[1]);
            const auto draft = av::sim::export_creator_draft(drill);
            std::ofstream out(arguments[2], std::ios::binary | std::ios::trunc);
            out << draft.dump(1);
            if (!out) {
                throw std::runtime_error("cannot write " + arguments[2]);
            }
            output = draft;
        } else {
            return usage();
        }
    } catch (const av::sim::SceneDocError& error) {
        std::cerr << error.what() << '\n';
        return 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    std::cout << output.dump(2) << '\n';
    return 0;
}
