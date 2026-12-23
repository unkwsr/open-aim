#include "../client/shop_stream.hpp"
#define CHECK(x) do { if (!(x)) return __LINE__; } while (false)
#include "av/core/asset_flight.hpp"
#include <atomic>
#include <barrier>
#include <future>
#include <memory>
#include <string>
#include <vector>

// Standalone CPU checks, no device or assets required.
int main() {
    using namespace aimval::assets;
    using P = std::shared_ptr<int>;
    auto vandal = std::make_shared<int>(1), bulldog = std::make_shared<int>(2);
    SlotTransition<P> slot;
    auto first = slot.request("vandal", vandal);
    CHECK(slot.model == vandal && slot.arms_only("bulldog"));
    auto later = slot.request("", {});
    CHECK(slot.model == vandal && !slot.arms_only("vandal") && !slot.matches(first));
    CHECK(slot.matches(later));
    slot.offer("vandal", bulldog);
    CHECK(slot.model == bulldog);
    slot.clear();
    CHECK(!slot.model && !slot.matches(later));
    auto b = slot.request("vandal", vandal);
    auto c = slot.request("", {});
    CHECK(!slot.matches(b) && slot.matches(c));
    CHECK(slot.arms_only("phantom") && slot.model == vandal);
    slot.offer("phantom", bulldog); // cached base of selected gun while its custom skin loads
    CHECK(!slot.arms_only("phantom"));
    slot.clear();
    CHECK(!slot.matches(c) && !slot.model);

    // Background prefetch and an explicit buy share a build, including when both race in cold.
    av::AssetFlight<std::string, int> flight;
    std::barrier together(3);
    std::atomic<int> builds{};
    const auto request = [&] {
        together.arrive_and_wait();
        return flight.get("bulldog", [&] { ++builds; return std::make_shared<int>(42); }, "test");
    };
    auto background = std::async(std::launch::async, request);
    auto explicit_buy = std::async(std::launch::async, request);
    together.arrive_and_wait();
    auto one = background.get(), two = explicit_buy.get();
    CHECK(one == two && builds == 1);
    one.reset(); two.reset();
    CHECK(*flight.get("bulldog", [&] { ++builds; return std::make_shared<int>(7); }, "test") == 7);
    CHECK(builds == 2); // evicted weak entry, valid next explicit purchase
    try {
        (void)flight.get("missing", []() -> P { throw std::runtime_error("missing"); }, "test");
        return 1;
    } catch (const std::runtime_error&) {}
    CHECK(flight.get("missing", [&] {return vandal;}, "test") == vandal);

    struct Item { std::string key; int agent; };
    for (int agent=0; agent<8; ++agent) {
        WarmQueue<Item> queue;
        queue.replace({{"vandal",0},{"classic",0}});
        CHECK(queue.next(false,false)->key=="vandal");
        queue.replace({{"bulldog",agent},{"bulldog",agent},{"classic",agent},{"knife",agent}});
        CHECK(!queue.next(true,false) && !queue.next(false,true));
        auto firstGun=queue.next(false,false);
        CHECK(firstGun && firstGun->key=="bulldog" && firstGun->agent==agent);
        queue.cancel("classic");
        CHECK(queue.next(false,false)->key=="knife");
        CHECK(!queue.next(false,false)); // no retry loop after eviction
        queue.replace({{"knife",agent}}); // new round with a different equipped variant
        CHECK(queue.next(false,false)->agent==agent);
    }
}
