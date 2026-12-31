#include "map_offscreen.hpp"

#include "av/core/path_text.hpp"
#include "av/render/scene_target.hpp"

#include "client.hpp"
#include "agents/agent_renderer.hpp"
#include "map_session.hpp"
#include "av/core/json.hpp"
#include "crosshair.hpp"

#include <d3d11sdklayers.h>
#include <wincodec.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <stdexcept>
#include <thread>

namespace aimval {
namespace {

using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;
namespace fs = std::filesystem;
using nlohmann::json;

constexpr unsigned default_width = 2560;
constexpr unsigned default_height = 1440;
constexpr auto format = DXGI_FORMAT_R8G8B8A8_UNORM;

void require(HRESULT status, const char* message)
{
    if (FAILED(status)) {
        throw std::runtime_error(std::string(message) + " (" + std::to_string(status) + ")");
    }
}

class Offscreen {
public:
    Offscreen(bool debug, unsigned target_width, unsigned target_height);
    std::vector<unsigned char> pixels() const;
    void check_debug() const;

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11RenderTargetView> target;

private:
    ComPtr<ID3D11Texture2D> color_;
};

Offscreen::Offscreen(bool debug, unsigned target_width, unsigned target_height)
{
    require(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
        debug ? D3D11_CREATE_DEVICE_DEBUG : 0, nullptr, 0, D3D11_SDK_VERSION,
        &device, nullptr, &context), debug ? "Create D3D11 debug device" : "Create D3D11 device");
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = target_width;
    desc.Height = target_height;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = format;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    require(device->CreateTexture2D(&desc, nullptr, &color_), "Create offscreen texture");
    require(device->CreateRenderTargetView(color_.Get(), nullptr, &target), "Create offscreen RTV");
}

std::vector<unsigned char> read_pixels(ID3D11Device* device, ID3D11DeviceContext* context,
                                       ID3D11Texture2D* color)
{
    D3D11_TEXTURE2D_DESC desc;
    color->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    require(device->CreateTexture2D(&desc, nullptr, &staging), "Create readback texture");
    const auto stride = static_cast<std::size_t>(desc.Width) * 4;
    std::vector<unsigned char> bytes(stride * desc.Height);
    context->OMSetRenderTargets(0, nullptr, nullptr);
    context->CopyResource(staging.Get(), color);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    require(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Read offscreen texture");
    const auto* data = static_cast<const unsigned char*>(mapped.pData);
    for (unsigned row = 0; row < desc.Height; ++row) {
        std::copy_n(data + static_cast<std::size_t>(row) * mapped.RowPitch, stride,
                    bytes.data() + row * stride);
    }
    context->Unmap(staging.Get(), 0);
    return bytes;
}

std::vector<unsigned char> Offscreen::pixels() const
{
    return read_pixels(device.Get(), context.Get(), color_.Get());
}

void Offscreen::check_debug() const
{
    ComPtr<ID3D11InfoQueue> queue;
    if (FAILED(device.As(&queue))) {
        return;
    }
    for (UINT64 i = 0; i < queue->GetNumStoredMessages(); ++i) {
        SIZE_T size{};
        require(queue->GetMessage(i, nullptr, &size), "Get D3D11 debug message size");
        std::vector<unsigned char> memory(size);
        auto* message = reinterpret_cast<D3D11_MESSAGE*>(memory.data());
        require(queue->GetMessage(i, message, &size), "Read D3D11 debug message");
        if (message->Severity == D3D11_MESSAGE_SEVERITY_ERROR ||
            message->Severity == D3D11_MESSAGE_SEVERITY_CORRUPTION ||
            message->Severity == D3D11_MESSAGE_SEVERITY_WARNING) {
            throw std::runtime_error(std::string("D3D11 debug: ") + message->pDescription);
        }
    }
}

class ComApartment {
public:
    ComApartment()
    {
        require(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "Initialize WIC COM apartment");
    }
    ~ComApartment() { CoUninitialize(); }
};

void save_png(const fs::path& file, std::vector<unsigned char> pixels, unsigned w, unsigned h)
{
    ComApartment apartment;
    ComPtr<IWICImagingFactory> wic;
    require(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                              IID_PPV_ARGS(&wic)), "Create WIC factory");
    ComPtr<IWICStream> stream;
    require(wic->CreateStream(&stream), "Create PNG stream");
    require(stream->InitializeFromFilename(file.c_str(), GENERIC_WRITE), "Open PNG path");
    ComPtr<IWICBitmapEncoder> encoder;
    require(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder), "Create PNG encoder");
    require(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "Initialize PNG encoder");
    ComPtr<IWICBitmapFrameEncode> frame;
    require(encoder->CreateNewFrame(&frame, nullptr), "Create PNG frame");
    require(frame->Initialize(nullptr), "Initialize PNG frame");
    require(frame->SetSize(w, h), "Set PNG size");
    WICPixelFormatGUID pixel_format = GUID_WICPixelFormat32bppBGRA;
    require(frame->SetPixelFormat(&pixel_format), "Set PNG format");
    if (pixel_format != GUID_WICPixelFormat32bppBGRA) {
        throw std::runtime_error("PNG encoder rejected BGRA output");
    }
    for (std::size_t i = 0; i < pixels.size(); i += 4) {
        std::swap(pixels[i], pixels[i + 2]);
    }
    require(frame->WritePixels(h, w * 4, static_cast<UINT>(pixels.size()), pixels.data()),
            "Write PNG pixels");
    require(frame->Commit(), "Finish PNG frame");
    require(encoder->Commit(), "Finish PNG");
}

