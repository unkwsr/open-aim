#include "game_shader.hpp"

#include "av/render/shader_cache.hpp"

#include <d3d11shader.h>
#include <d3dcompiler.h>
#include <glm/gtc/type_ptr.hpp>
#include <wrl/client.h>

#include <algorithm>
#include <bit>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <map>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace av::render::game_shader {
namespace {

using Microsoft::WRL::ComPtr;
using nlohmann::json;

void require(HRESULT status, const std::string& action)
{
    if (FAILED(status)) throw std::runtime_error(action + " (" + std::to_string(status) + ")");
}

// The game's axes from ours: z up instead of y, centimeters, a left handed space. As r.xzy in gun_light.
glm::mat4 to_game(const glm::mat4& view_to_world)
{
    glm::mat4 turn{0.f};
    turn[0][0] = turn[1][2] = turn[2][1] = 100.f;
    turn[3][3] = 1.f;
    glm::mat4 world = view_to_world;
    world[3] = {0, 0, 0, 1}; // the camera is the origin
    return turn * world;
}

struct FrameConstants {
    glm::mat4 projection;
    glm::mat4 to_world;
    glm::vec4 gradient;
};

// What the game keeps per particle: rows of its place, cells of its sheet, how far the next one shows and its age, numbers, color, speed.
struct ParticleInstance {
    std::array<glm::vec4, 3> rows;
    glm::ivec4 cells{0};
    glm::vec4 blend{0};
    glm::vec4 numbers, color, speed{0};
    glm::vec4 center{0}, shape{0}; // of a sprite: where and how far its life is over; width, height, turn, picture of the sheet
};

struct ParticleConstants {
    glm::mat4 to_world;
    glm::vec4 color;
    glm::vec4 dynamic;
    glm::vec4 cell;
    glm::vec4 next;
    glm::vec4 speed; // which way it flies in the world, and how fast
};

constexpr char vertex_head[] = R"HLSL(
cbuffer Bones : register(b10) { float4x4 bones[256]; };
cbuffer Frame : register(b0) {
    float4x4 projection;
    float4x4 toWorld;
    float4 gradient; // the third value beside the uv: a place along the resting model
};
struct Vertex {
    float3 p : POSITION;
    float3 n : NORMAL;
    float2 uv : TEXCOORD;
    uint4 joints : BLENDINDICES;
    float4 weights : BLENDWEIGHT;
    float4 tangent : TANGENT;
};
)HLSL";

constexpr char vertex_body[] = R"HLSL(
Out main(Vertex v) {
    float4x4 skin = bones[v.joints.x] * v.weights.x + bones[v.joints.y] * v.weights.y
        + bones[v.joints.z] * v.weights.z + bones[v.joints.w] * v.weights.w;
    float3x3 turn = mul((float3x3)toWorld, (float3x3)skin);
    // times 100: the depth a shader reads from the position's w is in centimeters
    float4 at = mul(projection, float4(mul(skin, float4(v.p, 1)).xyz, 1)) * 100;
    float3 n = normalize(mul(turn, v.n));
    float3 t = mul(turn, v.tangent.xyz);
    // no direction of the uv here: any one that is square to the normal
    if (dot(v.tangent.xyz, v.tangent.xyz) < 1e-8) t = cross(n, abs(n.z) < .9 ? float3(0, 0, 1) : float3(1, 0, 0));
    t = normalize(t - n * dot(n, t));
    float hand = v.tangent.w < 0 ? -1 : 1;
    if (determinant((float3x3)skin) < 0) hand = -hand;
    float4 uv = float4(v.uv, dot(gradient.xyz, v.p) + gradient.w, 0);
    Out o;
)HLSL";

// The inputs a vertex shader has to fill, in the order of their place. Two small ones may share a register.
std::vector<D3D11_SIGNATURE_PARAMETER_DESC> signature(ID3D11ShaderReflection* shader, unsigned inputs)
{
    std::vector<D3D11_SIGNATURE_PARAMETER_DESC> all;
    for (unsigned i = 0; i < inputs; ++i) {
        D3D11_SIGNATURE_PARAMETER_DESC in{};
        require(shader->GetInputParameterDesc(i, &in), "Read a shader input");
        if (in.SystemValueType == D3D_NAME_UNDEFINED || in.SystemValueType == D3D_NAME_POSITION) all.push_back(in); // the rest is made by the GPU
    }
    std::ranges::sort(all, {}, [](const auto& in) { return in.Register * 4 + std::countr_zero(unsigned{in.Mask}); });
    return all;
}

// Output fields that end up in exactly the register and components a pixel shader reads; holes are filled up.
struct Registers {
    std::string fields, values;
    unsigned place = 0, holes = 0; // place: the next free component, counted from the start

    void hole(unsigned count)
    {
        const auto n = "hole" + std::to_string(holes++);
        fields += "    float" + std::to_string(count) + " " + n + " : UNUSED" + std::to_string(holes) + ";\n";
        values += "    o." + n + " = 0;\n";
        place += count;
    }
    void fill()
    {
        if (place % 4) hole(4 - place % 4);
    }
    void add(const D3D11_SIGNATURE_PARAMETER_DESC& in, const std::string& value)
    {
        const unsigned first = std::countr_zero(unsigned{in.Mask}), at = in.Register * 4 + first;
        if (at < place) throw std::runtime_error("two inputs on one place in register " + std::to_string(in.Register));
        while (place < at) hole(std::min(4 - place % 4, at - place));
        const auto count = static_cast<unsigned>(std::popcount(unsigned{in.Mask})), n = place;
        const bool position = in.SystemValueType == D3D_NAME_POSITION;
        fields += "    float" + std::to_string(count) + " v" + std::to_string(n) + " : " +
            (position ? std::string{"SV_Position"} : in.SemanticName + std::to_string(in.SemanticIndex)) + ";\n";
        values += "    o.v" + std::to_string(n) + " = ((float4)(" + value + "))." + std::string{"xyzw"}.substr(0, count) + ";\n";
        place += count;
    }
};

// A vertex shader whose outputs lie register for register where the pixel shader reads them.
std::string vertex_source(ID3D11ShaderReflection* shader, unsigned inputs)
{
    const auto inputs_of = signature(shader, inputs);
    Registers out;
    for (const auto& in : inputs_of) {
        const std::string semantic = in.SemanticName;
        const bool position = in.SystemValueType == D3D_NAME_POSITION;
        const char* value = "0";
        if (position) value = "at";
        else if (semantic == "COLOR") value = "1";
        else if (semantic == "TEXCOORD") {
            if (in.SemanticIndex == 0) value = "uv";
            else if (in.SemanticIndex == 7) value = "float4(0, 0, 0, 1)"; // no fog on the gun
            else if (in.SemanticIndex == 10) value = "float4(t, 0)";
            else if (in.SemanticIndex == 11) value = "float4(n, hand)";
        }
        out.add(in, value);
    }
    out.fill();
    return vertex_head + ("struct Out {\n" + out.fields) + "};\n" + vertex_body + out.values + "    return o;\n}\n";
}

// The same around the effects' own vertex shader. Meters in the view become centimeters around the camera.
std::string particle_source(ID3D11ShaderReflection* shader, unsigned inputs, std::string_view effect_source)
{
    const auto inputs_of = signature(shader, inputs);
    // A sprite's shader reads its numbers, color and picture place from TEXCOORD1, 2 and 3; a mesh's from COLOR and TEXCOORD0.
    const bool sprite = std::ranges::none_of(inputs_of, [](const auto& entry) {
        const std::string_view semantic = entry.SemanticName;
        return semantic == "COLOR" || (semantic == "TEXCOORD" && entry.SemanticIndex == 0);
    });
    // A ribbon's has its picture place packed, the color in TEXCOORD3 and the numbers in 4.
    const bool ribbon = std::ranges::any_of(inputs_of, [](const auto& entry) {
        return std::string_view{entry.SemanticName} == "PACKED_TEXCOORDS";
    });
    Registers out;
    for (const auto& in : inputs_of) {
        const std::string semantic = in.SemanticName;
        const bool position = in.SystemValueType == D3D_NAME_POSITION;
        const char* value = nullptr;
        if (position) value = "p.clip * 100";
        else if (semantic == "COLOR") value = in.SemanticIndex == 0 ? "p.color" : in.SemanticIndex == 1 ? "particleColor" : in.SemanticIndex == 2 ? "particleNumbers" : nullptr;
        else if (semantic == "TEXCOORD") {
            if (in.SemanticIndex == 0) value = "float4(cell, p.uv1.yx)"; // the second set comes swapped
            else if (ribbon && in.SemanticIndex == 3) value = "particleColor * p.color";
            else if (ribbon && in.SemanticIndex == 4) value = "particleNumbers";
            else if (sprite && in.SemanticIndex == 1) value = "particleNumbers";
            else if (sprite && in.SemanticIndex == 2) value = "particleColor * p.color";
            else if (sprite && in.SemanticIndex >= 3 && in.SemanticIndex <= 6) value = "float4(cell, cell)"; // a sprite's sets are all the same
            else if (in.SemanticIndex == 7) value = "float4(0, 0, 0, 1)"; // no fog
            else if (in.SemanticIndex == 8 || in.SemanticIndex == 9) value = "float4(at, p.clip.w * 100)";
            else if (in.SemanticIndex == 10) value = "float4(t, particleNext.z)";
            else if (in.SemanticIndex == 11) value = "float4(n, 1)";
        } else if (semantic == "PACKED_TEXCOORDS") value = "float4(cell, p.uv1)";
        else if (semantic == "PARTICLE_SUBUVS") value = "float4(cell, p.uv * particleCell.xy + particleNext.xy)";
        else if (semantic == "PARTICLE_TIME") value = "particleNext.wwww";
        else if (semantic == "PARTICLE_VELOCITY") value = "particleSpeed";
        else if (semantic == "OUTCLIPDIST") value = "1"; // nothing is cut off
        if (!value && in.ReadWriteMask) throw std::runtime_error("a particle has no " + semantic + std::to_string(in.SemanticIndex));
        out.add(in, value ? value : "0");
    }
    out.fill();
    return std::string{effect_source} +
        "\ncbuffer GameParticle : register(b13) { float4x4 particleToWorld; float4 particleColor; float4 particleNumbers;\n"
        "float4 particleCell; float4 particleNext; float4 particleSpeed; };\nstruct GameOut {\n" + out.fields +
        "};\nGameOut game_main(Vertex v) {\n    Pixel p = vs_main(v);\n    float2 cell = p.uv * particleCell.xy + particleCell.zw;\n    float3 at = mul(particleToWorld, float4(p.p, 1)).xyz;\n"
        "    float3 n = normalize(mul((float3x3)particleToWorld, p.n));\n"
        "    float3 t = normalize(cross(n, abs(n.z) < .9 ? float3(0, 0, 1) : float3(1, 0, 0)));\n    GameOut o;\n" + out.values +
        "    return o;\n}\n";
}

