#include "creator_map.hpp"

#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <objbase.h>

TEST_CASE("Creator map backdrop is a PNG and refreshes when stale")
{
    const auto com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const auto folder = std::filesystem::path(AV_TEST_SCRATCH) / "creator-map";
    std::error_code error;
    std::filesystem::remove_all(folder, error);
    std::filesystem::create_directories(folder, error);

    av::assets::Texture texture;
    texture.format = av::assets::TextureFormat::rgba8;
    av::assets::TextureMip mip;
    mip.width = 2;
    mip.height = 2;
    mip.bytes = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255};
    texture.mips.push_back(mip);

    const auto png = folder / "ascent.png";
    REQUIRE(aimval::write_creator_map_png(png, texture));
    const auto signature = [&] {
        std::ifstream file(png, std::ios::binary);
        std::array<std::uint8_t, 8> read{};
        file.read(reinterpret_cast<char*>(read.data()), read.size());
        return read;
    }();
    const std::array<std::uint8_t, 8> expected{0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    CHECK(signature == expected);

    const auto pack = folder / "ascent.pack";
    {
        std::ofstream file(pack, std::ios::binary);
        file << "pack";
    }
    // The pack is newer than the picture, so the backdrop must be regenerated.
    // Set the time explicitly: a fast write can land in the same clock tick as
    // the PNG, which is a current picture too.
    std::filesystem::last_write_time(pack,
        std::filesystem::last_write_time(png) + std::chrono::minutes(1));
    CHECK_FALSE(aimval::creator_map_png_current(png, pack));
    std::filesystem::last_write_time(png,
        std::filesystem::last_write_time(pack) + std::chrono::minutes(1));
    CHECK(aimval::creator_map_png_current(png, pack));
    // Old builds wrote BMP bytes under the .png name; that is not current either.
    {
        std::ofstream file(png, std::ios::binary | std::ios::trunc);
        file << "BM";
    }
    CHECK_FALSE(aimval::creator_map_png_current(png, pack));
    std::filesystem::remove_all(folder, error);
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
}