void save_jpeg(const fs::path& file, std::vector<unsigned char> pixels, unsigned w, unsigned h)
{
    unsigned out_w = w;
    unsigned out_h = h;
    if (w > 960 && h > 540) {
        out_w = w / 2;
        out_h = h / 2;
        for (unsigned y = 0; y < out_h; ++y) {
            const unsigned sy = y * 2;
            for (unsigned x = 0; x < out_w; ++x) {
                const unsigned sx = x * 2;
                const std::size_t i00 = (static_cast<std::size_t>(sy) * w + sx) * 4;
                const std::size_t i10 = i00 + 4;
                const std::size_t i01 = i00 + static_cast<std::size_t>(w) * 4;
                const std::size_t i11 = i01 + 4;
                const std::size_t dst = (static_cast<std::size_t>(y) * out_w + x) * 3;
                pixels[dst + 0] = static_cast<unsigned char>((pixels[i00 + 2] + pixels[i10 + 2] + pixels[i01 + 2] + pixels[i11 + 2]) >> 2);
                pixels[dst + 1] = static_cast<unsigned char>((pixels[i00 + 1] + pixels[i10 + 1] + pixels[i01 + 1] + pixels[i11 + 1]) >> 2);
                pixels[dst + 2] = static_cast<unsigned char>((pixels[i00 + 0] + pixels[i10 + 0] + pixels[i01 + 0] + pixels[i11 + 0]) >> 2);
            }
        }
    } else {
        const std::size_t count = static_cast<std::size_t>(w) * h;
        for (std::size_t i = 0; i < count; ++i) {
            const auto r = pixels[i * 4 + 0];
            const auto g = pixels[i * 4 + 1];
            const auto b = pixels[i * 4 + 2];
            pixels[i * 3 + 0] = b;
            pixels[i * 3 + 1] = g;
            pixels[i * 3 + 2] = r;
        }
    }
    ComApartment apartment;
    ComPtr<IWICImagingFactory> wic;
    require(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                              IID_PPV_ARGS(&wic)), "Create WIC factory");
    ComPtr<IWICStream> stream;
    require(wic->CreateStream(&stream), "Create JPEG stream");
    require(stream->InitializeFromFilename(file.c_str(), GENERIC_WRITE), "Open JPEG path");
    ComPtr<IWICBitmapEncoder> encoder;
    require(wic->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &encoder), "Create JPEG encoder");
    require(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "Initialize JPEG encoder");
    ComPtr<IWICBitmapFrameEncode> frame;
    require(encoder->CreateNewFrame(&frame, nullptr), "Create JPEG frame");
    require(frame->Initialize(nullptr), "Initialize JPEG frame");
    require(frame->SetSize(out_w, out_h), "Set JPEG size");
    WICPixelFormatGUID pixel_format = GUID_WICPixelFormat24bppBGR;
    require(frame->SetPixelFormat(&pixel_format), "Set JPEG format");
    if (pixel_format != GUID_WICPixelFormat24bppBGR) {
        throw std::runtime_error("JPEG encoder rejected BGR output");
    }
    const UINT stride = out_w * 3;
    require(frame->WritePixels(out_h, stride, stride * out_h, pixels.data()), "Write JPEG pixels");
    require(frame->Commit(), "Finish JPEG frame");
    require(encoder->Commit(), "Finish JPEG");
}

