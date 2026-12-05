#include "rb4pc/runtime/five_fret_chart.hpp"

#include <algorithm>
#include <bit>

namespace rb4pc::runtime {
namespace {
std::uint8_t first_key(ChartDifficulty difficulty) {
    switch (difficulty) {
        case ChartDifficulty::easy: return 60;
        case ChartDifficulty::medium: return 72;
        case ChartDifficulty::hard: return 84;
        case ChartDifficulty::expert: return 96;
    }
    return 96;
}
}

FiveFretChart build_five_fret_chart(
    const MidiTrackSummary& track, ChartDifficulty difficulty, std::uint16_t ticks_per_quarter) {
    FiveFretChart result; result.difficulty = difficulty;
    const auto base = first_key(difficulty);
    std::vector<MidiNote> notes;
    for (const auto& note : track.notes) {
        if (note.key >= base && note.key < base + 5) notes.push_back(note);
    }
    std::sort(notes.begin(), notes.end(), [](const auto& left, const auto& right) {
        if (left.start_tick != right.start_tick) return left.start_tick < right.start_tick;
        return left.key < right.key;
    });
    for (const auto& note : notes) {
        const auto lane = static_cast<std::uint8_t>(note.key - base);
        if (result.chords.empty() || result.chords.back().start_tick != note.start_tick) {
            result.chords.push_back({note.start_tick, note.end_tick, static_cast<std::uint8_t>(1U << lane)});
        } else {
            auto& chord = result.chords.back();
            chord.end_tick = std::max(chord.end_tick, note.end_tick);
            chord.lane_mask = static_cast<std::uint8_t>(chord.lane_mask | (1U << lane));
        }
        auto& lane_end = result.chords.back().lane_end_ticks[lane];
        lane_end = std::max(lane_end, note.end_tick);
    }
    if (track.name == "PART DRUMS") {
        std::array<std::vector<MidiNote>, 3> tom_markers;
        for (const auto& note : track.notes)
            if (note.key >= 110 && note.key <= 112) tom_markers[note.key - 110].push_back(note);
        const bool pro = std::ranges::any_of(tom_markers, [](const auto& markers) { return !markers.empty(); });
        for (auto& chord : result.chords) {
            chord.end_tick = chord.start_tick;
            chord.lane_end_ticks.fill(0);
            if (!pro) continue;
            for (std::size_t index = 0; index < tom_markers.size(); ++index) {
                const auto bit = static_cast<std::uint8_t>(1U << (index + 2));
                if ((chord.lane_mask & bit) == 0) continue;
                const auto tom = std::ranges::any_of(tom_markers[index], [&](const auto& marker) {
                    return marker.start_tick <= chord.start_tick && chord.start_tick < marker.end_tick;
                });
                if (!tom) chord.cymbal_mask |= bit;
            }
        }
        return result;
    }
    if (ticks_per_quarter == 0 || difficulty < ChartDifficulty::hard) return result;

    std::vector<MidiNote> markers;
    for (const auto& note : track.notes) {
        if (note.key == base + 5 || note.key == base + 6) markers.push_back(note);
    }
    // The native writer uses a strict 170-tick window at 480 PPQN.
    const auto threshold = (170U * ticks_per_quarter + 479U) / 480U;
    for (std::size_t index = 1; index < result.chords.size(); ++index) {
        auto& chord = result.chords[index];
        if (!std::has_single_bit(chord.lane_mask)) continue;
        const auto& previous = result.chords[index - 1];
        const auto marker_at_chord = [&](std::uint8_t key) {
            return std::any_of(markers.begin(), markers.end(), [&](const auto& marker) {
                return marker.key == key && marker.start_tick <= chord.start_tick &&
                       chord.start_tick < marker.end_tick;
            });
        };
        const bool automatic = (previous.lane_mask & chord.lane_mask) == 0 &&
                               chord.start_tick - previous.start_tick < threshold;
        chord.hopo = !marker_at_chord(base + 6) && (marker_at_chord(base + 5) || automatic);
    }
    return result;
}

} // namespace rb4pc::runtime
