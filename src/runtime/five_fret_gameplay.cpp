#include "rb4pc/runtime/five_fret_gameplay.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace rb4pc::runtime {
namespace {
constexpr double hit_window_seconds = 0.100;
}

FiveFretGameplay::FiveFretGameplay(TimedFiveFretChart chart)
    : chart_(std::move(chart)), states_(chart_.chords.size(), ChordState::pending) {}

void FiveFretGameplay::update(double current_seconds) {
    if (current_seconds < 0) throw std::runtime_error("negative gameplay update time");
    while (next_chord_ < chart_.chords.size() &&
           current_seconds > chart_.chords[next_chord_].start_seconds + hit_window_seconds) {
        states_[next_chord_] = ChordState::missed;
        ++miss_count_; ++next_chord_;
        streak_ = 0;
    }
}

std::optional<ChordHitResult> FiveFretGameplay::strum(std::uint8_t lane_mask, double input_seconds) {
    if (lane_mask == 0 || (lane_mask & 0xe0U) != 0) throw std::runtime_error("invalid five-fret lane mask");
    update(input_seconds);
    if (next_chord_ >= chart_.chords.size()) return std::nullopt;
    const auto& chord = chart_.chords[next_chord_];
    if (std::abs(input_seconds - chord.start_seconds) > hit_window_seconds || lane_mask != chord.lane_mask)
        return std::nullopt;
    const auto result = judge_note(chord.start_seconds, input_seconds);
    const auto index = next_chord_++;
    const auto points = static_cast<std::uint64_t>(result.score) * multiplier();
    states_[index] = ChordState::hit;
    ++hit_count_;
    ++streak_;
    longest_streak_ = std::max(longest_streak_, streak_);
    score_ += points;
    return ChordHitResult{index, result, points};
}

std::optional<ChordHitResult> FiveFretGameplay::tap_hopo(std::uint8_t lane_mask, double input_seconds) {
    update(input_seconds);
    if (next_chord_ == 0 || next_chord_ >= chart_.chords.size() ||
        !chart_.chords[next_chord_].hopo || chart_.is_solo_note(next_chord_) ||
        states_[next_chord_ - 1] != ChordState::hit) return std::nullopt;
    return strum(lane_mask, input_seconds);
}

std::optional<ChordHitResult> FiveFretGameplay::tap_solo(std::uint8_t lane_mask, double input_seconds) {
    update(input_seconds);
    if (!chart_.is_solo_note(next_chord_)) return std::nullopt;
    return strum(lane_mask, input_seconds);
}

std::optional<ChordHitResult> FiveFretGameplay::hit_drum_pads(std::uint8_t pressed, double input_seconds, std::uint8_t cymbals) {
    update(input_seconds);
    if (pressed == 0 || next_chord_ >= chart_.chords.size()) return std::nullopt;
    const auto& chord = chart_.chords[next_chord_];
    if (std::abs(input_seconds - chord.start_seconds) > hit_window_seconds) return std::nullopt;
    if (drum_chord_ != next_chord_ || input_seconds - first_drum_hit_ > 0.050) drum_pads_ = 0;
    if ((pressed & ~chord.lane_mask) != 0 || (pressed & (cymbals ^ chord.cymbal_mask)) != 0) {
        drum_pads_ = 0;
        return std::nullopt;
    }
    drum_chord_ = next_chord_;
    if (drum_pads_ == 0) first_drum_hit_ = input_seconds;
    drum_pads_ = static_cast<std::uint8_t>(drum_pads_ | pressed);
    if (drum_pads_ != chord.lane_mask) return std::nullopt;
    drum_pads_ = 0;
    return strum(chord.lane_mask, input_seconds);
}

const TimedFiveFretChart& FiveFretGameplay::chart() const { return chart_; }
const std::vector<ChordState>& FiveFretGameplay::states() const { return states_; }
std::size_t FiveFretGameplay::hit_count() const { return hit_count_; }
std::size_t FiveFretGameplay::miss_count() const { return miss_count_; }
std::uint64_t FiveFretGameplay::score() const { return score_; }
std::size_t FiveFretGameplay::streak() const { return streak_; }
std::size_t FiveFretGameplay::longest_streak() const { return longest_streak_; }
unsigned FiveFretGameplay::multiplier() const {
    return 1 + static_cast<unsigned>(std::min<std::size_t>(streak_ / 10, 3));
}
bool FiveFretGameplay::finished() const { return next_chord_ == chart_.chords.size(); }

} // namespace rb4pc::runtime