// The noise the game's materials read from a small volume: a gradient per lattice point (rgb) and its product with the
// point's place (alpha). Made here, not taken from the game; it repeats after 15 points.
ComPtr<ID3D11ShaderResourceView> noise_volume(ID3D11Device* device)
{
    constexpr unsigned side = 16;
    constexpr int edges[12][3]{{0, 1, 1}, {0, 1, -1}, {0, -1, 1}, {0, -1, -1}, {1, 0, 1}, {1, 0, -1},
                               {-1, 0, 1}, {-1, 0, -1}, {1, 1, 0}, {1, -1, 0}, {-1, 1, 0}, {-1, -1, 0}};
    std::vector<std::uint8_t> texels;
    texels.reserve(side * side * side * 4);
    for (unsigned z = 0; z < side; ++z) {
        for (unsigned y = 0; y < side; ++y) {
            for (unsigned x = 0; x < side; ++x) {
                std::uint32_t h = (x % 15) * 374761393u + (y % 15) * 668265263u + (z % 15) * 2147483647u + 1274126177u;
                h = (h ^ (h >> 13)) * 1274126177u;
                h ^= h >> 16;
                const auto& g = edges[h % 12];
                for (const int v : g) texels.push_back(static_cast<std::uint8_t>(127 + 127 * v));
                texels.push_back(static_cast<std::uint8_t>(127 + g[0] * static_cast<int>(x) + g[1] * static_cast<int>(y) +
                                                           g[2] * static_cast<int>(z)));
            }
        }
    }
    const D3D11_TEXTURE3D_DESC desc{side, side, side, 1, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_USAGE_IMMUTABLE,
                                    D3D11_BIND_SHADER_RESOURCE, 0, 0};
    const D3D11_SUBRESOURCE_DATA data{texels.data(), side * 4, side * side * 4};
    ComPtr<ID3D11Texture3D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    require(device->CreateTexture3D(&desc, &data, &texture), "Create the noise volume");
    require(device->CreateShaderResourceView(texture.Get(), nullptr, &view), "Create the noise volume view");
    return view;
}

