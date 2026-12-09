#pragma once

#include <array>
#include <memory>
#include <vector>

struct ID3D11Device;
struct ID3D11DeviceContext;

namespace av {

// GPU passes inside one StaticMap::draw call that the bench can time separately.
enum class MapPass : unsigned {
    full_shadow = 0,
    cascade0,
    cascade1,
    cascade2,
    ssao_depth,
    ssao_ao,
    map_draw,
    // Client passes after the map, timed when the frame loop owns the profiler frame.
    viewmodel,
    finish,
    ui,
};

inline constexpr unsigned map_pass_count = 10;

[[nodiscard]] const char* map_pass_name(MapPass pass);

// One frame of map GPU timings in milliseconds. A negative pass value means the pass did not run
// that frame, for example a cached cascade or shadows disabled.
struct MapPassSample {
    unsigned frame{};
    std::array<float, map_pass_count> pass_ms{};
    float span_ms{};
};

// Records a timestamp pair per pass inside a ring of query frames and harvests them a few frames
// later. Nothing in the draw path blocks, so an unready ring slot is skipped instead of stalling.
// The map only records when a profiler is passed to draw, so normal play pays nothing.
class MapGpuProfiler {
public:
    explicit MapGpuProfiler(ID3D11Device* device, unsigned history = 4);
    ~MapGpuProfiler();
    MapGpuProfiler(const MapGpuProfiler&) = delete;
    MapGpuProfiler& operator=(const MapGpuProfiler&) = delete;

    // Returns true when this call opened the frame, so a nested caller leaves it open.
    bool begin_frame(ID3D11DeviceContext* context);
    void end_frame(ID3D11DeviceContext* context);
    void begin_pass(ID3D11DeviceContext* context, MapPass pass);
    void end_pass(ID3D11DeviceContext* context);

    // Harvest finished frames. Returns the number of samples added; wait false never blocks.
    unsigned collect(ID3D11DeviceContext* context, bool wait);
    // Wait for every pending frame, then drop the samples and counters.
    void reset(ID3D11DeviceContext* context);

    [[nodiscard]] const std::vector<MapPassSample>& samples() const;
    [[nodiscard]] unsigned skipped_frames() const;
    [[nodiscard]] unsigned disjoint_frames() const;
    [[nodiscard]] unsigned begun_frames() const;
    [[nodiscard]] unsigned recorded_frames() const;
    [[nodiscard]] unsigned wait_failures() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace av