void write_json(const fs::path& file, const json& report)
{
    std::ofstream output(file);
    output << report.dump(2) << '\n';
    output.close();
    if (!output) {
        throw std::runtime_error("Cannot write " + av::path_text(file));
    }
}

json adapter_name(ID3D11Device* device)
{
    ComPtr<IDXGIDevice> dxgi;
    require(device->QueryInterface(IID_PPV_ARGS(&dxgi)), "Query DXGI device");
    ComPtr<IDXGIAdapter> adapter;
    require(dxgi->GetAdapter(&adapter), "Get DXGI adapter");
    DXGI_ADAPTER_DESC desc;
    require(adapter->GetDesc(&desc), "Get DXGI adapter name");
    const auto size = WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, nullptr, 0,
                                          nullptr, nullptr);
    if (size <= 1) {
        throw std::runtime_error("Cannot convert GPU name to UTF-8");
    }
    std::string name(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name.data(), size, nullptr, nullptr);
    name.pop_back();
    return name;
}

ComPtr<ID3D11Query> query(ID3D11Device* device, D3D11_QUERY kind)
{
    const D3D11_QUERY_DESC desc{kind, 0};
    ComPtr<ID3D11Query> result;
    require(device->CreateQuery(&desc, &result), "Create timestamp query");
    return result;
}

template <typename T>
T get_query(ID3D11DeviceContext* context, ID3D11Query* query)
{
    T value{};
    const auto end = Clock::now() + std::chrono::seconds(20);
    HRESULT status;
    while ((status = context->GetData(query, &value, sizeof(value),
                                       D3D11_ASYNC_GETDATA_DONOTFLUSH)) == S_FALSE) {
        if (Clock::now() >= end) {
            throw std::runtime_error("Timed out waiting for GPU timestamp");
        }
        std::this_thread::yield();
    }
    require(status, "Read GPU timestamp");
    return value;
}

double median(std::vector<double> samples)
{
    if (samples.empty()) {
        return 0;
    }
    std::ranges::sort(samples);
    const auto mid = samples.size() / 2;
    return samples.size() % 2 ? samples[mid] : (samples[mid - 1] + samples[mid]) / 2;
}

double mean(const std::vector<double>& samples)
{
    if (samples.empty()) {
        return 0;
    }
    double total = 0;
    for (const auto value : samples) {
        total += value;
    }
    return total / static_cast<double>(samples.size());
}

// Nearest-rank percentile: the value at rank ceil(fraction * count).
double percentile(std::vector<double> samples, double fraction)
{
    if (samples.empty()) {
        return 0;
    }
    std::ranges::sort(samples);
    const auto rank = static_cast<std::size_t>(std::ceil(fraction * samples.size()));
    return samples[std::min(samples.size() - 1, rank == 0 ? 0 : rank - 1)];
}

json pass_table(const std::vector<av::MapPassSample>& samples)
{
    auto table = json::object();
    for (unsigned index = 0; index < av::map_pass_count; ++index) {
        std::vector<double> values;
        for (const auto& sample : samples) {
            if (sample.pass_ms[index] >= 0) {
                values.push_back(sample.pass_ms[index]);
            }
        }
        table[av::map_pass_name(static_cast<av::MapPass>(index))] = {
            {"samples", values.size()},
            {"frames", samples.size()},
            {"p50_ms", percentile(values, .5)},
            {"p99_ms", percentile(values, .99)},
            {"mean_ms", mean(values)},
        };
    }
    return table;
}

