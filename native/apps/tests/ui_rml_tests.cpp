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

