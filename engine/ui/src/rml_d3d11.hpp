#pragma once

#include <RmlUi/Core/RenderInterface.h>
#include <d3d11_1.h>
#include <wrl/client.h>

namespace av {

class RmlD3D11 final : public Rml::RenderInterface {
public:
    RmlD3D11(ID3D11Device*, ID3D11DeviceContext*);
    void begin(int width, int height);
    void end();

    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>,
                                                Rml::Span<const int>) override;
    void RenderGeometry(Rml::CompiledGeometryHandle, Rml::Vector2f,
                        Rml::TextureHandle) override;
    void ReleaseGeometry(Rml::CompiledGeometryHandle) override;
    Rml::TextureHandle LoadTexture(Rml::Vector2i&, const Rml::String&) override;
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>, Rml::Vector2i) override;
    void ReleaseTexture(Rml::TextureHandle) override;
    void EnableScissorRegion(bool) override;
    void SetScissorRegion(Rml::Rectanglei) override;
    void SetTransform(const Rml::Matrix4f*) override;

private:
    ID3D11Device* device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext1> context_;
    Microsoft::WRL::ComPtr<ID3DDeviceContextState> ui_state_, prior_state_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertex_shader_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixel_shader_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> layout_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> white_;
    Rml::Matrix4f transform_ = Rml::Matrix4f::Identity();
    D3D11_RECT scissor_{};
    bool clip_{};
    int width_{}, height_{};
};

}
