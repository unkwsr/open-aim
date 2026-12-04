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
    auto* maps = lobby->GetElementById("maps");
    auto* types = lobby->GetElementById("types");
    auto* fav = lobby->GetElementById("favorites");
    auto* rank = lobby->GetElementById("rank");
    auto* drills = lobby->GetElementById("drills");
    REQUIRE(quick);
    REQUIRE(maps);
    REQUIRE(types);
    REQUIRE(fav);
    REQUIRE(rank);
    REQUIRE(drills);
    CHECK(quick->GetBox().GetSize(Rml::BoxArea::Border).y == 36);
    CHECK(fav->GetBox().GetSize(Rml::BoxArea::Border).y == 34);
    CHECK(rank->GetBox().GetSize(Rml::BoxArea::Border).y == 34);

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

TEST_CASE("RmlUi main menu fits the Duel panel and four drill columns")
{
    auto rt = make_target(64, 64);
    av::RmlContext ui(rt.device.Get(), rt.gpu.Get(), stage_ui_data("rml-duel-panel"));
    auto* document = ui.context().LoadDocument("ui/screens/lobby.rml");
    REQUIRE(document);
    document->Show();
    auto* drills = document->GetElementById("drills");
    auto* panel = document->GetElementById("duels");
    auto* host = document->QuerySelector("[action='panel-host']");
    auto* solo = document->QuerySelector("[action='panel-solo']");
    auto* join = document->QuerySelector("[action='panel-join']");
    auto* code = document->GetElementById("panel-code");
    REQUIRE(drills);
    REQUIRE(panel);
    REQUIRE(host);
    REQUIRE(solo);
    REQUIRE(join);
    REQUIRE(code);
    std::string cards;
    for (int row = 0; row < 20; ++row) {
        cards += "<div class='drill-row'>";
        for (int column = 0; column < 4; ++column) {
            cards += "<div class='drill es-line'><div class='drill-art'></div></div>";
        }
        cards += "</div>";
    }
    drills->SetInnerRML(cards);
    for (const auto size : {Rml::Vector2i{2560, 1440}, Rml::Vector2i{1920, 1080}}) {
        CAPTURE(size.x);
        ui.context().SetDimensions(size);
        ui.context().Update();
        const auto bounds = [](Rml::Element* el) { return el->GetBox().GetSize(Rml::BoxArea::Border); };
        const auto position = [](Rml::Element* el) { return el->GetAbsoluteOffset(Rml::BoxArea::Border); };
        CHECK(bounds(panel).x == 420);
        CHECK(position(panel).x + bounds(panel).x == size.x);
        CHECK(position(panel).y + bounds(panel).y == size.y);
        CHECK(drills->GetScrollHeight() > drills->GetClientHeight());
        CHECK(bounds(host).y == bounds(solo).y);
        CHECK(bounds(code).y == bounds(join).y);
        auto* first = drills->GetChild(0)->GetChild(0);
        auto* fourth = drills->GetChild(0)->GetChild(3);
        auto* fifth = drills->GetChild(1)->GetChild(0);
        CHECK(position(first).y == position(fourth).y);
        CHECK(position(fifth).y > position(first).y);
        const auto left = position(first).x;
        const auto right = position(panel).x - (position(fourth).x + bounds(fourth).x);
        CHECK(left == doctest::Approx(right));
    }
}
