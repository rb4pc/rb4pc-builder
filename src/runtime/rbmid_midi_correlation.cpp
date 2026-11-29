#include "rb4pc/runtime/rbmid_midi_correlation.hpp"

#include "rb4pc/runtime/five_fret_chart.hpp"

#include <algorithm>
#include <array>
#include <sstream>

namespace rb4pc::runtime {
namespace {

bool is_five_fret_track(const std::string& name) {
    return name == "PART GUITAR" || name == "PART BASS";
}

} // namespace

RBMidMidiCorrelationReport correlate_rbmid_five_fret(
    const RBMidStructuralPrefix& rbmid, const MidiFileSummary& midi) {
    RBMidMidiCorrelationReport report;
    const auto track_count = std::min(rbmid.lyric_tracks.size(), rbmid.gem_tracks.size());
    constexpr std::array difficulties = {
        ChartDifficulty::easy, ChartDifficulty::medium,
        ChartDifficulty::hard, ChartDifficulty::expert};

    for (std::size_t rbmid_index = 0; rbmid_index < track_count; ++rbmid_index) {
        const auto& name = rbmid.lyric_tracks[rbmid_index].track_name;
        if (!is_five_fret_track(name)) continue;
        ++report.eligible_rbmid_track_count;
        const auto midi_iterator = std::find_if(midi.tracks.begin(), midi.tracks.end(),
            [&name](const MidiTrackSummary& track) { return track.name == name; });
        if (midi_iterator == midi.tracks.end()) continue;

        RBMidFiveFretTrackCorrelation correlation;
        correlation.track_name = name;
        correlation.rbmid_track_index = rbmid_index;
        correlation.midi_track_index = static_cast<std::size_t>(
            std::distance(midi.tracks.begin(), midi_iterator));
        for (const auto count : rbmid.gem_tracks[rbmid_index].gems_per_difficulty)
            correlation.rbmid_gem_counts.push_back(count);
        correlation.exact_geometry_match =
            rbmid.gem_tracks[rbmid_index].geometry_per_difficulty.size() == difficulties.size();
        for (std::size_t difficulty_index = 0; difficulty_index < difficulties.size(); ++difficulty_index) {
            const auto chart = build_five_fret_chart(*midi_iterator, difficulties[difficulty_index]);
            correlation.midi_chord_counts.push_back(chart.chords.size());
            if (difficulty_index >= rbmid.gem_tracks[rbmid_index].geometry_per_difficulty.size()) {
                correlation.exact_geometry_match = false;
                continue;
            }
            const auto& geometry = rbmid.gem_tracks[rbmid_index].geometry_per_difficulty[difficulty_index];
            if (geometry.size() != chart.chords.size()) correlation.exact_geometry_match = false;
            const auto compared = std::min(geometry.size(), chart.chords.size());
            correlation.compared_geometry_count += compared;
            for (std::size_t event_index = 0; event_index < compared; ++event_index) {
                const auto& rbmid_gem = geometry[event_index];
                const auto& midi_chord = chart.chords[event_index];
                const auto midi_length = midi_chord.end_tick - midi_chord.start_tick;
                const auto tick_matches = rbmid_gem.start_tick == midi_chord.start_tick;
                const auto length_matches = rbmid_gem.length_ticks == midi_length;
                const auto lanes_match = rbmid_gem.lanes == midi_chord.lane_mask;
                correlation.start_tick_mismatch_count += tick_matches ? 0U : 1U;
                correlation.length_mismatch_count += length_matches ? 0U : 1U;
                correlation.lane_mismatch_count += lanes_match ? 0U : 1U;
                if (tick_matches && length_matches && lanes_match) {
                    ++correlation.exact_geometry_event_count;
                } else {
                    correlation.exact_geometry_match = false;
                }
            }
        }
        correlation.exact_count_match =
            correlation.rbmid_gem_counts == correlation.midi_chord_counts;
        ++report.paired_track_count;
        report.exact_track_count += correlation.exact_count_match ? 1U : 0U;
        report.exact_geometry_track_count += correlation.exact_geometry_match ? 1U : 0U;
        report.compared_geometry_count += correlation.compared_geometry_count;
        report.five_fret_tracks.push_back(std::move(correlation));
    }
    return report;
}

std::string format_rbmid_midi_correlation_json(const RBMidMidiCorrelationReport& report) {
    std::ostringstream output;
    output << "{\n  \"schemaVersion\":1,\n  \"scope\":\"rbmid-midi-five-fret-correlation\""
           << ",\n  \"evidencePolicy\":\"exact-track-difficulty-counts-and-event-geometry\""
           << ",\n  \"eligibleRbmidTrackCount\":" << report.eligible_rbmid_track_count
           << ",\n  \"pairedTrackCount\":" << report.paired_track_count
           << ",\n  \"exactTrackCount\":" << report.exact_track_count
           << ",\n  \"exactGeometryTrackCount\":" << report.exact_geometry_track_count
           << ",\n  \"comparedGeometryCount\":" << report.compared_geometry_count
           << ",\n  \"tracks\":[";
    for (std::size_t index = 0; index < report.five_fret_tracks.size(); ++index) {
        const auto& track = report.five_fret_tracks[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"trackName\":\"" << track.track_name
               << "\",\"rbmidTrackIndex\":" << track.rbmid_track_index
               << ",\"midiTrackIndex\":" << track.midi_track_index
               << ",\"exactCountMatch\":" << (track.exact_count_match ? "true" : "false")
               << ",\"exactGeometryMatch\":" << (track.exact_geometry_match ? "true" : "false")
               << ",\"comparedGeometryCount\":" << track.compared_geometry_count
               << ",\"exactGeometryEventCount\":" << track.exact_geometry_event_count
               << ",\"startTickMismatchCount\":" << track.start_tick_mismatch_count
               << ",\"lengthMismatchCount\":" << track.length_mismatch_count
               << ",\"laneMismatchCount\":" << track.lane_mismatch_count
               << ",\"rbmidGemCounts\":[";
        for (std::size_t value = 0; value < track.rbmid_gem_counts.size(); ++value)
            output << (value == 0 ? "" : ",") << track.rbmid_gem_counts[value];
        output << "],\"midiChordCounts\":[";
        for (std::size_t value = 0; value < track.midi_chord_counts.size(); ++value)
            output << (value == 0 ? "" : ",") << track.midi_chord_counts[value];
        output << "]}";
    }
    output << "\n  ]\n}\n";
    return output.str();
}

} // namespace rb4pc::runtime