json benchmark(const Offscreen& output, av::StaticMap& map, const std::vector<MapPose>& poses,
               const av::MapVideo& video, bool pvs, bool hold_poses)
{
    using Milliseconds = std::chrono::duration<double, std::milli>;
    constexpr unsigned frames = 240;
    constexpr unsigned warmup = 80;
    auto* device = output.device.Get();
    auto* context = output.context.Get();
    // A fresh query slot per frame means no slot is reused before its data is harvested, so the
    // draw path never waits on a previous frame.
    av::MapGpuProfiler profiler(device, frames);
    const auto draw = [&](unsigned i) {
        // Hold each view long enough to measure steady-state rendering between camera cuts.
        const auto index = hold_poses ? i * poses.size() / frames : i;
        const auto& pose = poses[index % poses.size()];
        return map.draw(context, output.target.Get(), default_width, default_height, pose.camera,
                        pose.environment, video, pvs, -1, {}, &profiler);
    };
    for (unsigned i = 0; i < warmup; ++i) {
        (void)draw(i);
    }
    auto ready = query(device, D3D11_QUERY_EVENT);
    context->End(ready.Get());
    context->Flush();
    (void)get_query<BOOL>(context, ready.Get());
    profiler.reset(context);

    json runs = json::array();
    std::vector<double> fps;
    std::vector<double> cpu;
    std::vector<double> gpu;
    for (unsigned run = 0; run < 3; ++run) {
        std::vector<double> cpu_frames;
        cpu_frames.reserve(frames);
        av::MapDrawStats counts;
        const auto first_sample = profiler.samples().size();
        const auto start = Clock::now();
        for (unsigned i = 0; i < frames; ++i) {
            const auto before = Clock::now();
            const auto frame = draw(i);
            cpu_frames.push_back(Milliseconds(Clock::now() - before).count());
            counts.drawn += frame.drawn;
            counts.pvs_hidden += frame.pvs_hidden;
            counts.frustum_hidden += frame.frustum_hidden;
            counts.triangles += frame.triangles;
        }
        context->Flush();
        profiler.collect(context, true);
        const double elapsed = Milliseconds(Clock::now() - start).count();
        std::vector<double> gpu_frames;
        gpu_frames.reserve(frames);
        for (std::size_t i = first_sample; i < profiler.samples().size(); ++i) {
            gpu_frames.push_back(profiler.samples()[i].span_ms);
        }
        if (gpu_frames.empty()) {
            throw std::runtime_error("GPU pass profiler produced no samples");
        }
        fps.push_back(frames * 1000 / elapsed);
        gpu.push_back(median(gpu_frames));
        cpu.push_back(median(cpu_frames));
        runs.push_back({{"fps", fps.back()}, {"gpu_frame_ms", gpu.back()},
                        {"cpu_frame_ms", cpu.back()}, {"total_ms", elapsed},
                        {"pass_samples", profiler.samples().size() - first_sample},
                        {"batches_per_frame", double(counts.drawn) / frames},
                        {"pvs_hidden_per_frame", double(counts.pvs_hidden) / frames},
                        {"frustum_hidden_per_frame", double(counts.frustum_hidden) / frames},
                        {"triangles_per_frame", double(counts.triangles) / frames}});
    }
    return {{"width", default_width}, {"height", default_height}, {"samples", video.samples},
            {"render_scale", video.scale}, {"pvs", pvs}, {"reflex", "off"},
            {"ssao", video.ssao},
            {"hold_poses", hold_poses},
            {"frames_per_run", frames}, {"warmup_frames", warmup},
            {"adapter", adapter_name(device)}, {"median_fps", median(fps)},
            {"median_gpu_frame_ms", median(gpu)}, {"median_cpu_frame_ms", median(cpu)},
            {"passes", pass_table(profiler.samples())},
            {"profiler", {{"samples", profiler.samples().size()},
                          {"begun_frames", profiler.begun_frames()},
                          {"recorded_frames", profiler.recorded_frames()},
                          {"skipped_frames", profiler.skipped_frames()},
                          {"disjoint_frames", profiler.disjoint_frames()},
                          {"wait_failures", profiler.wait_failures()}}},
            {"runs", std::move(runs)}};
}

