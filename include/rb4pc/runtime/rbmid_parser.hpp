#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace rb4pc::runtime {

enum class RBMidFormat : std::uint32_t { rb4 = 0x10, rbvr = 0x2f };

struct RBMidHeader {
    RBMidFormat format = RBMidFormat::rb4;
    std::uintmax_t file_size = 0;
};

struct RBMidLyricTrackSummary {
    std::string track_name;
    std::size_t lyric_count = 0;
    std::uint32_t first_tick = 0;
    std::uint32_t last_tick = 0;
    std::int32_t unknown_one = 0;
    std::int32_t unknown_two = 0;
    std::uint8_t unknown_three = 0;
};

struct RBMidDrumFillTrackSummary {
    std::size_t lane_marker_count = 0;
    std::size_t fill_count = 0;
    std::uint32_t first_tick = 0;
    std::uint32_t last_tick = 0;
    std::size_t big_rock_ending_count = 0;
};

struct RBMidAnimationTrackSummary {
    std::string track_name;
    std::size_t event_count = 0;
    std::uint32_t first_tick = 0;
    std::uint32_t last_tick = 0;
    float first_millis = 0.0F;
    float last_millis = 0.0F;
    std::int32_t unknown_one = 0;
    std::int32_t unknown_two = 0;
    std::int32_t unknown_three = 0;
};

struct RBMidProMarkerTrackSummary {
    std::size_t marker_count = 0;
    std::uint32_t first_tick = 0;
    std::uint32_t last_tick = 0;
    std::uint32_t flags_union = 0;
    std::vector<std::uint32_t> distinct_flags;
    std::int32_t unknown_one = 0;
    std::int32_t unknown_two = 0;
};

struct RBMidLaneMarkerTrackSummary {
    std::size_t difficulty_count = 0;
    std::size_t marker_count = 0;
    std::uint32_t first_tick = 0;
    std::uint32_t last_tick = 0;
    std::uint32_t lanes_union = 0;
    std::vector<std::uint32_t> markers_per_difficulty;
    std::vector<std::uint32_t> distinct_lane_masks;
};

struct RBMidTrillMarkerTrackSummary {
    std::size_t difficulty_count = 0;
    std::size_t marker_count = 0;
    std::uint32_t first_tick = 0;
    std::uint32_t last_tick = 0;
    std::vector<std::uint32_t> markers_per_difficulty;
    std::vector<std::int32_t> distinct_first_frets;
    std::vector<std::int32_t> distinct_second_frets;
};

struct RBMidDrumMixTrackSummary {
    std::size_t difficulty_count = 0;
    std::size_t event_count = 0;
    std::uint32_t first_tick = 0;
    std::uint32_t last_tick = 0;
    std::size_t distinct_text_count = 0;
    std::vector<std::uint32_t> events_per_difficulty;
};

struct RBMidGemGeometry {
    float start_millis = 0.0F;
    std::uint32_t start_tick = 0;
    std::uint16_t length_ticks = 0;
    std::uint32_t lanes = 0;
    bool is_hopo = false;
    bool no_tail = false;
    std::uint32_t pro_cymbal = 0;
    std::uint16_t length_millis = 0;
};
struct RBMidGemTrackSummary {
    std::size_t difficulty_count = 0;
    std::size_t gem_count = 0;
    std::uint32_t first_tick = 0;
    std::uint32_t last_end_tick = 0;
    std::uint32_t lanes_union = 0;
    std::uint32_t pro_cymbal_union = 0;
    std::size_t hopo_count = 0;
    std::size_t no_tail_count = 0;
    std::int32_t hopo_threshold = 0;
    std::vector<std::uint32_t> difficulty_unknown_words;
    std::vector<std::uint32_t> gems_per_difficulty;
    std::vector<std::vector<RBMidGemGeometry>> geometry_per_difficulty;
};

struct RBMidSectionTrackSummary {
    std::size_t difficulty_count = 0;
    std::size_t section_count = 0;
    std::uint32_t first_tick = 0;
    std::uint32_t last_end_tick = 0;
    std::vector<std::uint32_t> type_counts_per_difficulty;
    std::vector<std::uint32_t> sections_per_type;
};

struct RBMidVocalPhrase {
    float start_millis = 0.0F;
    float length_millis = 0.0F;
    std::uint32_t start_tick = 0;
    std::uint32_t length_ticks = 0;
    std::int32_t unknown_index_a = 0;
    std::int32_t unknown_index_b = 0;
    bool pitched = false;
    bool unpitched = false;
    std::array<std::uint8_t, 9> padding{};
    float low_note = 0.0F;
    float high_note = 0.0F;
    std::uint8_t unknown_byte = 0;
    bool percussion = false;
};