// Volumetric fog of a place without any: adds no light, lets everything through.
ComPtr<ID3D11ShaderResourceView> no_fog(ID3D11Device* device)
{
    const std::uint32_t texel = 0xff000000u;
    const D3D11_TEXTURE3D_DESC desc{1, 1, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    const D3D11_SUBRESOURCE_DATA data{&texel, 4, 4};
    ComPtr<ID3D11Texture3D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    require(device->CreateTexture3D(&desc, &data, &texture), "Create the fog stand-in");
    require(device->CreateShaderResourceView(texture.Get(), nullptr, &view), "Create the fog stand-in view");
    return view;
}

// A shadow map that never shadows.
ComPtr<ID3D11ShaderResourceView> white(ID3D11Device* device)
{
    const std::uint32_t texel = 0xffffffffu;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    const D3D11_SUBRESOURCE_DATA data{&texel, 4, 0};
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    require(device->CreateTexture2D(&desc, &data, &texture), "Create the shadow stand-in");
    require(device->CreateShaderResourceView(texture.Get(), nullptr, &view), "Create the shadow stand-in view");
    return view;
}

// For effects that fade out in front of a surface when nobody knows what is behind them.
ComPtr<ID3D11ShaderResourceView> nothing_near(ID3D11Device* device)
{
    const float far_away = 1e6f;
    const D3D11_TEXTURE2D_DESC desc{1, 1, 1, 1, DXGI_FORMAT_R32_FLOAT, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    const D3D11_SUBRESOURCE_DATA data{&far_away, 4, 0};
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    require(device->CreateTexture2D(&desc, &data, &texture), "Create the distance stand-in");
    require(device->CreateShaderResourceView(texture.Get(), nullptr, &view), "Create the distance stand-in view");
    return view;
}

// Skins load beside a running round, so `first` goes in with the buffer: the immediate context is the render thread's alone.
ComPtr<ID3D11Buffer> constant_buffer(ID3D11Device* device, std::size_t bytes, const void* first = nullptr)
{
    const D3D11_BUFFER_DESC desc{static_cast<UINT>(bytes), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    const D3D11_SUBRESOURCE_DATA data{first, 0, 0};
    ComPtr<ID3D11Buffer> buffer;
    require(device->CreateBuffer(&desc, first ? &data : nullptr, &buffer), "Create a shader's numbers");
    return buffer;
}

// A table of colors: a few rows (or columns), one for each color of the skin.
bool few_rows(ID3D11ShaderResourceView* view)
{
    if (!view) return false;
    ComPtr<ID3D11Resource> resource;
    view->GetResource(&resource);
    ComPtr<ID3D11Texture2D> picture;
    if (FAILED(resource.As(&picture))) return false;
    D3D11_TEXTURE2D_DESC desc{};
    picture->GetDesc(&desc);
    return std::min(desc.Width, desc.Height) < 32;
}

// A cube picture of a material: "AVCUBE01", then format (DXGI), size and mips as 32 bit numbers,
// then every mip with its six faces, biggest first.
ComPtr<ID3D11ShaderResourceView> cube_picture(ID3D11Device* device, std::span<const std::byte> file)
{
    std::array<std::uint32_t, 3> head{};
    if (file.size() < 20 || std::memcmp(file.data(), "AVCUBE01", 8) != 0) throw std::runtime_error("bad cube picture");
    std::memcpy(head.data(), file.data() + 8, sizeof head);
    const auto [format, size, mips] = head;
    const bool blocks = format == DXGI_FORMAT_BC6H_UF16 || format == DXGI_FORMAT_BC6H_SF16 || format == DXGI_FORMAT_BC7_UNORM;
    const std::size_t each = blocks ? 16 : format == DXGI_FORMAT_R16G16B16A16_FLOAT ? 8 : format == DXGI_FORMAT_B8G8R8A8_UNORM ? 4 : 0;
    if (!each || !size || size > 4096 || !mips || mips > 13) throw std::runtime_error("cube picture of an unknown kind");
    std::vector<D3D11_SUBRESOURCE_DATA> data(std::size_t{6} * mips);
    std::size_t at = 20;
    for (std::uint32_t mip = 0; mip < mips; ++mip) {
        const std::size_t side = std::max(1u, size >> mip), across = blocks ? (side + 3) / 4 : side, bytes = across * across * each;
        for (std::size_t face = 0; face < 6; ++face, at += bytes) {
            if (at + bytes > file.size()) throw std::runtime_error("cube picture cut short");
            data[face * mips + mip] = {file.data() + at, static_cast<UINT>(across * each), 0};
        }
    }
    const D3D11_TEXTURE2D_DESC desc{size, size, mips, 6, static_cast<DXGI_FORMAT>(format), {1, 0}, D3D11_USAGE_IMMUTABLE,
                                    D3D11_BIND_SHADER_RESOURCE, 0, D3D11_RESOURCE_MISC_TEXTURECUBE};
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    require(device->CreateTexture2D(&desc, data.data(), &texture), "Create a cube picture");
    require(device->CreateShaderResourceView(texture.Get(), nullptr, &view), "Create a cube picture");
    return view;
}

// A flat picture with light above 1: "AVFLOAT1", width and height, then half floats.
ComPtr<ID3D11ShaderResourceView> float_picture(ID3D11Device* device, std::span<const std::byte> file)
{
    std::array<std::uint32_t, 2> size{};
    if (file.size() < 16 || std::memcmp(file.data(), "AVFLOAT1", 8) != 0) throw std::runtime_error("bad float picture");
    std::memcpy(size.data(), file.data() + 8, sizeof size);
    const auto [w, h] = size;
    if (!w || !h || w > 8192 || h > 8192 || file.size() < 16 + std::size_t{w} * h * 8) throw std::runtime_error("bad float picture");
    const D3D11_TEXTURE2D_DESC desc{w, h, 1, 1, DXGI_FORMAT_R16G16B16A16_FLOAT, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    const D3D11_SUBRESOURCE_DATA data{file.data() + 16, w * 8, 0};
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    require(device->CreateTexture2D(&desc, &data, &texture), "Create a float picture");
    require(device->CreateShaderResourceView(texture.Get(), nullptr, &view), "Create a float picture");
    return view;
}

enum class Live { world_to_clip, to_world, flipped, sv_to_world, view_size, time, forward, ortho, sun, sun_light, ambient, place, place_tint, cube_gain, cube_mips, object, axes, view_axes, ambient_sh, to_local, local_shift, cell_size, sprite_right, sprite_down, sheet, mesh_to_world, pre_exposure, view_to_world };

struct LiveName {
    const char* name;
    Live value;
    unsigned floats;
};
constexpr LiveName live_names[]{
    {"worldToClip", Live::world_to_clip, 16}, // for a vertex shader, centimeters
    {"toWorld", Live::to_world, 16},      // the view's place in the world
    {"meshToWorld", Live::mesh_to_world, 16}, // the mesh's own place, from its own space
    {"flipped", Live::flipped, 1},        // the game's flags, a whole number: may move its surface, is mirrored
    {"svToWorld", Live::sv_to_world, 16}, // pixel and depth to the world around the camera, four rows
    {"viewSize", Live::view_size, 4},     // width, height, 1 / width, 1 / height
    {"time", Live::time, 1},
    {"forward", Live::forward, 3},
    {"preExposure", Live::pre_exposure, 1},
    {"ortho", Live::ortho, 1},
    {"sun", Live::sun, 3},
    {"sunLight", Live::sun_light, 3},
    {"ambient", Live::ambient, 3},
    {"place", Live::place, 1},            // the light at the gun: how much red,
    {"placeTint", Live::place_tint, 2},   // then green and blue
    {"cubeGain", Live::cube_gain, 1},
    {"cubeMips", Live::cube_mips, 1},
    {"object", Live::object, 3},          // where the mesh stands
    {"axes", Live::axes, 12},             // the mesh's own directions in the world, mirrored only in a left hand
    {"toLocal", Live::to_local, 12},      // world directions to the mesh's own, three rows
    {"viewAxes", Live::view_axes, 12},     // world to view: per axis of the world its share of right, up and forward
    {"viewToWorld", Live::view_to_world, 12}, // the way back: right, up and forward in the world
    {"ambientSh", Live::ambient_sh, 12},   // the even light as the first of nine shapes, the others are 0
    {"cellSize", Live::cell_size, 2},     // of a particle's sheet of pictures
    {"spriteRight", Live::sprite_right, 4}, // where the picture's sides point, and 1: they are given
    {"spriteDown", Live::sprite_down, 4},
    {"sheet", Live::sheet, 4},             // pictures across and down, and one over that
    {"localShift", Live::local_shift, 3}, // the fourth, for places
};

class Loaded final : public Material {
public:
    void bind(ID3D11DeviceContext* context, const Frame& frame, const glm::mat4& component) override
    {
        const glm::mat4 world = to_game(frame.view_to_world);
        const FrameConstants constants{frame.projection, world, gradient};
        context->UpdateSubresource(frame_buffer.Get(), 0, nullptr, &constants, 0, 0);
        inputs(context, frame, world, component);
        context->VSSetShader(vertex.Get(), nullptr, 0);
        if (own_layout && buffers) {
            if (!frame.plain) throw std::runtime_error("a plain mesh without its buffers");
            const std::array views{frame.plain->uv.Get(), frame.plain->axes.Get(), frame.plain->color.Get()};
            for (std::size_t i = 0; i < views.size(); ++i)
                if ((*buffers)[i] >= 0) context->VSSetShaderResources(static_cast<UINT>((*buffers)[i]), 1, &views[i]);
            context->IASetInputLayout(own_layout.Get());
        } else if (own_layout) {
            D3D11_MAPPED_SUBRESOURCE mapping{};
            require(context->Map(bones.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapping), "Map a shader's bones");
            auto* rows = static_cast<glm::vec4*>(mapping.pData);
            // Our bones end in the view. The game's stay in the mesh's own space (meshToWorld leads on from there), and
            // that space has its second axis the other way round.
            const glm::mat4 turn = glm::scale(glm::mat4{1}, glm::vec3{1, -1, 1}), back = turn * glm::inverse(component);
            for (std::size_t i = 0; i < std::min(frame.bones.size(), most_bones); ++i) {
                const glm::mat4 turned = glm::transpose(back * frame.bones[i] * turn);
                for (int row = 0; row < 3; ++row) *rows++ = turned[row];
            }
            context->Unmap(bones.Get(), 0);
            context->VSSetShaderResources(bone_slot, 1, bone_view.GetAddressOf());
            context->IASetInputLayout(own_layout.Get());
        } else {
            context->VSSetConstantBuffers(0, 1, frame_buffer.GetAddressOf());
        }
        context->PSSetShader(pixel.Get(), nullptr, 0);
        context->OMSetBlendState(blend.Get(), nullptr, UINT_MAX);
        context->RSSetState(raster[frame.mirrored ? 1 : 0].Get());
    }

    void bind_particle(ID3D11DeviceContext* context, const Frame& frame, const glm::mat4& component, const Particle& particle) override
    {
        const glm::mat4 world = to_game(frame.view_to_world);
        const glm::vec4 speed = particle.flight.w > 0.f ? glm::vec4{glm::normalize(glm::mat3(world) * glm::vec3(particle.flight)), particle.flight.w} : glm::vec4{0};
        const ParticleConstants constants{world, particle.color, particle.dynamic, particle.cell, particle.next, speed};
        context->UpdateSubresource(frame_buffer.Get(), 0, nullptr, &constants, 0, 0);
        cell = {particle.cell.x, particle.cell.y};
        inputs(context, frame, world, component);
        if (own_layout) {
            const glm::mat4 rows = glm::transpose(world * component);
            const glm::vec2 one = glm::max(glm::abs(cell), glm::vec2{1e-6f});
            const glm::vec2 sheet = glm::round(1.f / one), at = glm::round(glm::vec2{particle.cell.z, particle.cell.w} / one);
            const ParticleInstance now{{rows[0], rows[1], rows[2]},
                                       glm::ivec4(glm::round(glm::vec4{glm::vec2{particle.cell.z, particle.cell.w} / one, glm::vec2{particle.next} / one})),
                                       {particle.next.z, particle.next.w, 0, 0}, particle.dynamic, particle.color,
                                       speed,
                                       {glm::vec3{world * component[3]}, particle.next.w},
                                       {glm::length(glm::vec3{world * component[0]}), glm::length(glm::vec3{world * component[1]}), 0,
                                        at.x + at.y * sheet.x + (std::min)(particle.next.z, .999f)}};
            context->UpdateSubresource(instance.Get(), 0, nullptr, &now, 0, 0);
            ID3D11Buffer* const more[2]{particle.axes, instance.Get()};
            const UINT strides[2]{2 * sizeof(glm::vec4), 0}, offsets[2]{};
            context->IASetVertexBuffers(1, 2, more, strides, offsets);
            context->IASetInputLayout(own_layout.Get());
        }
        context->VSSetConstantBuffers(13, 1, frame_buffer.GetAddressOf());
        context->VSSetShader(vertex.Get(), nullptr, 0);
        context->PSSetShader(pixel.Get(), nullptr, 0);
        context->OMSetBlendState(blend.Get(), nullptr, UINT_MAX);
    }

    [[nodiscard]] bool see_through() const override { return behind; }
    [[nodiscard]] bool modulates() const override { return factor; }
    [[nodiscard]] bool reads_scene() const override { return std::ranges::any_of(textures, &Texture::scene); }
    [[nodiscard]] bool reads_marks() const override { return std::ranges::any_of(textures, &Texture::marks); }
    [[nodiscard]] bool own_vertices() const override { return own_layout != nullptr; }
    [[nodiscard]] bool plain() const override { return buffers.has_value(); }

    struct Block {
        unsigned slot{};
        std::vector<float> numbers;
        bool live{};
        ComPtr<ID3D11Buffer> buffer;
        bool vertex{};
    };
    struct LiveItem {
        std::size_t block{}, at{};
        Live value{};
    };
    // Numbers a script of the skin moves during an event. They keep their last value, as the game's do.
    struct Move {
        std::size_t clock{}, block{};
        std::vector<std::size_t> at;
        std::vector<float> times, rows; // a row of `at` numbers for every time
        float before{-1};
        bool done{true};
        std::array<float, 2> loop{0, 0}; // this stretch again and again once it is over
        float turn{-1};                  // started anew it goes on from where it is, up to this time
        std::vector<float> from;
        std::array<float, 2> counts{0, 0}; // a kill's own at this many kills of the round: from, up to
        bool counted() const { return counts[1] > 0.f; }
    };
    // What a move follows: clocks of an event, then states (they have no end and the last word).
    enum Clock : std::size_t { magazine = 4, held = 5, kill = 6, kills = 7, meter = 8 };
    static constexpr bool is_state(std::size_t clock) { return clock == kills || clock == meter; }
    struct Texture {
        unsigned slot{}, sampler{};
        ID3D11ShaderResourceView* view{};
        bool cube{}, clamp{}, vertex{}, distance{}, scene{}, marks{};
        ComPtr<ID3D11SamplerState> own{}; // when it goes on differently in its two directions, or mirrored
    };
    static constexpr std::size_t most_bones = 256;

    ComPtr<ID3D11PixelShader> pixel;
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11Buffer> frame_buffer, bones, instance;
    ComPtr<ID3D11ShaderResourceView> bone_view;
    ComPtr<ID3D11InputLayout> own_layout; // with the game's own vertex shader only
    unsigned bone_slot{};
    bool own_space{}; // the points come in the game's own space (MoreVertex)
    std::optional<std::array<int, 3>> buffers; // slots of a plain mesh's data: texture coordinates, axes, colours
    ComPtr<ID3D11SamplerState> wrapped, clamped;
    ComPtr<ID3D11BlendState> blend;
    std::array<ComPtr<ID3D11RasterizerState>, 2> raster;
    std::vector<ComPtr<ID3D11ShaderResourceView>> own;
    std::vector<Block> blocks;
    std::vector<LiveItem> live;
    std::vector<Move> moves;
    std::vector<Texture> textures;
    glm::vec4 gradient{0};
    bool behind{}, factor{};
    glm::vec2 cell{1}; // of the particle that is drawn

private:
    // The numbers and pictures of both shaders.
    void inputs(ID3D11DeviceContext* context, const Frame& frame, const glm::mat4& world, const glm::mat4& component)
    {
        for (const auto& item : live) write(item, frame, world, component);
        move(frame.clocks);
        for (auto& block : blocks) {
            if (block.live) context->UpdateSubresource(block.buffer.Get(), 0, nullptr, block.numbers.data(), 0, 0);
            if (block.vertex) context->VSSetConstantBuffers(block.slot, 1, block.buffer.GetAddressOf());
            else context->PSSetConstantBuffers(block.slot, 1, block.buffer.GetAddressOf());
        }
        for (const auto& t : textures) {
            ID3D11ShaderResourceView* view = t.cube ? frame.cube : t.distance && frame.distance ? frame.distance
                : t.scene ? frame.scene : t.marks ? frame.marks : t.view;
            if (t.vertex) {
                context->VSSetShaderResources(t.slot, 1, &view);
                context->VSSetSamplers(t.sampler, 1, (t.own ? t.own : t.clamp ? clamped : wrapped).GetAddressOf());
                continue;
            }
            context->PSSetShaderResources(t.slot, 1, &view);
            context->PSSetSamplers(t.sampler, 1, (t.own ? t.own : t.clamp ? clamped : wrapped).GetAddressOf());
        }
    }

    void move(const decltype(Frame::clocks)& clocks)
    {
        // the event that began last has the last word
        const auto age = [&](const Move& m) { return is_state(m.clock) ? 0.f : m.counted() ? -.5f : clocks[m.clock]; };
        std::ranges::stable_sort(moves, [&](const Move& a, const Move& b) { return age(a) > age(b); });
        for (auto& m : moves) {
            const float now = clocks[m.clock], end = m.times.back();
            if (m.counted() && (clocks[kills] < m.counts[0] || clocks[kills] >= m.counts[1])) {
                m.before = -1.f;
                m.done = true;
                continue;
            }
            if (is_state(m.clock)) {
                if (m.clock == meter && now <= Frame::meter_off) continue;
                const auto next = static_cast<std::size_t>(std::ranges::upper_bound(m.times, now) - m.times.begin());
                const std::size_t b = std::min(next, m.times.size() - 1), a = next ? next - 1 : 0, n = m.at.size();
                const float part = m.clock == meter && b > a ? (now - m.times[a]) / (m.times[b] - m.times[a]) : 0.f;
                for (std::size_t i = 0; i < n; ++i)
                    blocks[m.block].numbers[m.at[i]] = std::lerp(m.rows[a * n + i], m.rows[b * n + i], part);
                continue;
            }
            const bool magazine = m.clock == Clock::magazine, loops = m.loop[1] > m.loop[0];
            if (m.turn >= 0.f && now >= 0.f && (m.before < 0.f || now < m.before)) {
                m.from.clear();
                for (const auto at : m.at) m.from.push_back(blocks[m.block].numbers[at]);
            }
            if (now < 0.f ? m.done : !magazine && m.done && m.before >= 0.f && now >= m.before) {
                m.before = now;
                continue;
            }
            const float at = now < 0.f ? end // broken off: the script sets the end
                : loops && now >= m.loop[1] ? m.loop[0] + std::fmod(now - m.loop[0], m.loop[1] - m.loop[0]) : std::min(now, end);
            m.done = now < 0.f || (!magazine && !loops && now >= end);
            m.before = now;
            const auto next = static_cast<std::size_t>(std::ranges::upper_bound(m.times, at) - m.times.begin());
            const std::size_t b = std::min(next, m.times.size() - 1), a = next ? next - 1 : 0, n = m.at.size();
            const float part = b > a ? (at - m.times[a]) / (m.times[b] - m.times[a]) : 0.f;
            const bool goes_on = now >= 0.f && now <= m.turn && m.from.size() == n;
            const auto turn = !goes_on ? 0 : static_cast<std::size_t>(std::ranges::lower_bound(m.times, m.turn) - m.times.begin());
            for (std::size_t i = 0; i < n; ++i) {
                float value = std::lerp(m.rows[a * n + i], m.rows[b * n + i], part);
                // never back towards where the first stretch began
                if (goes_on) value = m.rows[turn * n + i] < m.rows[i] ? std::min(value, m.from[i]) : std::max(value, m.from[i]);
                blocks[m.block].numbers[m.at[i]] = value;
            }
        }
    }

    void write(const LiveItem& item, const Frame& frame, const glm::mat4& world, const glm::mat4& component)
    {
        float* out = blocks[item.block].numbers.data() + item.at;
        const auto put = [&](const auto& v) { std::memcpy(out, glm::value_ptr(v), sizeof(v)); };
        switch (item.value) {
        case Live::world_to_clip: put(frame.projection * 100.f * glm::inverse(world)); break;
        case Live::to_world: put(world); break;
        case Live::mesh_to_world: put(own_space ? world * component * glm::scale(glm::mat4{1}, glm::vec3{1, -1, 1}) : world * component); break;
        case Live::flipped: {
            const std::uint32_t flag = (glm::determinant(glm::mat3(component)) < 0 ? 64u : 0u) | 0x8000u;
            std::memcpy(out, &flag, sizeof flag);
            break;
        }
        case Live::sv_to_world: {
            // pixel -> -1..1 -> view -> world, the rows a shader adds up as x, y, z and the constant
            glm::mat4 screen{1.f};
            screen[0][0] = 2.f / frame.size.x;
            screen[1][1] = -2.f / frame.size.y;
            screen[3][0] = -1.f;
            screen[3][1] = 1.f;
            put(world * glm::inverse(frame.projection) * screen);
            break;
        }
        case Live::view_axes: {
            // Directions only: `world` also turns meters into centimeters, the game's own rows are of length 1.
            const glm::mat3 axes = glm::mat3{world} / 100.f;
            glm::mat3x4 rows{0.f};
            for (int i = 0; i < 3; ++i) rows[i] = {axes[0][i], axes[1][i], -axes[2][i], 0.f};
            put(rows);
            break;
        }
        case Live::view_to_world: put(glm::mat3x4{glm::vec4{glm::vec3{world[0]} / 100.f, 0}, glm::vec4{glm::vec3{world[1]} / 100.f, 0}, glm::vec4{-glm::vec3{world[2]} / 100.f, 0}}); break;
        case Live::ambient_sh: { // the shader takes .886227 of it
            glm::mat3x4 rows{0.f};
            for (int i = 0; i < 3; ++i) rows[i].x = frame.ambient[i] / .886227f;
            put(rows);
            break;
        }
        case Live::view_size: put(glm::vec4{frame.size, 1.f / frame.size}); break;
        case Live::time: *out = frame.seconds; break;
        case Live::pre_exposure: *out = frame.pre_exposure; break;
        case Live::forward: put(glm::normalize(glm::vec3(world * glm::vec4{0, 0, -1, 0}))); break;
        case Live::ortho: *out = frame.projection[3][3] > .5f ? 1.f : 0.f; break;
        case Live::sun_light: put(frame.sun_light); break;
        case Live::sun: put(glm::normalize(glm::vec3(world * glm::vec4{frame.sun, 0}))); break;
        case Live::ambient: put(frame.ambient); break;
        case Live::place: *out = frame.place; break;
        case Live::place_tint: put(frame.place / std::max(frame.ambient.x, 1e-3f) * glm::vec2(frame.ambient.y, frame.ambient.z)); break;
        case Live::cube_gain: *out = frame.cube_gain; break;
        case Live::cube_mips: *out = frame.cube_mips; break;
        case Live::object: put(glm::vec3((world * component)[3])); break;
        case Live::axes: {
            glm::mat3 axes{world * component};
            axes[1] = -axes[1]; // the packs' y
            for (int i = 0; i < 3; ++i) {
                const glm::vec4 row{glm::normalize(axes[i]), 0.f};
                std::memcpy(out + i * 4, glm::value_ptr(row), sizeof row);
            }
            break;
        }
        case Live::cell_size: put(cell); break;
        case Live::sprite_right: put(glm::vec4{glm::normalize(glm::vec3{world * component[0]}), 1.f}); break;
        case Live::sprite_down: put(glm::vec4{-glm::normalize(glm::vec3{world * component[1]}), 1.f}); break;
        case Live::sheet: {
            const glm::vec2 one = glm::max(glm::abs(cell), glm::vec2{1e-6f});
            put(glm::vec4{glm::round(1.f / one), one});
            break;
        }
        case Live::local_shift:
        case Live::to_local: {
            // The packs keep the mesh right handed; the game's own space is the mirrored one.
            glm::mat3 axes{world * component};
            for (int i = 0; i < 3; ++i) axes[i] = glm::normalize(axes[i]);
            if (glm::determinant(axes) < 0) axes[1] = -axes[1];
            const glm::mat3 local = glm::transpose(axes);
            if (item.value == Live::local_shift) {
                put(-(local * glm::vec3((world * component)[3])));
                break;
            }
            for (int i = 0; i < 3; ++i) {
                const glm::vec4 row{local[i], 0.f};
                std::memcpy(out + i * 4, glm::value_ptr(row), sizeof row);
            }
            break;
        }
        }
    }
};

// The same for a mesh an emitter draws: its vertices, their axes, and the particle, one for all vertices.
void particle_vertex_shader(ID3D11Device* device, const json& spec, const Material::Bytes& bytes, Loaded& out)
{
    const auto code = bytes(spec.at("vs").get<std::string>());
    ComPtr<ID3D11ShaderReflection> shader;
    require(D3DReflect(code.data(), code.size(), IID_PPV_ARGS(&shader)), "Read the vertex shader");
    D3D11_SHADER_DESC about{};
    require(shader->GetDesc(&about), "Describe the vertex shader");
    if (D3D11_SHVER_GET_TYPE(about.Version) != D3D11_SHVER_VERTEX_SHADER) throw std::runtime_error("not a vertex shader");
    constexpr auto four = DXGI_FORMAT_R32G32B32A32_FLOAT;
    const bool sprite = spec.value("sprite", false);
    const auto row = [](unsigned i) { return static_cast<unsigned>(offsetof(ParticleInstance, rows) + i * sizeof(glm::vec4)); };
    std::vector<D3D11_INPUT_ELEMENT_DESC> layout;
    for (unsigned i = 0; i < about.InputParameters; ++i) {
        D3D11_SIGNATURE_PARAMETER_DESC in{};
        require(shader->GetInputParameterDesc(i, &in), "Read a vertex input");
        if (in.SystemValueType != D3D_NAME_UNDEFINED) continue;
        D3D11_INPUT_ELEMENT_DESC e{"ATTRIBUTE", in.SemanticIndex, four, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0};
        const auto from = [&](unsigned slot, std::size_t at, DXGI_FORMAT format = DXGI_FORMAT_R32G32B32A32_FLOAT) {
            e.InputSlot = slot;
            e.AlignedByteOffset = static_cast<UINT>(at);
            e.Format = format;
        };
        if (sprite) {
            switch (in.SemanticIndex) {
            case 0: case 1: from(2, offsetof(ParticleInstance, center)); break;
            case 2: from(2, offsetof(ParticleInstance, shape)); break;
            case 3: from(2, offsetof(ParticleInstance, color)); break;
            case 4: from(0, offsetof(ParticleVertex, uv), DXGI_FORMAT_R32G32_FLOAT); break;
            case 5: from(2, offsetof(ParticleInstance, numbers)); break;
            default:
                if (in.ReadWriteMask) throw std::runtime_error("vertex input " + std::to_string(in.SemanticIndex) + " of a sprite is not known");
            }
            layout.push_back(e);
            continue;
        }
        switch (in.SemanticIndex) {
        case 0: from(0, offsetof(ParticleVertex, position), DXGI_FORMAT_R32G32B32_FLOAT); break;
        case 1: from(1, 0); break;
        case 2: from(1, sizeof(glm::vec4)); break;
        case 3: from(0, offsetof(ParticleVertex, color)); break;
        case 4: from(0, offsetof(ParticleVertex, uv), DXGI_FORMAT_R32G32_FLOAT); break;
        case 5: from(0, offsetof(ParticleVertex, uv1), DXGI_FORMAT_R32G32_FLOAT); break;
        case 6: from(0, offsetof(ParticleVertex, uv2), DXGI_FORMAT_R32G32_FLOAT); break;
        case 7: from(0, offsetof(ParticleVertex, uv3), DXGI_FORMAT_R32G32_FLOAT); break;
        case 8: case 9: case 10: from(2, row(in.SemanticIndex - 8)); break;
        case 11: from(2, offsetof(ParticleInstance, cells), DXGI_FORMAT_R32G32B32A32_SINT); break;
        case 12: from(2, offsetof(ParticleInstance, blend)); break;
        case 13: from(2, offsetof(ParticleInstance, numbers)); break;
        case 14: from(2, offsetof(ParticleInstance, color)); break;
        case 15: from(2, offsetof(ParticleInstance, speed)); break;
        default:
            if (in.ReadWriteMask) throw std::runtime_error("vertex input " + std::to_string(in.SemanticIndex) + " of a particle is not known");
        }
        layout.push_back(e);
    }
    require(device->CreateVertexShader(code.data(), code.size(), nullptr, &out.vertex), "Create the game's vertex shader");
    require(device->CreateInputLayout(layout.data(), static_cast<UINT>(layout.size()), code.data(), code.size(), &out.own_layout),
            "Create the game's vertex layout");
    const D3D11_BUFFER_DESC desc{sizeof(ParticleInstance), D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0};
    require(device->CreateBuffer(&desc, nullptr, &out.instance), "Create a particle's numbers");
}

// The game's vertex shader names its inputs by number. Bones beyond four and vertex colours don't come with our meshes.
void own_vertex_shader(ID3D11Device* device, const json& spec, const Material::Bytes& bytes, const VertexPlaces& places, Loaded& out)
{
    out.own_space = true;
    const auto code = bytes(spec.at("vs").get<std::string>());
    ComPtr<ID3D11ShaderReflection> shader;
    require(D3DReflect(code.data(), code.size(), IID_PPV_ARGS(&shader)), "Read the vertex shader");
    D3D11_SHADER_DESC about{};
    require(shader->GetDesc(&about), "Describe the vertex shader");
    if (D3D11_SHVER_GET_TYPE(about.Version) != D3D11_SHVER_VERTEX_SHADER) throw std::runtime_error("not a vertex shader");
    const auto more = [](unsigned set) { return static_cast<unsigned>(offsetof(MoreVertex, uv) + set * sizeof(glm::vec2)); };
    std::vector<D3D11_INPUT_ELEMENT_DESC> layout;
    for (unsigned i = 0; i < about.InputParameters; ++i) {
        D3D11_SIGNATURE_PARAMETER_DESC in{};
        require(shader->GetInputParameterDesc(i, &in), "Read a vertex input");
        if (in.SystemValueType != D3D_NAME_UNDEFINED) continue;
        D3D11_INPUT_ELEMENT_DESC e{"ATTRIBUTE", in.SemanticIndex, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0};
        switch (in.SemanticIndex) {
        case 0: e.InputSlot = 1; e.Format = DXGI_FORMAT_R32G32B32_FLOAT; e.AlignedByteOffset = offsetof(MoreVertex, position); break;
        case 1: e.InputSlot = 1; e.AlignedByteOffset = offsetof(MoreVertex, tangent); break;
        case 2: e.InputSlot = 1; e.AlignedByteOffset = offsetof(MoreVertex, normal); break;
        case 3: case 14: e.Format = DXGI_FORMAT_R8G8B8A8_UINT; e.AlignedByteOffset = places.joints; break;
        case 4: case 15: e.Format = DXGI_FORMAT_R8G8B8A8_UNORM; e.AlignedByteOffset = places.weights; break;
        case 5: e.InputSlot = 1; e.AlignedByteOffset = more(0); break;
        case 6: e.InputSlot = 1; e.AlignedByteOffset = more(2); break;
        case 13: e.InputSlot = 1; e.Format = DXGI_FORMAT_R8G8B8A8_UNORM; e.AlignedByteOffset = offsetof(MoreVertex, color); break;
        // How far a face or shape key moves the point: none here. Nothing is bound to the slot, which reads as zero.
        case 9: case 10: e.InputSlot = 3; e.Format = DXGI_FORMAT_R32G32B32_FLOAT; break;
        default:
            if (in.ReadWriteMask) throw std::runtime_error("vertex input " + std::to_string(in.SemanticIndex) + " is not known");
            e.InputSlot = 1;
        }
        layout.push_back(e);
    }
    require(device->CreateVertexShader(code.data(), code.size(), nullptr, &out.vertex), "Create the game's vertex shader");
    require(device->CreateInputLayout(layout.data(), static_cast<UINT>(layout.size()), code.data(), code.size(), &out.own_layout),
            "Create the game's vertex layout");
    if (const auto mesh = spec.find("mesh"); mesh != spec.end()) {
        out.buffers = {mesh->value("uv", -1), mesh->value("axes", -1), mesh->value("color", -1)};
        if (std::ranges::any_of(*out.buffers, [](int slot) { return slot >= D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT; }))
            throw std::runtime_error("bad buffer slot");
        return;
    }
    out.bone_slot = spec.at("bones").get<unsigned>();
    constexpr auto rows = static_cast<UINT>(Loaded::most_bones * 3);
    const D3D11_BUFFER_DESC desc{rows * 16, D3D11_USAGE_DYNAMIC, D3D11_BIND_SHADER_RESOURCE, D3D11_CPU_ACCESS_WRITE, 0, 0};
    require(device->CreateBuffer(&desc, nullptr, &out.bones), "Create a shader's bones");
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    view.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    view.Buffer.NumElements = rows;
    require(device->CreateShaderResourceView(out.bones.Get(), &view, &out.bone_view), "Create a shader's bones");
}

} // namespace

PlainMesh::PlainMesh(ID3D11Device* device, std::span<const MoreVertex> vertices, std::span<const glm::vec4> tangents)
{
    const auto make = [&](DXGI_FORMAT format, unsigned count, unsigned bytes, const void* data, ComPtr<ID3D11ShaderResourceView>& out) {
        const D3D11_BUFFER_DESC desc{count * bytes, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0, 0};
        const D3D11_SUBRESOURCE_DATA from{data, 0, 0};
        ComPtr<ID3D11Buffer> buffer;
        require(device->CreateBuffer(&desc, &from, &buffer), "Create a plain mesh");
        D3D11_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = format;
        view.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        view.Buffer.NumElements = count;
        require(device->CreateShaderResourceView(buffer.Get(), &view, &out), "Create a plain mesh");
    };
    std::vector<glm::vec2> sets;
    std::vector<glm::vec4> both;
    std::vector<std::array<std::uint8_t, 4>> colors;
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        sets.insert(sets.end(), vertices[i].uv.begin(), vertices[i].uv.end());
        both.push_back(tangents[i]);
        both.push_back(vertices[i].normal);
        colors.push_back(vertices[i].color);
    }
    const auto size = static_cast<unsigned>(vertices.size());
    make(DXGI_FORMAT_R32G32_FLOAT, size * 4, sizeof(glm::vec2), sets.data(), uv);
    make(DXGI_FORMAT_R32G32B32A32_FLOAT, size * 2, sizeof(glm::vec4), both.data(), axes);
    make(DXGI_FORMAT_R8G8B8A8_UNORM, size, 4, colors.data(), color);
}

namespace {
std::shared_ptr<Loaded> make(ID3D11Device* device, const json& spec, const Material::Bytes& bytes, const Material::Picture& picture,
                             const VertexPlaces* places, std::string_view effect_source)
{
    auto out = std::make_shared<Loaded>();
    const auto code = bytes(spec.at("ps").get<std::string>());
    ComPtr<ID3D11ShaderReflection> shader;
    require(D3DReflect(code.data(), code.size(), IID_PPV_ARGS(&shader)), "Read the shader");
    D3D11_SHADER_DESC about{};
    require(shader->GetDesc(&about), "Describe the shader");
    if (D3D11_SHVER_GET_TYPE(about.Version) != D3D11_SHVER_PIXEL_SHADER) throw std::runtime_error("not a pixel shader");
    require(device->CreatePixelShader(code.data(), code.size(), nullptr, &out->pixel), "Create the shader");
    if (spec.contains("vs")) {
        if (places) own_vertex_shader(device, spec, bytes, *places, *out);
        else particle_vertex_shader(device, spec, bytes, *out);
    } else {
        const auto source = places ? vertex_source(shader.Get(), about.InputParameters)
                                   : particle_source(shader.Get(), about.InputParameters, effect_source);
        ComPtr<ID3DBlob> vertex, error;
        if (FAILED(cached_compile(source.data(), source.size(), "game shader", nullptr, nullptr, places ? "main" : "game_main", "vs_5_0",
                                  D3DCOMPILE_ENABLE_STRICTNESS, 0, &vertex, &error)))
            throw std::runtime_error(error ? static_cast<const char*>(error->GetBufferPointer()) : "no vertex shader");
        require(device->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr, &out->vertex),
                "Create the vertex shader");
    }
    // Blocks of the two shaders may share a number: "vertex" tells them apart.
    const auto block_of = [&](const json& item) {
        const auto slot = item.at("slot").get<unsigned>();
        const bool in_vertex = item.value("vertex", false);
        return std::ranges::find_if(out->blocks, [=](const Loaded::Block& b) { return b.slot == slot && b.vertex == in_vertex; });
    };
    out->frame_buffer = constant_buffer(device, std::max(sizeof(FrameConstants), sizeof(ParticleConstants)));

    for (const auto& item : spec.value("buffers", json::array())) {
        Loaded::Block block;
        block.slot = item.at("slot").get<unsigned>();
        block.vertex = item.value("vertex", false);
        block.numbers = item.at("floats").get<std::vector<float>>();
        block.numbers.resize(std::max<std::size_t>((block.numbers.size() + 3) / 4 * 4, 4), 0.f);
        if (block.slot >= D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT ||
            block.numbers.size() > D3D11_REQ_CONSTANT_BUFFER_ELEMENT_COUNT * 4u)
            throw std::runtime_error("bad number block");
        out->blocks.push_back(std::move(block));
    }
    for (const auto& item : spec.value("live", json::array())) {
        const auto block = block_of(item);
        const auto name = item.at("value").get<std::string>();
        const auto known = std::ranges::find_if(live_names, [&](const LiveName& n) { return name == n.name; });
        if (block == out->blocks.end() || known == std::end(live_names)) throw std::runtime_error("unknown live value " + name);
        const std::size_t at = item.at("register").get<std::size_t>() * 4 + item.value("comp", 0u);
        if (at + known->floats > block->numbers.size()) throw std::runtime_error("live value outside its block: " + name);
        block->live = true;
        out->live.push_back({static_cast<std::size_t>(block - out->blocks.begin()), at, known->value});
    }
    for (const auto& item : spec.value("moves", json::array())) {
        static constexpr std::array<std::string_view, 17> events{"equip", "reload", "inspect", "fire", "magazine",
                                                                 "idle", "kill", "kills", "meter",
                                                                 "attack1", "attack2", "attack3", "attack4", "attack5", "heavy",
                                                                 "zoomIn", "zoomOut"};
        const auto block = block_of(item);
        const auto on = item.at("on").get<std::string>();
        const auto event = std::ranges::find(events, on);
        Loaded::Move m;
        m.at = item.at("at").get<std::vector<std::size_t>>();
        m.times = item.at("times").get<std::vector<float>>();
        m.rows = item.at("rows").get<std::vector<float>>();
        m.loop = item.value("loop", m.loop);
        m.turn = item.value("turn", m.turn);
        m.counts = item.value("kills", m.counts);
        if (block == out->blocks.end() || event == events.end() || m.at.empty() || m.times.empty() ||
            m.loop[0] < 0.f || m.loop[1] < m.loop[0] || m.loop[1] > m.times.back() + 1e-3f || m.turn > m.times.back() ||
            !std::ranges::is_sorted(m.times) || m.rows.size() != m.at.size() * m.times.size() ||
            std::ranges::any_of(m.at, [&](std::size_t at) { return at >= block->numbers.size(); }))
            throw std::runtime_error("bad moving numbers for " + on);
        m.clock = static_cast<std::size_t>(event - events.begin());
        m.block = static_cast<std::size_t>(block - out->blocks.begin());
        block->live = true;
        out->moves.push_back(std::move(m));
    }
    for (auto& block : out->blocks)
        block.buffer = constant_buffer(device, block.numbers.size() * sizeof(float), block.numbers.data());
    for (const auto& item : spec.value("textures", json::array())) {
        Loaded::Texture t;
        t.slot = item.at("slot").get<unsigned>();
        t.sampler = item.value("sampler", t.slot);
        t.clamp = item.value("clamp", false);
        t.vertex = item.value("vertex", false);
        if (t.slot >= D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT || t.sampler >= D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT)
            throw std::runtime_error("bad picture slot");
        const auto engine = item.value("engine", std::string{});
        if (engine == "cube") t.cube = t.clamp = true;
        else if (engine == "shadow" || engine == "depth" || engine == "volume" || engine == "noFog") {
            out->own.push_back(engine == "shadow" ? white(device) : engine == "depth" ? nothing_near(device) : engine == "noFog" ? no_fog(device) : noise_volume(device));
            t.view = out->own.back().Get();
            t.distance = engine == "depth";
        } else if (engine == "scene" || !places && engine == "marks") { // marks: of particles only
            t.scene = t.clamp = engine == "scene";
            t.marks = engine == "marks";
        } else if (engine.empty() && item.value("cube", false)) {
            out->own.push_back(cube_picture(device, bytes(item.at("picture").get<std::string>())));
            t.view = out->own.back().Get();
        } else if (engine.empty() && item.at("picture").get<std::string>().ends_with(".float")) {
            out->own.push_back(float_picture(device, bytes(item.at("picture").get<std::string>())));
            t.view = out->own.back().Get();
        } else if (engine.empty()) t.view = picture(item.at("picture").get<std::string>(), item.value("srgb", false));
        else throw std::runtime_error("unknown engine picture " + engine);
        const bool nearest = item.value("nearest", false); // hard steps, for tables of colors
        auto edges = item.value("edges", std::string{}); // two letters: w goes on, c stops, m mirrors
        if (nearest && edges.empty()) edges = t.clamp ? "cc" : "ww";
        if (!edges.empty()) {
            const auto mode = [&](char c) {
                if (c == 'w') return D3D11_TEXTURE_ADDRESS_WRAP;
                if (c == 'c') return D3D11_TEXTURE_ADDRESS_CLAMP;
                if (c == 'm') return D3D11_TEXTURE_ADDRESS_MIRROR;
                throw std::runtime_error("unknown picture edge " + edges);
            };
            if (edges.size() != 2) throw std::runtime_error("unknown picture edge " + edges);
            D3D11_SAMPLER_DESC desc{};
            desc.Filter = nearest ? D3D11_FILTER_MIN_MAG_MIP_POINT : D3D11_FILTER_ANISOTROPIC;
            desc.MaxAnisotropy = 8;
            // Tables of colors have one size only in the game ("mips" names the ones with more). Our smaller copies mix
            // their few rows, so a white gun glowed pink.
            desc.MaxLOD = nearest && !item.value("mips", false) && few_rows(t.view) ? 0.f : D3D11_FLOAT32_MAX;
            desc.AddressU = mode(edges[0]);
            desc.AddressV = desc.AddressW = mode(edges[1]);
            require(device->CreateSamplerState(&desc, &t.own), "Create a sampler");
        }
        out->textures.push_back(t);
    }

    D3D11_SAMPLER_DESC sampling{};
    sampling.Filter = D3D11_FILTER_ANISOTROPIC;
    sampling.MaxAnisotropy = 8;
    sampling.MaxLOD = D3D11_FLOAT32_MAX;
    sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    require(device->CreateSamplerState(&sampling, &out->wrapped), "Create a sampler");
    sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    require(device->CreateSamplerState(&sampling, &out->clamped), "Create a sampler");

    // Alpha of the layer: how much still shows through. The shader's own alpha means something on see-through parts only.
    const auto kind = spec.value("blend", std::string{"opaque"});
    if (kind != "opaque" && kind != "masked" && kind != "translucent" && kind != "additive" && kind != "composite" && (kind != "modulate" || places))
        throw std::runtime_error("unknown blend " + kind);
    out->factor = kind == "modulate";
    const bool covers = kind == "translucent" || kind == "composite"; // composite: the light is already multiplied with how much it covers
    out->behind = kind == "translucent" || kind == "additive" || kind == "composite" || out->factor;
    D3D11_BLEND_DESC blending{};
    auto& target = blending.RenderTarget[0];
    target.BlendEnable = TRUE;
    target.BlendOp = target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    target.SrcBlend = kind == "translucent" ? D3D11_BLEND_SRC_ALPHA : D3D11_BLEND_ONE;
    target.DestBlend = covers ? D3D11_BLEND_INV_SRC_ALPHA : out->behind ? D3D11_BLEND_ONE : D3D11_BLEND_ZERO;
    target.SrcBlendAlpha = D3D11_BLEND_ZERO;
    target.DestBlendAlpha = covers ? D3D11_BLEND_INV_SRC_ALPHA : out->behind ? D3D11_BLEND_ONE : D3D11_BLEND_ZERO;
    if (!places) { // the effects' layer holds light and how much it covers
        target.SrcBlendAlpha = kind == "additive" ? D3D11_BLEND_ZERO : D3D11_BLEND_ONE;
        target.DestBlendAlpha = kind == "additive" ? D3D11_BLEND_ONE : D3D11_BLEND_INV_SRC_ALPHA;
    }
    if (out->factor) {
        target.SrcBlend = D3D11_BLEND_ZERO;
        target.DestBlend = D3D11_BLEND_SRC_COLOR;
        target.SrcBlendAlpha = D3D11_BLEND_ZERO;
        target.DestBlendAlpha = D3D11_BLEND_ONE;
    }
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    require(device->CreateBlendState(&blending, &out->blend), "Create a blend");

    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = spec.value("twoSided", false) ? D3D11_CULL_NONE : D3D11_CULL_BACK;
    raster.DepthClipEnable = raster.MultisampleEnable = TRUE;
    for (int mirrored = 0; mirrored < 2; ++mirrored) { // a left hand turns every face around
        raster.FrontCounterClockwise = mirrored ? FALSE : TRUE;
        require(device->CreateRasterizerState(&raster, &out->raster[static_cast<std::size_t>(mirrored)]), "Create a rasterizer");
    }
    const auto g = spec.value("gradient", std::array<float, 4>{});
    out->gradient = {g[0], g[1], g[2], g[3]};
    return out;
}
} // namespace

std::shared_ptr<Material> Material::load(ID3D11Device* device, const json& spec, const Bytes& bytes, const Picture& picture,
                                         const VertexPlaces& places)
{
    return make(device, spec, bytes, picture, &places, {});
}

std::shared_ptr<Material> Material::load_particle(ID3D11Device* device, const json& spec, const Bytes& bytes, const Picture& picture,
                                                  std::string_view effect_source)
{
    return make(device, spec, bytes, picture, nullptr, effect_source);
}

struct Layer::Impl {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11VertexShader> screen;
    std::array<ComPtr<ID3D11PixelShader>, 2> show; // one sample, several samples
    ComPtr<ID3D11BlendState> over;
    ComPtr<ID3D11DepthStencilState> no_depth;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11ShaderResourceView> view;
    D3D11_TEXTURE2D_DESC size{};

    // Bloom: the layer at half size, a quarter and so on, blurred by the way down and up.
    struct Level {
        ComPtr<ID3D11RenderTargetView> target;
        ComPtr<ID3D11ShaderResourceView> view;
        float width, height;
    };
    // Unreal's default bloom, no threshold: six blurs with these shares. Their widths, .3 to 64 percent of the picture,
    // are the levels here; 0 is a level between two of them.
    static constexpr std::array<float, 7> share{.3465f, .138f, .1176f, 0, .066f, .066f, .061f};
    static constexpr float bloom_strength = .675f / 6;
    float bloom{bloom_strength};
    // What lies behind glass: the picture so far, the layer with one sample, and both as light.
    ComPtr<ID3D11Texture2D> picture, drawn, light;
    ComPtr<ID3D11ShaderResourceView> picture_view, drawn_view, light_view;
    ComPtr<ID3D11RenderTargetView> light_target;
    ComPtr<ID3D11PixelShader> back;
    D3D11_TEXTURE2D_DESC picture_size{};
    ComPtr<ID3D11Texture2D> single; // the layer with one sample
    ComPtr<ID3D11ShaderResourceView> single_view;
    std::vector<Level> levels;
    ComPtr<ID3D11PixelShader> down, up;
    ComPtr<ID3D11BlendState> add;
    ComPtr<ID3D11SamplerState> smooth;
    ComPtr<ID3D11Buffer> strength;

    void spread(ID3D11DeviceContext* context);
};

Layer::Layer(ID3D11Device* device) : impl_(std::make_unique<Impl>())
{
    static constexpr char source[] =
#include "../film_shader.inc"
#include "gun_film.inc"
        R"HLSL(
#if SAMPLES
Texture2DMS<float4> layer : register(t0);
#else
Texture2D<float4> layer : register(t0);
#endif
Texture2D<float4> glow : register(t1);
SamplerState smooth : register(s0);
cbuffer Bloom : register(b0) { float4 bloom; }
float4 screen_main(uint id : SV_VertexID) : SV_Position {
    return float4(id == 1 ? 3 : -1, id == 2 ? -3 : 1, 0, 1);
}
#ifndef EXPOSURE
#define EXPOSURE 0
#endif
#if !SAMPLES
// Both draw into a target of their own size and read one of another: `at` over the target's size is the place in it.
float3 near(float2 uv, float2 offset) {
    float2 size;
    layer.GetDimensions(size.x, size.y);
    return min(max(layer.SampleLevel(smooth, uv + offset / size, 0).rgb, 0), 1000);
}
float4 down_main(float4 at : SV_Position) : SV_Target {
    float2 size;
    layer.GetDimensions(size.x, size.y);
    float2 uv = at.xy / max(floor(size / 2), 1);
    return float4((near(uv, float2(-1, -1)) + near(uv, float2(1, -1)) + near(uv, float2(-1, 1)) + near(uv, float2(1, 1))) / 4, 1);
}
float4 up_main(float4 at : SV_Position) : SV_Target {
    float2 uv = at.xy * bloom.xy;
    float3 c = near(uv, 0) * 4;
    c += (near(uv, float2(-1, 0)) + near(uv, float2(1, 0)) + near(uv, float2(0, -1)) + near(uv, float2(0, 1))) * 2;
    c += near(uv, float2(-1, -1)) + near(uv, float2(1, -1)) + near(uv, float2(-1, 1)) + near(uv, float2(1, 1));
    return float4(c / 16, 1);
}
// The picture as light: what the curve of show_main would have to be given. Every step halves what is still off, and more.
float4 back_main(float4 at : SV_Position) : SV_Target {
    float3 shown = glow.Load(int3(at.xy, 0)).rgb;
    if (bloom.w < .5) shown = shown <= .04045 ? shown / 12.92 : pow(max((shown + .055) / 1.055, 1e-6), 2.4);
    shown = clamp(shown, 1e-4, .97);
    float3 c = shown / (2 - 2 * shown);
    for (int i = 0; i < 8; ++i) c = clamp(c * shown / max(EXPOSURE > 0 ? ue_film(c * EXPOSURE) : gun_film(c, c), 1e-4), 0, 50);
    float4 over = layer.Load(int3(at.xy, 0));
    return float4(min(max(over.rgb, 0), 1000) + c * saturate(over.a), 1);
}
#endif
struct Shown {
    float4 light : SV_Target0;
    float4 behind : SV_Target1;
};
float3 code(float3 c) {
    c = saturate(c);
    return c <= .0031308 ? c * 12.92 : 1.055 * pow(max(c, 1e-6), 1 / 2.4) - .055;
}
// Each sample goes through the curve by itself: a bright edge would else swallow the picture beside it.
Shown show_main(float4 at : SV_Position) {
    uint w, h, count = 1;
#if SAMPLES
    layer.GetDimensions(w, h, count);
#endif
    float3 light = 0;
    float behind = 0, drawn = 0;
    float3 around = bloom.z > 0 ? glow.SampleLevel(smooth, at.xy * bloom.xy, 0).rgb * bloom.z : 0;
    for (uint i = 0; i < count; ++i) {
#if SAMPLES
        float4 c = layer.Load(int2(at.xy), i);
#else
        float4 c = layer.Load(int3(at.xy, 0));
#endif
        c.rgb = min(max(c.rgb, 0), 1000); // also turns a broken number into black
        c.rgb += around * (1 - saturate(c.a));
        light += code(EXPOSURE > 0 ? ue_film(c.rgb * EXPOSURE) : gun_film(c.rgb, c.rgb));
        // the picture behind is encoded, so its share is too (as for glass in the viewmodel shader)
        behind += pow(saturate(c.a), 1 / 2.2);
        drawn += dot(c.rgb, 1) + 1 - saturate(c.a);
    }
    // Where the picture behind shows, the glow lies over it as a screen: never darker, never past white.
    float3 beside = code(EXPOSURE > 0 ? ue_film(around * EXPOSURE) : gun_film(around, around)) * (behind / count);
    if (drawn <= 0 && max(beside.r, max(beside.g, beside.b)) < .002) discard;
    Shown o;
    o.behind = float4(behind / count * (1 - beside), behind / count);
    o.light = float4(light / count + beside, 1 - behind / count);
    return o;
}
)HLSL";
    impl_->device = device;
    const auto compile = [&](const char* entry, const char* profile, const D3D_SHADER_MACRO* defines) {
        ComPtr<ID3DBlob> code, error;
        if (FAILED(cached_compile(source, sizeof(source) - 1, "game shader layer", defines, nullptr, entry, profile,
                                  D3DCOMPILE_ENABLE_STRICTNESS, 0, &code, &error)))
            throw std::runtime_error(error ? static_cast<const char*>(error->GetBufferPointer()) : "no layer shader");
        return code;
    };
    const auto vertex = compile("screen_main", "vs_5_0", nullptr);
    require(device->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr, &impl_->screen),
            "Create the layer vertex shader");
    const char* exposure = std::getenv("AIMVAL_SHADER_EXPOSURE"); // dev aid
    for (std::size_t i = 0; i < 2; ++i) {
        const D3D_SHADER_MACRO defines[]{{"SAMPLES", i ? "1" : "0"}, {"EXPOSURE", exposure ? exposure : "1"}, {nullptr, nullptr}};
        const auto pixel = compile("show_main", "ps_5_0", defines);
        require(device->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(), nullptr, &impl_->show[i]),
                "Create the layer shader");
    }
    const D3D_SHADER_MACRO one[]{{"SAMPLES", "0"}, {"EXPOSURE", exposure ? exposure : "1"}, {nullptr, nullptr}}; // the way back needs the same curve
    const auto down = compile("down_main", "ps_5_0", one), up = compile("up_main", "ps_5_0", one);
    const auto back = compile("back_main", "ps_5_0", one);
    require(device->CreatePixelShader(back->GetBufferPointer(), back->GetBufferSize(), nullptr, &impl_->back), "Create the shader of what lies behind glass");
    require(device->CreatePixelShader(down->GetBufferPointer(), down->GetBufferSize(), nullptr, &impl_->down), "Create the bloom shader");
    require(device->CreatePixelShader(up->GetBufferPointer(), up->GetBufferSize(), nullptr, &impl_->up), "Create the bloom shader");
    if (const char* bloom = std::getenv("AIMVAL_GUN_BLOOM")) impl_->bloom = static_cast<float>(std::atof(bloom)); // dev aid, 0 is off
    D3D11_BLEND_DESC adding{};
    adding.RenderTarget[0].BlendEnable = TRUE;
    adding.RenderTarget[0].BlendOp = adding.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    adding.RenderTarget[0].SrcBlend = adding.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    adding.RenderTarget[0].DestBlend = adding.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_BLEND_FACTOR;
    adding.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    require(device->CreateBlendState(&adding, &impl_->add), "Create the bloom blend");
    D3D11_SAMPLER_DESC sampling{};
    sampling.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampling.MaxLOD = D3D11_FLOAT32_MAX;
    require(device->CreateSamplerState(&sampling, &impl_->smooth), "Create the bloom sampler");
    D3D11_BUFFER_DESC block{16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    require(device->CreateBuffer(&block, nullptr, &impl_->strength), "Create the bloom constants");
    D3D11_BLEND_DESC blending{};
    auto& target = blending.RenderTarget[0];
    target.BlendEnable = TRUE;
    target.BlendOp = target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    target.SrcBlend = target.SrcBlendAlpha = D3D11_BLEND_ONE;
    target.DestBlend = D3D11_BLEND_SRC1_COLOR;
    target.DestBlendAlpha = D3D11_BLEND_SRC1_ALPHA;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    require(device->CreateBlendState(&blending, &impl_->over), "Create the layer blend");
    D3D11_DEPTH_STENCIL_DESC depth{};
    require(device->CreateDepthStencilState(&depth, &impl_->no_depth), "Create the layer depth state");
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = raster.MultisampleEnable = TRUE;
    require(device->CreateRasterizerState(&raster, &impl_->raster), "Create the layer rasterizer");
}

