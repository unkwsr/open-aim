#include "map_offscreen.hpp"

#include "av/core/path_text.hpp"
#include "av/render/scene_target.hpp"

#include "client.hpp"
#include "drill_session.hpp"
#include "gun_light.hpp"
#include "av/sim/hitscan.hpp"
#include "agents/agent_renderer.hpp"
#include "finisher/finisher.hpp"
#include "av/core/file_layers.hpp"
#include "map_session.hpp"
#include "av/core/json.hpp"
#include "av/core/melee_motion.hpp"
#include "av/core/log.hpp"
#include "crosshair.hpp"
#include "kill_banner.hpp"
#include "studio_shot.hpp"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <d3d11sdklayers.h>
#include <dxgi1_4.h>
#include <wincodec.h>

#include <algorithm>
#include <chrono>
#include <iostream>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <format>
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
                const av::MapVideo& video)
{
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
            for (const auto index : map.pvs_hidden_batches(pose.camera.eye)) {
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
                          {"counts", draw_counts(stats)}, {"changed_pixels", changed_pixels},
                          {"culled_but_visible", std::move(culprits)}});
    }
    return result;
}

// The light where the camera stands: the map drawn from there in six small pictures, back in linear light, averaged
// over all directions. Returns the hue (brightness 1) and the brightness as the game's shaders take it (.4 a dark
// room, 4 in the open). `sunny` is the average that counts as 3.5, what guns get without this.
std::array<float, 4> spot_light(ID3D11Device* device, ID3D11DeviceContext* context, av::StaticMap& map,
                                const av::MapCamera& camera, const av::MapEnvironment& environment, av::MapVideo video)
{
    // a set brightness in white light, to compare with a picture of the game
    if (const char* v = std::getenv("AIMVAL_GUN_PLACE_SET")) return {1.f, 1.f, 1.f, std::clamp(static_cast<float>(std::atof(v)), 0.f, 8.f)};
    constexpr unsigned side = 32;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = side;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = format;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> color, read;
    ComPtr<ID3D11RenderTargetView> target;
    require(device->CreateTexture2D(&desc, nullptr, &color), "Create the light probe");
    require(device->CreateRenderTargetView(color.Get(), nullptr, &target), "Create the light probe target");
    desc.BindFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    require(device->CreateTexture2D(&desc, nullptr, &read), "Create the light probe readback");
    video.samples = 1;
    video.scale = 1;
    video.ssao = video.map_vfx = false;

    // the tone curve of map_shader.inc, backwards (columns, as glm keeps them)
    const glm::mat3 in{.59719f, .07600f, .02840f, .35458f, .90834f, .13383f, .04823f, .01566f, .83777f};
    const glm::mat3 out{1.60475f, -.10208f, -.00327f, -.53108f, 1.10813f, -.07276f, -.07367f, -.00605f, 1.07602f};
    const glm::mat3 before = glm::inverse(in), after = glm::inverse(out);
    const auto linear = [&](const unsigned char* p) {
        glm::vec3 c{p[0], p[1], p[2]};
        for (int i = 0; i < 3; ++i) {
            const float v = c[i] / 255;
            c[i] = v <= .04045f ? v / 12.92f : std::pow((v + .055f) / 1.055f, 2.4f);
        }
        c = after * c;
        for (int i = 0; i < 3; ++i) {
            const float y = std::clamp(c[i], 0.f, .95f);
            const float a = 1 - .983729f * y, b = .0245786f - .4329510f * y, d = -.000090537f - .238081f * y;
            c[i] = (-b + std::sqrt(b * b - 4 * a * d)) / (2 * a);
        }
        return glm::max(before * c * .6f, glm::vec3{0});
    };

    glm::vec3 sum{0};
    float weights = 0;
    constexpr float quarter = glm::half_pi<float>();
    for (int face = 0; face < 6; ++face) {
        auto eye = camera;
        eye.yaw = face < 4 ? face * quarter : 0;
        eye.pitch = face < 4 ? 0 : (face == 4 ? 1 : -1) * (quarter - .001f);
        eye.roll = 0;
        eye.fov_16_9 = glm::degrees(2 * std::atan(16.f / 9)); // 90 degrees both ways in a square picture
        (void)map.draw(context, target.Get(), side, side, eye, environment, video, false);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->CopyResource(read.Get(), color.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        require(context->Map(read.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Read the light probe");
        for (unsigned y = 0; y < side; ++y) {
            for (unsigned x = 0; x < side; ++x) {
                const glm::vec2 at{(x + .5f) * 2 / side - 1, (y + .5f) * 2 / side - 1};
                const float weight = std::pow(1 + glm::dot(at, at), -1.5f); // the part of the sphere this pixel covers
                sum += weight * linear(static_cast<const unsigned char*>(mapped.pData) + y * mapped.RowPitch + x * 4);
                weights += weight;
            }
        }
        context->Unmap(read.Get(), 0);
    }
    const glm::vec3 light = glm::max(sum / weights, glm::vec3{1e-5f});
    const float bright = std::max(glm::dot(light, glm::vec3{.2126f, .7152f, .0722f}), 1e-5f);
    float sunny = .23f; // the brightest of 12 places on Ascent
    if (const char* v = std::getenv("AIMVAL_GUN_PLACE_SUNNY")) sunny = std::max(static_cast<float>(std::atof(v)), 1e-4f);
    const float place = std::clamp(3.5f * bright / sunny, .4f, 4.f);
    if (!std::getenv("AIMVAL_GUN_LIGHT_BAKE")) av::log(av::LogLevel::info, std::format("Light of the spot: average {:.4f} {:.4f} {:.4f}, brightness {:.4f}, place {:.2f}",
                                          light.r, light.g, light.b, bright, place));
    return {light.r / bright, light.g / bright, light.b / bright, place};
}

// The grid of GunLight for this map: every two meters, over every floor, at the height of the eyes.
void bake_gun_light(ID3D11Device* device, ID3D11DeviceContext* context, av::StaticMap& map, const fs::path& root, const std::string& name,
                    av::MapCamera camera, const av::MapEnvironment& environment, const av::MapVideo& video, const fs::path& file)
{
    const auto file_name = map_collision_path(root, name);
    const auto world = av::sim::ProjectileWorld::load_map(file_name);
    const auto ground = av::sim::CollisionWorld::load_map(file_name);
    glm::dvec3 low{1e9}, high{-1e9};
    for (const auto& t : ground.terrain_triangles()) {
        for (const auto& p : t) {
            low = glm::min(low, glm::dvec3{p.x, p.y, p.z});
            high = glm::max(high, glm::dvec3{p.x, p.y, p.z});
        }
    }
    std::vector<GunLight::Spot> spots;
    const auto begin = std::chrono::steady_clock::now();
    constexpr double cell = GunLight::cell;
    for (double x = std::ceil(low.x / cell) * cell; x <= high.x; x += cell) {
        for (double z = std::ceil(low.z / cell) * cell; z <= high.z; z += cell) {
            double y = high.y + 1;
            for (int floors = 0; floors < 8 && y > low.y; ++floors) {
                const auto hit = world.raycast_solid({x, y, z}, {0, -1, 0}, y - low.y + 1);
                if (!hit) break;
                y -= hit->distance;
                const double floor = y;
                y -= .3;
                if (std::abs(hit->normal.y) < .6 || world.raycast_solid({x, floor + .05, z}, {0, 1, 0}, 1.7)) continue; // steep, or no room to stand
                camera.eye = {static_cast<float>(x), static_cast<float>(floor + 1.6), static_cast<float>(z)};
                spots.push_back({{x, floor + 1.6, z}, spot_light(device, context, map, camera, environment, video)});
            }
        }
    }
    GunLight::save(file, spots);
    av::log(av::LogLevel::info, std::format("Light grid {}: {} places in {:.0f} s", name, spots.size(),
                                          std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count()));
}

bool wants_spot_light()
{
    const char* v = std::getenv("AIMVAL_GUN_PLACE");
    return v && *v == '1';
}

// Renders options.sequence: {"fps", "seconds", "out", "events": [{"t", "viewmodel", "melee",
// "held", "inspect", "fire", "heavy", "combo", "ads", "reload", "kill": eliminations so far}]}. Each frame builds the same ViewmodelInput fields a drill
// fills from its clock, so the clip, emission and effect timing match play.
// With "round": true the gun is the round's own: "hold" (the trigger, true or false), "ads" and "reload" are what a
// player presses, and the weapon simulation of a round makes the shots, the recoil of gun and view and the aiming.
struct RoundGun {
    av::sim::WeaponRules rules;
    const av::sim::WeaponDefinition* weapon{};
    av::sim::WeaponState previous, now;
    av::sim::WeaponInput press;
    av::sim::ShotRandom random{1};
    av::vm::ReloadTail tail;
    double start{};
    std::int64_t ticks{};

    explicit RoundGun(const fs::path& root)
        : rules(av::sim::WeaponRules::load(root / "data/rulesets/upstream-weapons.json", root / "data/rulesets/upstream.json"))
    {
    }
    void equip(const std::string& id, double at)
    {
        weapon = &rules.weapon(id);
        previous = now = av::sim::equip_weapon(*weapon);
        start = at;
        ticks = 0;
    }
    // Up to the picture at `t`; presses count from the tick after them.
    double advance(double t, bool aimed)
    {
        const double due = (t - start) / av::sim::tick_seconds;
        for (; static_cast<double>(ticks) < due; ++ticks) {
            previous = now;
            av::sim::update_weapon_zoom(now, *weapon, aimed ? 1 : 0);
            (void)av::sim::step_weapon(now, *weapon, press, av::sim::PlayerState{}, {}, random);
            press.reload = false;
        }
        return std::clamp(due - static_cast<double>(ticks - 1), 0., 1.);
    }
};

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
    std::unique_ptr<RoundGun> round;
    bool aimed{};
    std::optional<double> inspect_start, fire_at, reload_at, kill_at;
    bool heavy{};
    // knife-forms-v1: the shape in hand and the one its inspect began in, kept per knife like the game does.
    std::map<std::string, bool> other_shape;
    bool inspected_other{}, shape_due{};
    unsigned combo{};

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
    view.world_camera = pose.camera;
    if (const char* v = std::getenv("AIMVAL_GLOW")) view.glow_level = std::atoi(v);
    {
        const auto& e = pose.camera.eye;
        view.spot_light = GunLight::load(root, fs::path(options.map).string()).at({e[0], e[1], e[2]});
    }
    if (wants_spot_light()) {
        view.spot_light = spot_light(output.device.Get(), output.context.Get(), map, pose.camera, pose.environment, video);
    }
    std::optional<KillBanner> banner;
    std::vector<DrillKillEvent> kills;
    std::string shown;
    const int pause = script.value("pause", 0); // milliseconds after each frame, to leave the PC to others
    std::size_t next = 0;
    const auto frames = static_cast<unsigned>(std::llround(length * fps));
    // For checks: every frame three times as plain pixels, whole, without the effects, and the map alone. No pictures then.
    std::ofstream layers;
    if (script.contains("layers")) layers.open(fs::path(script.at("layers").get<std::string>()), std::ios::binary);
    if (script.value("round", false)) round = std::make_unique<RoundGun>(root);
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
                shown = id;
                melee = e.value("melee", false);
                equip_start = e.value("held", false) ? at - 100 : at;
                inspect_start.reset();
                fire_at.reset();
                reload_at.reset();
                if (round && !melee) round->equip(e.at("weapon").get<std::string>(), at);
            }
            if (round && round->weapon) {
                if (e.contains("hold")) round->press.fire = e.at("hold").get<bool>();
                if (e.contains("ads")) aimed = e.at("ads").get<bool>();
                if (e.value("reload", false)) round->press.reload = true;
                if (e.value("hold", false) || e.value("ads", false) || e.value("reload", false)) inspect_start.reset();
            }
            // Let an offscreen sequence exercise both edges of the ADS animation.
            if (e.contains("ads")) view.ads = e.at("ads").get<bool>() ? 1.f : 0.f;
            if (e.value("inspect", false)) {
                inspect_start = at;
                inspected_other = other_shape[shown];
                shape_due = true;
            }
            if (e.value("reload", false)) reload_at = at;
            if (e.contains("kill")) {
                kill_at = at;
                view.eliminations = e.at("kill").get<unsigned>();
                kills.push_back({.seconds = at, .headshot = false, .tier = view.eliminations, .skin = shown, .ordinal = view.eliminations});
            }
            if (e.value("fire", false)) {
                fire_at = at;
                if (melee) inspect_start.reset();
                heavy = e.value("heavy", false);
                combo = e.value("combo", 0u);
            }
        }
        // Drills start their clock well before the first input; keep looping clips off zero.
        view.seconds = static_cast<float>(t + 5);
        view.equip_seconds = static_cast<float>(t - equip_start);
        view.inspect_seconds = inspect_start ? static_cast<float>(t - *inspect_start) : -1.f;
        view.reload_seconds = reload_at ? static_cast<float>(t - *reload_at) : -1.f;
        view.elimination_seconds = kill_at ? static_cast<float>(t - *kill_at) : -1.f;
        view.fire_seconds = fire_at ? static_cast<float>(t - *fire_at) : -1.f;
        view.fire_tick = fire_at ? std::llround(*fire_at * 128) : -1;
        view.fire_heavy = fire_at && heavy;
        view.melee_heavy = melee && view.fire_heavy;
        view.melee_combo = melee && fire_at ? combo : 0;
        view.fire_burst_span = 0;
        view.fire_burst_index = 0;
        view.fire_interval_seconds = 0;
        view.is_melee = melee;
        if (melee) {
            auto& other = other_shape[shown];
            const auto swap = av::melee::imported_forms().get(shown).swap;
            if (inspect_start && shape_due && swap[inspected_other] > 0 && t - *inspect_start >= swap[inspected_other]) {
                other = !inspected_other;
                shape_due = false;
            }
            view.melee_form_now = other;
            view.melee_kunai = inspect_start ? inspected_other : other;
        }
        view.native_graph_frame = !melee;
        view.zoomable = !melee;
        auto camera = pose.camera;
        if (round && round->weapon) {
            const auto& weapon = *round->weapon;
            const double part = round->advance(t, aimed);
            const auto& gun = round->now;
            view.fire_seconds = view.reload_seconds = -1.f;
            view.fire_tick = -1;
            view.fov_horizontal = base.fov_horizontal;
            view.ads = static_cast<float>(std::lerp(round->previous.adsAmount, gun.adsAmount, part));
            view.zoomable = !weapon.levels.empty();
            view.run_speed = static_cast<float>(weapon.runSpeed);
            view.ammo = gun.magazine;
            view.magazine_size = weapon.magazineSize;
            set_viewmodel_fire(view, round->previous, gun, part, weapon);
            if (gun.reloadEndTick) {
                view.reload_seconds = static_cast<float>(std::max(0.0, weapon.reloadSeconds -
                    (static_cast<double>(gun.reloadEndTick - (gun.tick - 1)) - part) * av::sim::tick_seconds));
            }
            const float running = view.reload_seconds;
            view.reload_seconds = round->tail.age(t, running, weapon.reloadSeconds, view.ads > 0.f);
            view.reload_done = running < 0.f && view.reload_seconds >= 0.f;
            if (view.reload_done && ((view.fire_seconds >= 0.f && view.fire_seconds < view.reload_seconds) ||
                                     (view.inspect_seconds >= 0.f && view.inspect_seconds < view.reload_seconds) ||
                                     !(model && model->reload_tail(view.reload_seconds)))) {
                view.reload_done = false;
                view.reload_seconds = -1.f;
            }
            set_viewmodel_recoil(view, round->previous, gun, part, weapon);
            camera.yaw += static_cast<float>(std::lerp(round->previous.cameraRecoil.yaw, gun.cameraRecoil.yaw, part));
            camera.pitch += static_cast<float>(std::lerp(round->previous.cameraRecoil.pitch, gun.cameraRecoil.pitch, part));
            camera.fov_16_9 = static_cast<float>(2 * std::atan(std::tan(camera.fov_16_9 * glm::pi<double>() / 360) /
                std::lerp(round->previous.zoomMagnification, gun.zoomMagnification, part)) * 180 / glm::pi<double>());
            view.world_camera = camera;
        }
        video.vfx_seconds = static_cast<float>(t + 5);
        (void)map.draw(output.context.Get(), scene.target(), width, height, camera,
                       pose.environment, video, options.pvs);
        if (model) {
            model->draw(output.context.Get(), scene.target(), width, height, view);
        }
        scene.finish(output.context.Get(), output.target.Get());
        if (!kills.empty()) {
            if (!banner) banner.emplace(output.device.Get(), root);
            banner->draw(output.context.Get(), output.target.Get(), width, height, kills, t, shown);
            kills.clear();
        } else if (banner) {
            banner->draw(output.context.Get(), output.target.Get(), width, height, {}, t, shown);
        }
        if (pause > 0) std::this_thread::sleep_for(std::chrono::milliseconds(pause));
        if (layers.is_open()) {
            const auto put = [&] {
                const auto full = output.pixels(); // half as wide and high
                const std::size_t w = width / 2, h = height / 2, line = std::size_t{width} * 4;
                std::vector<unsigned char> p(w * h * 4);
                for (std::size_t y = 0; y < h; ++y) {
                    for (std::size_t x = 0; x < w * 4; ++x) {
                        const auto at = y * 2 * line + x / 4 * 8 + x % 4;
                        p[y * w * 4 + x] = static_cast<unsigned char>((full[at] + full[at + 4] + full[at + line] + full[at + line + 4] + 2) / 4);
                    }
                }
                layers.write(reinterpret_cast<const char*>(p.data()), static_cast<std::streamsize>(p.size()));
            };
            put();
            for (const bool gun : {true, false}) {
                (void)map.draw(output.context.Get(), scene.target(), width, height, camera, pose.environment, video, options.pvs);
                if (gun && model) {
                    view.without_effects = true;
                    model->draw(output.context.Get(), scene.target(), width, height, view);
                    view.without_effects = false;
                }
                scene.finish(output.context.Get(), output.target.Get());
                put();
            }
            continue;
        }
        char name[32];
        std::snprintf(name, sizeof name, "frame_%05u.png", frame);
        save_png(out / name, output.pixels(), width, height);
    }
    output.check_debug();
}

