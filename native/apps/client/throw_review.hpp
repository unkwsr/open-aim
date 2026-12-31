#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace aimval {

// A visual trace only. Never feed samples back into the simulation or run log.
template<class Point>
class ThrowReview {
public:
    void clear() { *this = {}; }
    void record(std::int64_t born, std::uint64_t id, const Point& point, bool landed)
    {
        if (born < born_ || (born == born_ && id < id_)) return;
        if (born != born_ || id != id_) {
            born_ = born;
            id_ = id;
            points_.clear();
            landed_ = false;
            expired_ = false;
        }
        if (landed_ || expired_) return;
        if (points_.size() == 4096) {
            expired_ = true;
            return;
        }
        points_.push_back(point);
        landed_ = landed;
    }

    [[nodiscard]] bool ready() const { return landed_; }
    [[nodiscard]] const Point& sample(std::size_t tick) const {
        return points_.at(std::min(tick, points_.size() - 1));
    }
    [[nodiscard]] std::size_t size() const { return points_.size(); }
    [[nodiscard]] std::int64_t born() const { return born_; }

private:
    std::vector<Point> points_;
    std::int64_t born_ = -1;
    std::uint64_t id_ = 0;
    bool landed_ = false;
    bool expired_ = false;
};
} // namespace aimval
