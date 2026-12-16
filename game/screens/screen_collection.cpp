#include "player_screens.hpp"

#include <RmlUi/Core.h>

#include <algorithm>
#include <format>
#include <vector>

namespace aimval {
namespace {

// Rank gun buddies (port: app/buddy-collection.js @ead0996, unkwsr/open-aim PR 50).
struct BuddyItem {
    const char* id;
    const char* name;
    const char* icon;
};
constexpr BuddyItem buddy_items[]{
    {"none", "None", ""},
    {"radiant", "Radiant", "/aim-viewmodel/gun-buddy-radiant-icon.png"},
    {"immortal", "Immortal", "/aim-viewmodel/gun-buddy-immortal-icon.png"},
};

const BuddyItem* find_buddy(std::string_view id)
{
    for (const auto& item : buddy_items) {
        if (id == item.id) return &item;
    }
    return nullptr;
}

std::string resolve_key_label(const nlohmann::json& binds, std::string_view action)
{
    if (action == "ads") {
        return "Right-click";
    }
    const auto it = binds.find(std::string(action));
    if (it != binds.end() && it->is_array()) {
        for (const auto& entry : *it) {
            if (entry.is_number_integer() && entry.get<unsigned>() > 0) {
                return format_keybind_code(entry.get<unsigned>());
            }
        }
    }
    return "Unbound";
}

}

void PlayerScreens::update_collection()
{
    std::string tabs_rml;
    for (const auto& weapon : catalog_.weapons) {
        tabs_rml += std::format(
            "<button action='col-tab' field='{}' class='es-control {}'>{}</button>",
            weapon.id, weapon.id == collection_tab_ ? "es-red-wash es-red-line" : "",
            t(weapon.label));
    }
    tabs_rml += std::format(
        "<button action='col-tab' field='agents' class='es-control {}'>{}</button>",
        collection_tab_ == "agents" ? "es-red-wash es-red-line" : "", t("Agents"));
    tabs_rml += std::format(
        "<button action='col-tab' field='buddies' class='es-control {}'>{}</button>",
        collection_tab_ == "buddies" ? "es-red-wash es-red-line" : "", t("Buddies"));
    set_text(document_, "col-tabs", tabs_rml);

    if (collection_tab_ == "buddies") {
        if (!catalog_.find_weapon(collection_buddy_weapon_) || collection_buddy_weapon_ == "melee") {
            collection_buddy_weapon_ = "vandal";
        }
        const auto equipped = menus_.ui_prefs_.equipped_buddy(collection_buddy_weapon_);
        const auto* preview_buddy = find_buddy(collection_preview_id_);
        if (!preview_buddy) {
            preview_buddy = find_buddy(equipped);
        }
        if (!preview_buddy) {
            preview_buddy = &buddy_items[1];
        }
        collection_preview_id_ = preview_buddy->id;
        const auto icon_rml = [&](const BuddyItem& item, const char* css) {
            return *item.icon && ui_.has_asset(std::string_view(item.icon).substr(1))
                ? std::format("<img class='{}' src='{}'/>", css, item.icon) : std::string{};
        };

        std::string preview_rml = icon_rml(*preview_buddy, "col-hero-face es-line");
        preview_rml += std::format("<h2 class='es-text'>{}</h2>", t(preview_buddy->name));
        set_text(document_, "col-preview", preview_rml);

        // Which gun to put it on. Lists each gun's current buddy so the whole loadout is visible.
        std::string weapons_rml;
        for (const auto& weapon : catalog_.weapons) {
            if (weapon.id == "melee") continue;
            const auto* on = find_buddy(menus_.ui_prefs_.equipped_buddy(weapon.id));
            weapons_rml += std::format(
                "<button action='col-buddy-weapon' field='{}' class='col-variant-btn es-control {}'>{} | {}</button>",
                weapon.id, weapon.id == collection_buddy_weapon_ ? "es-red-wash" : "",
                t(weapon.label), t(on ? on->name : "None"));
        }
        const bool is_equipped = equipped == preview_buddy->id;
        const auto* gun = catalog_.find_weapon(collection_buddy_weapon_);
        const std::string info_rml = std::format(
            "<h2>{}</h2>"
            "<span class='es-muted'>{}</span>"
            "<div class='col-variants'>{}</div>"
            "<button action='col-buddy' field='{}' class='col-equip {}' {}>{}</button>"
            "<button action='col-buddy-all' field='{}' class='col-equip es-control'>{}</button>",
            t(preview_buddy->name), t("Pick a gun, then equip"), weapons_rml,
            preview_buddy->id, is_equipped ? "es-green-wash" : "es-primary",
            is_equipped ? "disabled" : "",
            is_equipped ? t("Equipped") : std::format("{} {}", t("Equip on"), t(gun ? gun->label : "")),
            preview_buddy->id, t("Equip on all guns"));
        set_text(document_, "col-info", info_rml);

        std::string tiles_rml;
        for (const auto& item : buddy_items) {
            const bool sel = preview_buddy == &item;
            const bool eq = equipped == item.id;
            const auto icon = icon_rml(item, "col-tile-face");
            tiles_rml += std::format(
                "<button action='col-pick' field='{}' class='col-tile es-control {}'>"
                "{}<span class='col-tile-name es-text'>{}</span>{}</button>",
                item.id, sel ? "es-red-line es-red-wash" : "es-line",
                icon.empty() ? std::format("<span class='es-muted'>{}</span>", t("Gun buddy")) : icon,
                t(item.name),
                eq ? std::format("<span class='col-tile-tag es-green-wash'>{}</span>", t("Equipped")) : "");
        }
        set_text(document_, "col-tiles", tiles_rml);
        return;
    }

    if (collection_tab_ == "agents") {
        const auto* current_agent = catalog_.find_agent(menus_.ui_prefs_.agent);
        const auto* preview_agent = catalog_.find_agent(collection_preview_id_);
        if (!preview_agent) {
            preview_agent = current_agent ? current_agent : &catalog_.agents.front();
            collection_preview_id_ = preview_agent->id;
        }
        const bool is_equipped = preview_agent->id == menus_.ui_prefs_.agent;
        std::string preview_rml;
        if (ui_.has_asset(preview_agent->face_asset.substr(1))) {
            preview_rml = std::format("<img class='col-hero-face es-line' src='{}'/>",
                                      markup(preview_agent->face_asset));
        }
        preview_rml += std::format("<h2 class='es-text'>{}</h2>", markup(preview_agent->name));
        set_text(document_, "col-preview", preview_rml);

        std::string kit_rml;
        for (const auto& item : preview_agent->kit) {
            kit_rml += std::format(
                "<span class='ap-kit-pill es-raised es-line'>"
                "<span class='inline es-red-2' style='margin-right:4px;'>{}</span>{}</span>",
                markup(resolve_key_label(menus_.settings_.binds, item.action)),
                t(item.label));
        }
        const std::string info_rml = std::format(
            "<h2>{}</h2>"
            "<span class='es-muted'>{}</span>"
            "<div class='ap-kit'>{}</div>"
            "<button action='col-equip-agent' field='{}' class='col-equip {}' {}>{}</button>",
            markup(preview_agent->name), t(preview_agent->role), kit_rml,
            markup(preview_agent->id), is_equipped ? "es-green-wash" : "es-primary",
            is_equipped ? "disabled" : "", t(is_equipped ? "Equipped" : "Equip"));
        set_text(document_, "col-info", info_rml);

        std::string tiles_rml;
        for (const auto& agent : catalog_.agents) {
            const bool sel = agent.id == preview_agent->id;
            const bool eq = agent.id == menus_.ui_prefs_.agent;
            tiles_rml += std::format(
                "<button action='col-pick' field='{}' class='col-tile es-control {}'>"
                "{}"
                "<span class='col-tile-name es-text'>{}</span>"
                "{}"
                "</button>",
                markup(agent.id), sel ? "es-red-line es-red-wash" : "es-line",
                ui_.has_asset(agent.face_asset.substr(1))
                    ? std::format("<img class='col-tile-face' src='{}'/>", markup(agent.face_asset))
                    : std::format("<span class='es-muted'>{}</span>", t(agent.role)),
                markup(agent.name),
                eq ? std::format("<span class='col-tile-tag es-green-wash'>{}</span>", t("Equipped"))
                   : "");
        }
        set_text(document_, "col-tiles", tiles_rml);
        return;
    }

    const auto* weapon = catalog_.find_weapon(collection_tab_);
    if (!weapon) {
        weapon = &catalog_.weapons.front();
        collection_tab_ = weapon->id;
    }
    const std::string equipped_id = menus_.ui_prefs_.equipped_skin(weapon->id);
    const SkinItem* preview = nullptr;
    for (const auto& s : weapon->skins) {
        if (s.id == collection_preview_id_) {
            preview = &s;
            break;
        }
    }
    if (!preview) {
        for (const auto& s : weapon->skins) {
            if (s.id == equipped_id) {
                preview = &s;
                break;
            }
        }
    }
    if (!preview && !weapon->skins.empty()) {
        preview = &weapon->skins.front();
    }
    if (!preview) {
        return;
    }
    collection_preview_id_ = preview->id;
    const bool is_equipped = preview->id == equipped_id;

    std::string preview_rml;
    if (!preview->image_asset.empty() && ui_.has_asset(preview->image_asset.substr(1))) {
        preview_rml = std::format("<img class='col-hero' src='{}'/>", markup(preview->image_asset));
    } else {
        const std::string swatch_style = !preview->swatch.empty()
            ? std::format("background-color:{};", markup(preview->swatch)) : "";
        preview_rml = std::format(
            "<div class='col-fallback-card es-raised es-line'>"
            "<h2 class='es-text'>{}</h2>"
            "{}"
            "<span class='es-muted'>{}</span>"
            "</div>",
            markup(preview->name),
            swatch_style.empty() ? "" : std::format("<div class='col-swatch-bar es-line' style='{}'></div>", swatch_style),
            preview->variant.empty() ? t(weapon->label) : markup(preview->variant));
    }
    set_text(document_, "col-preview", preview_rml);

    std::string variants_rml;
    if (!preview->family.empty()) {
        for (const auto& s : weapon->skins) {
            if (s.family != preview->family) {
                continue;
            }
            const bool active = s.id == preview->id;
            if (!s.swatch.empty()) {
                variants_rml += std::format(
                    "<button action='col-pick' field='{}' class='col-swatch-btn {}' style='background-color:{};'></button>",
                    markup(s.id), active ? "es-red-line" : "es-line", markup(s.swatch));
            } else {
                variants_rml += std::format(
                    "<button action='col-pick' field='{}' class='col-variant-btn es-control {}'>{}</button>",
                    markup(s.id), active ? "es-red-wash" : "", markup(s.variant));
            }
        }
    }

    // Gun buddy row (port: app/buddy-collection.js @ead0996, unkwsr/open-aim PR 50).
    std::string buddy_rml;
    if (weapon->id != "melee") {
        const auto buddy = menus_.ui_prefs_.equipped_buddy(weapon->id);
        for (const auto& [id, label] : {std::pair{"none", "None"}, {"radiant", "Radiant"},
                                        {"immortal", "Immortal"}}) {
            buddy_rml += std::format(
                "<button action='col-buddy' field='{}' class='col-variant-btn es-control {}'>{}</button>",
                id, buddy == id ? "es-red-wash" : "", t(label));
        }
        buddy_rml = std::format("<span class='es-muted'>{}</span><div class='col-variants'>{}</div>",
                                t("Gun buddy"), buddy_rml);
    }

    const std::string availability = preview->has_pack ? "Pack ready"
        : preview->local_vfx ? "Local VFX skin" : "Preview";
    const std::string info_rml = std::format(
        "<h2>{}</h2>"
        "<span class='es-muted'>{} | {}</span>"
        "{}"
        "<button action='col-equip' field='{}' class='col-equip {}' {}>{}</button>"
        "{}",
        markup(preview->name),
        preview->variant.empty() ? t(is_equipped ? "Equipped" : "Not equipped")
                                 : markup(preview->variant),
        t(availability),
        variants_rml.empty() ? "" : std::format("<div class='col-variants'>{}</div>", variants_rml),
        markup(preview->id), is_equipped ? "es-green-wash" : "es-primary",
        is_equipped ? "disabled" : "", t(is_equipped ? "Equipped" : "Equip"), buddy_rml);
    set_text(document_, "col-info", info_rml);

    // One tile per family (matching app/collection.js:94-103).
    std::vector<std::vector<const SkinItem*>> groups;
    for (const auto& s : weapon->skins) {
        if (s.family.empty()) {
            groups.push_back({&s});
            continue;
        }
        bool added = false;
        for (auto& g : groups) {
            if (g.front()->family == s.family) {
                g.push_back(&s);
                added = true;
                break;
            }
        }
        if (!added) {
            groups.push_back({&s});
        }
    }
    std::string tiles_rml;
    for (const auto& group : groups) {
        const SkinItem* shown = group.front();
        bool sel = false;
        bool eq = false;
        for (const auto* s : group) {
            if (s->id == preview->id) {
                sel = true;
                shown = s;
            }
            if (s->id == equipped_id) {
                eq = true;
                if (!sel) {
                    shown = s;
                }
            }
        }
        std::string thumb;
        if (!shown->image_asset.empty() && ui_.has_asset(shown->image_asset.substr(1))) {
            thumb = std::format("<img class='col-tile-img' src='{}'/>", markup(shown->image_asset));
        } else {
            const std::string bar = !shown->swatch.empty()
                ? std::format("<div class='col-swatch-bar es-line' style='background-color:{};'></div>",
                              markup(shown->swatch))
                : std::format("<span class='es-muted'>{}</span>", t(weapon->label));
            thumb = "<div style='height:62px;display:flex;align-items:center;'>" + bar + "</div>";
        }
        const std::string badge = eq
            ? std::format("<span class='col-tile-tag es-green-wash'>{}</span>", t("Equipped"))
            : group.size() > 1
                ? std::format("<span class='col-tile-tag es-raised es-line es-soft'>{}</span>",
                              group.size())
                : "";
        tiles_rml += std::format(
            "<button action='col-pick' field='{}' class='col-tile es-control {}'>"
            "{}<span class='col-tile-name es-text'>{}</span>{}</button>",
            markup(shown->id), sel ? "es-red-line es-red-wash" : "es-line",
            thumb, markup(group.front()->name), badge);
    }
    if (auto* strip = document_->GetElementById("col-tiles")) {
        // Rebuilding the tiles resets the scroll: put it back once the new tiles are laid out.
        collection_scroll_pending_ = strip->GetScrollLeft();
    }
    set_text(document_, "col-tiles", tiles_rml);
}

void PlayerScreens::scroll_collection_strip(float pixels)
{
    auto* strip = document_ ? document_->GetElementById("col-tiles") : nullptr;
    if (!strip) {
        return;
    }
    const float limit = std::max(0.f, strip->GetScrollWidth() - strip->GetClientWidth());
    const float to = std::clamp(strip->GetScrollLeft() + pixels, 0.f, limit);
    strip->ScrollTo(Rml::Vector2f(to, 0.f), Rml::ScrollBehavior::Smooth);
    collection_scroll_pending_ = -1.f;
}

// Called every frame on the Collection screen: restores the scroll after a rebuild and
// shows each arrow only while there are more skins past that edge.
void PlayerScreens::sync_collection_strip()
{
    auto* strip = document_ ? document_->GetElementById("col-tiles") : nullptr;
    if (!strip) {
        return;
    }
    const float limit = std::max(0.f, strip->GetScrollWidth() - strip->GetClientWidth());
    if (collection_scroll_pending_ >= 0.f && strip->GetNumChildren() > 0 && limit > 0.f) {
        strip->SetScrollLeft(std::min(collection_scroll_pending_, limit));
        collection_scroll_pending_ = -1.f;
    }
    const float left = strip->GetScrollLeft();
    if (auto* prev = document_->GetElementById("col-prev")) {
        prev->SetClass("col-arrow-off", left <= 1.f);
    }
    if (auto* next = document_->GetElementById("col-next")) {
        next->SetClass("col-arrow-off", left >= limit - 1.f);
    }
}

bool PlayerScreens::handle_collection_action(const std::string& action, Rml::Element* element)
{
    const std::string field = element->GetAttribute<Rml::String>("field", {});
    if (action == "col-scroll") {
        // Page by most of the visible width so one tile stays in view as an anchor.
        auto* strip = document_->GetElementById("col-tiles");
        const int dir = element->GetAttribute<int>("index", 0);
        if (strip && dir) {
            scroll_collection_strip(static_cast<float>(dir) * strip->GetClientWidth() * .8f);
        }
        return false; // nothing to rebuild
    }
    if (action == "col-tab" && !field.empty()) {
        collection_tab_ = field;
        collection_preview_id_.clear();
        if (auto* strip = document_->GetElementById("col-tiles")) {
            strip->SetScrollLeft(0.f);
        }
        return true;
    }
    if (action == "col-pick" && !field.empty()) {
        collection_preview_id_ = field;
        return true;
    }
    if (action == "col-equip" && !field.empty()) {
        menus_.ui_prefs_.equip_skin(collection_tab_, field);
        menus_.save_ui_prefs();
        return true;
    }
    if (action == "col-buddy" && !field.empty()) {
        menus_.ui_prefs_.equip_buddy(
            collection_tab_ == "buddies" ? collection_buddy_weapon_ : collection_tab_, field);
        menus_.save_ui_prefs();
        return true;
    }
    if (action == "col-buddy-weapon" && !field.empty()) {
        collection_buddy_weapon_ = field;
        return true;
    }
    if (action == "col-buddy-all" && !field.empty()) {
        for (const auto& weapon : catalog_.weapons) {
            if (weapon.id != "melee") menus_.ui_prefs_.equip_buddy(weapon.id, field);
        }
        menus_.save_ui_prefs();
        return true;
    }
    if (action == "col-equip-agent" && !field.empty()) {
        menus_.ui_prefs_.agent = field;
        menus_.save_ui_prefs();
        return true;
    }
    return false;
}

void PlayerScreens::update_agent_picker()
{
    std::string cards;
    const auto& current = menus_.ui_prefs_.agent;
    for (size_t i = 0; i < catalog_.agents.size(); ++i) {
        const auto& agent = catalog_.agents[i];
        const bool is_on = agent.id == current;
        const bool is_focus = int(i) == agent_focus_;
        std::string kit_rml;
        for (const auto& item : agent.kit) {
            kit_rml += std::format(
                "<span class='ap-kit-pill es-bg es-line'>"
                "<span class='inline es-red-2' style='margin-right:4px;'>{}</span>{}</span>",
                markup(resolve_key_label(menus_.settings_.binds, item.action)),
                t(item.label));
        }
        const std::string face = ui_.has_asset(agent.face_asset.substr(1))
            ? std::format("<img class='ap-face es-bg es-line' src='{}'/>", markup(agent.face_asset))
            : "<div class='ap-face es-bg es-line'></div>";
        cards += std::format(
            "<button action='ap-pick' field='{}' index='{}' class='ap-card es-control {}'>"
            "{}<div class='ap-body'>"
            "<div class='ap-name-row'>"
            "<span class='ap-name es-text'><span class='ap-key es-bg es-line-2 es-soft'>{}</span>{}</span>"
            "{}"
            "</div>"
            "<span class='ap-role es-muted'>{}</span>"
            "<div class='ap-kit'>{}</div>"
            "</div></button>",
            markup(agent.id), i,
            is_on ? "es-red-wash es-red-line" : is_focus ? "es-red-line" : "es-line-2",
            face, i + 1, markup(agent.name),
            is_on ? std::format("<span class='es-primary' style='padding:2px 6px;font-size:10px;'>{}</span>",
                                t("Playing"))
                  : "",
            t(agent.role), kit_rml);
    }
    set_text(document_, "ap-list", cards);
}

bool PlayerScreens::handle_agent_action(const std::string& action, Rml::Element* element)
{
    if (action == "ap-pick") {
        const std::string field = element->GetAttribute<Rml::String>("field", {});
        if (!field.empty()) {
            const bool changed = menus_.ui_prefs_.agent != field;
            menus_.ui_prefs_.agent = field;
            menus_.save_ui_prefs();
            action_ = changed ? MenuAction::start : MenuAction::resume;
            return true;
        }
    }
    return false;
}

}
