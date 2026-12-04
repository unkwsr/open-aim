#include "av/core/json.hpp"
#include "av/ui/rml_context.hpp"
#include "collection_catalog.hpp"
#include "combat_report.hpp"
#include "crosshair.hpp"
#include "i18n.hpp"
#include "sens_tools.hpp"
#include "ui_preferences.hpp"
#include "valorant_preview.hpp"

#include <RmlUi/Core.h>
#include <doctest/doctest.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

namespace fs = std::filesystem;

struct OffscreenTarget {
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> gpu;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
};

OffscreenTarget make_target(UINT width, UINT height)
{
    OffscreenTarget out;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &out.device, nullptr, &out.gpu)));
    D3D11_TEXTURE2D_DESC desc{width, height, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
                              D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
    REQUIRE(SUCCEEDED(out.device->CreateTexture2D(&desc, nullptr, &out.texture)));
    REQUIRE(SUCCEEDED(out.device->CreateRenderTargetView(out.texture.Get(), nullptr, &out.target)));
    out.gpu->OMSetRenderTargets(1, out.target.GetAddressOf(), nullptr);
    const float clear[4]{0, 0, 0, 1};
    out.gpu->ClearRenderTargetView(out.target.Get(), clear);
    return out;
}

fs::path stage_screens_data(const fs::path& name)
{
    const auto source = fs::path(AV_TEST_SOURCE_ROOT);
    const auto staged = fs::path(AV_TEST_SCRATCH) / name / "data";
    std::error_code ignored;
    fs::remove_all(staged, ignored);
    fs::create_directories(staged / "ui" / "screens");
    fs::copy(source / "data" / "ui", staged / "ui",
             fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    fs::copy(source / "game" / "screens" / "documents", staged / "ui" / "screens",
             fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    return staged;
}

}

TEST_CASE("Sens tools compute eDPI, cm/360 and cross-game conversions")
{
    const auto metrics = aimval::compute_sens_metrics(0.4, 800);
    REQUIRE(metrics.valid);
    CHECK(metrics.edpi == doctest::Approx(320.0));
    CHECK(metrics.cm_per_360 == doctest::Approx(40.8163).epsilon(0.001));
    CHECK(metrics.inches_per_360 == doctest::Approx(16.0694).epsilon(0.001));

    const auto* cs2 = aimval::find_sens_game("cs2");
    REQUIRE(cs2);
    CHECK(aimval::convert_to_valorant_sens(1.2, cs2->yaw) == doctest::Approx(1.2 * 0.022 / 0.07));
    CHECK(aimval::convert_from_valorant_sens(0.4, cs2->yaw) == doctest::Approx(0.4 * 0.07 / 0.022));

    CHECK_FALSE(aimval::compute_sens_metrics(0.0, 800).valid);
    CHECK_FALSE(aimval::compute_sens_metrics(0.4, 0).valid);
    CHECK(aimval::convert_to_valorant_sens(-1.0, 0.022) == 0.0);
}

TEST_CASE("I18n loader resolves locale packs with English fallback and override priority")
{
    const auto scratch = fs::path(AV_TEST_SCRATCH) / "i18n-test";
    std::error_code ignored;
    fs::remove_all(scratch, ignored);
    fs::create_directories(scratch / "data" / "overrides" / "i18n");
    {
        std::ofstream out(scratch / "data" / "overrides" / "i18n" / "ko.json", std::ios::binary);
        out << R"({"Settings":"OVERRIDE_KO","{} maps":"CUSTOM_{}_MAPS"})";
    }

    const auto overridden = aimval::I18nCatalog::load(scratch / "data", "ko");
    CHECK(overridden.loaded());
    CHECK(overridden.translate("Settings") == "OVERRIDE_KO");
    CHECK(overridden.translate("5 maps") == "CUSTOM_5_MAPS");
    CHECK(overridden.translate("Missing key stays English") == "Missing key stays English");

    const auto english = aimval::I18nCatalog::load(scratch / "data", "en");
    CHECK(english.loaded());
    CHECK(english.translate("Settings") == "Settings");

    if (fs::is_directory(AV_UPSTREAM_DIR)) {
        const auto source_data = fs::path(AV_TEST_SOURCE_ROOT) / "data";
        const auto ko = aimval::I18nCatalog::load(source_data, "ko");
        const auto ja = aimval::I18nCatalog::load(source_data, "ja");
        const auto zh = aimval::I18nCatalog::load(source_data, "zh");
        CHECK(ko.loaded());
        CHECK(ja.loaded());
        CHECK(zh.loaded());
        CHECK(ko.translate("Settings") != "Settings");
        CHECK(ja.translate("Settings") != "Settings");
        CHECK(zh.translate("Settings") != "Settings");
        CHECK(ko.translate("Unmapped English phrase 9876") == "Unmapped English phrase 9876");
    }
}

TEST_CASE("VALORANT import preview computes diff and automatic backup supports one-click undo")
{
    const auto root = fs::path(AV_TEST_SCRATCH) / "import-undo-test";
    std::error_code ignored;
    fs::remove_all(root, ignored);
    fs::create_directories(root / "account" / "Windows");
    fs::create_directories(root / "account" / "WindowsClient");
    const auto settings_path = root / "aimval" / "settings.json";
    const auto riot = root / "account" / "Windows" / "RiotUserSettings.ini";
    const auto keys = root / "account" / "WindowsClient" / "BackupKeybinds.json";

    aimval::PlayerSettings initial;
    initial.sensitivity = 0.5;
    initial.ads = 1.0;
    initial.scope = 1.0;
    initial.binds = {{"jump", {32}}, {"fire", {1}}};
    aimval::save_player_settings(settings_path, initial);

    {
        std::ofstream out(riot, std::ios::binary);
        out << "[Settings]\n"
               "EAresFloatSettingName::MouseSensitivity=0.35\n"
               "EAresFloatSettingName::MouseSensitivityADS=0.85\n";
    }
    {
        std::ofstream out(keys, std::ios::binary);
        out << R"({"actionMappings":[{"name":"Jump","key":"MouseScrollDown","bindIndex":1}]})";
    }

    const auto preview = aimval::preview_valorant_import({riot, keys}, initial, false);
    REQUIRE(preview.changed);
    CHECK(preview.next.sensitivity == doctest::Approx(0.35));
    CHECK(preview.next.ads == doctest::Approx(0.85));
    CHECK(preview.next.binds.at("jump") == nlohmann::json({32, 256}));
    CHECK(preview.diffs.size() >= 3);
    CHECK_FALSE(aimval::has_import_backup(settings_path));

    aimval::apply_valorant_import(settings_path, initial, preview.next);
    REQUIRE(aimval::has_import_backup(settings_path));
    const auto after_apply = aimval::load_player_settings(settings_path, initial);
    CHECK(after_apply.sensitivity == doctest::Approx(0.35));
    CHECK(after_apply.ads == doctest::Approx(0.85));

    const auto restored = aimval::undo_valorant_import(settings_path, initial);
    CHECK(restored.sensitivity == doctest::Approx(0.5));
    CHECK(restored.ads == doctest::Approx(1.0));
    CHECK(restored.binds.at("jump") == nlohmann::json({32}));
    CHECK_FALSE(aimval::has_import_backup(settings_path));
    const auto reloaded = aimval::load_player_settings(settings_path, initial);
    CHECK(reloaded.sensitivity == doctest::Approx(0.5));
}

TEST_CASE("Collection catalog includes registry skins, melee, agents and UI prefs persist")
{
    const auto source_data = fs::path(AV_TEST_SOURCE_ROOT) / "data";
    const auto catalog = aimval::CollectionCatalog::load(source_data);
    const auto* vandal = catalog.find_weapon("vandal");
    const auto* melee = catalog.find_weapon("melee");
    REQUIRE(vandal);
    REQUIRE(melee);
    CHECK(catalog.agents.size() == 3);
    CHECK(catalog.find_agent("jett") != nullptr);
    CHECK(catalog.find_agent("neon") != nullptr);
    CHECK(catalog.find_agent("chamber") != nullptr);

    const bool has_prelude_standard = std::ranges::any_of(
        vandal->skins, [](const aimval::SkinItem& s) {
            return s.id == "prelude-chaos-vandal-standard" && s.local_vfx;
        });
    const bool has_prelude_blue = std::ranges::any_of(
        vandal->skins, [](const aimval::SkinItem& s) { return s.id == "prelude-chaos-vandal-blue"; });
    CHECK(has_prelude_standard);
    CHECK(has_prelude_blue);
    CHECK(melee->skins.size() >= 5);

    const auto prefs_path = aimval::ui_preferences_path(
        fs::path(AV_TEST_SCRATCH) / "prefs-test" / "settings.json");
    std::error_code ignored;
    fs::remove(prefs_path, ignored);
    aimval::UiPreferences prefs;
    prefs.language = "ko";
    prefs.sfx_volume = 0.65f;
    prefs.agent = "chamber";
    prefs.equip_skin("vandal", "prelude-chaos-vandal-green");
    prefs.equip_skin("melee", "kuronami");
    aimval::save_ui_preferences(prefs_path, prefs);

    const auto loaded = aimval::load_ui_preferences(prefs_path);
    CHECK(loaded.language == "ko");
    CHECK(loaded.sfx_volume == doctest::Approx(0.65f));
    CHECK(loaded.agent == "chamber");
    CHECK(loaded.equipped_skin("vandal") == "prelude-chaos-vandal-green");
    CHECK(loaded.equipped_skin("melee") == "kuronami");
}

TEST_CASE("RmlUi loads Settings, Collection and Agent Picker documents and renders CJK text")
{
    auto rt = make_target(1280, 720);
    const auto data = stage_screens_data("rml-screens2");
    av::RmlContext ui(rt.device.Get(), rt.gpu.Get(), data);

    const auto verify_doc = [&](const char* path, std::initializer_list<const char*> ids) {
        auto* doc = ui.context().LoadDocument(path);
        REQUIRE(doc);
        doc->Show();
        ui.render(1280, 720);
        for (const char* id : ids) {
            auto* el = doc->GetElementById(id);
            REQUIRE(el);
        }
        doc->Close();
    };

    verify_doc("ui/screens/settings.rml", {"settings-title", "st-tabs", "st-body", "nav-back"});
    verify_doc("ui/screens/collection.rml",
               {"col-title", "col-preview", "col-info", "col-tabs", "col-tiles"});
    verify_doc("ui/screens/agent_picker.rml", {"ap-title", "ap-close", "ap-list", "ap-hint"});
    verify_doc("ui/screens/lobby.rml", {"brand-title", "nav-collection", "nav-settings"});
    verify_doc("ui/screens/pause.rml", {"pause-title", "btn-agent", "btn-settings"});
    verify_doc("ui/screens/creator.rml",
               {"creator-title", "creator-map", "creator-status", "creator-props", "creator-runs"});

    // Creator status text is for failures only, so an empty status must take no
    // row. The screen hides it when there is nothing to say.
    {
        auto* creator = ui.context().LoadDocument("ui/screens/creator.rml");
        REQUIRE(creator);
        creator->Show();
        ui.render(1280, 720);
        auto* status = creator->GetElementById("creator-status");
        REQUIRE(status);
        status->SetInnerRML("Export failed: no bots");
        creator->UpdateDocument();
        CHECK(status->IsVisible());
        status->SetClass("is-hidden", true);
        creator->UpdateDocument();
        CHECK_FALSE(status->IsVisible());
        status->SetClass("is-hidden", false);
        creator->UpdateDocument();
        CHECK(status->IsVisible());
        creator->Close();
    }

    const auto default_rects = av::crosshair_rects(nlohmann::json::object(), {});
    CHECK(default_rects.size() >= 4);
    nlohmann::json sniper_cfg = {{"advancedOptions", true}, {"sniperCenterDot", true},
                               {"sniperDotThickness", 2.0f}, {"sniperDotOpacity", 0.8f}};
    av::CrosshairInput sniper_in;
    sniper_in.scope = 1.0f;
    CHECK(av::crosshair_rects(sniper_cfg, sniper_in).size() == 1);

    auto* cjk = ui.context().LoadDocumentFromMemory(R"(
        <rml><head><link type="text/rcss" href="/ui/theme.rcss"/></head>
        <body class="es-bg es-text es-head" style="display:block;width:100%;height:100%;">
        <div id="cjk" style="padding:20px;font-size:24px;">설정 / 設定 / 设置</div>
        </body></rml>
    )");
    REQUIRE(cjk);
    cjk->Show();
    ui.render(1280, 720);
    REQUIRE(cjk->GetElementById("cjk"));
    CHECK(cjk->GetElementById("cjk")->GetClientWidth() > 0);
    cjk->Close();

    // Verify RmlUi input fires capture-phase blur when clicking empty space and
    // change(linebreak=true) on Enter.
    struct InputEvents final : Rml::EventListener {
        void ProcessEvent(Rml::Event& event) override
        {
            if (event.GetId() == Rml::EventId::Blur &&
                event.GetTargetElement() && event.GetTargetElement()->GetId() == "edit-box") {
                ++blurs;
            } else if (event.GetId() == Rml::EventId::Change &&
                       event.GetTargetElement() &&
                       event.GetTargetElement()->GetId() == "edit-box") {
                if (event.GetParameter<bool>("linebreak", false)) {
                    ++linebreaks;
                }
            }
        }
        int blurs{};
        int linebreaks{};
    } input_events;
    auto* input_doc = ui.context().LoadDocumentFromMemory(R"(
        <rml><head><link type="text/rcss" href="/ui/theme.rcss"/></head>
        <body class="es-bg" style="display:block;width:100%;height:100%;">
        <input id="edit-box" type="text" value="0.40" style="width:120px;height:32px;"/>
        <div id="empty-space" style="width:400px;height:400px;"></div>
        </body></rml>
    )");
    REQUIRE(input_doc);
    input_doc->AddEventListener("blur", &input_events, true);
    input_doc->AddEventListener("change", &input_events);
    input_doc->Show();
    ui.render(1280, 720);
    auto* box = input_doc->GetElementById("edit-box");
    REQUIRE(box);
    box->Focus();
    ui.process_message(nullptr, WM_KEYDOWN, VK_RETURN, 0);
    ui.process_message(nullptr, WM_KEYUP, VK_RETURN, 0);
    CHECK(input_events.linebreaks == 1);
    const LPARAM empty_pt = MAKELPARAM(200, 200);
    ui.process_message(nullptr, WM_MOUSEMOVE, 0, empty_pt);
    ui.process_message(nullptr, WM_LBUTTONDOWN, MK_LBUTTON, empty_pt);
    ui.process_message(nullptr, WM_LBUTTONUP, 0, empty_pt);
    CHECK(input_events.blurs == 1);
    input_doc->Close();
}

TEST_CASE("combat_report_fixture")
{
    const auto report = aimval::combat_report_fixture();
    CHECK(report.active);
    CHECK(report.killer_player_name == "AcePlayer");
    CHECK(report.killer_agent_id == "kayo");
    CHECK(report.killer_agent_name == "KAY/O");
    CHECK(report.killer_weapon_id == "vandal");
    CHECK(report.killer_weapon_name == "Vandal");
    CHECK(report.killer_health == 64);
    CHECK(report.killer_armor == 25);
    REQUIRE(report.opponents.size() == 1);
    const auto& opp = report.opponents[0];
    CHECK(opp.is_killer);
    CHECK(opp.damage_dealt == 120);
    CHECK(opp.damage_taken == 160);
    CHECK(opp.hits_dealt.total_hits() == 3);
    CHECK(opp.hits_taken.total_hits() == 1);
    CHECK(aimval::combat_report_agent_texture("kayo") == "/ui/hud/combat_report/agent_kayo.png");
    CHECK(aimval::combat_report_agent_texture("unknown").empty());
    CHECK(aimval::combat_report_weapon_texture("vandal") == "/ui/hud/combat_report/weapon_vandal.png");
    CHECK(aimval::combat_report_weapon_texture("unknown").empty());
}

TEST_CASE("combat_report_layout_matches_export")
{
    const auto root = fs::path(AV_TEST_SOURCE_ROOT);
    const auto spec = av::read_json(root / "data" / "ui" / "combat_report.json");
    std::ifstream rml_stream(root / "game" / "screens" / "documents" / "combat_report.rml");
    REQUIRE(rml_stream.is_open());
    const std::string rml((std::istreambuf_iterator<char>(rml_stream)),
                          std::istreambuf_iterator<char>());
    const auto& layout = spec.at("layout");
    const auto& fonts = spec.at("fonts");
    const auto has = [&](std::string_view token) {
        CHECK_MESSAGE(rml.find(token) != std::string::npos, "Missing in combat_report.rml: ", token);
    };
    has(std::format("padding-right: {}px", layout.at("offsetRight").get<int>()));
    has(std::format("width: {}px", layout.at("hudWidth").get<int>()));
    has(std::format("height: {}px", layout.at("killedByHeaderHeight").get<int>()));
    has(std::format("height: {}px", layout.at("columnHeaderHeight").get<int>()));
    has(std::format("height: {}px", layout.at("rowHeight").get<int>()));
    has(std::format("width: {}px", layout.at("portraitSize").get<int>()));
    has(std::format("max-width: {}px", layout.at("weaponIconMax").at(0).get<int>()));
    has(std::format("max-height: {}px", layout.at("weaponIconMax").at(1).get<int>()));
    has(std::format("width: {}px", layout.at("damageTotalBoxWidth").get<int>()));
    has(std::format("width: {}px", layout.at("paperDollWidth").get<int>()));
    has(std::format("height: {}px", layout.at("paperDollHeight").get<int>()));
    has(std::format("width: {}px", layout.at("damageBarWidth").get<int>()));
    has(std::format("width: {}px", layout.at("headerBarSize").at(0).get<int>()));
    has(std::format("padding: {}px", layout.at("footerPaddingY").get<int>()));
    has(std::format("font-size: {}pt", fonts.at("titleSizePt").get<int>()));
    has(std::format("font-size: {}pt", fonts.at("killerNameSizePt").get<int>()));
    has(std::format("font-size: {}pt", fonts.at("labelSizePt").get<int>()));
    has(std::format("font-size: {}pt", fonts.at("opponentNameSizePt").get<int>()));
    has(std::format("font-size: {}pt", fonts.at("hitCountSizePt").get<int>()));
}
