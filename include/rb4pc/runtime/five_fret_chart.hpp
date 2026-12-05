#pragma once

#include "rb4pc/runtime/midi_parser.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace rb4pc::runtime {

enum class ChartDifficulty : std::uint8_t { easy, medium, hard, expert };

struct FiveFretChord {
    std::uint64_t start_tick = 0;
    std::uint64_t end_tick = 0;
    std::uint8_t lane_mask = 0;
    bool hopo = false;
    std::array<std::uint64_t, 5> lane_end_ticks{};
    std::uint8_t cymbal_mask = 0;
};

struct FiveFretChart {
    ChartDifficulty difficulty = ChartDifficulty::expert;
    std::vector<FiveFretChord> chords;
};

[[nodiscard]] FiveFretChart build_five_fret_chart(
    const MidiTrackSummary& track,
    ChartDifficulty difficulty,
    std::uint16_t ticks_per_quarter = 0);

} // namespace rb4pc::runtime
