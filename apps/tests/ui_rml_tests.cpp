#include "av/ui/rml_context.hpp"

#include <RmlUi/Core.h>
#include <doctest/doctest.h>
#include <d3d11.h>
#include <windows.h>
#include <wrl/client.h>

#include <filesystem>
#include <string>
#include <vector>

namespace {

struct OffscreenTarget {
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> gpu;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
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
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    REQUIRE(SUCCEEDED(out.device->CreateTexture2D(&desc, nullptr, &out.staging)));
    out.gpu->OMSetRenderTargets(1, out.target.GetAddressOf(), nullptr);
    const float clear[4]{0, 0, 0, 1};
    out.gpu->ClearRenderTargetView(out.target.Get(), clear);
    return out;
}

std::filesystem::path stage_ui_data(const std::filesystem::path& scratch_name)
{
    namespace fs = std::filesystem;
    const auto source = fs::path(AV_TEST_SOURCE_ROOT);
    const auto staged = fs::path(AV_TEST_SCRATCH) / scratch_name / "data";
    std::error_code ignored;
    fs::remove_all(staged, ignored);
    fs::create_directories(staged / "ui" / "screens");
    fs::copy(source / "data" / "ui", staged / "ui",
             fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    fs::copy(source / "game" / "screens" / "documents", staged / "ui" / "screens",
             fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    return staged;
}

struct ClickCounter final : Rml::EventListener {
    void ProcessEvent(Rml::Event& event) override
    {
        auto* el = event.GetTargetElement();
        while (el && !el->HasAttribute("action")) {
            el = el->GetParentNode();
        }
        if (el) {
            actions.push_back(el->GetAttribute<Rml::String>("action", {}));
        }
    }

    std::vector<std::string> actions;
};

}

TEST_CASE("RmlUi draws into the active D3D11 target and restores it")
{
    auto rt = make_target(64, 64);
    av::RmlContext ui(rt.device.Get(), rt.gpu.Get(),
                      std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data");
    auto* document = ui.context().LoadDocumentFromMemory(R"(
        <rml><head><link type="text/rcss" href="/ui/theme.rcss"/></head>
        <body class="es-bg" style="display: block; width: 100%; height: 100%; margin: 0;">
        <div id="patch" style="display: block; width: 32px; height: 32px;
                              background-color: #ff000080;"></div>
        </body></rml>
    )");
    REQUIRE(document);
    document->Show();
    ui.render(64, 64);
    REQUIRE(document->GetElementById("patch"));
    CHECK(document->GetElementById("patch")->GetClientHeight() == 32);
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> restored;
    rt.gpu->OMGetRenderTargets(1, &restored, nullptr);
    CHECK(restored.Get() == rt.target.Get());

    rt.gpu->CopyResource(rt.staging.Get(), rt.texture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    REQUIRE(SUCCEEDED(rt.gpu->Map(rt.staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
    const auto* pixels = static_cast<const unsigned char*>(mapped.pData);
    CHECK(pixels[16 * mapped.RowPitch + 16 * 4] == doctest::Approx(132).epsilon(0.01));
    CHECK(pixels[48 * mapped.RowPitch + 48 * 4] == 9);
    rt.gpu->Unmap(rt.staging.Get(), 0);
}

TEST_CASE("RmlUi loads all player screen documents, theme tokens and transitions cleanly")
{
    auto rt = make_target(1280, 720);
    const auto data = stage_ui_data("rml-screens");
    av::RmlContext ui(rt.device.Get(), rt.gpu.Get(), data);

    CHECK_FALSE(ui.has_asset("aim-maps/nonexistent.cover.webp"));
    if (std::filesystem::is_directory(AV_UPSTREAM_DIR)) {
        CHECK(ui.has_asset("aim-maps/ascent.cover.webp"));
        // The AimVal wordmark is an optional local asset; the Lobby hides it when
        // it is missing, so a checkout without one must still pass.
    }

    ClickCounter listener;
    const auto open = [&](const char* path) {
        auto* doc = ui.context().LoadDocument(path);
        REQUIRE(doc);
        doc->AddEventListener("click", &listener);
        doc->Show();
        ui.render(1280, 720);
        return doc;
    };

    auto* lobby = open("ui/screens/lobby.rml");
    auto* quick = lobby->GetElementById("quick-start");
    auto* banner = lobby->GetElementById("ml-banner");
    auto* tabs = lobby->GetElementById("ml-tabs");
    auto* list = lobby->GetElementById("ml-list");
    auto* go = lobby->GetElementById("ml-go");
    auto* stage = lobby->GetElementById("ml-stage");
    REQUIRE(quick);
    REQUIRE(banner);
    REQUIRE(tabs);
    REQUIRE(list);
    REQUIRE(go);
    REQUIRE(stage);
    CHECK(quick->GetBox().GetSize(Rml::BoxArea::Border).y == 36);

    // Click Quick start through the Win32 message translator to exercise pointer hit testing.
    const auto box = quick->GetAbsoluteOffset(Rml::BoxArea::Border);
    const int cx = int(box.x + quick->GetClientWidth() * 0.5f);
    const int cy = int(box.y + quick->GetClientHeight() * 0.5f);
    const LPARAM lparam = MAKELPARAM(cx, cy);
    CHECK(ui.process_message(nullptr, WM_MOUSEMOVE, 0, lparam));
    CHECK(ui.process_message(nullptr, WM_LBUTTONDOWN, MK_LBUTTON, lparam));
    CHECK(ui.process_message(nullptr, WM_LBUTTONUP, 0, lparam));
    ui.render(1280, 720);
    REQUIRE(listener.actions.size() == 1);
    CHECK(listener.actions.back() == "quick-start");
    lobby->Close();

    auto* loading = open("ui/screens/loading.rml");
    REQUIRE(loading->GetElementById("drill-name"));
    REQUIRE(loading->GetElementById("loading-map"));
    REQUIRE(loading->GetElementById("loading-row"));
    REQUIRE(loading->GetElementById("loading-track"));
    REQUIRE(loading->GetElementById("cover"));
    REQUIRE(loading->GetElementById("cover-fallback"));
    loading->Close();

    auto* pause = open("ui/screens/pause.rml");
    REQUIRE(pause->GetElementById("drill-name"));
    pause->Close();

    auto* results = open("ui/screens/results.rml");
    REQUIRE(results->GetElementById("drill-name"));
    REQUIRE(results->GetElementById("verdict"));
    REQUIRE(results->GetElementById("score"));
    REQUIRE(results->GetElementById("time"));
    REQUIRE(results->GetElementById("hit-rate"));
    REQUIRE(results->GetElementById("kills"));
    REQUIRE(results->GetElementById("records"));
    results->Close();

    CHECK(ui.process_message(nullptr, WM_KEYDOWN, VK_TAB, 0));
    CHECK(ui.process_message(nullptr, WM_KEYUP, VK_TAB, 0));
    CHECK(ui.process_message(nullptr, WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), 0));
    CHECK_FALSE(ui.process_message(nullptr, WM_USER, 0, 0));
}

TEST_CASE("RmlUi S13 lobby lays out two panes, bottom control bar, picker, stats, and duels drawer")
{
    auto rt = make_target(64, 64);
    av::RmlContext ui(rt.device.Get(), rt.gpu.Get(), stage_ui_data("rml-duel-panel"));
    auto* document = ui.context().LoadDocument("ui/screens/lobby.rml");
    REQUIRE(document);
    document->Show();
    auto* side = document->GetElementById("ml-side");
    auto* stage = document->GetElementById("ml-stage");
    auto* list = document->GetElementById("ml-list");
    auto* panel = document->GetElementById("duels");
    auto* host = document->QuerySelector("[action='panel-host']");
    auto* solo = document->QuerySelector("[action='panel-solo']");
    auto* join = document->QuerySelector("[action='panel-join']");
    auto* code = document->GetElementById("panel-code");
    REQUIRE(side);
    REQUIRE(stage);
    REQUIRE(list);
    REQUIRE(panel);
    REQUIRE(host);
    REQUIRE(solo);
    REQUIRE(join);
    REQUIRE(code);
    REQUIRE(document->GetElementById("ml-picker"));
    REQUIRE(document->GetElementById("ml-stats"));

    std::string rows;
    for (int row = 0; row < 25; ++row) {
        rows += "<button class='ml-row'><div class='ml-row-info'>"
                "<div class='ml-row-title es-soft'>Ascent A Main</div>"
                "<div class='ml-row-sub es-dim'><span>Pre-aim</span></div>"
                "</div></button>";
    }
    list->SetInnerRML(rows);
    for (const auto size : {Rml::Vector2i{2560, 1440}, Rml::Vector2i{1920, 1080}}) {
        CAPTURE(size.x);
        ui.context().SetDimensions(size);
        ui.context().Update();
        const auto bounds = [](Rml::Element* el) { return el->GetBox().GetSize(Rml::BoxArea::Border); };
        const auto position = [](Rml::Element* el) { return el->GetAbsoluteOffset(Rml::BoxArea::Border); };
        CHECK(bounds(side).x == 390);
        CHECK(position(stage).x == 390);
        CHECK(bounds(side).x + bounds(stage).x == size.x);
        CHECK(list->GetScrollHeight() > list->GetClientHeight());
        panel->SetClass("hidden", false);
        ui.context().Update();
        CHECK(bounds(panel).x == 420);
        CHECK(position(panel).x + bounds(panel).x == size.x);
        CHECK(bounds(host).y == bounds(solo).y);
        CHECK(bounds(code).y == bounds(join).y);
    }
}

TEST_CASE("RmlUi playlist edit rows and between-round card lay out without clipping at 1920x1080")
{
    auto rt = make_target(64, 64);
    av::RmlContext ui(rt.device.Get(), rt.gpu.Get(), stage_ui_data("rml-playlist-layout"));
    ui.context().SetDimensions({1920, 1080});

    auto* lobby = ui.context().LoadDocument("ui/screens/lobby.rml");
    REQUIRE(lobby);
    lobby->Show();
    lobby->GetElementById("ml-plan-img")->SetClass("hidden", true);
    lobby->GetElementById("ml-foot")->SetClass("hidden", true);
    auto* pl_stage = lobby->GetElementById("playlist-stage");
    auto* pl_foot = lobby->GetElementById("playlist-foot");
    REQUIRE(pl_stage);
    REQUIRE(pl_foot);
    pl_stage->SetClass("hidden", false);
    pl_foot->SetClass("hidden", false);
    pl_stage->SetInnerRML(
        "<div class='playlist-list'>"
        "<div class='playlist-row'>"
        "<span class='playlist-grip'></span>"
        "<span class='playlist-num'>1</span>"
        "<div class='playlist-thumb-box'></div>"
        "<div class='playlist-info'><div class='playlist-name'>A Main</div><div class='playlist-sub'>Abyss | Pre-aim</div></div>"
        "<div class='playlist-step'><button class='playlist-step-btn'>-</button>"
        "<span class='playlist-step-val'>1 round</span><button class='playlist-step-btn'>+</button></div>"
        "<button id='test-pl-rm' class='playlist-rm'>X</button>"
        "</div>"
        "<button id='test-pl-add' class='playlist-addrow'>+ Add drill</button>"
        "</div>");
    ui.context().Update();

    const auto stage_pos = pl_stage->GetAbsoluteOffset(Rml::BoxArea::Border);
    const auto stage_size = pl_stage->GetBox().GetSize(Rml::BoxArea::Border);
    auto* thumb = lobby->QuerySelector(".playlist-thumb-box");
    auto* rm = lobby->GetElementById("test-pl-rm");
    auto* add = lobby->GetElementById("test-pl-add");
    REQUIRE(thumb);
    REQUIRE(rm);
    REQUIRE(add);
    CHECK(stage_size.x == doctest::Approx(1530.0f));
    CHECK(thumb->GetBox().GetSize(Rml::BoxArea::Border).x == doctest::Approx(180.0f));
    CHECK(thumb->GetBox().GetSize(Rml::BoxArea::Border).y == doctest::Approx(100.0f));
    const auto rm_pos = rm->GetAbsoluteOffset(Rml::BoxArea::Border);
    const auto rm_size = rm->GetBox().GetSize(Rml::BoxArea::Border);
    CHECK(rm_pos.x + rm_size.x <= stage_pos.x + stage_size.x);
    CHECK(add->GetBox().GetSize(Rml::BoxArea::Padding).y >= 28.0f);
    lobby->Close();

    auto* results = ui.context().LoadDocument("ui/screens/results.rml");
    REQUIRE(results);
    results->Show();
    auto* panel = results->QuerySelector(".round-panel");
    auto* pl_res = results->GetElementById("playlist-result");
    REQUIRE(panel);
    REQUIRE(pl_res);
    CHECK(pl_res->GetParentNode() != panel);
    pl_res->SetClass("hidden", false);
    pl_res->SetInnerRML(
        "<div id='test-pl-card' class='pl-card'>"
        "<div class='pl-card-seg'><div class='pl-seg pl-seg-cur'><div class='pl-seg-fill' style='width: 50.0%;'></div></div></div>"
        "<div class='pl-card-in'>"
        "<div class='pl-card-left'><div class='pl-card-kicker'>Finished</div><h2 class='pl-card-title'>A Main</h2><div class='pl-card-sc'>1,850</div></div>"
        "<div class='playlist-ring-wrap'><button class='playlist-ring'><span>3</span></button></div>"
        "<div class='pl-card-nx'><div class='pl-card-kicker'>Next</div><h2 class='pl-card-title'>B Main</h2><div class='pl-card-th-box'></div></div>"
        "</div>"
        "<div class='pl-card-ft'><button class='pl-card-ft-btn'><span class='pl-kbd'>Space</span><span>go now</span></button></div>"
        "</div>");
    ui.context().Update();

    auto* card = results->GetElementById("test-pl-card");
    auto* ring_wrap = results->QuerySelector(".playlist-ring-wrap");
    REQUIRE(card);
    REQUIRE(ring_wrap);
    const auto card_pos = card->GetAbsoluteOffset(Rml::BoxArea::Border);
    const auto card_size = card->GetBox().GetSize(Rml::BoxArea::Border);
    CHECK(card_size.x == doctest::Approx(580.0f));
    CHECK(std::abs((card_pos.x + card_size.x * 0.5f) - 960.0f) <= 1.0f);
    CHECK(card_pos.y + card_size.y == doctest::Approx(1080.0f - 28.0f));
    CHECK(ring_wrap->GetBox().GetSize(Rml::BoxArea::Border).x == doctest::Approx(58.0f));
    CHECK(ring_wrap->GetBox().GetSize(Rml::BoxArea::Border).y == doctest::Approx(58.0f));
    results->Close();
}
