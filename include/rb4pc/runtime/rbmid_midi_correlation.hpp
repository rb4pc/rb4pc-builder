#pragma once

#include "rb4pc/runtime/midi_parser.hpp"
#include "rb4pc/runtime/rbmid_parser.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace rb4pc::runtime {

struct RBMidInstrumentTrackCorrelation {
    std::string track_name;
    std::size_t rbmid_track_index = 0;
    std::size_t midi_track_index = 0;
    std::vector<std::size_t> rbmid_gem_counts;
    std::vector<std::size_t> midi_chord_counts;
    bool exact_count_match = false;
    bool exact_geometry_match = false;
    std::size_t compared_geometry_count = 0;
    std::size_t exact_geometry_event_count = 0;
    std::size_t start_tick_mismatch_count = 0;
    std::size_t length_mismatch_count = 0;
    std::size_t length_mismatch_no_tail_count = 0;
    std::size_t length_mismatch_tailed_count = 0;
    std::size_t longest_lane_length_difference_count = 0;
    std::size_t no_tail_event_count = 0;
    std::size_t no_tail_zero_length_count = 0;
    std::size_t no_tail_midi_nonzero_length_count = 0;
    std::uint16_t minimum_no_tail_length = 0;
    std::uint16_t maximum_no_tail_length = 0;
    std::uint16_t minimum_tailed_length = 0;
    std::uint16_t maximum_tailed_length = 0;
    std::size_t no_tail_hopo_threshold_mismatch_count = 0;
    std::size_t no_tail_fixed_160_mismatch_count = 0;
    std::size_t hopo_event_count = 0;
    std::size_t hopo_rule_mismatch_count = 0;
    std::vector<std::int64_t> distinct_longest_lane_length_deltas;
    std::size_t drum_tick_group_count = 0;
    std::size_t drum_tick_group_content_mismatch_count = 0;
    std::size_t drum_cymbal_rule_mismatch_count = 0;
    std::size_t literal_257_count = 0;
    std::size_t predicted_cymbal_count = 0;
    std::size_t cymbal_false_positive_count = 0;
    std::size_t cymbal_false_negative_count = 0;
    std::vector<std::uint32_t> distinct_pro_cymbal_values;
    std::vector<std::size_t> drum_events_per_lane;
    std::vector<std::size_t> literal_257_per_lane;
    std::size_t lane_mismatch_count = 0;
};
struct RBMidMidiCorrelationReport {
    std::size_t eligible_rbmid_track_count = 0;
    std::size_t paired_track_count = 0;
    std::size_t exact_track_count = 0;
    std::size_t exact_geometry_track_count = 0;
    std::size_t compared_geometry_count = 0;
    std::vector<RBMidInstrumentTrackCorrelation> instrument_tracks;
};

[[nodiscard]] RBMidMidiCorrelationReport correlate_rbmid_instruments(
    const RBMidStructuralPrefix& rbmid, const MidiFileSummary& midi);
[[nodiscard]] std::string format_rbmid_midi_correlation_json(
    const RBMidMidiCorrelationReport& report);

} // namespace rb4pc::runtime