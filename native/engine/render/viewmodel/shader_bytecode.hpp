// muzzle-port-v1: copied from xBambooz/aimval 58e0800 (openVaim muzzle particles port).
#pragma once

#include <d3dcompiler.h>
#include <wrl/client.h>

#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace av {

// One process-lifetime cache per embedded source. Blobs do not own a D3D device.
class ShaderBytecode {
public:
    ShaderBytecode(std::string_view source, const char* name) : source_(source), name_(name) {}

    Microsoft::WRL::ComPtr<ID3DBlob> get(const char* entry, const char* profile)
    {
        const std::pair<std::string, std::string> key{entry, profile};
        std::lock_guard lock(mutex_);
        if (const auto found = blobs_.find(key); found != blobs_.end()) return found->second;

        Microsoft::WRL::ComPtr<ID3DBlob> code, error;
        if (FAILED(D3DCompile(source_.data(), source_.size(), name_, nullptr, nullptr,
                              entry, profile, D3DCOMPILE_ENABLE_STRICTNESS, 0, &code, &error))) {
            throw std::runtime_error(error ? static_cast<const char*>(error->GetBufferPointer())
                                           : std::string("Could not compile shader ") + name_);
        }
        blobs_.emplace(key, code);
        return code;
    }

private:
    std::string_view source_;
    const char* name_;
    std::mutex mutex_;
    std::map<std::pair<std::string, std::string>, Microsoft::WRL::ComPtr<ID3DBlob>> blobs_;
};

}
