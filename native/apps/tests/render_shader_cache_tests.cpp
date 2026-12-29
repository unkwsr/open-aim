#include "av/render/shader_cache.hpp"

#include <doctest/doctest.h>

#include <d3dcompiler.h>
#include <wrl/client.h>

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

using Microsoft::WRL::ComPtr;

std::string bytes_of(ID3DBlob* blob)
{
    return {static_cast<const char*>(blob->GetBufferPointer()), blob->GetBufferSize()};
}

} // namespace

TEST_CASE("Shaders compile once per process and come back from the disk cache")
{
    namespace fs = std::filesystem;
    const auto root = fs::path(AV_TEST_SCRATCH) / "shader-cache";
    std::error_code ignored;
    fs::remove_all(root, ignored);
    _wputenv_s(L"AIMVAL_SHADER_CACHE", root.wstring().c_str());
    // A source no other test compiles, so the first call below really compiles.
    const std::string source = "float4 main(float4 p : POSITION) : SV_Position { return p * " +
        std::to_string(std::rand() % 1000 + 2) + ".5; }";
    ComPtr<ID3DBlob> first, second, plain, errors;
    REQUIRE(SUCCEEDED(av::render::cached_compile(source.data(), source.size(), "t", nullptr, nullptr, "main",
                                                 "vs_5_0", 0, 0, &first, &errors)));
    REQUIRE(SUCCEEDED(D3DCompile(source.data(), source.size(), "t", nullptr, nullptr, "main", "vs_5_0", 0, 0,
                                 &plain, nullptr)));
    CHECK(bytes_of(first.Get()) == bytes_of(plain.Get()));
    REQUIRE(SUCCEEDED(av::render::cached_compile(source.data(), source.size(), "t", nullptr, nullptr, "main",
                                                 "vs_5_0", 0, 0, &second, nullptr)));
    CHECK(second.Get() == first.Get());
    int files = 0;
    for (const auto& entry : fs::directory_iterator(root)) files += entry.path().extension() == ".cso";
    CHECK(files == 1);

    // Other flags are another shader; a broken source reports its error and is not cached.
    ComPtr<ID3DBlob> optimized, broken;
    REQUIRE(SUCCEEDED(av::render::cached_compile(source.data(), source.size(), "t", nullptr, nullptr, "main",
                                                 "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &optimized,
                                                 nullptr)));
    CHECK(optimized.Get() != first.Get());
    errors.Reset();
    const std::string bad = "float4 main() : SV_Position { return nope; }";
    CHECK(FAILED(av::render::cached_compile(bad.data(), bad.size(), "t", nullptr, nullptr, "main", "vs_5_0", 0, 0,
                                            &broken, &errors)));
    CHECK(errors);
    CHECK_FALSE(broken);
    _wputenv_s(L"AIMVAL_SHADER_CACHE", L"");
}
