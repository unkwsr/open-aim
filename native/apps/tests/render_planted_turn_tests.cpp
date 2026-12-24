#include "agents/planted_turn.hpp"

#include <doctest/doctest.h>
#include <limits>
#include <cmath>

namespace {
constexpr float rad(float d) { return d * std::numbers::pi_v<float> / 180.f; }
struct Trace {
    double last_clip{};
    float feet{}, peak_twist{};
    int starts{};
    bool wrong_stance{}, nonfinite{};
    std::string_view first;
};
template<class Heading>
Trace replay(int hz, bool crouch, Heading heading) {
    av::agents::PlantedTurn turn;
    Trace trace;
    std::string_view previous;
    for (int i = 0; i < 4 * hz; ++i) {
        const double now = double(i) / hz;
        const float yaw = rad(heading(now));
        const auto step = turn.update(yaw, crouch, true, now);
        trace.feet = step.feet;
        trace.nonfinite |= !std::isfinite(step.feet) || !(step.phase >= 0.f && step.phase <= 1.f);
        trace.peak_twist = std::max(trace.peak_twist, std::abs(yaw - step.feet));
        if (!step.clip.empty()) {
            if (trace.first.empty()) trace.first = step.clip;
            trace.starts += previous != step.clip;
            trace.last_clip = now;
            trace.wrong_stance |= !step.clip.starts_with(crouch ? "TP_Core_CrouchTurn" : "TP_Core_Turn");
        }
        previous = step.clip;
    }
    return trace;
}
}

TEST_CASE("Fast turns follow the view without queueing another one-second clip") {
    for (const int hz : {60, 165}) for (const bool crouch : {false,true}) for (const float angle : {-180.f,-90.f,90.f,180.f}) {
        const auto trace = replay(hz, crouch, [angle](double t) { return angle * float(std::min(t / .10, 1.)); });
        CAPTURE(hz);
        CAPTURE(crouch);
        CAPTURE(angle);
        CHECK_FALSE(trace.wrong_stance);
        CHECK_FALSE(trace.nonfinite);
        CHECK(trace.starts == 1);
        CHECK(trace.first.ends_with(std::abs(angle) > 100.f ? "180_LB" : "90_LB"));
        CHECK(trace.last_clip - .10 < .65);
        CHECK(trace.feet == doctest::Approx(rad(angle)));
        CHECK(trace.peak_twist <= rad(60.01f));
    }
}

TEST_CASE("A reversal can release the old clip and plant back in the opposite direction") {
    for (const int hz : {60,165}) {
        const auto trace = replay(hz, false, [](double t) {
            return t < .1 ? float(t*900.) : float(90.*(1.-std::clamp((t-.1)/.15,0.,1.)));
        });
        CHECK(trace.starts <= 2);
        CHECK(trace.last_clip - .25 < .75);
        CHECK(std::abs(trace.feet) < rad(5));
        const auto slow = replay(hz, true, [](double t) { return float(std::min(90., t*45.)); });
        CHECK(slow.starts > 0);
        CHECK(slow.last_clip - 2. < .8);
        CHECK(std::abs(slow.feet - rad(90)) < rad(18));
    }
}

TEST_CASE("Idle jitter, wraparound and time discontinuities don't manufacture steps") {
    using av::agents::PlantedTurn;
    for (const int hz : {60,165}) {
        PlantedTurn turn;
        for (int i=0; i<2*hz; ++i) {
            auto step=turn.update(rad(4.f*std::sin(float(i))),false,true,double(i)/hz);
            CHECK(step.clip.empty());
            CHECK(std::abs(step.feet)<rad(.01f));
        }
        turn.reset(rad(175),0.);
        CHECK(turn.update(rad(-178),false,true,.016).clip.empty());
        turn.reset(0,0.);
        CHECK_FALSE(turn.update(rad(70),false,true,.025).clip.empty());
        CHECK(turn.update(rad(70),false,false,.041).clip.empty()); // first movement or airborne frame
        const auto gap=turn.update(rad(-90),true,true,5.);
        CHECK(gap.clip.empty());
        CHECK(gap.feet == doctest::Approx(rad(-90)));
        const auto rewind=turn.update(rad(120),false,true,0.);
        CHECK(rewind.clip.empty());
        CHECK(rewind.feet == doctest::Approx(rad(120)));
    }
}


TEST_CASE("A crouch change uses a crouched step and a bad sample cannot poison future turns") {
    av::agents::PlantedTurn turn;
    turn.reset(0,0.);
    bool crouch_step=false;
    for (int i=1;i<=200;++i) {
        const double t=i/165.;
        const float yaw=rad(float(std::min(180.,850.*t)));
        const auto step=turn.update(yaw,t>.07,true,t);
        if (!step.clip.empty() && step.clip.starts_with("TP_Core_CrouchTurn")) crouch_step=true;
    }
    CHECK(crouch_step);
    CHECK(std::isfinite(turn.update(std::numeric_limits<float>::quiet_NaN(),false,true,1.3).feet));
    CHECK(turn.update(rad(180),false,true,1.32).clip.empty());
    turn.reset(std::numeric_limits<float>::quiet_NaN(),1.4);
    CHECK(std::isfinite(turn.update(0,false,true,1.42).feet));
    // Continuous spin crosses the wrapped input boundary, then settles.
    turn.reset(0,0.);
    for (int i=1;i<=800;++i) {
        const double t=i/165.;
        const float yaw=std::remainder(rad(float(std::min(720.,360.*t))),rad(360));
        const auto step=turn.update(yaw,false,true,t);
        CHECK(std::isfinite(step.feet));
        if (t>3.5) {
            CHECK(step.clip.empty());
            CHECK(std::abs(std::remainder(step.feet-yaw,rad(360))) <= rad(45.01f));
        }
    }
}