// The authored poses plus standing eyes sampled from baked PVS cells, four headings each.
std::vector<MapPose> pvs_probes(const std::filesystem::path& path,
                                const std::vector<MapPose>& poses)
{
    constexpr unsigned eyes = 24;
    constexpr float quarter = 1.5707964f;
    auto probes = poses;
    for (const auto& eye : av::sample_pvs_eyes(path, eyes)) {
        for (unsigned heading = 0; heading < 4; ++heading) {
            auto probe = poses.front();
            probe.camera.eye = eye;
            probe.camera.yaw = quarter * static_cast<float>(heading);
            probe.camera.pitch = heading % 2 ? -.2f : .1f;
            probes.push_back(probe);
        }
    }
    return probes;
}

json verify_pvs(const Offscreen& output, av::StaticMap& map, const std::vector<MapPose>& poses,
                const av::MapVideo& settings)
{
    const auto video = av::pvs_validation_video(settings);
    auto result = json::array();
    for (const auto& pose : poses) {
        const auto draw = [&](bool pvs) {
            return map.draw(output.context.Get(), output.target.Get(), default_width, default_height,
                            pose.camera, pose.environment, video, pvs);
        };
        const auto stats = draw(true);
        const auto visible = output.pixels();
        json culprits = json::array();
        (void)draw(false);
        const auto baseline = output.pixels();
        unsigned changed_pixels = 0;
        for (std::size_t i = 0; i < visible.size(); i += 4) {
            changed_pixels += !std::equal(visible.begin() + i, visible.begin() + i + 4,
                                          baseline.begin() + i);
        }
        if (changed_pixels) {
            // Name the hidden batches whose forced drawing alone changes the picture.
            for (const auto index : map.pvs_hidden_batches(output.context.Get(), pose.camera.eye, video)) {
                (void)map.draw(output.context.Get(), output.target.Get(), default_width, default_height,
                               pose.camera, pose.environment, video, true,
                               static_cast<int>(index));
                const auto forced = output.pixels();
                if (forced != visible) {
                    culprits.push_back(map.batch_label(index));
                }
            }
        }
        result.push_back({{"eye", pose.camera.eye}, {"yaw", pose.camera.yaw},
                          {"pitch", pose.camera.pitch}, {"vfx_seconds", video.vfx_seconds},
                          {"counts", draw_counts(stats)}, {"changed_pixels", changed_pixels},
                          {"culled_but_visible", std::move(culprits)}});
    }
    return result;
}

