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

    auto failed = slot.request("vandal", vandal);
    slot.failed();
    CHECK(!slot.requested && !slot.matches(failed) && slot.model == vandal);
    auto again = slot.request("", {});
    CHECK(slot.matches(again) && slot.model == vandal);
    slot.clear();
    // Pause preparation is speculative; only the latest protocol token may ACK.
    CHECK(!skin_request_id(0) && !skin_request_id(-1) && !skin_request_id(1.5));
    CHECK(skin_request_id(1) && skin_request_id(9007199254740991.));
    CHECK(!skin_request_id(9007199254740992.));
    CHECK(exact_skin_selection("default", "classic", "classic", true, true));
    CHECK(exact_skin_selection("", "knife", "knife", true, true));
    CHECK(exact_skin_selection("default-vandal", "vandal", "default-vandal", true, true));
    CHECK(exact_skin_selection("vandal", "vandal", "default-vandal", true, true));
    CHECK(exact_skin_selection("knife", "melee", "melee", true, true));
    CHECK(!exact_skin_selection("vandal", "vandal", "other", true, false));
    CHECK(!exact_skin_selection("prime-vandal", "vandal", "default-vandal", true, true));
    CHECK(!exact_skin_selection("prime-vandal", "vandal", "prime-vandal", false, false));
    CHECK(exact_skin_selection("prime-vandal", "vandal", "prime-vandal", true, false));
    CHECK(!exact_skin_selection("default", "classic", "melee", true, false));
    // The preference sentinel is not a generic pack ID. A previously exact
    // resolved (but foreign weapon) skin cannot pass the request contract.
    struct ModelIdentity { std::string pack, id; };
    CHECK(same_skin_identity(ModelIdentity{"a.pack", "same"}, ModelIdentity{"a.pack", "same"}));
    CHECK(!same_skin_identity(ModelIdentity{"a.pack", "same"}, ModelIdentity{"b.pack", "same"}));
    CHECK(!same_skin_identity(ModelIdentity{"a.pack", "first"}, ModelIdentity{"a.pack", "second"}));
    CHECK(normalize_skin_selection("default").empty());
    CHECK(normalize_skin_selection("default-vandal") == "default-vandal");
    CHECK(normalize_skin_selection("prime-vandal") == "prime-vandal");
    struct Skin { std::string id; };
    struct Weapon { std::string id, fallback_skin; std::vector<Skin> skins; };
    const std::vector<Weapon> catalog{
        {"vandal", "default-vandal", {{"prime-vandal"}, {"shared-id"}}},
        {"guardian", "default", {{"prime-guardian"}, {"shared-id"}}},
        {"melee", "default", {{"butterfly"}}}};
    CHECK(exact_skin_selection("prime-guardian", "vandal", "prime-guardian", true, false));
    CHECK(!skin_selection_matches_weapon("vandal", "prime-guardian", catalog));
    CHECK(!skin_selection_matches_weapon("vandal", "guardian", catalog));
    CHECK(!skin_selection_matches_weapon("vandal", "tourdeforce", catalog));
    CHECK(!skin_selection_matches_weapon("melee", "default-vandal", catalog));
    CHECK(!skin_selection_matches_weapon("vandal", "knife", catalog));
    CHECK(skin_selection_matches_weapon("guardian", "prime-guardian", catalog));
    CHECK(skin_selection_matches_weapon("guardian", "shared-id", catalog));
    CHECK(skin_selection_matches_weapon("melee", "butterfly", catalog));
    CHECK(skin_selection_matches_weapon("guardian", "default", catalog));
    CHECK(skin_selection_matches_weapon("vandal", "not-yet-listed", catalog));
    CHECK(skin_selection_matches_weapon("melee", "new", catalog, "knife"));
    CHECK(!skin_selection_matches_weapon("vandal", "new", catalog, "guardian"));
    SkinPreparation<P> prep;
    const auto a1 = prep.begin(1);
    prep.slot = 0;
    const auto b1 = prep.begin(2);
    prep.slot = 0;
    const auto c1 = prep.begin(3);
    prep.slot = 0;
    CHECK(!prep.complete(a1, vandal) && !prep.complete(b1, bulldog));
    CHECK(prep.complete(c1, vandal) == 3 && prep.prepared_slots[0] == vandal);
    CHECK(!prep.complete(c1, bulldog)); // no duplicate ACK
    const auto next = prep.begin(4);
    prep.slot = 1;
    CHECK(prep.complete(next, bulldog) == 4 && prep.prepared_slots[0] == vandal);
    CHECK(prep.prepared_slots[1] == bulldog);
    const auto fail = prep.begin(5);
    prep.slot = 0;
    CHECK(prep.complete(fail) == 5 && prep.prepared_slots[0] == vandal);
    const auto retry = prep.begin(6);
    prep.slot = 0;
    prep.retire(); // resume before cold job has finished; authority is the resume snapshot
    CHECK(!prep.complete(retry, bulldog));
    CHECK(prep.prepared_slots[0] == vandal && prep.prepared_slots[1] == bulldog);
    prep.clear(); // resume bound the slots / round teardown
    CHECK(!prep.prepared_slots[0] && !prep.prepared_slots[1]);
    const auto reused_id = prep.begin(1);
    CHECK(!prep.matches(a1) && prep.matches(reused_id));
    CHECK(prep.complete(reused_id) == 1); // unowned weapon, future-only acknowledgement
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
