#pragma once

// agent-smoke-v1: the agents' real smoke clouds (VALORANT particle systems + material shaders),
// ported from the web game's smoke renderer (original/app/site/next/js/CnrSARj_.js: classes dF/gf,
// functions RF/xF/LF/VF/bF/JF, smoke packs smoke-<agent>-<team>.json).
// Packs are converted for D3D11 by tools/smoke_hlsl.py into <content>/smoke/.

#include "av/render/static_map.hpp"

#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <span>
#include <string>

namespace aimval {

struct SmokeNode {
    std::string id;     // stable per cast ("player-jett-<born tick>")
    std::string agent;  // "jett", "omen"
    std::string team;   // "enemy" or "ally"
    double at{};        // seconds (render clock) when the smoke was cast
    std::array<float, 3> position{};  // three.js world metres
    double life{};                     // seconds; > 0 overrides the agent's (Studio smokes)
};

class AgentSmoke {
public:
    AgentSmoke(ID3D11Device*, const std::filesystem::path& root);
    ~AgentSmoke();
    // Call after the world and before the gun. now: render clock in seconds.
    void draw(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
              unsigned width, unsigned height, const av::MapCamera&, double now,
              std::span<const SmokeNode>);
    void reset();
    // first-use-warm-v1: load a smoke pack before its first cast (it reads, decodes and uploads).
    void warm(ID3D11DeviceContext* context, const std::string& agent, const std::string& team)
    {
        (void)pack(context, agent, team);
    }
    // CnrSARj_.js vf get ready: the pack is loaded (a missing pack stays null).
    bool ready(const std::string& agent, const std::string& team) const
    {
        const auto it = packs_.find(agent + "-" + team);
        return it != packs_.end() && it->second;
    }

    struct Pack;
    struct Cloud;

private:
    Pack* pack(ID3D11DeviceContext*, const std::string& agent, const std::string& team);

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    std::filesystem::path dir_;
    std::map<std::string, std::unique_ptr<Pack>> packs_;
    std::map<std::string, std::unique_ptr<Cloud>> clouds_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> view_, host_, zeros_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> white_, black3d_, far_depth_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> point_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> cull_back_, cull_none_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> translucent_, additive_, modulate_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth_write_, depth_read_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> quad_uv_, quad_index_;

    // smoke-hdr-v1: the web's main path (CnrSARj_.js vf render with a scene target). Translucent
    // layers draw linear into a half-float copy of the scene, tested against a copy of the scene
    // depth, then go back to the 8-bit scene encoded to sRGB.
    struct Hdr;
    // Draws the translucent layers through the HDR pass; false = not possible here (fallback).
    bool draw_hdr(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*, unsigned width,
                  unsigned height, const D3D11_RECT& region,
                  const std::function<void(ID3D11ShaderResourceView* scene_depth)>& layers);
    std::unique_ptr<Hdr> hdr_;
    bool hdr_failed_{};
};

} // namespace aimval