// Renders options.sequence: {"fps", "seconds", "out", "events": [{"t", "viewmodel", "melee",
// "held", "inspect", "fire", "heavy"}]}. Each frame builds the same ViewmodelInput fields a drill
// fills from its clock, so the clip, emission and effect timing match play.
template <class Pose>
void render_sequence(Offscreen& output, av::StaticMap& map, const Pose& pose,
                     const av::ViewmodelInput& base, const Options& options, const fs::path& root,
                     unsigned width, unsigned height)
{
    const auto script = av::read_json(*options.sequence);
    const double fps = script.value("fps", 60.0);
    const double length = script.at("seconds").get<double>();
    const fs::path out = script.at("out").get<std::string>();
    if (fps <= 0 || fps > 240 || length <= 0 || length > 120) {
        throw std::runtime_error("--sequence needs fps up to 240 and seconds up to 120");
    }
    fs::create_directories(out);
    auto events = script.at("events");
    std::stable_sort(events.begin(), events.end(), [](const json& a, const json& b) {
        return a.at("t").get<double>() < b.at("t").get<double>();
    });

    std::map<std::string, std::unique_ptr<av::Viewmodel>> models;
    av::Viewmodel* model{};
    bool melee{};
    double equip_start{};
    std::optional<double> inspect_start, fire_at;
    bool heavy{};

    av::SceneTarget scene;
    scene.reset(output.device.Get(), width, height, options.map_video.samples,
                options.anti_aliasing == 1);
    auto video = options.map_video;
    video.samples = 1;
    auto view = base;
    view.valorant_lighting = options.map_video.valorant_lighting;
    if (view.valorant_lighting) {
        view.map_lighting = map.viewmodel_lighting(pose.camera, pose.environment, video);
    }
    std::size_t next = 0;
    const auto frames = static_cast<unsigned>(std::llround(length * fps));
    for (unsigned frame = 0; frame < frames; ++frame) {
        const double t = frame / fps;
        for (; next < events.size() && events[next].at("t").get<double>() <= t + 1e-9; ++next) {
            const auto& e = events[next];
            const double at = e.at("t").get<double>();
            if (e.contains("viewmodel")) {
                const auto id = e.at("viewmodel").get<std::string>();
                auto& slot = models[id];
                if (!slot) {
                    const auto pack = viewmodel_pack(root, fs::path(id).wstring());
                    slot = std::make_unique<av::Viewmodel>(output.device.Get(), pack, root,
                                                           viewmodel_id(pack, fs::path(id).wstring()));
                }
                model = slot.get();
                melee = e.value("melee", false);
                equip_start = e.value("held", false) ? at - 100 : at;
                inspect_start.reset();
                fire_at.reset();
            }
            // Let an offscreen sequence exercise both edges of the ADS animation.
            if (e.contains("ads")) view.ads = e.at("ads").get<bool>() ? 1.f : 0.f;
            if (e.value("inspect", false)) inspect_start = at;
            if (e.value("fire", false)) {
                fire_at = at;
                heavy = e.value("heavy", false);
            }
        }
        // Drills start their clock well before the first input; keep looping clips off zero.
        view.seconds = static_cast<float>(t + 5);
        view.equip_seconds = static_cast<float>(t - equip_start);
        view.inspect_seconds = inspect_start ? static_cast<float>(t - *inspect_start) : -1.f;
        view.fire_seconds = fire_at ? static_cast<float>(t - *fire_at) : -1.f;
        view.fire_tick = fire_at ? std::llround(*fire_at * 128) : -1;
        view.fire_heavy = fire_at && heavy;
        view.fire_burst_span = 0;
        view.fire_burst_index = 0;
        view.fire_interval_seconds = 0;
        view.is_melee = melee;
        view.native_graph_frame = !melee;
        view.zoomable = !melee;
        video.vfx_seconds = static_cast<float>(t + 5);
        (void)map.draw(output.context.Get(), scene.target(), width, height, pose.camera,
                       pose.environment, video, options.pvs);
        if (model) {
            model->draw(output.context.Get(), scene.target(), width, height, view);
        }
        scene.finish(output.context.Get(), output.target.Get());
        char name[32];
        std::snprintf(name, sizeof name, "frame_%05u.png", frame);
        save_png(out / name, output.pixels(), width, height);
    }
    output.check_debug();
}

}

