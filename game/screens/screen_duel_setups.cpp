#include "player_screens.hpp"

#include "av/core/clock.hpp"
#include "av/core/json.hpp"
#include "av/net/duels.hpp"
#include "av/net/map_assets.hpp"

#include <RmlUi/Core.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>

namespace aimval {
namespace {

using Json = nlohmann::json;
constexpr double degrees = 180 / std::numbers::pi;

std::filesystem::path user_setups()
{
    return creator_folder().parent_path() / "duels";
}

std::string_view side_name(bool defender)
{
    return defender ? "defender" : "attacker";
}

Json read_setups(const std::filesystem::path& path, const std::string& map)
{
    if (!std::filesystem::exists(path)) return {{"map", map}, {"setups", Json::array()}};
    auto document = av::read_json(path);
    (void)av::net::parse_duel_setups(document, map);
    return document;
}

auto find_setup(Json& entries, const Json& id)
{
    return std::ranges::find_if(entries, [&](const Json& entry) { return entry.at("id") == id; });
}

}

void PlayerScreens::load_duel_setups(std::string map)
{
    if (!av::net::map_assets(map)) throw std::runtime_error("Unsupported Duel map");
    const auto draft_name = map + ".draft.json";
    const auto local = user_setups() / draft_name;
    auto drafts = read_setups(std::filesystem::exists(local) ? local : data_ / "duels" / draft_name,
                              map);
    const auto approved_name = map + ".json";
    const auto local_approved = user_setups() / approved_name;
    auto approved = read_setups(std::filesystem::exists(local_approved) ? local_approved
                                 : data_ / "duels" / approved_name, map);
    auto& entries = drafts["setups"];
    for (const auto& entry : approved["setups"]) {
        if (find_setup(entries, entry.at("id")) == entries.end()) entries.push_back(entry);
    }
    duel_map_ = load_creator_map(data_, map);
    duel_drafts_ = std::move(drafts);
    duel_approved_ = std::move(approved);
    duel_map_id_ = std::move(map);
    duel_selected_ = 0;
}

void PlayerScreens::update_duel_setups()
{
    if (duel_map_id_.empty()) load_duel_setups("ascent");
    std::string maps;
    for (const auto& map : menus_.maps_) {
        if (!av::net::map_assets(map)) continue;
        maps += std::format("<button action='duel-select-map' value='{}' class='es-control {}'>{}</button>",
            markup(map), map == duel_map_id_ ? "es-red-wash" : "", markup(menus_.map_name(map)));
    }
    set_text(document_, "duel-maps", maps);
    auto* image = document_->GetElementById("duel-map-img");
    image->SetClass("is-hidden", !duel_map_.image);
    if (duel_map_.image) image->SetAttribute("src", duel_map_.source);
    auto& drafts = duel_drafts_.at("setups");
    auto& approved = duel_approved_.at("setups");
    std::string entries, markers, fields;
    for (std::size_t i = 0; i < drafts.size(); ++i) {
        const auto name = drafts[i].value("name", drafts[i].at("id").get<std::string>());
        entries += std::format("<button action='duel-select' index='{}' class='creator-item {}'>"
            "<span class='creator-item-name'>{}</span></button>",
            i, i == duel_selected_ ? "is-on" : "", markup(name));
    }
    if (duel_selected_ < drafts.size()) {
        const auto& setup = drafts[duel_selected_];
        for (bool defender : {false, true}) {
            const auto role = side_name(defender);
            const auto& area = setup.at("sides").at(role).at("spawn").at("area");
            const auto x = (area[0][0].get<double>() + area[1][0].get<double>()) / 2;
            const auto z = (area[0][2].get<double>() + area[1][2].get<double>()) / 2;
            markers += std::format("<div class='creator-marker {} {}' style='left:{:.4f}%; top:{:.4f}%'>{}</div>",
                defender ? "creator-start" : "creator-bot", defender == duel_defender_ ? "is-on" : "",
                100 * (x * duel_map_.scale_u + duel_map_.offset_u),
                100 * (z * duel_map_.scale_v + duel_map_.offset_v), defender ? "B" : "A");
        }
        const auto& spawn = setup.at("sides").at(side_name(duel_defender_)).at("spawn");
        const auto& area = spawn.at("area");
        const auto& yaw = spawn.at("yaw");
        const auto found = find_setup(approved, setup.at("id"));
        fields = std::format(
            "<button action='duel-side' class='es-control'>Editing spawn {}</button>"
            "<label for='duel-name'>Setup name</label>"
            "<input id='duel-name' class='es-control' type='text' maxlength='80'/>"
            "<label for='duel-height'>Height (m)</label>"
            "<input id='duel-height' class='es-control' type='text' value='{:.2f}'/>"
            "<label for='duel-yaw'>Yaw (degrees)</label>"
            "<input id='duel-yaw' class='es-control' type='text' value='{:.2f}'/>"
            "<button action='duel-coordinates' class='es-control'>Apply fields</button>"
            "<button action='duel-preview' class='es-control'>Test against bot</button>"
            "<button action='duel-duplicate' class='es-control'>Duplicate setup</button>"
            "<button action='duel-save' class='es-control'>Save drafts</button>"
            "<button action='duel-approve' class='es-primary'>{}</button>"
            "{}<button action='duel-delete' class='es-exit'>Delete draft</button>",
            duel_defender_ ? "B" : "A", (area[0][1].get<double>() + area[1][1].get<double>()) / 2,
            (yaw[0].get<double>() + yaw[1].get<double>()) * degrees / 2,
            found != approved.end() && *found == setup ? "Approved" : "Approve setup",
            found == approved.end() ? "" :
                "<button action='duel-unapprove' class='es-control'>Remove approval</button>");
    } else {
        fields = "<button action='duel-save' class='es-control'>Save drafts</button>";
    }
    set_text(document_, "duel-markers", markers);
    set_text(document_, "duel-entries", entries);
    set_text(document_, "duel-fields", fields);
    if (auto* name = dynamic_cast<Rml::ElementFormControl*>(document_->GetElementById("duel-name"))) {
        name->SetValue(drafts[duel_selected_].value("name", std::string("Duel")));
    }
}

bool PlayerScreens::handle_duel_setup_action(const std::string& action, Rml::Element* element,
                                             Rml::Event* event)
{
    if (screen_ != Screen::duel_setups || !action.starts_with("duel-")) return false;
    if (menus_.connecting) return true;
    menus_.error({});
    try {
        if (action == "duel-back") {
            menus_.set_screen(Screen::creator);
        } else if (action == "duel-select-map") {
            load_duel_setups(element->GetAttribute<Rml::String>("value", {}));
        } else if (action == "duel-select") {
            duel_selected_ = element->GetAttribute<unsigned>("index", 0);
        } else if (action == "duel-side") {
            duel_defender_ = !duel_defender_;
        } else if (action == "duel-save") {
            (void)av::net::parse_duel_setups(duel_drafts_, duel_map_id_);
            save_player_json(user_setups() / (duel_map_id_ + ".draft.json"), duel_drafts_);
        } else {
            auto& drafts = duel_drafts_.at("setups");
            if (duel_selected_ >= drafts.size()) return true;
            auto& setup = drafts[duel_selected_];
            if (action == "duel-preview") {
                if (!menus_.connecting) {
                    const auto rank = std::clamp(menus_.settings_.rank, 0, int(rank_ids.size()) - 1);
                    menus_.room_request = {{}, duel_map_id_, "duels", std::string(rank_ids[rank]),
                        "vandal", {{"map", duel_map_id_}, {"setups", Json::array({setup})}}};
                    action_ = MenuAction::connect;
                }
            } else if (action == "duel-approve" || action == "duel-unapprove") {
                auto approved = duel_approved_;
                auto& entries = approved.at("setups");
                const auto found = find_setup(entries, setup.at("id"));
                if (found != entries.end()) entries.erase(found);
                if (action == "duel-approve") {
                    entries.push_back(setup);
                    save_player_json(user_setups() / (duel_map_id_ + ".draft.json"), duel_drafts_);
                }
                (void)av::net::parse_duel_setups(approved, duel_map_id_);
                save_player_json(user_setups() / (duel_map_id_ + ".json"), approved);
                duel_approved_ = std::move(approved);
            } else if (action == "duel-delete") {
                auto& approved = duel_approved_.at("setups");
                if (find_setup(approved, setup.at("id")) != approved.end()) {
                    throw std::runtime_error("Remove approval before deleting this draft");
                }
                drafts.erase(drafts.begin() + duel_selected_);
                if (!drafts.empty()) duel_selected_ = std::min(duel_selected_, drafts.size() - 1);
            } else if (action == "duel-duplicate") {
                auto copy = setup;
                copy["id"] = std::format("custom-{}", av::monotonic_ns());
                copy["name"] = setup.value("name", std::string("Duel")) + " copy";
                copy.erase("reason");
                drafts.push_back(std::move(copy));
                duel_selected_ = drafts.size() - 1;
            } else if (action == "duel-map" || action == "duel-coordinates") {
                auto edited = setup;
                auto& spawn = edited["sides"][side_name(duel_defender_)]["spawn"];
                auto& area = spawn.at("area");
                const auto shift = [&](int axis, double center) {
                    const auto delta = center - (area[0][axis].get<double>() +
                        area[1][axis].get<double>()) / 2;
                    for (auto& point : area) point[axis] = point[axis].get<double>() + delta;
                };
                if (action == "duel-map") {
                    if (!event || !duel_map_.image || duel_map_.scale_u == 0 || duel_map_.scale_v == 0) {
                        return true;
                    }
                    const auto origin = element->GetAbsoluteOffset();
                    const auto width = element->GetClientWidth();
                    const auto height = element->GetClientHeight();
                    if (width <= 0 || height <= 0) return true;
                    const auto u = (event->GetParameter("mouse_x", 0.f) - origin.x) / width;
                    const auto v = (event->GetParameter("mouse_y", 0.f) - origin.y) / height;
                    shift(0, (u - duel_map_.offset_u) / duel_map_.scale_u);
                    shift(2, (v - duel_map_.offset_v) / duel_map_.scale_v);
                } else {
                    const auto field_value = [&](const char* id) {
                        auto* field = dynamic_cast<Rml::ElementFormControl*>(document_->GetElementById(id));
                        if (!field) throw std::runtime_error("Missing spawn field");
                        return field->GetValue();
                    };
                    const auto number = [&](const char* id) {
                        const auto text = field_value(id);
                        std::size_t used = 0;
                        const auto result = std::stod(text, &used);
                        if (used != text.size() || !std::isfinite(result)) {
                            throw std::runtime_error("Enter a valid height and yaw");
                        }
                        return result;
                    };
                    const auto name = field_value("duel-name");
                    if (name.empty() || name.size() > 80) throw std::runtime_error("Enter a setup name");
                    edited["name"] = name;
                    shift(1, number("duel-height"));
                    auto& yaw = spawn.at("yaw");
                    const auto delta = number("duel-yaw") / degrees -
                        (yaw[0].get<double>() + yaw[1].get<double>()) / 2;
                    for (auto& angle : yaw) angle = angle.get<double>() + delta;
                }
                edited.erase("reason");
                (void)av::net::parse_duel_setups({{"map", duel_map_id_},
                    {"setups", Json::array({edited})}}, duel_map_id_);
                setup = std::move(edited);
            }
        }
    } catch (const std::exception& error) {
        menus_.error(error.what());
    }
    return true;
}

}
