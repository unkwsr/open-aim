#pragma once

#include <filesystem>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11RenderTargetView;

namespace aimval {

struct Options;
struct Settings;
void run_map_offscreen(const Options& options, const Settings& settings,
                       const std::filesystem::path& root);
void save_render_target_png(const std::filesystem::path& file, ID3D11Device* device,
                            ID3D11DeviceContext* context, ID3D11RenderTargetView* target);

}
