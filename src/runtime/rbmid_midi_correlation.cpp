#include "rb4pc/runtime/rbmid_midi_correlation.hpp"

#include "rb4pc/runtime/five_fret_chart.hpp"

#include <algorithm>
#include <array>
#include <set>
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
    constexpr std::array<std::uint8_t, 4> first_keys = {60, 72, 84, 96};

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
        std::set<std::int64_t> longest_lane_length_deltas;
        bool has_no_tail_length = false;
        bool has_tailed_length = false;
        const auto stored_hopo_threshold = rbmid.gem_tracks[rbmid_index].hopo_threshold;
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
                const auto longest_lane_length = midi_chord.end_tick - midi_chord.start_tick;
                std::uint64_t shortest_lane_length = longest_lane_length;
                for (const auto& note : midi_iterator->notes) {
                    if (note.start_tick != midi_chord.start_tick ||
                        note.key < first_keys[difficulty_index] ||
                        note.key >= first_keys[difficulty_index] + 5) continue;
                    shortest_lane_length = std::min(shortest_lane_length, note.end_tick - note.start_tick);
                }
                const auto tick_matches = rbmid_gem.start_tick == midi_chord.start_tick;
                const auto length_matches = rbmid_gem.length_ticks == shortest_lane_length;
                const auto lanes_match = rbmid_gem.lanes == midi_chord.lane_mask;
                const auto single_lane = [](std::uint32_t lanes) {
                    return lanes != 0 && (lanes & (lanes - 1U)) == 0;
                };
                bool automatic_hopo = false;
                if (event_index != 0) {
                    const auto& previous = geometry[event_index - 1];
                    const auto gap = rbmid_gem.start_tick - previous.start_tick;
                    automatic_hopo = single_lane(rbmid_gem.lanes) &&
                        (rbmid_gem.lanes & previous.lanes) == 0 &&
                        gap < static_cast<std::uint32_t>(stored_hopo_threshold);
                }
                const auto force_hopo_key = static_cast<std::uint8_t>(first_keys[difficulty_index] + 5U);
                const auto force_strum_key = static_cast<std::uint8_t>(first_keys[difficulty_index] + 6U);
                const auto marker_active = [&](std::uint8_t key) {
                    return std::any_of(midi_iterator->notes.begin(), midi_iterator->notes.end(),
                        [&](const MidiNote& note) {
                            return note.key == key && note.start_tick <= midi_chord.start_tick &&
                                   midi_chord.start_tick < note.end_tick;
                        });
                };
                const auto force_hopo_active = marker_active(force_hopo_key);
                const auto force_strum_active = marker_active(force_strum_key);
                const auto predicted_hopo = force_strum_active ? false :
                    (force_hopo_active ? true : automatic_hopo);
                correlation.hopo_event_count += rbmid_gem.is_hopo ? 1U : 0U;
                correlation.hopo_rule_mismatch_count +=
                    predicted_hopo != rbmid_gem.is_hopo ? 1U : 0U;                if (rbmid_gem.no_tail) {
                    ++correlation.no_tail_event_count;
                    correlation.no_tail_zero_length_count += rbmid_gem.length_ticks == 0 ? 1U : 0U;
                    correlation.no_tail_midi_nonzero_length_count += longest_lane_length != 0 ? 1U : 0U;
                    if (!has_no_tail_length) {
                        correlation.minimum_no_tail_length = rbmid_gem.length_ticks;
                        correlation.maximum_no_tail_length = rbmid_gem.length_ticks;
                        has_no_tail_length = true;
                    } else {
                        correlation.minimum_no_tail_length = std::min(correlation.minimum_no_tail_length, rbmid_gem.length_ticks);
                        correlation.maximum_no_tail_length = std::max(correlation.maximum_no_tail_length, rbmid_gem.length_ticks);
                    }
                } else if (!has_tailed_length) {
                    correlation.minimum_tailed_length = rbmid_gem.length_ticks;
                    correlation.maximum_tailed_length = rbmid_gem.length_ticks;
                    has_tailed_length = true;
                } else {
                    correlation.minimum_tailed_length = std::min(correlation.minimum_tailed_length, rbmid_gem.length_ticks);
                    correlation.maximum_tailed_length = std::max(correlation.maximum_tailed_length, rbmid_gem.length_ticks);
                }
                const auto predicted_no_tail_by_hopo =
                    rbmid_gem.length_ticks < static_cast<std::uint64_t>(stored_hopo_threshold);
                const auto predicted_no_tail_by_160 = rbmid_gem.length_ticks < 160U;
                correlation.no_tail_hopo_threshold_mismatch_count +=
                    predicted_no_tail_by_hopo != rbmid_gem.no_tail ? 1U : 0U;
                correlation.no_tail_fixed_160_mismatch_count +=
                    predicted_no_tail_by_160 != rbmid_gem.no_tail ? 1U : 0U;
                if (rbmid_gem.length_ticks != longest_lane_length) {
                    ++correlation.longest_lane_length_difference_count;
                    longest_lane_length_deltas.insert(
                        static_cast<std::int64_t>(rbmid_gem.length_ticks) -
                        static_cast<std::int64_t>(longest_lane_length));
                }
                correlation.start_tick_mismatch_count += tick_matches ? 0U : 1U;
                correlation.length_mismatch_count += length_matches ? 0U : 1U;
                if (!length_matches) {
                    correlation.length_mismatch_no_tail_count += rbmid_gem.no_tail ? 1U : 0U;
                    correlation.length_mismatch_tailed_count += rbmid_gem.no_tail ? 0U : 1U;
                }
                correlation.lane_mismatch_count += lanes_match ? 0U : 1U;
                if (tick_matches && length_matches && lanes_match) {
                    ++correlation.exact_geometry_event_count;
                } else {
                    correlation.exact_geometry_match = false;
                }
            }
        }
        correlation.distinct_longest_lane_length_deltas.assign(
            longest_lane_length_deltas.begin(), longest_lane_length_deltas.end());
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
           << ",\n  \"evidencePolicy\":\"exact-track-difficulty-counts-and-shortest-lane-geometry\""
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
               << ",\"lengthMismatchNoTailCount\":" << track.length_mismatch_no_tail_count
               << ",\"lengthMismatchTailedCount\":" << track.length_mismatch_tailed_count
               << ",\"longestLaneLengthDifferenceCount\":" << track.longest_lane_length_difference_count
               << ",\"noTailEventCount\":" << track.no_tail_event_count
               << ",\"noTailZeroLengthCount\":" << track.no_tail_zero_length_count
               << ",\"noTailMidiNonzeroLengthCount\":" << track.no_tail_midi_nonzero_length_count
               << ",\"minimumNoTailLength\":" << track.minimum_no_tail_length
               << ",\"maximumNoTailLength\":" << track.maximum_no_tail_length
               << ",\"minimumTailedLength\":" << track.minimum_tailed_length
               << ",\"maximumTailedLength\":" << track.maximum_tailed_length
               << ",\"noTailHopoThresholdMismatchCount\":" << track.no_tail_hopo_threshold_mismatch_count
               << ",\"noTailFixed160MismatchCount\":" << track.no_tail_fixed_160_mismatch_count
               << ",\"hopoEventCount\":" << track.hopo_event_count
               << ",\"hopoRuleMismatchCount\":" << track.hopo_rule_mismatch_count               << ",\"distinctLongestLaneLengthDeltas\":[";
        for (std::size_t value = 0; value < track.distinct_longest_lane_length_deltas.size(); ++value)
            output << (value == 0 ? "" : ",") << track.distinct_longest_lane_length_deltas[value];
        output << "]"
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