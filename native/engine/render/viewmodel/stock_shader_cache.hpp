#pragma once

#include "av/render/shader_cache.hpp"

namespace av::vm::stock_cache {
using av::render::shader_cache::read;
using av::render::shader_cache::write;

// Existing expanded stock and custom-skin sources are compiled with this exact contract.
inline std::filesystem::path path(std::string_view source, const char* entry, const char* target) noexcept
{
    return av::render::shader_cache::path({source, "viewmodel", entry, target, D3DCOMPILE_ENABLE_STRICTNESS});
}
}
