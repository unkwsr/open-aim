#include "drill_session.hpp"
#include "av/core/log.hpp"

#include <chrono>
#include <cstdlib>
#include <format>
#include <fstream>

namespace aimval {
namespace fs = std::filesystem;
namespace replay = av::sim::replay;

bool DrillSession::set_playback(const nlohmann::json& run)
{
    try {
        start_playback(std::make_shared<const replay::Tape>(replay::Tape::decode(run)));
        return true;
    } catch (const std::exception& error) {
        av::log(av::LogLevel::warning, error.what());
        return false;
    }
}

void DrillSession::start_playback(std::shared_ptr<const replay::Tape> tape)
{
    if (!tape) throw std::invalid_argument("Missing replay");
    playback_ = std::move(tape);
    playback_pos_ = playback_event_ = 0;
    playback_kill_ticks_.clear();
    if (const char* dbg = std::getenv("AIMVAL_WATCH_DEBUG"); dbg && *dbg && run_record_.is_object()) {
        // run-replay-v1 (debug): what this watch round was actually built from, to diff with the recording.
        auto built = run_record_;
        built.erase("inputs");
        built.erase("events");
        std::ofstream(fs::path(dbg), std::ios::binary | std::ios::app) << built.dump() << "\n";
    }
    run_record_ = nullptr;
    intent_ = {};
}

std::string DrillSession::save_run()
{
    if (playback_ || run_record_.is_null() || !result().complete) return {};
    if (!run_file_.empty()) return run_file_;
    const auto& r = result();
    run_record_["result"] = {{"score", r.score}, {"kills", r.kills}, {"hits", r.hits}, {"shots", r.shots},
        {"headshots", r.headshots}, {"time", r.time}, {"endReason", r.endReason}, {"ticks", round_.tick()},
        {"rank", r.rank}};
    const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const auto dir_text = run_record_["recordDir"].get<std::string>();
    const fs::path dir(std::u8string(dir_text.begin(), dir_text.end()));
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) return {};
    const auto code = run_record_.value("shareCode", "");
    const auto path = dir / std::format("run-{}-{}.json", code.empty() ? "local" : code, stamp);
    auto tmp = path;
    tmp += ".tmp";
    try {
        std::ofstream out(tmp, std::ios::binary);
        if (!out) return {};
        out << run_record_;
        out.close();
        if (out) {
            fs::rename(tmp, path, ec);
            if (!ec) {
                const auto text = path.generic_u8string();
                run_file_.assign(text.begin(), text.end());
            }
        }
    } catch (const nlohmann::json::exception& error) {
        av::log(av::LogLevel::warning, error.what());
    }
    if (run_file_.empty()) {
        fs::remove(tmp, ec);
        return {};
    }
    av::log(av::LogLevel::info, std::format("run-replay: saved {} ({} ticks)", run_file_, run_record_["inputs"].size()));
    return run_file_;
}

void DrillSession::record_run_event(std::string_view kind, nlohmann::json detail)
{
    if (run_record_.is_null()) return;
    detail["kind"] = kind;
    detail["at"] = run_record_["inputs"].size();
    run_record_["events"].push_back(std::move(detail));
}

// pause-timer-native-v1. The switch goes into the recording, or a replay would end at the normal time.
// A watched run follows its recording, not the viewer's switch.
void DrillSession::set_timer_paused(bool on)
{
    if (playback_ || on == round_.timer_paused()) return;
    record_run_event("timer", {{"paused", on}});
    round_.set_timer_paused(on);
}

bool DrillSession::playback_verified() const
{
    if (!playback_ || !result().complete || playback_pos_ != playback_size()) return false;
    const auto& want = playback_->result;
    const auto& got = result();
    return want.value("score", -1.0) == got.score &&
           want.value("kills", std::uint64_t{0}) == got.kills &&
           want.value("hits", std::uint64_t{0}) == got.hits &&
           want.value("shots", std::uint64_t{0}) == got.shots &&
           want.value("headshots", got.headshots) == got.headshots &&
           (!want.contains("endReason") || want.at("endReason") == got.endReason);
}

void DrillSession::apply_playback_events()
{
    const auto& events = playback_->events;
    while (playback_event_ < events.size() && events[playback_event_].at == playback_pos_) {
        const auto& e = events[playback_event_++];
        if (replay::apply_round_event(round_, e)) continue;
        if (e.action == replay::Action::buy) { buy(e.item); continue; }
        bool slotted = false;
        for (int slot = 0; slot < 3; ++slot) {
            if (slot_weapon(slot) == e.item) { pending_slot_ = slot; slotted = true; }
        }
        // Older runs have no launch loadout. Draw their recorded gun even if absent.
        if (!slotted && !e.item.empty()) buy(e.item);
    }
}

} // namespace aimval
