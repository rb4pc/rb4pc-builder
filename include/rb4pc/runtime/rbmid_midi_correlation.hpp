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
    std::size_t shortest_lane_length_mismatch_count = 0;
    std::size_t rb4_highest_lane_length_mismatch_count = 0;
    std::size_t rb4_duplicate_lane_event_count = 0;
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
struct RBMidVocalTrackCorrelation {
    std::string track_name;
    std::size_t rbmid_vocal_index = 0;
    std::size_t midi_track_index = 0;
    std::size_t rbmid_note_count = 0;
    std::size_t midi_note_count = 0;
    std::size_t compared_note_count = 0;
    std::size_t exact_note_count = 0;
    std::size_t unordered_exact_tuple_match_count = 0;
    std::size_t unordered_all_midi_exact_tuple_match_count = 0;
    std::vector<std::int32_t> unmatched_rbmid_pitches;
    std::vector<std::size_t> unmatched_rbmid_pitch_counts;
    std::size_t unmatched_empty_lyric_count = 0;
    std::size_t unmatched_hidden_lyric_count = 0;
    std::size_t unmatched_unpitched_count = 0;
    std::size_t unmatched_generous_unpitched_count = 0;
    std::size_t unmatched_range_divider_count = 0;
    std::size_t unmatched_portamento_count = 0;
    std::size_t unmatched_lyric_shift_count = 0;
    std::size_t unmatched_last_note_count = 0;
    std::size_t unmatched_second_pitch_difference_count = 0;
    std::size_t portamento_start_at_midi_end_first_pitch_count = 0;
    std::size_t portamento_end_at_midi_start_second_pitch_count = 0;
    std::size_t portamento_endpoint_pair_count = 0;
    std::size_t portamento_start_at_midi_start_first_pitch_count = 0;
    std::size_t portamento_end_at_midi_end_second_pitch_count = 0;
    std::size_t adjacent_midi_pair_count = 0;
    std::size_t adjacent_midi_nonoverlap_pair_count = 0;
    std::size_t adjacent_midi_different_pitch_pair_count = 0;
    std::size_t adjacent_pair_exact_portamento_count = 0;
    std::uint64_t minimum_portamento_gap_ticks = 0;
    std::uint64_t maximum_portamento_gap_ticks = 0;
    std::size_t midi_plus_lyric_count = 0;
    std::size_t plus_lyric_exact_portamento_count = 0;
    std::size_t portamento_without_plus_lyric_count = 0;
    std::size_t source_plus_lyric_exact_portamento_count = 0;
    std::size_t portamento_without_source_plus_lyric_count = 0;
    std::size_t source_plus_predicted_pair_count = 0;
    std::size_t source_plus_false_positive_count = 0;
    std::size_t unordered_tick_pitch_match_count = 0;
    std::size_t midi_total_note_count = 0;
    std::size_t midi_phrase_marker_count = 0;
    std::size_t midi_percussion_note_count = 0;
    std::size_t rbmid_percussion_tick_count = 0;
    std::size_t midi_note_96_count = 0;
    std::size_t midi_note_97_count = 0;
    std::size_t percussion_tick_note_96_match_count = 0;
    std::size_t percussion_tick_note_97_match_count = 0;
    std::size_t authored_vocal_note_count = 0;
    std::size_t authored_portamento_count = 0;
    std::size_t authored_unpitched_count = 0;
    std::size_t authored_generous_unpitched_count = 0;
    std::size_t authored_range_divider_count = 0;
    std::size_t authored_lyric_shift_count = 0;
    std::size_t authored_hidden_lyric_count = 0;
    std::size_t authored_last_note_count = 0;
    std::size_t authored_last_note_portamento_count = 0;
    std::size_t authored_nonzero_unknown_byte_count = 0;
    std::size_t authored_second_pitch_difference_count = 0;
    std::size_t authored_unknown_byte_not_one_count = 0;
    std::size_t authored_portamento_marker_mismatch_count = 0;
    std::size_t missing_source_lyric_unpitched_count = 0;
    std::size_t missing_source_lyric_generous_unpitched_count = 0;
    std::size_t missing_source_lyric_portamento_count = 0;
    std::size_t predicted_dollar_marker_count = 0;
    std::size_t hidden_lyric_dollar_rule_mismatch_count = 0;
    std::size_t hidden_lyric_dollar_false_positive_count = 0;
    std::size_t hidden_lyric_dollar_false_negative_count = 0;
    std::size_t authored_empty_native_lyric_count = 0;
    std::size_t native_lyric_unpitched_marker_mismatch_count = 0;
    std::size_t native_lyric_generous_marker_mismatch_count = 0;
    std::size_t native_lyric_range_divider_marker_mismatch_count = 0;
    std::size_t native_lyric_shift_marker_mismatch_count = 0;
    std::size_t native_lyric_portamento_marker_mismatch_count = 0;
    std::vector<std::uint8_t> distinct_authored_unknown_bytes;
    std::vector<std::uint8_t> lyric_shift_candidate_character_codes;
    std::vector<std::size_t> lyric_shift_candidate_mismatch_counts;
    std::vector<std::uint8_t> hidden_lyric_candidate_character_codes;
    std::vector<std::size_t> hidden_lyric_candidate_mismatch_counts;
    std::size_t predicted_last_note_count = 0;
    std::size_t last_note_rule_mismatch_count = 0;
    std::size_t last_note_rule_false_positive_count = 0;
    std::size_t last_note_rule_false_negative_count = 0;
    std::size_t last_note_false_positive_portamento_count = 0;
    std::size_t last_note_false_positive_hidden_count = 0;
    std::size_t last_note_false_positive_unpitched_count = 0;
    std::size_t last_note_false_positive_lyric_shift_count = 0;
    std::size_t missing_source_lyric_count = 0;
    std::size_t unpitched_marker_rule_mismatch_count = 0;
    std::size_t unpitched_marker_false_positive_count = 0;
    std::size_t unpitched_marker_false_negative_count = 0;
    std::size_t generous_unpitched_marker_rule_mismatch_count = 0;
    std::size_t range_divider_marker_rule_mismatch_count = 0;
    std::size_t lyric_shift_marker_rule_mismatch_count = 0;
    std::size_t start_tick_mismatch_count = 0;
    std::size_t length_mismatch_count = 0;
    std::size_t pitch_mismatch_count = 0;
    bool exact_count_match = false;
    bool exact_geometry_match = false;
};
struct RBMidMidiCorrelationReport {
    RBMidFormat source_format = RBMidFormat::rb4;
    std::size_t eligible_rbmid_track_count = 0;
    std::size_t paired_track_count = 0;
    std::size_t exact_track_count = 0;
    std::size_t exact_geometry_track_count = 0;
    std::size_t compared_geometry_count = 0;
    std::vector<RBMidInstrumentTrackCorrelation> instrument_tracks;
    std::size_t eligible_vocal_track_count = 0;
    std::size_t paired_vocal_track_count = 0;
    std::size_t unpaired_vocal_track_count = 0;
    std::size_t unpaired_nonempty_vocal_track_count = 0;
    std::size_t exact_vocal_track_count = 0;
    std::vector<RBMidVocalTrackCorrelation> vocal_tracks;
};

[[nodiscard]] RBMidMidiCorrelationReport correlate_rbmid_instruments(
    const RBMidStructuralPrefix& rbmid, const MidiFileSummary& midi);
[[nodiscard]] std::string format_rbmid_midi_correlation_json(
    const RBMidMidiCorrelationReport& report);

} // namespace rb4pc::runtime
