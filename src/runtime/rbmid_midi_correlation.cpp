#include "rb4pc/runtime/rbmid_midi_correlation.hpp"

#include "rb4pc/runtime/five_fret_chart.hpp"

#include <algorithm>
#include <array>
#include <set>
#include <sstream>

namespace rb4pc::runtime {
namespace {

bool is_five_fret_track(const std::string& name) {
    return name == "PART GUITAR" || name == "PART BASS" || name == "PART DRUMS";
}

} // namespace

RBMidMidiCorrelationReport correlate_rbmid_instruments(
    const RBMidStructuralPrefix& rbmid, const MidiFileSummary& midi) {
    RBMidMidiCorrelationReport report;
    const auto track_count = std::min(rbmid.lyric_tracks.size(), rbmid.gem_tracks.size());
    constexpr std::array difficulties = {
        ChartDifficulty::easy, ChartDifficulty::medium,
        ChartDifficulty::hard, ChartDifficulty::expert};
    constexpr std::array<std::uint8_t, 4> first_keys = {60, 72, 84, 96};
    struct CorrelationEvent {
        std::uint64_t start_tick = 0;
        std::uint64_t end_tick = 0;
        std::uint8_t lane_mask = 0;
        std::uint64_t source_order = 0;
    };

    for (std::size_t rbmid_index = 0; rbmid_index < track_count; ++rbmid_index) {
        const auto& name = rbmid.lyric_tracks[rbmid_index].track_name;
        if (!is_five_fret_track(name)) continue;
        ++report.eligible_rbmid_track_count;
        const auto midi_iterator = std::find_if(midi.tracks.begin(), midi.tracks.end(),
            [&name](const MidiTrackSummary& track) { return track.name == name; });
        if (midi_iterator == midi.tracks.end()) continue;

        RBMidInstrumentTrackCorrelation correlation;
        correlation.track_name = name;
        correlation.rbmid_track_index = rbmid_index;
        correlation.midi_track_index = static_cast<std::size_t>(
            std::distance(midi.tracks.begin(), midi_iterator));
        for (const auto count : rbmid.gem_tracks[rbmid_index].gems_per_difficulty)
            correlation.rbmid_gem_counts.push_back(count);
        std::set<std::int64_t> longest_lane_length_deltas;
        std::set<std::uint32_t> pro_cymbal_values;
        correlation.drum_events_per_lane.assign(5, 0);
        correlation.literal_257_per_lane.assign(5, 0);
        bool has_no_tail_length = false;
        bool has_tailed_length = false;
        const auto stored_hopo_threshold = rbmid.gem_tracks[rbmid_index].hopo_threshold;
        correlation.exact_geometry_match =
            rbmid.gem_tracks[rbmid_index].geometry_per_difficulty.size() == difficulties.size();
        for (std::size_t difficulty_index = 0; difficulty_index < difficulties.size(); ++difficulty_index) {
            const auto chart = build_five_fret_chart(*midi_iterator, difficulties[difficulty_index]);
            std::vector<CorrelationEvent> midi_events;
            midi_events.reserve(chart.chords.size());
            for (const auto& chord : chart.chords)
                midi_events.push_back({chord.start_tick, chord.end_tick, chord.lane_mask, 0});
            if (name == "PART DRUMS") {
                midi_events.clear();
                for (const auto& note : midi_iterator->notes) {
                    if (note.key < first_keys[difficulty_index] ||
                        note.key >= first_keys[difficulty_index] + 5) continue;
                    midi_events.push_back({note.start_tick, note.end_tick,
                        static_cast<std::uint8_t>(1U << (note.key - first_keys[difficulty_index])),
                        note.source_order});
                }
                std::sort(midi_events.begin(), midi_events.end(), [](const auto& left, const auto& right) {
                    if (left.start_tick != right.start_tick) return left.start_tick < right.start_tick;
                    return left.source_order < right.source_order;
                });
            }
            correlation.midi_chord_counts.push_back(midi_events.size());
            if (difficulty_index >= rbmid.gem_tracks[rbmid_index].geometry_per_difficulty.size()) {
                correlation.exact_geometry_match = false;
                continue;
            }
            const auto& geometry = rbmid.gem_tracks[rbmid_index].geometry_per_difficulty[difficulty_index];
            if (geometry.size() != midi_events.size()) correlation.exact_geometry_match = false;
            const auto compared = std::min(geometry.size(), midi_events.size());
            correlation.compared_geometry_count += compared;
            if (name == "PART DRUMS" && geometry.size() == midi_events.size()) {
                std::size_t group_start = 0;
                while (group_start < geometry.size()) {
                    std::size_t group_end = group_start + 1;
                    while (group_end < geometry.size() &&
                           geometry[group_end].start_tick == geometry[group_start].start_tick)
                        ++group_end;
                    ++correlation.drum_tick_group_count;
                    std::vector<std::pair<std::uint32_t, std::uint64_t>> rbmid_group;
                    std::vector<std::pair<std::uint32_t, std::uint64_t>> midi_group;
                    for (std::size_t group_index = group_start; group_index < group_end; ++group_index) {
                        rbmid_group.emplace_back(geometry[group_index].lanes,
                            geometry[group_index].length_ticks);
                        midi_group.emplace_back(midi_events[group_index].lane_mask,
                            midi_events[group_index].end_tick - midi_events[group_index].start_tick);
                    }
                    std::sort(rbmid_group.begin(), rbmid_group.end());
                    std::sort(midi_group.begin(), midi_group.end());
                    correlation.drum_tick_group_content_mismatch_count +=
                        rbmid_group == midi_group ? 0U : 1U;
                    group_start = group_end;
                }
            }
            for (std::size_t event_index = 0; event_index < compared; ++event_index) {
                const auto& rbmid_gem = geometry[event_index];
                const auto& midi_chord = midi_events[event_index];
                const auto longest_lane_length = midi_chord.end_tick - midi_chord.start_tick;
                std::uint64_t shortest_lane_length = longest_lane_length;
                for (const auto& note : midi_iterator->notes) {
                    if (note.start_tick != midi_chord.start_tick ||
                        note.key < first_keys[difficulty_index] ||
                        note.key >= first_keys[difficulty_index] + 5) continue;
                    shortest_lane_length = std::min(shortest_lane_length, note.end_tick - note.start_tick);
                }
                if (name == "PART DRUMS") {
                    const auto marker_active_at_tick = [&](std::uint8_t key) {
                        return std::any_of(midi_iterator->notes.begin(), midi_iterator->notes.end(),
                            [&](const MidiNote& note) {
                                return note.key == key && note.start_tick <= rbmid_gem.start_tick &&
                                       rbmid_gem.start_tick < note.end_tick;
                            });
                    };
                    const auto cymbal =
                        ((rbmid_gem.lanes & 4U) != 0 && !marker_active_at_tick(110)) ||
                        ((rbmid_gem.lanes & 8U) != 0 && !marker_active_at_tick(111)) ||
                        ((rbmid_gem.lanes & 16U) != 0 && !marker_active_at_tick(112));
                    const std::uint32_t predicted_literal = 0x100U + (cymbal ? 1U : 0U);
                    correlation.literal_257_count += rbmid_gem.pro_cymbal == 257U ? 1U : 0U;
                    correlation.predicted_cymbal_count += cymbal ? 1U : 0U;
                    correlation.cymbal_false_positive_count +=
                        cymbal && rbmid_gem.pro_cymbal != 257U ? 1U : 0U;
                    correlation.cymbal_false_negative_count +=
                        !cymbal && rbmid_gem.pro_cymbal == 257U ? 1U : 0U;
                    correlation.drum_cymbal_rule_mismatch_count +=
                        predicted_literal != rbmid_gem.pro_cymbal ? 1U : 0U;
                    pro_cymbal_values.insert(rbmid_gem.pro_cymbal);
                    std::uint8_t lane_index = 0;
                    while (lane_index < 5 && (rbmid_gem.lanes & (1U << lane_index)) == 0) ++lane_index;
                    if (lane_index < 5) {
                        ++correlation.drum_events_per_lane[lane_index];
                        correlation.literal_257_per_lane[lane_index] +=
                            rbmid_gem.pro_cymbal == 257U ? 1U : 0U;
                    }
                }                const auto tick_matches = rbmid_gem.start_tick == midi_chord.start_tick;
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
        correlation.distinct_pro_cymbal_values.assign(pro_cymbal_values.begin(), pro_cymbal_values.end());
        correlation.distinct_longest_lane_length_deltas.assign(
            longest_lane_length_deltas.begin(), longest_lane_length_deltas.end());
        correlation.exact_count_match =
            correlation.rbmid_gem_counts == correlation.midi_chord_counts;
        if (name == "PART DRUMS" && correlation.exact_count_match &&
            correlation.drum_tick_group_content_mismatch_count == 0) {
            correlation.exact_geometry_match = true;
            correlation.exact_geometry_event_count = correlation.compared_geometry_count;
        }
        ++report.paired_track_count;
        report.exact_track_count += correlation.exact_count_match ? 1U : 0U;
        report.exact_geometry_track_count += correlation.exact_geometry_match ? 1U : 0U;
        report.compared_geometry_count += correlation.compared_geometry_count;
        report.instrument_tracks.push_back(std::move(correlation));
    }
    return report;
}

std::string format_rbmid_midi_correlation_json(const RBMidMidiCorrelationReport& report) {
    std::ostringstream output;
    output << "{\n  \"schemaVersion\":1,\n  \"scope\":\"rbmid-midi-instrument-correlation\""
           << ",\n  \"evidencePolicy\":\"paired-instrument-counts-geometry-flags\""
           << ",\n  \"eligibleRbmidTrackCount\":" << report.eligible_rbmid_track_count
           << ",\n  \"pairedTrackCount\":" << report.paired_track_count
           << ",\n  \"exactTrackCount\":" << report.exact_track_count
           << ",\n  \"exactGeometryTrackCount\":" << report.exact_geometry_track_count
           << ",\n  \"comparedGeometryCount\":" << report.compared_geometry_count
           << ",\n  \"tracks\":[";
    for (std::size_t index = 0; index < report.instrument_tracks.size(); ++index) {
        const auto& track = report.instrument_tracks[index];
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
        output << "],\"drumEventsPerLane\":[";
        for (std::size_t value = 0; value < track.drum_events_per_lane.size(); ++value)
            output << (value == 0 ? "" : ",") << track.drum_events_per_lane[value];
        output << "],\"literal257PerLane\":[";
        for (std::size_t value = 0; value < track.literal_257_per_lane.size(); ++value)
            output << (value == 0 ? "" : ",") << track.literal_257_per_lane[value];
        output << "]"
               << ",\"drumTickGroupCount\":" << track.drum_tick_group_count
               << ",\"drumTickGroupContentMismatchCount\":" << track.drum_tick_group_content_mismatch_count
               << ",\"drumCymbalRuleMismatchCount\":" << track.drum_cymbal_rule_mismatch_count
               << ",\"literal257Count\":" << track.literal_257_count
               << ",\"predictedCymbalCount\":" << track.predicted_cymbal_count
               << ",\"cymbalFalsePositiveCount\":" << track.cymbal_false_positive_count
               << ",\"cymbalFalseNegativeCount\":" << track.cymbal_false_negative_count
               << ",\"distinctProCymbalValues\":[";
        for (std::size_t value = 0; value < track.distinct_pro_cymbal_values.size(); ++value)
            output << (value == 0 ? "" : ",") << track.distinct_pro_cymbal_values[value];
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