Layer::~Layer() = default;

void Layer::open(ID3D11DeviceContext* context, ID3D11DepthStencilView* depth)
{
    auto& s = *impl_;
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11Texture2D> buffer;
    depth->GetResource(&resource);
    require(resource.As(&buffer), "Read the depth buffer");
    D3D11_TEXTURE2D_DESC like{};
    buffer->GetDesc(&like);
    if (!s.texture || like.Width != s.size.Width || like.Height != s.size.Height ||
        like.SampleDesc.Count != s.size.SampleDesc.Count || like.SampleDesc.Quality != s.size.SampleDesc.Quality) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = like.Width;
        desc.Height = like.Height;
        desc.MipLevels = desc.ArraySize = 1;
        desc.SampleDesc = like.SampleDesc;
        desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        require(s.device->CreateTexture2D(&desc, nullptr, s.texture.ReleaseAndGetAddressOf()), "Create the light layer");
        require(s.device->CreateRenderTargetView(s.texture.Get(), nullptr, s.target.ReleaseAndGetAddressOf()),
                "Create the light layer target");
        require(s.device->CreateShaderResourceView(s.texture.Get(), nullptr, s.view.ReleaseAndGetAddressOf()),
                "Create the light layer view");
        s.size = desc;
        desc.SampleDesc = {1, 0};
        s.levels.clear();
        if (s.bloom > 0) {
            require(s.device->CreateTexture2D(&desc, nullptr, s.single.ReleaseAndGetAddressOf()), "Create the bloom source");
            require(s.device->CreateShaderResourceView(s.single.Get(), nullptr, s.single_view.ReleaseAndGetAddressOf()),
                    "Create the bloom source view");
            for (std::size_t i = 0; i < Impl::share.size() && desc.Width > 1 && desc.Height > 1; ++i) {
                desc.Width /= 2;
                desc.Height /= 2;
                Impl::Level level{.width = static_cast<float>(desc.Width), .height = static_cast<float>(desc.Height)};
                ComPtr<ID3D11Texture2D> picture;
                require(s.device->CreateTexture2D(&desc, nullptr, &picture), "Create a bloom level");
                require(s.device->CreateRenderTargetView(picture.Get(), nullptr, &level.target), "Create a bloom target");
                require(s.device->CreateShaderResourceView(picture.Get(), nullptr, &level.view), "Create a bloom view");
                s.levels.push_back(std::move(level));
            }
        }
    }
    constexpr float empty[4]{0, 0, 0, 1};
    context->ClearRenderTargetView(s.target.Get(), empty);
    context->OMSetRenderTargets(1, s.target.GetAddressOf(), depth);
}

