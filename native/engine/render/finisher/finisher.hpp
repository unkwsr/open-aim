#pragma once

#include "av/render/static_map.hpp"
#include "vfx/system.hpp"

#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include <array>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// VALORANT's finishers: what a skin plays on the victim of the round's last kill (docs/SKINS_VFX.md,
// "Finishers"). One pack per finisher class, content/finishers/<id>.pack,
// shared by the skins that data/skins/finishers.json points at it.
namespace av::finisher {

// The finisher a skin plays at the level in use: empty without one, or while its level lacks it.
class Catalog {
public:
    explicit Catalog(const std::filesystem::path& root);
    [[nodiscard]] std::string_view find(std::string_view skin) const;
    [[nodiscard]] std::size_t size() const noexcept { return skins_.size(); }

private:
    std::vector<std::pair<std::string, std::string>> skins_; // sorted by skin
};

struct Sound {
    float at{};                     // seconds after the kill
    std::vector<std::string> files; // aim-audio/finishers/<file>, one is picked
};

// How the victim's body looks at one moment. Offsets are in meters: right, up, toward the killer.
struct BodyState {
    bool hidden{};
    float burn{};                   // 0 whole .. 1 gone
    glm::vec3 color{1};             // of the burning edge
    glm::vec3 offset{0};
};

// The parts of a pack that need no GPU; also what the tests read.
struct Script {
    struct Node {
        std::string name;
        float from{}, to{};
        std::vector<glm::mat4> samples; // one: it stands still
    };
    struct Prop {
        std::string name, base, light;
        unsigned vertices{}, indices{}, bones{}, samples{};
        float from{}, to{};
        std::vector<glm::vec2> spans;   // visible times inside from..to; empty: all of it
        std::optional<glm::vec2> in, out;
        glm::vec3 tint{1}, glow{0}, rim{0};
        float opacity{1};
        int mode{};                     // 0 solid, 1 blended, 2 added
        bool cutout{};
        bool sky{}; // a dome around the whole place, drawn only where the sky shows
        bool cull{}; // one-sided in the game: a room seen from outside shows its far walls
        std::vector<glm::vec4> palette; // samples * bones rows of 3x4 matrices
    };
    std::string id;
    float length{};
    std::optional<glm::vec2> loop;      // repeats from y back to x (an ability that is held or flies)
    std::vector<Node> nodes;
    std::vector<Prop> props;
    std::vector<Sound> sounds;
    nlohmann::json clip;                // the victim's animation, death clip format; null without one
    std::optional<float> hide;
    std::optional<glm::vec2> burn;
    glm::vec3 color{1};
    std::vector<glm::vec4> move;        // time, then centimeters in the skeleton frame

    // Throws when the pack's description does not fit its data.
    static Script parse(const nlohmann::json& description, std::span<const std::byte> bytes);
    [[nodiscard]] BodyState body(float seconds) const;
    // The moment to show `seconds` after the start: itself, or inside the loop.
    [[nodiscard]] float moment(float seconds) const;
};

[[nodiscard]] glm::mat4 sample(const Script::Node& node, float seconds);
// 0 hidden .. 1 whole, from the visible spans and the fades of a prop.
[[nodiscard]] float presence(const Script::Prop& prop, float seconds);
// Skeleton frame (centimeters, +X toward the killer, +Z up, Y mirrored) to the world: a body at
// `feet` that is turned by `yaw` like an agent model (+Z at yaw 0).
[[nodiscard]] glm::mat4 placement(glm::vec3 feet, float yaw);
// The same frame with +X along a direction in the world.
[[nodiscard]] glm::mat4 placement(glm::vec3 at, glm::vec3 direction);

// Where an effect is seen from when that is not the map's camera: the hands' own frame.
struct View {
    glm::mat4 projection{1};
    glm::mat4 view{1};
    glm::vec3 eye{0};
};

struct Look {
    glm::vec3 drift{0}; // how fast `place` moves (m/s): particles that were let go stay behind
    float opacity{1};
};

// Everything one finisher shows, on the GPU. Built once, then drawn at any time.
class Effect {
public:
    Effect(ID3D11Device* device, const std::filesystem::path& pack);
    ~Effect();
    Effect(const Effect&) = delete;
    Effect& operator=(const Effect&) = delete;

    [[nodiscard]] const Script& script() const noexcept;
    // `depth` holds the scene; props write to it.
    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              ID3D11DepthStencilView* depth, unsigned width, unsigned height,
              const MapCamera& camera, const glm::mat4& place, float seconds, const Look& look = {});
    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              ID3D11DepthStencilView* depth, unsigned width, unsigned height,
              const View& view, const glm::mat4& place, float seconds, const Look& look = {});
    // Particle effects and props of the last draw, for tests.
    [[nodiscard]] std::size_t drawn() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Effects by the name of their pack, for abilities (hush-*). Read on a worker thread
// at the first ask, kept as long as someone holds the library, shared by everyone on one device.
class Library {
public:
    static std::shared_ptr<Library> of(ID3D11Device* device, const std::filesystem::path& root);
    Library(ID3D11Device* device, const std::filesystem::path& root);
    ~Library();
    void load(std::span<const std::string_view> names);
    // The loaded effect, or null: not asked for, still loading, or no such pack on this PC.
    [[nodiscard]] std::shared_ptr<Effect> ready(std::string_view name);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Holds the finisher of the skin in hand: read on a worker thread when the skin is picked up and
// dropped again when another skin takes its place, so switching skins never waits for it.
class Player {
public:
    Player(ID3D11Device* device, const std::filesystem::path& root);
    ~Player();

    // Call every frame with the skins that could make the next kill.
    void want(std::span<const std::string_view> skins);
    // The loaded finisher of a skin, or null (none, locked by level, or still loading).
    [[nodiscard]] std::shared_ptr<Effect> ready(std::string_view skin);

    void start(std::shared_ptr<Effect> effect, glm::vec3 feet, float yaw, double now);
    void stop();
    [[nodiscard]] bool playing(double now) const;
    [[nodiscard]] float length() const;
    // Sounds that became due since the last call.
    [[nodiscard]] std::vector<const Sound*> due(double now);
    [[nodiscard]] glm::vec3 position() const noexcept { return feet_; }
    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              ID3D11DepthStencilView* depth, unsigned width, unsigned height,
              const MapCamera& camera, double now);
    [[nodiscard]] std::size_t held() const noexcept { return slots_.size(); }

private:
    struct Slot {
        std::string id;
        std::future<std::shared_ptr<Effect>> loading;
        std::shared_ptr<Effect> effect;
    };
    ID3D11Device* device_;
    std::filesystem::path packs_;
    Catalog catalog_;
    std::vector<Slot> slots_;
    std::shared_ptr<Effect> current_;
    glm::vec3 feet_{0};
    float yaw_{};
    double started_{-1};
    std::size_t next_sound_{};
};

}
