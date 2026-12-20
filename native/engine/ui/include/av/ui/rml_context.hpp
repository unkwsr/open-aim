#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string_view>

struct ID3D11Device;
struct ID3D11DeviceContext;
namespace Rml { class Context; }

namespace av {

class RmlContext {
public:
    RmlContext(ID3D11Device*, ID3D11DeviceContext*, const std::filesystem::path& data_root);
    ~RmlContext();
    RmlContext(const RmlContext&) = delete;
    RmlContext& operator=(const RmlContext&) = delete;

    Rml::Context& context() const;
    void render(int width, int height);
    bool has_asset(std::string_view relative_path) const;
    bool process_message(void* hwnd, unsigned msg, std::uintptr_t wp, std::intptr_t lp);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
