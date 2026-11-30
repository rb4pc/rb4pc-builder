#pragma once

#include "rb4pc/runtime/midi_parser.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace rb4pc::runtime {

struct RB4LyricPrefix {
    std::vector<std::uint8_t> bytes;
    std::size_t track_count = 0;
    std::size_t lyric_count = 0;
    std::size_t drum_lane_marker_count = 0;
    std::size_t drum_fill_count = 0;
    std::size_t big_rock_ending_count = 0;
    std::size_t pro_marker_count = 0;
    std::size_t lane_marker_count = 0;
    std::size_t trill_marker_count = 0;
    std::size_t drum_mix_event_count = 0;
    std::size_t gem_count = 0;
    std::size_t section_count = 0;
    std::size_t vocal_track_count = 0;
    std::size_t vocal_phrase_count = 0;
    std::size_t vocal_note_count = 0;
    std::size_t vocal_percussion_count = 0;
    std::size_t vocal_freestyle_count = 0;
    std::size_t hand_map_event_count = 0;
    std::size_t left_hand_position_count = 0;
    std::size_t strum_map_event_count = 0;
    std::size_t markup_record_count = 0;
    std::size_t markup_pitch_count = 0;
    std::size_t embedded_midi_track_count = 0;
    std::size_t embedded_midi_event_count = 0;
    std::size_t embedded_midi_string_count = 0;
    std::size_t midi_tempo_count = 0;
    std::size_t midi_time_signature_count = 0;
    std::size_t midi_beat_count = 0;
    std::size_t vocal_range_count_offset = 0;
    bool empty_rb4_vocal_range_sentinel = false;
    std::size_t rbvr_tick_insertion_offset = 0;
    std::size_t vr_events_insertion_offset = 0;
};

[[nodiscard]] RB4LyricPrefix build_rb4_lyric_prefix(const MidiFileSummary& midi);
[[nodiscard]] RB4LyricPrefix build_rb4_drum_fill_prefix(const MidiFileSummary& midi);
[[nodiscard]] RB4LyricPrefix build_rb4_animation_prefix(const MidiFileSummary& midi);
[[nodiscard]] RB4LyricPrefix build_rb4_pro_marker_prefix(const MidiFileSummary& midi);
[[nodiscard]] RB4LyricPrefix build_rb4_lane_marker_prefix(const MidiFileSummary& midi);
[[nodiscard]] RB4LyricPrefix build_rb4_trill_marker_prefix(const MidiFileSummary& midi);
[[nodiscard]] RB4LyricPrefix build_rb4_drum_mix_prefix(const MidiFileSummary& midi);
[[nodiscard]] RB4LyricPrefix build_rb4_gem_track_prefix(const MidiFileSummary& midi);
[[nodiscard]] RB4LyricPrefix build_rb4_section_prefix(const MidiFileSummary& midi);
[[nodiscard]] RB4LyricPrefix build_rb4_vocal_prefix(const MidiFileSummary& midi);
[[nodiscard]] RB4LyricPrefix build_rb4_global_prefix(const MidiFileSummary& midi);
[[nodiscard]] RB4LyricPrefix build_rb4_map_prefix(const MidiFileSummary& midi);
[[nodiscard]] RB4LyricPrefix build_rb4_markup_prefix(const MidiFileSummary& midi);
[[nodiscard]] RB4LyricPrefix build_rb4_embedded_midi_prefix(const MidiFileSummary& midi);
[[nodiscard]] RB4LyricPrefix build_rb4_native(const MidiFileSummary& midi);
[[nodiscard]] RB4LyricPrefix build_rbvr_native(const MidiFileSummary& midi);
void write_rb4_lyric_prefix(const std::filesystem::path& output_path,
                            const RB4LyricPrefix& prefix);

} // namespace rb4pc::runtime