#pragma once
#include "av/core/custom_skins.hpp"
#include "av/core/json.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace av::custom_skins {
inline std::string shader_text(const std::filesystem::path& path)
{
    const auto n = std::filesystem::file_size(path);
    if (!n || n > 262144) throw std::runtime_error("invalid skin shader size");
    std::string text(static_cast<std::size_t>(n), '\0');
    std::ifstream in(path, std::ios::binary);
    if (!in.read(text.data(), text.size()) || text.find('\0') != text.npos)
        throw std::runtime_error("invalid skin shader");
    return text;
}
inline void insert_shader(std::string& text, const char* marker, const std::string& source)
{
    text.replace(text.find(marker), std::char_traits<char>::length(marker), source + "\n");
}

// Data-only animation controller. No per-frame file access or script execution.
struct Controller {
    enum Mask : unsigned { beat = 1, after = 2, idle = 4, inspect = 8, opaque = 16 };
    std::array<unsigned,256> mask{};
    unsigned milestone{5}, step{1}, cap{10}, layers{}, sight{};
    float pulseDecay{1.6f}, fireDecay{9.f}, duration{1.f}, delay{};
    std::string event{"inspect"};
    std::vector<std::pair<std::string,unsigned>> sheets;
    std::vector<unsigned char> intro, loop;
    double start{}, loopStart{}, period{}, offset{}, fps{}, end{};
    std::string program;
    void load(const Skin& skin, const char* base) {
        const auto config = read_json(skin.asset("effects/controller.json"));
        const auto& m = config.at("material");
        layers = std::clamp(m.value("layers", 255u), 1u, 255u);
        milestone = std::max(1u, m.value("milestone", 5u));
        step = std::max(1u, m.value("progressStep", 1u));
        cap = m.value("progressCap", 10u);
        pulseDecay = m.value("pulseDecay", 1.6f);
        fireDecay = m.value("fireDecay", 9.f);
        sight = m.value("sightLayer", 0u);
        event = m.value("event", "inspect");
        duration = std::max(.001f, m.value("duration", 1.f));
        delay = m.value("delay", 0.f);
        auto read_mask = [&](const char* key, unsigned bit) {
            for (auto i : m.value(key, std::vector<unsigned>{})) mask.at(i) |= bit;
        };
        read_mask("beatLayers",beat); read_mask("afterKill",after); read_mask("idleLayers",idle);
        read_mask("inspectLayers",inspect); read_mask("opaqueSheets",opaque);
        if (m.contains("sheets")) {
            for (auto key : {"core","spark","idle","inspect","panel","halo"}) {
                if (!m.at("sheets").contains(key)) continue;
                const auto index = m.at("sheets").at(key).get<unsigned>();
                if (index >= mask.size()) throw std::runtime_error("invalid layer");
                sheets.emplace_back(key,index);
            }
        }
        if (config.contains("beat")) {
            const auto& b = config.at("beat");
            intro = b.at("intro").get<std::vector<unsigned char>>();
            loop = b.at("loop").get<std::vector<unsigned char>>();
            start=b.at("start"); loopStart=b.at("loopStart"); period=b.at("duration");
            offset=b.at("offset"); fps=b.at("fps"); end=b.at("end");
            if (intro.empty() || loop.size()<2 || !(fps>0 && loopStart>start &&
                period > (loop.size()-1)/fps && end>loopStart)) throw std::runtime_error("invalid pulse track");
        }
        program=base;
        if (skin.has('x')) {
            insert_shader(program,"// @folder_vertex", "if (skinState.x > 0.) {\n" +
                shader_text(skin.asset("effects/vertex.hlsl")) + "\n}");
        }
        insert_shader(program,"// @folder_surface","#define SKIN_SURFACE\n" + shader_text(skin.asset("effects/surface.hlsl")));
    }
    float sample(double elapsed) const {
        if (loop.empty() || !(elapsed >= start && elapsed < end)) return 0.f;
        auto pulse = [&](double position) {
            double t = std::fmod(position - offset, period);
            if (t < 0.) t += period;
            const auto last=loop.size()-1;
            if (t>=last/fps) return std::lerp(loop[last]/255.f,loop[0]/255.f,
                static_cast<float>((t-last/fps)/(period-last/fps)));
            const double x=t*fps;
            const auto i=std::min(static_cast<std::size_t>(x),last-1);
            return std::lerp(loop[i]/255.f,loop[i+1]/255.f,static_cast<float>(x-i));
        };
        if (elapsed>=loopStart) return pulse(elapsed-loopStart);
        const double x=(elapsed-start)*intro.size()/(loopStart-start);
        const auto i=std::min(static_cast<std::size_t>(x),intro.size()-1);
        return std::lerp(intro[i]/255.f,i+1<intro.size()?intro[i+1]/255.f:pulse(0.),static_cast<float>(x-i));
    }
};
}