struct RBMidVocalNote {
    std::int32_t unknown_index = 0;
    std::int32_t midi_note = 0;
    std::int32_t midi_note_two = 0;
    float start_millis = 0.0F;
    std::uint32_t start_tick = 0;
    float length_millis = 0.0F;
    std::uint16_t length_ticks = 0;
    std::string lyric;
    bool last_note = false;
    bool unpitched = false;
    bool generous_unpitched = false;
    bool range_divider = false;
    std::uint8_t unknown_byte = 0;
    bool portamento = false;
    bool lyric_shift = false;
    bool show_lyric = false;
};

struct RBMidVocalFreestyleRegion {
    float start_millis = 0.0F;
    float end_millis = 0.0F;
};
struct RBMidVocalTrackSummary {
    std::vector<RBMidVocalPhrase> fake_phrases;
    std::vector<RBMidVocalPhrase> authored_phrases;
    std::vector<RBMidVocalNote> notes;
    std::vector<std::uint32_t> percussion_ticks;
    std::vector<RBMidVocalFreestyleRegion> freestyle_regions;
    std::size_t fake_phrase_count = 0;
    std::size_t authored_phrase_count = 0;
    std::size_t note_count = 0;
    std::size_t percussion_count = 0;
    std::size_t freestyle_region_count = 0;
    std::size_t distinct_lyric_count = 0;
    std::size_t unpitched_note_count = 0;
    std::size_t portamento_note_count = 0;
    std::size_t hidden_lyric_count = 0;
    std::size_t nonzero_phrase_padding_byte_count = 0;
    std::uint32_t first_note_tick = 0;
    std::uint32_t last_note_end_tick = 0;
    std::int32_t minimum_midi_note = 0;
    std::int32_t maximum_midi_note = 0;
};

struct RBMidGlobalFieldsSummary {
    std::size_t tick_float_record_count = 0;
    std::uint32_t first_tick_float_tick = 0;
    std::uint32_t last_tick_float_tick = 0;
    std::size_t vocal_range_count = 0;
    std::size_t empty_vocal_range_sentinel_count = 0;
    std::int32_t minimum_vocal_range_tick = 0;
    std::int32_t maximum_vocal_range_tick = 0;
    float minimum_vocal_low_note = 0.0F;
    float maximum_vocal_high_note = 0.0F;
    std::int32_t hopo_threshold = 0;
    std::uint32_t playable_track_count = 0;
    std::uint32_t final_event_tick = 0;
    std::uint32_t rbvr_tick = 0;
    float preview_start_millis = 0.0F;
    float preview_end_millis = 0.0F;
};
struct RBMidMapTrackSummary {
    std::size_t event_count = 0;
    float first_start_time = 0.0F;
    float last_start_time = 0.0F;
    std::vector<std::int32_t> distinct_map_codes;
};

