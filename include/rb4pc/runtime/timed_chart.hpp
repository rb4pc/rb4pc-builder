#pragma once

#include "rb4pc/runtime/five_fret_chart.hpp"

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace rb4pc::runtime {

struct TimedFiveFretChord {
    std::uint64_t start_tick = 0;
    std::uint64_t end_tick = 0;
    double start_seconds = 0;
    double end_seconds = 0;
    std::uint8_t lane_mask = 0;
    bool hopo = false;
    std::array<double, 5> lane_end_seconds{};
    std::uint8_t cymbal_mask = 0;
};

struct TimedFiveFretChart {
    ChartDifficulty difficulty = ChartDifficulty::expert;
    std::vector<TimedFiveFretChord> chords;
    // Half-open chord index ranges for authored Overdrive phrases.
    std::vector<std::pair<std::size_t, std::size_t>> overdrive_phrases;
    std::vector<double> quarter_note_times;
    std::vector<std::pair<std::size_t, std::size_t>> solo_sections;
    [[nodiscard]] bool is_solo_note(std::size_t chord_index) const;
};

[[nodiscard]] TimedFiveFretChart slice_practice_chart(const TimedFiveFretChart& chart,
                                                     double start_seconds, double end_seconds);

[[nodiscard]] TimedFiveFretChart time_five_fret_chart(
    const MidiFileSummary& midi,
    const FiveFretChart& chart);

[[nodiscard]] std::vector<std::size_t> visible_five_fret_chords(
    const TimedFiveFretChart& chart,
    double current_seconds,
    double past_window_seconds,
    double future_window_seconds);

} // namespace rb4pc::runtime
