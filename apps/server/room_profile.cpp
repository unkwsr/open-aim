#include "room_profile.hpp"

#include <algorithm>
#include <ctime>
#include <fstream>
#include <iostream>
#include <limits>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#endif

namespace av::server {
namespace {

std::uint64_t peak_rss_kib()
{
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters{};
    return K32GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))
        ? counters.PeakWorkingSetSize / 1024 : 0;
#else
    std::ifstream status("/proc/self/status");
    std::string key;
    while (status >> key) {
        if (key == "VmHWM:") {
            std::uint64_t kib = 0;
            status >> kib;
            return kib;
        }
        status.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    }
    return 0;
#endif
}

} // namespace

RoomTickSample RoomProfile::sample()
{
    std::uint64_t cpu = 0;
#ifdef _WIN32
    // Windows thread CPU time is too coarse for samples this short.
    QueryThreadCycleTime(GetCurrentThread(), &cpu);
#else
    timespec time{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &time) == 0) {
        cpu = std::uint64_t(time.tv_sec) * 1'000'000'000 + time.tv_nsec;
    }
#endif
    return {std::chrono::steady_clock::now(), cpu};
}

void RoomProfile::record(RoomTickSample start, std::size_t rooms)
{
    if (rooms == 0) return;
    const auto finish = sample();
    roomTicks_ += rooms;
    wall_ += finish.wall - start.wall;
    cpu_ += finish.cpu >= start.cpu ? finish.cpu - start.cpu : 0;
}

void RoomProfile::record_storage(net::DuelStorage storage)
{
    duelStorage_.pvp = std::max(duelStorage_.pvp, storage.pvp);
    duelStorage_.solo = std::max(duelStorage_.solo, storage.solo);
}

void RoomProfile::report() const
{
    if (roomTicks_ == 0) return;
    const double count = static_cast<double>(roomTicks_);
    std::cout << "Room tick profile: " << roomTicks_
              << " room ticks, mean wall " << wall_.count() / (1000 * count) << " us";
#ifdef _WIN32
    std::cout << ", mean thread CPU cycles " << cpu_ / count;
#else
    std::cout << ", mean thread CPU " << cpu_ / (1000 * count) << " us";
#endif
    std::cout << ", process peak RSS " << peak_rss_kib() << " KiB" << std::endl;
    if (duelStorage_.pvp > 0 || duelStorage_.solo > 0) {
        std::cout << "Duel room object bytes: PvP " << duelStorage_.pvp
                  << ", solo " << duelStorage_.solo << std::endl;
    }
}

} // namespace av::server