// Leaves the finished glow in the first level, still to be multiplied by the last share and the strength.
void Layer::Impl::spread(ID3D11DeviceContext* context)
{
    ID3D11ShaderResourceView* none = nullptr;
    const auto draw = [&](const Level& to, ID3D11ShaderResourceView* from) {
        context->PSSetShaderResources(0, 1, &none);
        context->OMSetRenderTargets(1, to.target.GetAddressOf(), nullptr);
        const D3D11_VIEWPORT whole{0, 0, to.width, to.height, 0, 1};
        context->RSSetViewports(1, &whole);
        const float place[4]{1 / to.width, 1 / to.height, 0, 0};
        context->UpdateSubresource(strength.Get(), 0, nullptr, place, 0, 0);
        context->PSSetShaderResources(0, 1, &from);
        context->Draw(3, 0);
    };
    if (size.SampleDesc.Count > 1) context->ResolveSubresource(single.Get(), 0, texture.Get(), 0, size.Format);
    else context->CopyResource(single.Get(), texture.Get());
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->PSSetShader(down.Get(), nullptr, 0);
    for (std::size_t i = 0; i < levels.size(); ++i) draw(levels[i], i ? levels[i - 1].view.Get() : single_view.Get());
    context->PSSetShader(up.Get(), nullptr, 0);
    for (std::size_t i = levels.size() - 1; i-- > 0;) {
        const float part = share[i] / share[levels.size() - 1], factor[4]{part, part, part, part};
        context->OMSetBlendState(add.Get(), factor, UINT_MAX);
        draw(levels[i], levels[i + 1].view.Get());
    }
    context->PSSetShaderResources(0, 1, &none);
}

