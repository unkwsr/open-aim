#include "drill_runtime.hpp"

#include <algorithm>
#include <glm/geometric.hpp>

namespace av::sim::drill_detail {
namespace {

// port: app/site/next/js/CnrSARj_.js (beautified 764-785) @f74986c
double sample(std::span<const std::array<double, 2>> curve, double t)
{
    const auto next = std::ranges::find_if(curve, [t](const auto& key) { return key[0] >= t; });
    if (next == curve.begin()) {
        return next->at(1);
    }
    if (next == curve.end()) {
        return curve.back()[1];
    }
    const auto& old = *(next - 1);
    return old[1] + (((*next)[1] - old[1]) * (t - old[0])) / ((*next)[0] - old[0]);
}

// port: app/site/next/js/CnrSARj_.js (beautified 689-713) @f74986c
bool crosses_smoke(Vec3 from, Vec3 to, Vec3 center, double radius)
{
    const auto start = from - center;
    const auto finish = to - center;
    const double squared = radius * radius;
    const bool insideStart = glm::dot(start, start) <= squared;
    const bool insideFinish = glm::dot(finish, finish) <= squared;
    if (insideStart != insideFinish) {
        return true;
    }
    const auto delta = finish - start;
    const double length = glm::dot(delta, delta);
    if (insideStart || length < 1e-12) {
        return false;
    }
    const double along = std::clamp(-glm::dot(start, delta) / length, 0.0, 1.0);
    const auto nearest = start + delta * along;
    return glm::dot(nearest, nearest) <= squared;
}

bool crosses_cylinder(Vec3 from, Vec3 to, Vec3 base, double radius, double height)
{
    if (height <= 0.01 || radius <= 0.01) {
        return false;
    }
    const double sx = from.x - base.x, sz = from.z - base.z;
    const double fx = to.x - base.x, fz = to.z - base.z;
    const double dx = fx - sx, dz = fz - sz;
    const double dy = to.y - from.y;
    const double a = dx * dx + dz * dz;
    const double b = 2.0 * (sx * dx + sz * dz);
    const double c = sx * sx + sz * sz - radius * radius;
    if (a < 1e-12) {
        return false;
    }
    const double disc = b * b - 4.0 * a * c;
    if (disc < 0.0) {
        return false;
    }
    const double sq = std::sqrt(disc);
    for (const double t : {(-b - sq) / (2.0 * a), (-b + sq) / (2.0 * a)}) {
        if (t >= 0.0 && t <= 1.0) {
            const double y = from.y + dy * t;
            if (y >= base.y && y <= base.y + height) {
                return true;
            }
        }
    }
    return false;
}

// port: app/site/next/js/CnrSARj_.js (beautified 1829-1851) @f74986c
double prop_scale(const PropSmoke& smoke, std::int64_t tick)
{
    const auto& spec = smoke.spec;
    const auto age = tick - smoke.bornTick;
    if (age < 0) {
        return 0;
    }
    const auto expand = [&] {
        return age < spec.expandTicks
            ? sample(spec.expandCurve, double(age) / double(spec.expandTicks)) : 1.0;
    };
    if (spec.contractInTelegraph) {
        if (age >= spec.lifeTicks) {
            return 0;
        }
        double scale = expand();
        const auto fading = age - (spec.lifeTicks - spec.telegraphTicks);
        if (fading > 0) {
            scale *= sample(spec.contractCurve, double(fading) / double(spec.telegraphTicks));
        }
        return scale;
    }
    if (age < spec.expandTicks) {
        return expand();
    }
    if (age < spec.lifeTicks) {
        return 1;
    }
    const auto over = age - spec.lifeTicks;
    return over < spec.contractTicks
        ? sample(spec.contractCurve, double(over) / double(spec.contractTicks)) : 0;
}

}

// port: app/site/next/js/CnrSARj_.js (beautified 1806-1828) @f74986c
std::vector<PropSmoke> make_prop_smokes(const SceneDoc& doc, const nlohmann::json& rules)
{
    std::vector<PropSmoke> smokes;
    const auto props = doc.extras.find("props");
    if (props == doc.extras.end() || !props->is_array()) {
        return smokes;
    }
    const auto& table = rules.at("propSmoke");
    const auto ticks = [](double seconds) { return std::llround(seconds * tick_rate); };
    for (const auto& prop : *props) {
        if (prop.value("kind", std::string()) != "smoke") {
            continue;
        }
        if (smokes.size() >= table.at("max").get<std::size_t>()) {
            break;
        }
        const auto agent = prop.at("agent").get<std::string>();
        const auto found = table.at("agents").find(agent);
        if (found == table.at("agents").end()) {
            throw std::runtime_error("Smoke prop agent \"" + agent + "\" is not ported");
        }
        const auto& data = *found;
        const double life = prop.value("life", 0.0) > 0
            ? std::min(table.at("maxLife").get<double>(), prop.at("life").get<double>())
            : data.at("life").get<double>();
        PropSmoke smoke;
        const auto& at = prop.at("position");
        smoke.position = {at.at("x"), at.at("y").get<double>() + data.at("lift").get<double>(),
                          at.at("z")};
        smoke.bornTick = ticks(std::max(0.0, prop.at("at").get<double>()))
            + ticks(data.at("delay"));
        smoke.spec = {ticks(data.at("expand")), ticks(life), ticks(data.at("contract")),
                      ticks(data.at("telegraph")), data.at("radius"),
                      data.value("contractInTelegraph", false), data.at("expandCurve"),
                      data.at("contractCurve"), data.value("cylinder", false),
                      data.value("height", 0.0)};
        smokes.push_back(std::move(smoke));
    }
    return smokes;
}

// port: app/site/next/js/CnrSARj_.js (beautified 656-660, 1046-1055, 9788-9794) @f74986c
bool smoke_blocks(Vec3 from, Vec3 to, const Frame& frame)
{
    const auto& s = frame.settings;
    const auto expandTicks = std::llround(s.smokeExpansion / tick_seconds);
    const auto lifeTicks = std::llround(s.smokeLife / tick_seconds);
    const auto fadeTicks = std::llround(s.smokeFade / tick_seconds);
    for (const auto& actor : frame.actors) {
        for (const auto& smoke : actor.smokes) {
            const auto age = frame.tick - smoke.tick;
            if (smoke.tick < 0 || age >= lifeTicks) {
                continue;
            }
            double scale = age < expandTicks ? sample(s.growCurve, double(age) / expandTicks) : 1;
            if (age > lifeTicks - fadeTicks) {
                scale *= sample(s.fadeCurve, double(age - lifeTicks + fadeTicks) / fadeTicks);
            }
            const double radius = s.smokeRadius * scale;
            if (radius > 0.01 && crosses_smoke(from, to, smoke.position, radius)) {
                return true;
            }
        }
    }
    // port: app/site/next/js/CnrSARj_.js (beautified 1853-1859) @f74986c
    for (const auto& smoke : frame.props) {
        const double scale = prop_scale(smoke, frame.tick);
        if (smoke.spec.cylinder) {
            if (scale > 0.01 && crosses_cylinder(from, to, smoke.position, smoke.spec.radius,
                                                 smoke.spec.height * scale)) {
                return true;
            }
        } else {
            const double radius = smoke.spec.radius * scale;
            if (radius > 0.01 && crosses_smoke(from, to, smoke.position, radius)) {
                return true;
            }
        }
    }
    return false;
}

// port: app/site/next/js/CnrSARj_.js (beautified 600-655) @f74986c
double tag_scale(const Bot& bot, const Settings& settings)
{
    if (bot.tagType < 0) {
        return 1;
    }
    const auto [duration, start, startTangent, endTangent] = settings.tag[bot.tagType];
    const double t = std::clamp(bot.tagTime / duration, 0.0, 1.0);
    const double squared = t * t;
    const double cubed = squared * t;
    return start * (2 * cubed - 3 * squared + 1)
        + startTangent * (cubed - 2 * squared + t)
        - 2 * cubed + 3 * squared + endTangent * (cubed - squared);
}

}