void run_map_offscreen(const Options& options, const Settings& settings, const fs::path& root)
{
    const auto poses = map_poses(root / "data", options.map, settings.fov_16_9);
    const auto path = map_pack(root, options.map);
    const auto [width, height] = options.shot_size.value_or(
        std::array{default_width, default_height});
    Offscreen output(options.d3d_debug, width, height);
    av::StaticMap map(output.device.Get(), path, map_sky(root, options.map));
    const auto label = path.stem().string();
    if (options.map_mode == MapMode::bench) {
        auto report = benchmark(output, map, poses, options.map_video, options.pvs,
                                options.hold_bench_poses);
        report["map"] = label;
        output.check_debug();
        write_json(options.output.value_or(fs::path(label + "-bench.json")), report);
    } else if (options.map_mode == MapMode::verify_pvs) {
        auto probes = verify_pvs(output, map, pvs_probes(path, poses), options.map_video);
        output.check_debug();
        const bool changed = std::ranges::any_of(probes, [](const auto& probe) {
            return probe.at("changed_pixels") != 0;
        });
        write_json(options.output.value_or(fs::path(label + "-pvs.json")),
                   {{"pvs_batch_names", map.pvs_batch_names()},
                    {"unmatched_names", map.pvs_unmatched_names()},
                    {"probes", std::move(probes)}});
        if (changed) {
            throw std::runtime_error("PVS changed visible pixels");
        }
    } else {
        if (options.pose >= poses.size()) {
            throw std::runtime_error("Map pose must be between 0 and " +
                                     std::to_string(poses.size() - 1));
        }
        auto pose = poses[options.pose];
        constexpr float radians = 3.14159265f / 180;
        if (options.eye) {
            pose.camera.eye = *options.eye;
        }
        if (options.yaw_degrees) {
            pose.camera.yaw = *options.yaw_degrees * radians;
        }
        if (options.pitch_degrees) {
            pose.camera.pitch = *options.pitch_degrees * radians;
        }
        auto weapon_view = options.weapon_view;
        weapon_view.anisotropy = options.map_video.anisotropy;
        const bool scope = weapon_view.ads > 0 && av::sniper_scope(options.viewmodel);
        if (weapon_view.ads > 0) {
            const auto rules = av::read_json(root / "data/rulesets/upstream-weapons.json");
            auto id = fs::path(options.viewmodel).string();
            if (id == "viewmodel" || id.find("vandal") != std::string::npos) {
                id = "vandal";
            } else if (id == "rogue-operator") {
                id = "operator";
            } else if (id.find("phantom") != std::string::npos) {
                id = "phantom";
            }
            const auto& weapons = rules.at("weapons");
            const auto found = std::ranges::find_if(weapons,
                [&](const auto& weapon) { return weapon.at("id") == id; });
            if (found != weapons.end() && !found->at("ads").at("levels").empty()) {
                const auto& level = found->at("ads").at("levels").front();
                const auto zoom = level.at("zoomMultiplier").get<float>();
                // port: app/site/aim-ads/ads-session.mjs (viewFov) @f74986c
                weapon_view.fov_horizontal *= level.value("fov1PDegrees", 70.f) / 70.f;
                pose.camera.fov_16_9 = 2 * std::atan(
                    std::tan(pose.camera.fov_16_9 * radians / 2) / zoom) / radians;
            }
        }
        if (options.sequence) {
            render_sequence(output, map, pose, weapon_view, options, root, width, height);
            return;
        }
        std::optional<av::agents::Renderer> agents;
        std::optional<av::agents::Instance> instance;
        std::string look, motion, weapon;
        double agent_seconds{};
        av::MapOpaquePass draw_agent;
        if (options.agent_shot) {
            const auto agent = av::read_json(*options.agent_shot);
            agents.emplace(output.device.Get(), root);
            if (!agents->available()) {
                throw std::runtime_error("Import agent packs before rendering --agent-shot");
            }
            agents->set_map(fs::path(options.map).string());
            const auto pos = agent.at("position").get<std::array<float, 3>>();
            look = agent.value("look", std::string{});
            motion = agent.value("motion", std::string("stand"));
            weapon = agent.value("weapon", std::string{});
            agent_seconds = agent.value("seconds", 0.);
            instance = av::agents::Instance{1, 0, {pos[0], pos[1], pos[2]},
                agent.at("yaw"), agent.value("scale", 1.f), agent.value("crouch", 0.f),
                look, motion, weapon, agent.value("ads", false), agent.value("outline", true)};
            instance->firing = agent.value("firing", false);
            instance->reloading = agent.value("reloading", false);
            instance->empty_reload = agent.value("empty_reload", false);
            instance->equipping = agent.value("equipping", false);
            instance->melee_alt = agent.value("melee_alt", false);
            instance->melee_grip = agent.value("melee_grip", std::string{});
            instance->weapon_seconds = agent_seconds;
            instance->hit = agent.value("hit", false);
            instance->dead = agent.value("dead", false);
            instance->face_vfx = agent.value("face_vfx", true);
            instance->team_tint = agent.value("team_tint", -1);
            draw_agent = [&](ID3D11RenderTargetView* target, ID3D11DepthStencilView* depth,
                             unsigned w, unsigned h) {
                agents->draw(output.context.Get(), target, depth, w, h, pose.camera,
                             pose.environment, true, agent_seconds, {&*instance, 1},
                             options.map_video.anisotropy);
            };
        }
        av::SceneTarget scene;
        scene.reset(output.device.Get(), width, height, options.map_video.samples,
                    options.anti_aliasing == 1);
        auto video = options.map_video;
        video.samples = 1;
        (void)map.draw(output.context.Get(), scene.target(), width, height, pose.camera,
                       pose.environment, video, options.pvs, -1, draw_agent);
        if (!options.viewmodel.empty()) {
            const auto pack = viewmodel_pack(root, options.viewmodel);
            av::Viewmodel viewmodel(output.device.Get(), pack, root, viewmodel_id(pack, options.viewmodel));
            if (!scope) {
                weapon_view.world_camera = pose.camera; // muzzle-port-v1
                weapon_view.valorant_lighting = options.map_video.valorant_lighting;
                if (options.map_video.valorant_lighting) {
                    weapon_view.map_lighting = map.viewmodel_lighting(pose.camera, pose.environment, video);
                }
                if (weapon_view.ads > 0) {
                    // Capture aid: a Collection sight folds on its own clock, and this path draws
                    // one frame. Warm the ADS transition first so the captured frame shows the
                    // open device instead of the open clip's first, folded frame. Use the graph
                    // ADS frame the live client uses, not the offline clip.
                    weapon_view.native_graph_frame = true;
                    auto warm = weapon_view;
                    warm.seconds = 0;
                    viewmodel.prepare(warm);
                    viewmodel.prepare(weapon_view);
                }
                viewmodel.draw(output.context.Get(), scene.target(), width, height,
                               weapon_view);
            }
        }
        scene.finish(output.context.Get(), output.target.Get());
        if (scope || options.crosshair) {
            const auto profile = options.crosshair ? av::read_json(*options.crosshair)
                                                    : json::object();
            av::Crosshair hud(output.device.Get(), root, scope);
            av::CrosshairInput input;
            input.scope = scope ? options.weapon_view.ads : 0;
            input.warden_scope = scope && options.viewmodel == L"warden";
            input.tour_scope = scope && options.viewmodel == L"tourdeforce";
            input.ads = options.weapon_view.ads > 0;
            hud.draw(output.context.Get(), output.target.Get(), width, height, profile, input);
        }
        auto pixels = output.pixels();
        output.check_debug();
        save_png(options.output.value_or(fs::path(label + "-" + std::to_string(options.pose) +
                                                  ".png")), std::move(pixels), width, height);
    }
}

void save_render_target_png(const fs::path& file, ID3D11Device* device,
                            ID3D11DeviceContext* context, ID3D11RenderTargetView* target)
{
    ComPtr<ID3D11Resource> resource;
    target->GetResource(&resource);
    ComPtr<ID3D11Texture2D> color;
    require(resource.As(&color), "Get capture texture");
    D3D11_TEXTURE2D_DESC desc;
    color->GetDesc(&desc);
    if (desc.Format != format || desc.SampleDesc.Count != 1) {
        throw std::runtime_error("PNG capture requires a single-sample RGBA8 render target");
    }
    save_png(file, read_pixels(device, context, color.Get()), desc.Width, desc.Height);
}

void save_texture_jpeg(const fs::path& file, ID3D11Device* device,
                       ID3D11DeviceContext* context, ID3D11Texture2D* color)
{
    D3D11_TEXTURE2D_DESC desc;
    color->GetDesc(&desc);
    if (desc.Format != format || desc.SampleDesc.Count != 1) {
        throw std::runtime_error("JPEG capture requires a single-sample RGBA8 texture");
    }
    save_jpeg(file, read_pixels(device, context, color), desc.Width, desc.Height);
}

}