// Video memory this program uses now, in megabytes.
double video_memory(ID3D11Device* device, ID3D11DeviceContext* context)
{
    context->Flush();
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIAdapter3> memory;
    DXGI_QUERY_VIDEO_MEMORY_INFO info{};
    require(device->QueryInterface(IID_PPV_ARGS(&dxgi)), "Get the graphics device");
    require(dxgi->GetAdapter(&adapter), "Get the graphics card");
    require(adapter.As(&memory), "Get the graphics card's memory");
    require(memory->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info), "Read the video memory");
    return static_cast<double>(info.CurrentUsage) / 1e6;
}

// Cost of one skin: idle, a held spray with its effects, then inspect, in milliseconds per frame.
// port: none (a tool for this repository; AIMVAL_BENCH_VIEWMODEL=1 with --shot)
json benchmark_viewmodel(const Offscreen& output, av::SceneTarget& scene, av::Viewmodel& model,
                         av::ViewmodelInput view, unsigned width, unsigned height)
{
    constexpr int frames = 300, warmup = 60;
    constexpr double step = 1. / 240, interval = .1;
    ComPtr<ID3D11Query> disjoint, begin, end;
    D3D11_QUERY_DESC desc{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
    require(output.device->CreateQuery(&desc, &disjoint), "Create timer");
    desc.Query = D3D11_QUERY_TIMESTAMP;
    require(output.device->CreateQuery(&desc, &begin), "Create timer");
    require(output.device->CreateQuery(&desc, &end), "Create timer");
    const auto wait = [&](ID3D11Query* query, void* data, UINT size) {
        while (output.context->GetData(query, data, size, 0) == S_FALSE) std::this_thread::yield();
    };
    json report;
    for (const std::string_view part : {"idle", "spray", "inspect"}) {
        const bool spray = part == "spray", inspect = part == "inspect";
        std::vector<double> gpu, cpu;
        for (int i = 0; i < warmup + frames; ++i) {
            // a test beside a running game: small batches with pauses
            if (i % 60 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(150));
            const double t = i * step;
            view.seconds = static_cast<float>(20 + (spray ? 5 : 0) + t);
            view.equip_seconds = static_cast<float>(100 + t);
            const auto shot = std::floor(t / interval);
            view.fire_seconds = spray ? static_cast<float>(t - shot * interval) : -1.f;
            view.fire_tick = spray ? static_cast<std::int64_t>(shot * 13 + 1) : -1;
            view.inspect_seconds = inspect ? static_cast<float>(i) * 4.f / (warmup + frames) : -1.f;
            output.context->Begin(disjoint.Get());
            output.context->End(begin.Get());
            const auto start = std::chrono::steady_clock::now();
            model.draw(output.context.Get(), scene.target(), width, height, view);
            const auto stop = std::chrono::steady_clock::now();
            output.context->End(end.Get());
            output.context->End(disjoint.Get());
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};
            UINT64 a{}, b{};
            wait(disjoint.Get(), &clock, sizeof clock);
            wait(begin.Get(), &a, sizeof a);
            wait(end.Get(), &b, sizeof b);
            if (i < warmup || clock.Disjoint || !clock.Frequency) continue;
            gpu.push_back(double(b - a) * 1000 / double(clock.Frequency));
            cpu.push_back(std::chrono::duration<double, std::milli>(stop - start).count());
        }
        const auto numbers = [](std::vector<double> values) {
            if (values.empty()) return json::object();
            std::ranges::sort(values);
            return json{{"median", values[values.size() / 2]},
                        {"p95", values[values.size() * 95 / 100]}, {"max", values.back()}};
        };
        report[std::string(part)] = {{"gpu_ms", numbers(gpu)}, {"cpu_ms", numbers(cpu)}};
    }
    return report;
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
        const bool warden = options.viewmodel == L"warden" || options.viewmodel.find(L"-warden") != std::wstring::npos;
        const bool scope = weapon_view.ads > 0 && (warden || av::sniper_scope(options.viewmodel));
        if (weapon_view.ads > 0) {
            const auto rules = av::read_json(root / "data/rulesets/upstream-weapons.json");
            auto id = fs::path(options.viewmodel).string();
            if (id == "viewmodel" || id.find("vandal") != std::string::npos) {
                id = "vandal";
            } else if (id == "rogue-operator") {
                id = "operator";
            } else if (id.find("phantom") != std::string::npos) {
                id = "phantom";
            } else if (warden) {
                id = "warden";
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
        if (const char* file = std::getenv("AIMVAL_GUN_LIGHT_BAKE")) {
            bake_gun_light(output.device.Get(), output.context.Get(), map, root, fs::path(options.map).string(), pose.camera,
                           pose.environment, options.map_video, file);
            return;
        }
        if (options.sequence) {
            render_sequence(output, map, pose, weapon_view, options, root, width, height);
            return;
        }
        std::optional<av::agents::Renderer> agents;
        std::optional<av::agents::Instance> instance;
        std::string look, motion, weapon, look_clip;
        double agent_seconds{};
        av::MapOpaquePass draw_agent;
        std::optional<av::finisher::Effect> finisher;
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
            av::finisher::BodyState body;
            const glm::vec3 feet = instance->position;
            const float yaw = instance->yaw;
            if (!options.finisher.empty()) {
                const auto started = std::chrono::steady_clock::now();
                finisher.emplace(output.device.Get(), av::pack_root(root) / "finishers" / (options.finisher + ".pack"));
                const auto& script = finisher->script();
                std::size_t triangles = 0;
                for (const auto& prop : script.props) triangles += prop.indices / 3;
                std::cout << "finisher " << script.id << ": " << script.length << " s, " << script.props.size() << " props, "
                          << triangles << " prop triangles, loaded in " << std::chrono::duration<double, std::milli>(
                                 std::chrono::steady_clock::now() - started).count() << " ms\n";
                body = script.body(options.finisher_seconds);
                instance->outline = false;
                instance->burn = body.burn;
                instance->burn_color = body.color;
                instance->position += glm::vec3{std::cos(yaw) * body.offset.x + std::sin(yaw) * body.offset.z,
                    body.offset.y, -std::sin(yaw) * body.offset.x + std::cos(yaw) * body.offset.z};
                instance->death_seconds = options.finisher_seconds;
                if (script.clip.is_object() && agents->add_clip("finisher", script.clip)) {
                    instance->death_clip = "finisher";
                    instance->death_seconds = std::min(instance->death_seconds, script.clip.at("duration").get<double>() - .051);
                } else if (const auto clip = agents->death_clip("Normal", "Front", 999)) {
                    look_clip = clip->key;
                    instance->death_clip = look_clip;
                    instance->death_seconds = std::min(instance->death_seconds, clip->hold);
                } else {
                    instance->death_seconds = -1;
                }
            }
            draw_agent = [&, body, feet, yaw](ID3D11RenderTargetView* target, ID3D11DepthStencilView* depth,
                             unsigned w, unsigned h) {
                if (!body.hidden)
                agents->draw(output.context.Get(), target, depth, w, h, pose.camera,
                             pose.environment, true, agent_seconds, {&*instance, 1},
                             options.map_video.anisotropy);
                if (finisher) {
                    finisher->draw(output.context.Get(), target, depth, w, h, pose.camera,
                                   av::finisher::placement(feet, yaw), options.finisher_seconds);
                    std::cout << "drawn " << finisher->drawn() << "\n";
                }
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
            const bool bench = std::getenv("AIMVAL_BENCH_VIEWMODEL");
            const double memory_before = bench ? video_memory(output.device.Get(), output.context.Get()) : 0;
            const auto load_start = std::chrono::steady_clock::now();
            av::Viewmodel viewmodel(output.device.Get(), pack, root, viewmodel_id(pack, options.viewmodel));
            const double load_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - load_start).count();
            if (!scope) {
                // Test captures: pictures with the weapon glow setting (0-3), which captures leave out.
                if (const char* v = std::getenv("AIMVAL_GLOW")) weapon_view.glow_level = std::atoi(v);
                weapon_view.world_camera = pose.camera; // muzzle-port-v1
                {
                    const auto& e = pose.camera.eye;
                    weapon_view.spot_light = GunLight::load(root, fs::path(options.map).string()).at({e[0], e[1], e[2]});
                }
                if (wants_spot_light()) {
                    weapon_view.spot_light = spot_light(output.device.Get(), output.context.Get(), map, pose.camera,
                                                        pose.environment, video);
                }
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
                const auto first_start = std::chrono::steady_clock::now();
                viewmodel.draw(output.context.Get(), scene.target(), width, height,
                               weapon_view);
                const double first_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - first_start).count();
                const double memory_after = bench ? video_memory(output.device.Get(), output.context.Get()) : 0;
                if (bench) {
                    auto report = benchmark_viewmodel(output, scene, viewmodel, weapon_view, width, height);
                    report["skin"] = fs::path(options.viewmodel).string();
                    report["load_ms"] = load_ms;
                    report["first_draw_ms"] = first_ms;
                    report["video_mb"] = memory_after - memory_before;
                    if (wants_spot_light()) {
                        const auto begin = std::chrono::steady_clock::now();
                        for (int i = 0; i < 10; ++i) {
                            (void)spot_light(output.device.Get(), output.context.Get(), map, pose.camera, pose.environment, video);
                        }
                        report["spot_ms"] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count() / 10;
                    }
                    write_json(options.output.value_or(fs::path("viewmodel-bench.json")), report);
                    return;
                }
            }
        }
        scene.finish(output.context.Get(), output.target.Get());
        if (scope || options.crosshair) {
            const auto profile = options.crosshair ? av::read_json(*options.crosshair)
                                                    : json::object();
            av::Crosshair hud(output.device.Get(), root, scope);
            av::CrosshairInput input;
            input.scope = scope ? options.weapon_view.ads : 0;
            input.warden_scope = scope && warden;
            input.scope_skin = fs::path(options.viewmodel).string();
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

namespace {

std::array<float, 16> studio_columns(const glm::mat4& m)
{
    std::array<float, 16> out{};
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) out[static_cast<std::size_t>(c * 4 + r)] = m[c][r];
    return out;
}

// One frame of the gun over black and over white, `factor` times the size, matted and averaged
// back down. The view window is in view-space metres.
std::vector<unsigned char> studio_frame(Offscreen& output, av::SceneTarget& scene,
                                        av::Viewmodel& model, av::ViewmodelInput view,
                                        unsigned w, unsigned h, unsigned factor,
                                        float left, float right, float bottom, float top,
                                        const glm::mat4& turn = glm::mat4{1})
{
    // The gun 10 m ahead, turned so its barrel points left: VALORANT's own side views show the
    // gun's left side. Orthographic, so every colour of a gun keeps one scale.
    constexpr float distance = 10.f;
    view.studio_view = studio_columns(glm::translate(glm::mat4{1}, {0.f, 0.f, -distance}) *
        glm::rotate(glm::mat4{1}, glm::half_pi<float>(), {0.f, 1.f, 0.f}) * turn);
    view.studio_projection = studio_columns(
        glm::orthoRH_ZO(left, right, bottom, top, distance - 5.f, distance + 5.f));
    std::vector<unsigned char> frames[2];
    for (int pass = 0; pass < 2; ++pass) {
        const float shade = static_cast<float>(pass);
        const float clear[]{shade, shade, shade, 0};
        output.context->ClearRenderTargetView(scene.target(), clear);
        model.draw(output.context.Get(), scene.target(), w * factor, h * factor, view);
        scene.finish(output.context.Get(), output.target.Get());
        frames[pass] = output.pixels();
    }
    return studio::matte(frames[0], frames[1], w * factor, h * factor, factor);
}

}

void run_studio_shot(const Options& options, const fs::path& root)
{
    const auto frame = studio::canvas(options.studio_width);
    constexpr unsigned supersample = 2;
    const unsigned w = frame.width * supersample, h = frame.height * supersample;
    Offscreen output(options.d3d_debug, w, h);
    const auto pack = viewmodel_pack(root, options.studio);
    av::Viewmodel model(output.device.Get(), pack, root, viewmodel_id(pack, options.studio));
    av::ViewmodelInput view;
    view.studio = true;
    view.anisotropy = 16;
    // Settled idle: long after the equip, no action running.
    view.seconds = 20;
    view.equip_seconds = 100;
    view.native_graph_frame = true;
    // AIMVAL_STUDIO_MOMENT=inspect:1.5 (or fire, heavy, kills): the gun at that moment instead of at rest. A skin whose color
    // comes and goes shows the one of its icon only then.
    if (const auto* moment = std::getenv("AIMVAL_STUDIO_MOMENT"); moment && *moment) {
        const std::string text(moment);
        const auto colon = text.find(':');
        const auto what = text.substr(0, colon);
        const float value = colon == std::string::npos ? 0.f : std::strtof(text.c_str() + colon + 1, nullptr);
        if (what == "inspect") view.inspect_seconds = value;
        else if (what == "fire" || what == "heavy") {
            view.fire_seconds = value;
            view.fire_tick = 1;
            view.melee_heavy = view.fire_heavy = what == "heavy";
        } else if (what == "kills") {
            view.eliminations = static_cast<int>(value);
            view.elimination_seconds = 5;
        }
    }
    av::SceneTarget scene;
    scene.reset(output.device.Get(), w, h, 4, false);
    // First a wide look (one millimetre a pixel) to find where the gun is, then the framed picture.
    constexpr float metre = .001f;
    const float half_w = w * metre / 2, half_h = h * metre / 2;
    auto probe = studio_frame(output, scene, model, view, w, h, 1, -half_w, half_w, -half_h, half_h);
    auto box = studio::alpha_box(probe, w, h);
    // AIMVAL_STUDIO_FACE=1 (knives): a held knife can face the camera with its edge. Try the other two axes
    // towards the camera and keep the turn that shows the most (the flat side, as the game's icons), long
    // side across.
    glm::mat4 turn{1};
    if (const auto* face = std::getenv("AIMVAL_STUDIO_FACE"); face && *face == '1' && box) {
        const auto area = [](const auto& b) { return float(b->x1 - b->x0) * float(b->y1 - b->y0); };
        float best = area(box);
        for (const auto& candidate : {glm::rotate(glm::mat4{1}, glm::half_pi<float>(), {0.f, 1.f, 0.f}),
                                      glm::rotate(glm::mat4{1}, glm::half_pi<float>(), {0.f, 0.f, 1.f})}) {
            auto p = studio_frame(output, scene, model, view, w, h, 1, -half_w, half_w, -half_h, half_h, candidate);
            const auto b = studio::alpha_box(p, w, h);
            if (b && area(b) > best * 1.3f) { best = area(b); turn = candidate; probe = std::move(p); box = b; }
        }
        if (box && box->y1 - box->y0 > box->x1 - box->x0) {
            const glm::mat4 across = glm::rotate(glm::mat4{1}, glm::half_pi<float>(), {1.f, 0.f, 0.f}) * turn;
            auto p = studio_frame(output, scene, model, view, w, h, 1, -half_w, half_w, -half_h, half_h, across);
            const auto b = studio::alpha_box(p, w, h);
            if (b && b->x1 - b->x0 > b->y1 - b->y0) { turn = across; probe = std::move(p); box = b; }
        }
    }
    // AIMVAL_STUDIO_FLIP=1..3: 1 turns the picture upside down (in its plane), 2 shows the back, 3 both. The game's
    // icons of some knives (fans) are held the other way round than the hand holds them.
    if (const auto* flip = std::getenv("AIMVAL_STUDIO_FLIP"); flip && *flip >= '1' && *flip <= '3' && box) {
        const int bits = *flip - '0';
        if (bits & 1) turn = glm::rotate(glm::mat4{1}, glm::pi<float>(), {1.f, 0.f, 0.f}) * turn;
        if (bits & 2) turn = glm::rotate(glm::mat4{1}, glm::pi<float>(), {0.f, 1.f, 0.f}) * turn;
        probe = studio_frame(output, scene, model, view, w, h, 1, -half_w, half_w, -half_h, half_h, turn);
        box = studio::alpha_box(probe, w, h);
    }
    if (!box) throw std::runtime_error("The gun has no visible pixels");
    const float x0 = -half_w + box->x0 * metre, x1 = -half_w + box->x1 * metre;
    const float y1 = half_h - box->y0 * metre, y0 = half_h - box->y1 * metre;
    const float fit = studio::fit_scale(frame, x1 - x0, y1 - y0);
    const float scale = options.studio_scale.value_or(fit);
    json report{{"pack", fs::path(options.studio).string()},
                {"box_m", {x0, y0, x1, y1}},
                {"fit_scale", fit},
                {"scale", scale},
                {"width", frame.width},
                {"height", frame.height},
                {"clipped", box->x0 == 0 || box->y0 == 0 || box->x1 == w || box->y1 == h}};
    if (!options.studio_probe) {
        const float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
        const float hw = frame.width / (2 * scale), hh = frame.height / (2 * scale);
        auto pixels = studio_frame(output, scene, model, view, frame.width, frame.height, supersample,
                                   cx - hw, cx + hw, cy - hh, cy + hh, turn);
        output.check_debug();
        save_png(*options.output, std::move(pixels), frame.width, frame.height);
    }
    auto sidecar = *options.output;
    write_json(sidecar.replace_extension(".json"), report);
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
