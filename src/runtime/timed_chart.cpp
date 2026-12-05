#include "rb4pc/runtime/timed_chart.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace rb4pc::runtime {

bool TimedFiveFretChart::is_solo_note(std::size_t chord_index) const {
    return std::any_of(solo_sections.begin(), solo_sections.end(),
                       [chord_index](const auto& section) {
                           return chord_index >= section.first && chord_index < section.second;
                       });
}

TimedFiveFretChart time_five_fret_chart(const MidiFileSummary& midi, const FiveFretChart& chart) {
    TimedFiveFretChart result; result.difficulty = chart.difficulty; result.chords.reserve(chart.chords.size());
    for (const auto& chord : chart.chords) {
        if (chord.end_tick < chord.start_tick) throw std::runtime_error("five-fret chord ends before it starts");
        TimedFiveFretChord timed{chord.start_tick, chord.end_tick,
                                 midi_tick_to_seconds(midi, chord.start_tick),
                                 midi_tick_to_seconds(midi, chord.end_tick), chord.lane_mask, chord.hopo};
        for (std::size_t lane = 0; lane < timed.lane_end_seconds.size(); ++lane) {
            if ((chord.lane_mask & (1U << lane)) == 0) continue;
            timed.lane_end_seconds[lane] = midi_tick_to_seconds(midi, chord.lane_end_ticks[lane]);
        }
        timed.cymbal_mask = chord.cymbal_mask;
        result.chords.push_back(timed);
    }
    return result;
}

std::vector<std::size_t> visible_five_fret_chords(
    const TimedFiveFretChart& chart,
    double current_seconds,
    double past_window_seconds,
    double future_window_seconds) {
    if (current_seconds < 0 || past_window_seconds < 0 || future_window_seconds < 0)
        throw std::runtime_error("negative chart window time");
    const auto first_visible = current_seconds - past_window_seconds;
    const auto last_visible = current_seconds + future_window_seconds;
    std::vector<std::size_t> result;
    for (std::size_t index = 0; index < chart.chords.size(); ++index) {
        const auto& chord = chart.chords[index];
        if (chord.start_seconds > last_visible) break;
        if (chord.end_seconds >= first_visible) result.push_back(index);
    }
    return result;
}

TimedFiveFretChart slice_practice_chart(const TimedFiveFretChart& chart, double start_seconds, double end_seconds) {
    if (!std::isfinite(start_seconds) || !std::isfinite(end_seconds) || start_seconds < 0 ||
        end_seconds <= start_seconds)
        throw std::invalid_argument("invalid practice interval");
    const auto time_order = [](const auto& chord, double boundary) { return chord.start_seconds < boundary; };
    const auto first = std::lower_bound(chart.chords.begin(), chart.chords.end(), start_seconds, time_order);
    const auto last = std::lower_bound(first, chart.chords.end(), end_seconds, time_order);
    if (first == last) throw std::invalid_argument("practice interval has no notes at this difficulty");

    TimedFiveFretChart result;
    result.difficulty = chart.difficulty;
    result.chords.assign(first, last);
    result.chords.front().hopo = false;
    for (auto& chord : result.chords) {
        chord.start_seconds -= start_seconds;
        chord.end_seconds = std::min(chord.end_seconds, end_seconds) - start_seconds;
        for (auto& end : chord.lane_end_seconds)
            if (end != 0) end = std::min(end, end_seconds) - start_seconds;
    }
    const auto first_index = static_cast<std::size_t>(first - chart.chords.begin());
    const auto last_index = static_cast<std::size_t>(last - chart.chords.begin());
    const auto intersect = [&](const auto& ranges, auto& clipped) {
        for (const auto& [begin, end] : ranges) {
            const auto left = std::max(begin, first_index);
            const auto right = std::min(end, last_index);
            if (left < right) clipped.emplace_back(left - first_index, right - first_index);
        }
    };
    intersect(chart.solo_sections, result.solo_sections);
    intersect(chart.overdrive_phrases, result.overdrive_phrases);
    result.quarter_note_times = chart.quarter_note_times;
    for (auto& time : result.quarter_note_times) time -= start_seconds;
    return result;
}

} // namespace rb4pc::runtime
