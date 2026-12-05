#include "rb4pc/runtime/five_fret_import.hpp"

#include "rb4pc/runtime/five_fret_chart.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace rb4pc::runtime {

ImportedFiveFretChart import_five_fret_midi(
    const std::filesystem::path& midi_path,
    std::string track_name,
    ChartDifficulty difficulty) {
    auto midi = parse_standard_midi(midi_path);
    const auto track = std::find_if(midi.tracks.begin(), midi.tracks.end(), [&track_name](const auto& candidate) {
        return candidate.name == track_name;
    });
    if (track == midi.tracks.end()) throw std::runtime_error("requested five-fret MIDI track was not found");
    auto chart = build_five_fret_chart(*track, difficulty, midi.header.division);
    if (chart.chords.empty()) throw std::runtime_error("requested five-fret MIDI track has no chords at this difficulty");
    auto timed_chart = time_five_fret_chart(midi, chart);
    const auto& chords = timed_chart.chords;
    for (const auto& marker : track->notes) {
        if ((marker.key != 116 && marker.key != 103) || marker.start_tick >= marker.end_tick) continue;
        const auto by_tick = [](const auto& chord, auto tick) { return chord.start_tick < tick; };
        const auto first = std::lower_bound(chords.begin(), chords.end(), marker.start_tick, by_tick);
        const auto end = std::lower_bound(first, chords.end(), marker.end_tick, by_tick);
        auto& sections = marker.key == 116 ? timed_chart.overdrive_phrases : timed_chart.solo_sections;
        if (first != end) sections.emplace_back(first - chords.begin(), end - chords.begin());
    }
    for (auto* sections : {&timed_chart.overdrive_phrases, &timed_chart.solo_sections}) {
        std::sort(sections->begin(), sections->end(), [](const auto& a, const auto& b) {
            return a.second == b.second ? a.first < b.first : a.second < b.second;
        });
        sections->erase(std::unique(sections->begin(), sections->end()), sections->end());
    }
    for (std::uint64_t quarter = 0; quarter <= track->end_tick / midi.header.division + 1; ++quarter)
        timed_chart.quarter_note_times.push_back(midi_tick_to_seconds(midi, quarter * midi.header.division));
    return {std::move(track_name), std::move(midi), std::move(timed_chart)};
}

} // namespace rb4pc::runtime