ID3D11ShaderResourceView* Layer::scene(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, ID3D11DepthStencilView* depth)
{
    auto& s = *impl_;
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11Texture2D> from;
    target->GetResource(&resource);
    require(resource.As(&from), "Read the picture");
    D3D11_TEXTURE2D_DESC desc{};
    from->GetDesc(&desc);
    D3D11_RENDER_TARGET_VIEW_DESC shown{};
    target->GetDesc(&shown);
    if (!s.picture || desc.Width != s.picture_size.Width || desc.Height != s.picture_size.Height || desc.Format != s.picture_size.Format) {
        s.picture_size = desc;
        auto one = desc;
        one.MipLevels = one.ArraySize = 1;
        one.SampleDesc = {1, 0};
        one.Usage = D3D11_USAGE_DEFAULT;
        one.CPUAccessFlags = one.MiscFlags = 0;
        one.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        const D3D11_SHADER_RESOURCE_VIEW_DESC view{.Format = shown.Format, .ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D, .Texture2D = {0, 1}};
        require(s.device->CreateTexture2D(&one, nullptr, s.picture.ReleaseAndGetAddressOf()), "Create the picture behind glass");
        require(s.device->CreateShaderResourceView(s.picture.Get(), &view, s.picture_view.ReleaseAndGetAddressOf()), "Create its view");
        one.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        require(s.device->CreateTexture2D(&one, nullptr, s.drawn.ReleaseAndGetAddressOf()), "Create the layer behind glass");
        require(s.device->CreateShaderResourceView(s.drawn.Get(), nullptr, s.drawn_view.ReleaseAndGetAddressOf()), "Create its view");
        one.BindFlags |= D3D11_BIND_RENDER_TARGET;
        require(s.device->CreateTexture2D(&one, nullptr, s.light.ReleaseAndGetAddressOf()), "Create the light behind glass");
        require(s.device->CreateShaderResourceView(s.light.Get(), nullptr, s.light_view.ReleaseAndGetAddressOf()), "Create its view");
        require(s.device->CreateRenderTargetView(s.light.Get(), nullptr, s.light_target.ReleaseAndGetAddressOf()), "Create its target");
    }
    ID3D11ShaderResourceView* none[2]{};
    context->OMSetRenderTargets(0, nullptr, nullptr);
    if (desc.SampleDesc.Count > 1) context->ResolveSubresource(s.picture.Get(), 0, from.Get(), 0, shown.Format);
    else context->CopyResource(s.picture.Get(), from.Get());
    if (s.size.SampleDesc.Count > 1) context->ResolveSubresource(s.drawn.Get(), 0, s.texture.Get(), 0, s.size.Format);
    else context->CopyResource(s.drawn.Get(), s.texture.Get());
    const bool linear = shown.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || shown.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    const float numbers[4]{0, 0, 0, linear ? 1.f : 0.f};
    context->UpdateSubresource(s.strength.Get(), 0, nullptr, numbers, 0, 0);
    context->PSSetShaderResources(0, 2, none);
    context->OMSetRenderTargets(1, s.light_target.GetAddressOf(), nullptr);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->OMSetDepthStencilState(s.no_depth.Get(), 0);
    context->RSSetState(s.raster.Get());
    context->IASetInputLayout(nullptr);
    context->VSSetShader(s.screen.Get(), nullptr, 0);
    context->PSSetShader(s.back.Get(), nullptr, 0);
    context->PSSetConstantBuffers(0, 1, s.strength.GetAddressOf());
    ID3D11ShaderResourceView* const views[2]{s.drawn_view.Get(), s.picture_view.Get()};
    context->PSSetShaderResources(0, 2, views);
    context->Draw(3, 0);
    context->PSSetShaderResources(0, 2, none);
    context->OMSetRenderTargets(1, s.target.GetAddressOf(), depth);
    return s.light_view.Get();
}