struct RBMidHandPositionTrackSummary {
    std::size_t event_count = 0;
    float first_start_time = 0.0F;
    float last_end_time = 0.0F;
    std::int32_t minimum_position = 0;
    std::int32_t maximum_position = 0;
    std::vector<std::uint8_t> distinct_unknown_bytes;
};
struct RBMidMarkupArraySummary {
    std::size_t record_count = 0;
    std::uint32_t first_tick = 0;
    std::uint32_t last_end_tick = 0;
    std::size_t nested_value_count = 0;
    std::vector<std::int32_t> distinct_values;
};
struct RBMidVrEventArraySummary {
    std::size_t record_count = 0;
    std::size_t nested_string_count = 0;
    std::size_t distinct_string_count = 0;
    std::uint32_t first_tick = 0;
    std::uint32_t last_end_tick = 0;
    std::uint8_t flags_union = 0;
    std::size_t reversed_by_one_tick_count = 0;
    std::vector<std::int32_t> distinct_unknown_values;
    std::vector<std::uint8_t> distinct_unknown_bytes;
};
struct RBMidMidiTrackSummary {
    std::size_t event_count = 0;
    std::size_t text_event_count = 0;
    std::size_t string_pool_count = 0;
    std::size_t distinct_string_count = 0;
    std::uint32_t first_tick = 0;
    std::uint32_t last_tick = 0;
    std::int32_t unknown_header_value = 0;
    std::uint8_t unknown_header_byte = 0;
    std::vector<std::uint8_t> distinct_event_kinds;
    std::vector<std::uint8_t> distinct_midi_message_types;
    std::vector<std::uint8_t> distinct_text_types;
};
struct RBMidMidiTimingSummary {
    std::int32_t fuser_revision = 0;
    std::int32_t fuser_revision_two = 0;
    std::uint32_t final_tick = 0;
    std::uint32_t measure_count = 0;
    std::vector<std::uint32_t> unknown_words;
    std::vector<float> unknown_floats;
    std::size_t tempo_count = 0;
    std::size_t time_signature_count = 0;
    std::size_t beat_count = 0;
    std::size_t downbeat_count = 0;
    std::size_t fuser_blob_count = 0;
    std::size_t fuser_blob_byte_count = 0;
    std::size_t track_name_count = 0;
    std::size_t distinct_track_name_count = 0;
    std::vector<std::int32_t> distinct_downbeat_values;
};
struct RBMidStructuralPrefix {
    RBMidHeader header;
    std::vector<RBMidLyricTrackSummary> lyric_tracks;
    std::vector<RBMidDrumFillTrackSummary> drum_fill_tracks;
    std::vector<RBMidAnimationTrackSummary> animation_tracks;
    std::vector<RBMidProMarkerTrackSummary> pro_marker_tracks;
    std::vector<RBMidLaneMarkerTrackSummary> lane_marker_tracks;
    std::vector<RBMidTrillMarkerTrackSummary> trill_marker_tracks;
    std::vector<RBMidDrumMixTrackSummary> drum_mix_tracks;
    std::vector<RBMidGemTrackSummary> gem_tracks;
    std::vector<RBMidSectionTrackSummary> section_tracks;
    std::vector<RBMidVocalTrackSummary> vocal_tracks;
    RBMidGlobalFieldsSummary global_fields;
    std::vector<RBMidMapTrackSummary> hand_map_tracks;
    std::vector<RBMidHandPositionTrackSummary> left_hand_position_tracks;
    std::vector<RBMidMapTrackSummary> strum_map_tracks;
    std::vector<RBMidMarkupArraySummary> markup_arrays;
    std::vector<RBMidVrEventArraySummary> vr_event_arrays;
    std::vector<RBMidMidiTrackSummary> midi_tracks;
    RBMidMidiTimingSummary midi_timing;
    std::size_t total_lyric_count = 0;
    std::size_t total_drum_lane_marker_count = 0;
    std::size_t total_drum_fill_count = 0;
    std::size_t total_big_rock_ending_count = 0;
    std::size_t total_animation_event_count = 0;
    std::size_t total_pro_marker_count = 0;
    std::size_t total_lane_marker_count = 0;
    std::size_t total_trill_marker_count = 0;
    std::size_t total_drum_mix_event_count = 0;
    std::size_t total_gem_count = 0;
    std::size_t total_section_count = 0;
    std::size_t total_vocal_note_count = 0;
    std::size_t total_hand_map_event_count = 0;
    std::size_t total_left_hand_position_count = 0;
    std::size_t total_strum_map_event_count = 0;
    std::size_t total_markup_record_count = 0;
    std::size_t total_markup_pitch_count = 0;
    std::size_t total_vr_event_record_count = 0;
    std::size_t total_midi_event_count = 0;
    std::size_t total_midi_text_event_count = 0;
    std::uint64_t drum_fills_offset = 0;
    std::uint64_t animations_offset = 0;
    std::uint64_t pro_markers_offset = 0;
    std::uint64_t lane_markers_offset = 0;
    std::uint64_t trill_markers_offset = 0;
    std::uint64_t drum_mixes_offset = 0;
    std::uint64_t gem_tracks_offset = 0;
    std::uint64_t overdrive_solo_offset = 0;
    std::uint64_t vocal_tracks_offset = 0;
    std::uint64_t global_fields_offset = 0;
    std::uint64_t maps_offset = 0;
    std::uint64_t markup_offset = 0;
    std::uint64_t vr_events_offset = 0;
    std::uint64_t midi_resource_offset = 0;
    std::uint64_t midi_timing_offset = 0;
    std::uint64_t file_end_offset = 0;
    std::uint32_t last_track_final_tick = 0;
    std::uint64_t remaining_bytes = 0;
};

struct RBMidSemanticAudit {
    bool complete_file = false;
    bool unique_track_names = false;
    bool playable_track_count_matches_gem_tracks = false;
    bool final_tick_covers_global_event = false;
    bool final_tick_covers_embedded_tracks = false;
    bool preview_range_ordered = false;
    bool vocal_range_ordered = false;
    std::int64_t final_tick_minus_global_event = 0;
    std::int64_t final_tick_minus_embedded_track = 0;
    std::int64_t measure_minus_downbeat_count = 0;
};

[[nodiscard]] RBMidSemanticAudit audit_rbmid_semantics(const RBMidStructuralPrefix& prefix);
[[nodiscard]] std::string format_rbmid_semantic_audit_json(const RBMidStructuralPrefix& prefix,
                                                            const RBMidSemanticAudit& audit);
[[nodiscard]] RBMidHeader parse_rbmid_header(const std::filesystem::path& path);
[[nodiscard]] RBMidStructuralPrefix parse_rbmid_structural_prefix(const std::filesystem::path& path);
[[nodiscard]] std::string format_rbmid_structural_prefix_json(const RBMidStructuralPrefix& prefix);

} // namespace rb4pc::runtime