void Layer::composite(ID3D11DeviceContext* context, ID3D11RenderTargetView* target)
{
    auto& s = *impl_;
    context->OMSetRenderTargets(0, nullptr, nullptr);
    context->OMSetDepthStencilState(s.no_depth.Get(), 0);
    context->RSSetState(s.raster.Get());
    context->IASetInputLayout(nullptr);
    context->VSSetShader(s.screen.Get(), nullptr, 0);
    context->PSSetSamplers(0, 1, s.smooth.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, s.strength.GetAddressOf());
    const bool glows = !s.levels.empty();
    if (glows) {
        UINT count = 1;
        D3D11_VIEWPORT before{};
        context->RSGetViewports(&count, &before);
        s.spread(context);
        context->RSSetViewports(1, &before);
    }
    const float shown[4]{1.f / static_cast<float>(s.size.Width), 1.f / static_cast<float>(s.size.Height),
                         glows ? s.bloom * Impl::share[s.levels.size() - 1] : 0, 0};
    context->UpdateSubresource(s.strength.Get(), 0, nullptr, shown, 0, 0);
    context->OMSetRenderTargets(1, &target, nullptr);
    if (glows) context->PSSetShaderResources(1, 1, s.levels[0].view.GetAddressOf()); // after its time as a target
    context->OMSetBlendState(s.over.Get(), nullptr, UINT_MAX);
    context->OMSetDepthStencilState(s.no_depth.Get(), 0);
    context->RSSetState(s.raster.Get());
    context->IASetInputLayout(nullptr);
    context->VSSetShader(s.screen.Get(), nullptr, 0);
    context->PSSetShader(s.show[s.size.SampleDesc.Count > 1 ? 1 : 0].Get(), nullptr, 0);
    context->PSSetShaderResources(0, 1, s.view.GetAddressOf());
    context->Draw(3, 0);
    ID3D11ShaderResourceView* none[2]{};
    context->PSSetShaderResources(0, 2, none);
}

} // namespace av::render::game_shader
