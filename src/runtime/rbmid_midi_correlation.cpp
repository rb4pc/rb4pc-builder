#include "rb4pc/runtime/rbmid_midi_correlation.hpp"

#include "rb4pc/runtime/five_fret_chart.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <sstream>
#include <tuple>

namespace rb4pc::runtime {
namespace {

bool is_five_fret_track(const std::string& name) {
    return name == "PART GUITAR" || name == "PART BASS" || name == "PART DRUMS";
}

} // namespace

RBMidMidiCorrelationReport correlate_rbmid_instruments(
    const RBMidStructuralPrefix& rbmid, const MidiFileSummary& midi) {
    RBMidMidiCorrelationReport report;
    report.source_format = rbmid.header.format;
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
                    if (left.end_tick != right.end_tick) return left.end_tick < right.end_tick;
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
                std::uint64_t highest_lane_length = longest_lane_length;
                std::uint8_t highest_lane_key = 0;
                bool has_highest_lane = false;
                bool duplicate_lane = false;
                std::set<std::uint8_t> component_keys;
                for (const auto& note : midi_iterator->notes) {
                    if (note.start_tick != midi_chord.start_tick ||
                        note.key < first_keys[difficulty_index] ||
                        note.key >= first_keys[difficulty_index] + 5) continue;
                    const auto component_length = note.end_tick - note.start_tick;
                    shortest_lane_length = std::min(shortest_lane_length, component_length);
                    if (!has_highest_lane || note.key > highest_lane_key) {
                        highest_lane_length = component_length;
                        highest_lane_key = note.key;
                        has_highest_lane = true;
                    }
                    duplicate_lane = !component_keys.insert(note.key).second || duplicate_lane;
                }
                const auto rb4_length = duplicate_lane ? 0U : highest_lane_length;
                const auto expected_length = name == "PART DRUMS" ? longest_lane_length :
                    rbmid.header.format == RBMidFormat::rb4 ? rb4_length : shortest_lane_length;
                if (name == "PART DRUMS") {
                    const auto marker_active_at_tick = [&](std::uint8_t key) {
                        const auto anticipation = rbmid.header.format == RBMidFormat::rb4 &&
                            difficulty_index >= 2 ? 3U : 0U;
                        return std::any_of(midi_iterator->notes.begin(), midi_iterator->notes.end(),
                            [&](const MidiNote& note) {
                                return note.key == key &&
                                       note.start_tick <= rbmid_gem.start_tick + anticipation &&
                                       rbmid_gem.start_tick < note.end_tick;
                            });
                    };
                    const auto cymbal =
                        ((rbmid_gem.lanes & 4U) != 0 && !marker_active_at_tick(110)) ||
                        ((rbmid_gem.lanes & 8U) != 0 && !marker_active_at_tick(111)) ||
                        ((rbmid_gem.lanes & 16U) != 0 && !marker_active_at_tick(112));
                    const std::uint32_t predicted_literal = rbmid.header.format == RBMidFormat::rb4
                        ? (cymbal ? 1U : 0U) : 0x100U + (cymbal ? 1U : 0U);
                    const auto actual_cymbal = rbmid.header.format == RBMidFormat::rb4
                        ? rbmid_gem.pro_cymbal == 1U : rbmid_gem.pro_cymbal == 257U;
                    correlation.literal_257_count += rbmid_gem.pro_cymbal == 257U ? 1U : 0U;
                    correlation.predicted_cymbal_count += cymbal ? 1U : 0U;
                    correlation.cymbal_false_positive_count += cymbal && !actual_cymbal ? 1U : 0U;
                    correlation.cymbal_false_negative_count += !cymbal && actual_cymbal ? 1U : 0U;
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
                }
                const auto tick_matches = rbmid_gem.start_tick == midi_chord.start_tick;
                const auto length_matches = rbmid_gem.length_ticks == expected_length;
                correlation.shortest_lane_length_mismatch_count +=
                    rbmid_gem.length_ticks != shortest_lane_length ? 1U : 0U;
                if (rbmid.header.format == RBMidFormat::rb4 && name != "PART DRUMS") {
                    correlation.rb4_highest_lane_length_mismatch_count +=
                        rbmid_gem.length_ticks != rb4_length ? 1U : 0U;
                    correlation.rb4_duplicate_lane_event_count += duplicate_lane ? 1U : 0U;
                }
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
                const auto predicted_hopo =
                    rbmid.header.format == RBMidFormat::rb4 && difficulty_index < 2 ? false :
                    (force_strum_active ? false : (force_hopo_active ? true : automatic_hopo));
                correlation.hopo_event_count += rbmid_gem.is_hopo ? 1U : 0U;
                correlation.hopo_rule_mismatch_count +=
                    predicted_hopo != rbmid_gem.is_hopo ? 1U : 0U;
                if (rbmid_gem.no_tail) {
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
                    rbmid.header.format == RBMidFormat::rb4 && difficulty_index == 3
                        ? rbmid_gem.length_ticks <= 120U
                        : rbmid_gem.length_ticks < static_cast<std::uint64_t>(stored_hopo_threshold);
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
    constexpr std::array<const char*, 4> vocal_track_names = {
        "PART VOCALS", "HARM1", "HARM2", "HARM3"};
    report.eligible_vocal_track_count = rbmid.vocal_tracks.size();
    for (std::size_t vocal_index = 0;
         vocal_index < rbmid.vocal_tracks.size() && vocal_index < vocal_track_names.size();
         ++vocal_index) {
        const auto name = std::string(vocal_track_names[vocal_index]);
        const auto midi_iterator = std::find_if(midi.tracks.begin(), midi.tracks.end(),
            [&name](const MidiTrackSummary& track) { return track.name == name; });
        if (midi_iterator == midi.tracks.end()) {
            ++report.unpaired_vocal_track_count;
            report.unpaired_nonempty_vocal_track_count +=
                rbmid.vocal_tracks[vocal_index].notes.empty() ? 0U : 1U;
            continue;
        }

        RBMidVocalTrackCorrelation correlation;
        correlation.track_name = name;
        correlation.rbmid_vocal_index = vocal_index;
        correlation.midi_track_index = static_cast<std::size_t>(
            std::distance(midi.tracks.begin(), midi_iterator));
        correlation.rbmid_note_count = rbmid.vocal_tracks[vocal_index].notes.size();
        std::vector<const MidiNote*> midi_notes;
        for (const auto& note : midi_iterator->notes) {
            if (note.key >= 36 && note.key <= 84) midi_notes.push_back(&note);
        }
        correlation.midi_total_note_count = midi_iterator->notes.size();
        for (const auto& note : midi_iterator->notes) {
            correlation.midi_phrase_marker_count +=
                note.key == 105 || note.key == 106 ? 1U : 0U;
            correlation.midi_percussion_note_count +=
                note.key == 96 || note.key == 97 ? 1U : 0U;
        }
        correlation.midi_note_count = midi_notes.size();
        correlation.rbmid_percussion_tick_count =
            rbmid.vocal_tracks[vocal_index].percussion_ticks.size();
        std::map<std::uint64_t, std::size_t> note_96_ticks;
        std::map<std::uint64_t, std::size_t> note_97_ticks;
        for (const auto& note : midi_iterator->notes) {
            if (note.key == 96) {
                ++correlation.midi_note_96_count;
                ++note_96_ticks[note.start_tick];
            } else if (note.key == 97) {
                ++correlation.midi_note_97_count;
                ++note_97_ticks[note.start_tick];
            }
        }
        const auto match_percussion_ticks = [](const std::vector<std::uint32_t>& rbmid_ticks,
                                                auto midi_ticks) {
            std::size_t matches = 0;
            for (const auto tick : rbmid_ticks) {
                auto iterator = midi_ticks.find(tick);
                if (iterator != midi_ticks.end() && iterator->second != 0) {
                    ++matches;
                    --iterator->second;
                }
            }
            return matches;
        };
        correlation.percussion_tick_note_96_match_count = match_percussion_ticks(
            rbmid.vocal_tracks[vocal_index].percussion_ticks, note_96_ticks);
        correlation.percussion_tick_note_97_match_count = match_percussion_ticks(
            rbmid.vocal_tracks[vocal_index].percussion_ticks, note_97_ticks);
        constexpr std::array<std::uint8_t, 14> lyric_shift_candidates = {
            33, 35, 36, 37, 38, 42, 43, 45, 47, 61, 64, 94, 95, 126};
        correlation.lyric_shift_candidate_character_codes.assign(
            lyric_shift_candidates.begin(), lyric_shift_candidates.end());
        correlation.lyric_shift_candidate_mismatch_counts.assign(
            lyric_shift_candidates.size(), 0);
        correlation.hidden_lyric_candidate_character_codes.assign(
            lyric_shift_candidates.begin(), lyric_shift_candidates.end());
        correlation.hidden_lyric_candidate_mismatch_counts.assign(
            lyric_shift_candidates.size(), 0);
        std::map<std::uint64_t, std::string> own_lyrics;
        for (const auto& event : midi_iterator->text_events) {
            if (event.type == 1) own_lyrics.try_emplace(event.tick, event.text);
            if (event.type == 5) own_lyrics[event.tick] = event.text;
        }
        std::map<std::uint64_t, std::string> inherited_lyrics;
        if (name == "HARM2" || name == "HARM3") {
            const auto harmony_one = std::find_if(midi.tracks.begin(), midi.tracks.end(),
                [](const MidiTrackSummary& track) { return track.name == "HARM1"; });
            if (harmony_one != midi.tracks.end()) {
                for (const auto& event : harmony_one->text_events) {
                    if (event.type == 1)
                        inherited_lyrics.try_emplace(event.tick, event.text);
                    if (event.type == 5) inherited_lyrics[event.tick] = event.text;
                }
            }
        }
        using VocalNoteTuple = std::tuple<std::uint64_t, std::uint64_t, std::int32_t>;
        std::vector<const RBMidVocalNote*> authored_native_notes;
        std::set<std::uint8_t> authored_unknown_bytes;
        std::map<VocalNoteTuple, std::size_t> authored_note_counts;
        for (const auto* note : midi_notes)
            ++authored_note_counts[{note->start_tick,
                note->end_tick - note->start_tick, note->key}];
        for (const auto& note : rbmid.vocal_tracks[vocal_index].notes) {
            const VocalNoteTuple tuple{note.start_tick, note.length_ticks, note.midi_note};
            auto authored = authored_note_counts.find(tuple);
            if (authored == authored_note_counts.end() || authored->second == 0) continue;
            --authored->second;
            authored_native_notes.push_back(&note);
            ++correlation.authored_vocal_note_count;
            correlation.authored_portamento_count += note.portamento ? 1U : 0U;
            correlation.authored_unpitched_count += note.unpitched ? 1U : 0U;
            correlation.authored_generous_unpitched_count +=
                note.generous_unpitched ? 1U : 0U;
            correlation.authored_range_divider_count += note.range_divider ? 1U : 0U;
            correlation.authored_lyric_shift_count += note.lyric_shift ? 1U : 0U;
            correlation.authored_hidden_lyric_count += note.show_lyric ? 0U : 1U;
            correlation.authored_last_note_count += note.last_note ? 1U : 0U;
            correlation.authored_last_note_portamento_count +=
                note.last_note && note.portamento ? 1U : 0U;
            correlation.authored_nonzero_unknown_byte_count += note.unknown_byte != 0 ? 1U : 0U;
            correlation.authored_unknown_byte_not_one_count +=
                note.unknown_byte != 1 ? 1U : 0U;
            authored_unknown_bytes.insert(note.unknown_byte);
            correlation.authored_empty_native_lyric_count += note.lyric.empty() ? 1U : 0U;
            const auto native_unpitched =
                note.lyric.find('#') != std::string::npos ||
                note.lyric.find('^') != std::string::npos;
            const auto native_generous = note.lyric.find('^') != std::string::npos;
            const auto native_range_divider = note.lyric.find('%') != std::string::npos;
            const auto native_shift = note.lyric.find('$') != std::string::npos;
            const auto native_portamento = note.lyric.starts_with("+");
            correlation.native_lyric_unpitched_marker_mismatch_count +=
                native_unpitched != note.unpitched ? 1U : 0U;
            correlation.native_lyric_generous_marker_mismatch_count +=
                native_generous != note.generous_unpitched ? 1U : 0U;
            correlation.native_lyric_range_divider_marker_mismatch_count +=
                native_range_divider != note.range_divider ? 1U : 0U;
            correlation.native_lyric_shift_marker_mismatch_count +=
                native_shift != note.lyric_shift ? 1U : 0U;
            correlation.native_lyric_portamento_marker_mismatch_count +=
                native_portamento != note.portamento ? 1U : 0U;
            correlation.authored_second_pitch_difference_count +=
                note.midi_note_two != note.midi_note ? 1U : 0U;
            auto lyric = own_lyrics.find(note.start_tick);
            const std::string* source_lyric =
                lyric == own_lyrics.end() ? nullptr : &lyric->second;
            if (source_lyric == nullptr) {
                const auto inherited = inherited_lyrics.find(note.start_tick);
                if (inherited != inherited_lyrics.end()) source_lyric = &inherited->second;
            }
            if (source_lyric == nullptr) {
                ++correlation.missing_source_lyric_count;
                correlation.missing_source_lyric_unpitched_count +=
                    note.unpitched ? 1U : 0U;
                correlation.missing_source_lyric_generous_unpitched_count +=
                    note.generous_unpitched ? 1U : 0U;
                correlation.missing_source_lyric_portamento_count +=
                    note.portamento ? 1U : 0U;
                continue;
            }
            const auto predicted_portamento = source_lyric->starts_with("+");
            const auto predicted_unpitched =
                source_lyric->find('#') != std::string::npos ||
                source_lyric->find('^') != std::string::npos;
            const auto predicted_generous = source_lyric->find('^') != std::string::npos;
            const auto predicted_range_divider = source_lyric->find('%') != std::string::npos;
            const auto predicted_lyric_shift = source_lyric->find('$') != std::string::npos;
            for (std::size_t candidate_index = 0;
                 candidate_index < lyric_shift_candidates.size(); ++candidate_index) {
                const auto predicted = source_lyric->find(static_cast<char>(
                    lyric_shift_candidates[candidate_index])) != std::string::npos;
                correlation.lyric_shift_candidate_mismatch_counts[candidate_index] +=
                    predicted != note.lyric_shift ? 1U : 0U;
                correlation.hidden_lyric_candidate_mismatch_counts[candidate_index] +=
                    predicted != !note.show_lyric ? 1U : 0U;
            }
            correlation.predicted_dollar_marker_count += predicted_lyric_shift ? 1U : 0U;
            correlation.hidden_lyric_dollar_rule_mismatch_count +=
                predicted_lyric_shift != !note.show_lyric ? 1U : 0U;
            correlation.hidden_lyric_dollar_false_positive_count +=
                predicted_lyric_shift && note.show_lyric ? 1U : 0U;
            correlation.hidden_lyric_dollar_false_negative_count +=
                !predicted_lyric_shift && !note.show_lyric ? 1U : 0U;
            correlation.authored_portamento_marker_mismatch_count +=
                predicted_portamento != note.portamento ? 1U : 0U;
            correlation.unpitched_marker_rule_mismatch_count +=
                predicted_unpitched != note.unpitched ? 1U : 0U;
            correlation.unpitched_marker_false_positive_count +=
                predicted_unpitched && !note.unpitched ? 1U : 0U;
            correlation.unpitched_marker_false_negative_count +=
                !predicted_unpitched && note.unpitched ? 1U : 0U;
            correlation.generous_unpitched_marker_rule_mismatch_count +=
                predicted_generous != note.generous_unpitched ? 1U : 0U;
            correlation.range_divider_marker_rule_mismatch_count +=
                predicted_range_divider != note.range_divider ? 1U : 0U;
            correlation.lyric_shift_marker_rule_mismatch_count +=
                predicted_lyric_shift != note.lyric_shift ? 1U : 0U;
        }
        correlation.exact_count_match =
            correlation.rbmid_note_count == correlation.midi_note_count;
        correlation.compared_note_count = std::min(
            correlation.rbmid_note_count, correlation.midi_note_count);
        correlation.exact_geometry_match = correlation.exact_count_match;
        for (std::size_t note_index = 0;
             note_index < correlation.compared_note_count; ++note_index) {
            const auto& rbmid_note = rbmid.vocal_tracks[vocal_index].notes[note_index];
            const auto& midi_note = *midi_notes[note_index];
            const auto tick_matches = rbmid_note.start_tick == midi_note.start_tick;
            const auto length_matches = rbmid_note.length_ticks ==
                midi_note.end_tick - midi_note.start_tick;
            const auto pitch_matches = rbmid_note.midi_note == midi_note.key;
            correlation.start_tick_mismatch_count += tick_matches ? 0U : 1U;
            correlation.length_mismatch_count += length_matches ? 0U : 1U;
            correlation.pitch_mismatch_count += pitch_matches ? 0U : 1U;
            if (tick_matches && length_matches && pitch_matches) {
                ++correlation.exact_note_count;
            } else {
                correlation.exact_geometry_match = false;
            }
        }
        const MidiTrackSummary* phrase_track = &*midi_iterator;
        const auto has_phrase_markers = [](const MidiTrackSummary& track) {
            return std::any_of(track.notes.begin(), track.notes.end(),
                [](const MidiNote& note) { return note.key == 105 || note.key == 106; });
        };
        if (name == "HARM2" || name == "HARM3") {
            const auto harmony_one = std::find_if(midi.tracks.begin(), midi.tracks.end(),
                [](const MidiTrackSummary& track) { return track.name == "HARM1"; });
            if (harmony_one != midi.tracks.end() && has_phrase_markers(*harmony_one))
                phrase_track = &*harmony_one;
        }
        std::set<const RBMidVocalNote*> predicted_last_notes;
        for (const auto& phrase : phrase_track->notes) {
            if (phrase.key != 105 && phrase.key != 106) continue;
            const RBMidVocalNote* last = nullptr;
            for (const auto* note : authored_native_notes) {
                if (note->start_tick < phrase.start_tick ||
                    note->start_tick >= phrase.end_tick) continue;
                if (last == nullptr || note->start_tick > last->start_tick ||
                    (note->start_tick == last->start_tick &&
                     note->length_ticks > last->length_ticks)) last = note;
            }
            if (last != nullptr) {
                const RBMidVocalNote* next = nullptr;
                for (const auto* candidate : authored_native_notes) {
                    if (candidate->start_tick <= last->start_tick) continue;
                    if (next == nullptr || candidate->start_tick < next->start_tick) next = candidate;
                }
                const auto last_end = last->start_tick + last->length_ticks;
                const auto continuous_portamento = last_end <= phrase.end_tick &&
                    next != nullptr && next->portamento &&
                    next->start_tick >= last_end &&
                    next->start_tick - last_end < midi.header.division / 4U;
                const auto overlaps_next_phrase = std::any_of(phrase_track->notes.begin(),
                    phrase_track->notes.end(), [&phrase](const MidiNote& candidate) {
                        return (candidate.key == 105 || candidate.key == 106) &&
                               candidate.start_tick > phrase.start_tick &&
                               candidate.start_tick < phrase.end_tick;
                    });
                if (rbmid.header.format == RBMidFormat::rb4 ||
                    (!continuous_portamento && !overlaps_next_phrase))
                    predicted_last_notes.insert(last);
            }
        }
        correlation.predicted_last_note_count = predicted_last_notes.size();
        for (const auto* note : authored_native_notes) {
            const auto predicted = predicted_last_notes.contains(note);
            correlation.last_note_rule_mismatch_count +=
                predicted != note->last_note ? 1U : 0U;
            correlation.last_note_rule_false_positive_count +=
                predicted && !note->last_note ? 1U : 0U;
            correlation.last_note_rule_false_negative_count +=
                !predicted && note->last_note ? 1U : 0U;
            if (predicted && !note->last_note) {
                correlation.last_note_false_positive_portamento_count +=
                    note->portamento ? 1U : 0U;
                correlation.last_note_false_positive_hidden_count +=
                    note->show_lyric ? 0U : 1U;
                correlation.last_note_false_positive_unpitched_count +=
                    note->unpitched ? 1U : 0U;
                correlation.last_note_false_positive_lyric_shift_count +=
                    note->lyric_shift ? 1U : 0U;
            }
        }
        correlation.distinct_authored_unknown_bytes.assign(
            authored_unknown_bytes.begin(), authored_unknown_bytes.end());
        using ExactTuple = std::tuple<std::uint64_t, std::uint64_t, std::int32_t>;
        using TickPitch = std::pair<std::uint64_t, std::int32_t>;
        std::map<ExactTuple, std::size_t> midi_exact_counts;
        std::map<ExactTuple, std::size_t> all_midi_exact_counts;
        std::map<TickPitch, std::size_t> midi_tick_pitch_counts;
        for (const auto& note : midi_iterator->notes)
            ++all_midi_exact_counts[{note.start_tick, note.end_tick - note.start_tick, note.key}];
        for (const auto* note : midi_notes) {
            ++midi_exact_counts[{note->start_tick, note->end_tick - note->start_tick, note->key}];
            ++midi_tick_pitch_counts[{note->start_tick, note->key}];
        }
        std::map<std::int32_t, std::size_t> unmatched_pitch_counts;
        for (const auto& note : rbmid.vocal_tracks[vocal_index].notes) {
            const ExactTuple exact{note.start_tick, note.length_ticks, note.midi_note};
            auto exact_iterator = midi_exact_counts.find(exact);
            if (exact_iterator != midi_exact_counts.end() && exact_iterator->second != 0) {
                ++correlation.unordered_exact_tuple_match_count;
                --exact_iterator->second;
            }
            auto all_midi_iterator = all_midi_exact_counts.find(exact);
            if (all_midi_iterator != all_midi_exact_counts.end() &&
                all_midi_iterator->second != 0) {
                ++correlation.unordered_all_midi_exact_tuple_match_count;
                --all_midi_iterator->second;
            } else {
                ++unmatched_pitch_counts[note.midi_note];
                correlation.unmatched_empty_lyric_count += note.lyric.empty() ? 1U : 0U;
                correlation.unmatched_hidden_lyric_count += note.show_lyric ? 0U : 1U;
                correlation.unmatched_unpitched_count += note.unpitched ? 1U : 0U;
                correlation.unmatched_generous_unpitched_count += note.generous_unpitched ? 1U : 0U;
                correlation.unmatched_range_divider_count += note.range_divider ? 1U : 0U;
                correlation.unmatched_portamento_count += note.portamento ? 1U : 0U;
                correlation.unmatched_lyric_shift_count += note.lyric_shift ? 1U : 0U;
                correlation.unmatched_last_note_count += note.last_note ? 1U : 0U;
                correlation.unmatched_second_pitch_difference_count +=
                    note.midi_note_two != note.midi_note ? 1U : 0U;
                const auto note_end_tick = note.start_tick + note.length_ticks;
                const auto starts_at_end = std::any_of(midi_notes.begin(), midi_notes.end(),
                    [&note](const MidiNote* midi_note) {
                        return midi_note->end_tick == note.start_tick &&
                            midi_note->key == note.midi_note;
                    });
                const auto ends_at_start = std::any_of(midi_notes.begin(), midi_notes.end(),
                    [&note, note_end_tick](const MidiNote* midi_note) {
                        return midi_note->start_tick == note_end_tick &&
                            midi_note->key == note.midi_note_two;
                    });
                const auto starts_at_start = std::any_of(midi_notes.begin(), midi_notes.end(),
                    [&note](const MidiNote* midi_note) {
                        return midi_note->start_tick == note.start_tick &&
                            midi_note->key == note.midi_note;
                    });
                const auto ends_at_end = std::any_of(midi_notes.begin(), midi_notes.end(),
                    [&note, note_end_tick](const MidiNote* midi_note) {
                        return midi_note->end_tick == note_end_tick &&
                            midi_note->key == note.midi_note_two;
                    });
                correlation.portamento_start_at_midi_end_first_pitch_count += starts_at_end ? 1U : 0U;
                correlation.portamento_end_at_midi_start_second_pitch_count += ends_at_start ? 1U : 0U;
                correlation.portamento_endpoint_pair_count += starts_at_end && ends_at_start ? 1U : 0U;
                correlation.portamento_start_at_midi_start_first_pitch_count += starts_at_start ? 1U : 0U;
                correlation.portamento_end_at_midi_end_second_pitch_count += ends_at_end ? 1U : 0U;
            }
            const TickPitch tick_pitch{note.start_tick, note.midi_note};
            auto tick_pitch_iterator = midi_tick_pitch_counts.find(tick_pitch);
            if (tick_pitch_iterator != midi_tick_pitch_counts.end() &&
                tick_pitch_iterator->second != 0) {
                ++correlation.unordered_tick_pitch_match_count;
                --tick_pitch_iterator->second;
            }
        }
        using PortamentoTuple = std::tuple<std::uint64_t, std::uint64_t, std::int32_t, std::int32_t>;
        std::map<PortamentoTuple, std::size_t> portamento_counts;
        for (const auto& note : rbmid.vocal_tracks[vocal_index].notes) {
            if (note.portamento) {
                ++portamento_counts[{note.start_tick, note.length_ticks,
                    note.midi_note, note.midi_note_two}];
            }
        }
        std::sort(midi_notes.begin(), midi_notes.end(), [](const MidiNote* left, const MidiNote* right) {
            if (left->start_tick != right->start_tick) return left->start_tick < right->start_tick;
            return left->source_order < right->source_order;
        });
        std::set<std::uint64_t> own_lyric_ticks;
        std::set<std::uint64_t> plus_lyric_ticks;
        for (const auto& event : midi_iterator->text_events) {
            if (event.type == 5) own_lyric_ticks.insert(event.tick);
            if (event.text.starts_with("+")) {
                ++correlation.midi_plus_lyric_count;
                plus_lyric_ticks.insert(event.tick);
            }
        }
        auto source_plus_lyric_ticks = plus_lyric_ticks;
        if (name == "HARM2" || name == "HARM3") {
            const auto harmony_one = std::find_if(midi.tracks.begin(), midi.tracks.end(),
                [](const MidiTrackSummary& track) { return track.name == "HARM1"; });
            if (harmony_one != midi.tracks.end()) {
                for (const auto& event : harmony_one->text_events) {
                    if (event.text.starts_with("+") && !own_lyric_ticks.contains(event.tick))
                        source_plus_lyric_ticks.insert(event.tick);
                }
            }
        }
        bool has_portamento_gap = false;
        for (std::size_t note_index = 1; note_index < midi_notes.size(); ++note_index) {
            const auto& previous = *midi_notes[note_index - 1];
            const auto& current = *midi_notes[note_index];
            ++correlation.adjacent_midi_pair_count;
            if (current.start_tick < previous.end_tick) continue;
            ++correlation.adjacent_midi_nonoverlap_pair_count;
            correlation.adjacent_midi_different_pitch_pair_count +=
                previous.key != current.key ? 1U : 0U;
            const auto gap = current.start_tick - previous.end_tick;
            const PortamentoTuple candidate{previous.end_tick, gap, previous.key, current.key};
            auto iterator = portamento_counts.find(candidate);
            const auto has_portamento =
                iterator != portamento_counts.end() && iterator->second != 0;
            const auto source_plus = source_plus_lyric_ticks.contains(current.start_tick);
            correlation.source_plus_predicted_pair_count += source_plus ? 1U : 0U;
            correlation.source_plus_false_positive_count +=
                source_plus && !has_portamento ? 1U : 0U;
            if (!has_portamento) continue;
            --iterator->second;
            ++correlation.adjacent_pair_exact_portamento_count;
            correlation.plus_lyric_exact_portamento_count +=
                plus_lyric_ticks.contains(current.start_tick) ? 1U : 0U;
            correlation.source_plus_lyric_exact_portamento_count +=
                source_plus_lyric_ticks.contains(current.start_tick) ? 1U : 0U;
            if (!has_portamento_gap) {
                correlation.minimum_portamento_gap_ticks = gap;
                correlation.maximum_portamento_gap_ticks = gap;
                has_portamento_gap = true;
            } else {
                correlation.minimum_portamento_gap_ticks =
                    std::min(correlation.minimum_portamento_gap_ticks, gap);
                correlation.maximum_portamento_gap_ticks =
                    std::max(correlation.maximum_portamento_gap_ticks, gap);
            }
        }
        correlation.portamento_without_plus_lyric_count =
            correlation.unmatched_portamento_count -
            correlation.plus_lyric_exact_portamento_count;
        correlation.portamento_without_source_plus_lyric_count =
            correlation.unmatched_portamento_count -
            correlation.source_plus_lyric_exact_portamento_count;
        for (const auto& [pitch, count] : unmatched_pitch_counts) {
            correlation.unmatched_rbmid_pitches.push_back(pitch);
            correlation.unmatched_rbmid_pitch_counts.push_back(count);
        }
        correlation.exact_count_match = correlation.rbmid_note_count ==
            correlation.midi_note_count + correlation.unmatched_portamento_count;
        correlation.exact_geometry_match = correlation.exact_count_match &&
            correlation.unordered_exact_tuple_match_count == correlation.midi_note_count &&
            correlation.unmatched_portamento_count ==
                correlation.portamento_endpoint_pair_count &&
            correlation.unmatched_portamento_count ==
                correlation.adjacent_pair_exact_portamento_count &&
            correlation.unmatched_portamento_count ==
                correlation.source_plus_predicted_pair_count &&
            correlation.source_plus_false_positive_count == 0 &&
            correlation.portamento_without_source_plus_lyric_count == 0;        ++report.paired_vocal_track_count;
        report.exact_vocal_track_count += correlation.exact_geometry_match ? 1U : 0U;
        report.vocal_tracks.push_back(std::move(correlation));
    }

    return report;
}

std::string format_rbmid_midi_correlation_json(const RBMidMidiCorrelationReport& report) {
    std::ostringstream output;
    output << "{\n  \"schemaVersion\":1,\n  \"scope\":\"rbmid-midi-correlation\""
           << ",\n  \"evidencePolicy\":\"paired-instrument-vocal-geometry-flags\""
           << ",\n  \"sourceFormat\":\""
           << (report.source_format == RBMidFormat::rb4 ? "RB4" : "RBVR") << "\""
           << ",\n  \"eligibleRbmidTrackCount\":" << report.eligible_rbmid_track_count
           << ",\n  \"pairedTrackCount\":" << report.paired_track_count
           << ",\n  \"exactTrackCount\":" << report.exact_track_count
           << ",\n  \"exactGeometryTrackCount\":" << report.exact_geometry_track_count
           << ",\n  \"comparedGeometryCount\":" << report.compared_geometry_count
           << ",\n  \"eligibleVocalTrackCount\":" << report.eligible_vocal_track_count
           << ",\n  \"pairedVocalTrackCount\":" << report.paired_vocal_track_count
           << ",\n  \"unpairedVocalTrackCount\":" << report.unpaired_vocal_track_count
           << ",\n  \"unpairedNonemptyVocalTrackCount\":" << report.unpaired_nonempty_vocal_track_count
           << ",\n  \"exactVocalTrackCount\":" << report.exact_vocal_track_count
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
               << ",\"shortestLaneLengthMismatchCount\":" << track.shortest_lane_length_mismatch_count
               << ",\"rb4HighestLaneLengthMismatchCount\":" << track.rb4_highest_lane_length_mismatch_count
               << ",\"rb4DuplicateLaneEventCount\":" << track.rb4_duplicate_lane_event_count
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
               << ",\"hopoRuleMismatchCount\":" << track.hopo_rule_mismatch_count
               << ",\"distinctLongestLaneLengthDeltas\":[";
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
    output << "\n  ],\n  \"vocalTracks\":[";
    for (std::size_t index = 0; index < report.vocal_tracks.size(); ++index) {
        const auto& track = report.vocal_tracks[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"trackName\":\"" << track.track_name
               << "\",\"rbmidVocalIndex\":" << track.rbmid_vocal_index
               << ",\"midiTrackIndex\":" << track.midi_track_index
               << ",\"rbmidNoteCount\":" << track.rbmid_note_count
               << ",\"midiNoteCount\":" << track.midi_note_count
               << ",\"comparedNoteCount\":" << track.compared_note_count
               << ",\"exactNoteCount\":" << track.exact_note_count
               << ",\"unorderedExactTupleMatchCount\":" << track.unordered_exact_tuple_match_count
               << ",\"unorderedAllMidiExactTupleMatchCount\":" << track.unordered_all_midi_exact_tuple_match_count
               << ",\"unorderedTickPitchMatchCount\":" << track.unordered_tick_pitch_match_count
               << ",\"midiTotalNoteCount\":" << track.midi_total_note_count
               << ",\"midiPhraseMarkerCount\":" << track.midi_phrase_marker_count
               << ",\"midiPercussionNoteCount\":" << track.midi_percussion_note_count
               << ",\"rbmidPercussionTickCount\":" << track.rbmid_percussion_tick_count
               << ",\"midiNote96Count\":" << track.midi_note_96_count
               << ",\"midiNote97Count\":" << track.midi_note_97_count
               << ",\"percussionTickNote96MatchCount\":" << track.percussion_tick_note_96_match_count
               << ",\"percussionTickNote97MatchCount\":" << track.percussion_tick_note_97_match_count
               << ",\"authoredVocalNoteCount\":" << track.authored_vocal_note_count
               << ",\"authoredPortamentoCount\":" << track.authored_portamento_count
               << ",\"authoredUnpitchedCount\":" << track.authored_unpitched_count
               << ",\"authoredGenerousUnpitchedCount\":" << track.authored_generous_unpitched_count
               << ",\"authoredRangeDividerCount\":" << track.authored_range_divider_count
               << ",\"authoredLyricShiftCount\":" << track.authored_lyric_shift_count
               << ",\"authoredHiddenLyricCount\":" << track.authored_hidden_lyric_count
               << ",\"authoredLastNoteCount\":" << track.authored_last_note_count
               << ",\"authoredLastNotePortamentoCount\":" << track.authored_last_note_portamento_count
               << ",\"authoredNonzeroUnknownByteCount\":" << track.authored_nonzero_unknown_byte_count
               << ",\"authoredSecondPitchDifferenceCount\":" << track.authored_second_pitch_difference_count
               << ",\"authoredUnknownByteNotOneCount\":" << track.authored_unknown_byte_not_one_count
               << ",\"authoredPortamentoMarkerMismatchCount\":" << track.authored_portamento_marker_mismatch_count
               << ",\"missingSourceLyricUnpitchedCount\":" << track.missing_source_lyric_unpitched_count
               << ",\"missingSourceLyricGenerousUnpitchedCount\":" << track.missing_source_lyric_generous_unpitched_count
               << ",\"missingSourceLyricPortamentoCount\":" << track.missing_source_lyric_portamento_count
               << ",\"predictedDollarMarkerCount\":" << track.predicted_dollar_marker_count
               << ",\"hiddenLyricDollarRuleMismatchCount\":" << track.hidden_lyric_dollar_rule_mismatch_count
               << ",\"hiddenLyricDollarFalsePositiveCount\":" << track.hidden_lyric_dollar_false_positive_count
               << ",\"hiddenLyricDollarFalseNegativeCount\":" << track.hidden_lyric_dollar_false_negative_count
               << ",\"authoredEmptyNativeLyricCount\":" << track.authored_empty_native_lyric_count
               << ",\"nativeLyricUnpitchedMarkerMismatchCount\":" << track.native_lyric_unpitched_marker_mismatch_count
               << ",\"nativeLyricGenerousMarkerMismatchCount\":" << track.native_lyric_generous_marker_mismatch_count
               << ",\"nativeLyricRangeDividerMarkerMismatchCount\":" << track.native_lyric_range_divider_marker_mismatch_count
               << ",\"nativeLyricShiftMarkerMismatchCount\":" << track.native_lyric_shift_marker_mismatch_count
               << ",\"nativeLyricPortamentoMarkerMismatchCount\":" << track.native_lyric_portamento_marker_mismatch_count
               << ",\"distinctAuthoredUnknownBytes\":[";
        for (std::size_t value = 0; value < track.distinct_authored_unknown_bytes.size(); ++value)
            output << (value == 0 ? "" : ",")
                   << static_cast<unsigned>(track.distinct_authored_unknown_bytes[value]);
        output << "],\"lyricShiftCandidateCharacterCodes\":[";
        for (std::size_t value = 0; value < track.lyric_shift_candidate_character_codes.size(); ++value)
            output << (value == 0 ? "" : ",")
                   << static_cast<unsigned>(track.lyric_shift_candidate_character_codes[value]);
        output << "],\"lyricShiftCandidateMismatchCounts\":[";
        for (std::size_t value = 0; value < track.lyric_shift_candidate_mismatch_counts.size(); ++value)
            output << (value == 0 ? "" : ",")
                   << track.lyric_shift_candidate_mismatch_counts[value];
        output << "],\"hiddenLyricCandidateCharacterCodes\":[";
        for (std::size_t value = 0; value < track.hidden_lyric_candidate_character_codes.size(); ++value)
            output << (value == 0 ? "" : ",")
                   << static_cast<unsigned>(track.hidden_lyric_candidate_character_codes[value]);
        output << "],\"hiddenLyricCandidateMismatchCounts\":[";
        for (std::size_t value = 0; value < track.hidden_lyric_candidate_mismatch_counts.size(); ++value)
            output << (value == 0 ? "" : ",")
                   << track.hidden_lyric_candidate_mismatch_counts[value];
        output << "]"
               << ",\"predictedLastNoteCount\":" << track.predicted_last_note_count
               << ",\"lastNoteRuleMismatchCount\":" << track.last_note_rule_mismatch_count
               << ",\"lastNoteRuleFalsePositiveCount\":" << track.last_note_rule_false_positive_count
               << ",\"lastNoteRuleFalseNegativeCount\":" << track.last_note_rule_false_negative_count
               << ",\"lastNoteFalsePositivePortamentoCount\":" << track.last_note_false_positive_portamento_count
               << ",\"lastNoteFalsePositiveHiddenCount\":" << track.last_note_false_positive_hidden_count
               << ",\"lastNoteFalsePositiveUnpitchedCount\":" << track.last_note_false_positive_unpitched_count
               << ",\"lastNoteFalsePositiveLyricShiftCount\":" << track.last_note_false_positive_lyric_shift_count
               << ",\"missingSourceLyricCount\":" << track.missing_source_lyric_count
               << ",\"unpitchedMarkerRuleMismatchCount\":" << track.unpitched_marker_rule_mismatch_count
               << ",\"unpitchedMarkerFalsePositiveCount\":" << track.unpitched_marker_false_positive_count
               << ",\"unpitchedMarkerFalseNegativeCount\":" << track.unpitched_marker_false_negative_count
               << ",\"generousUnpitchedMarkerRuleMismatchCount\":" << track.generous_unpitched_marker_rule_mismatch_count
               << ",\"rangeDividerMarkerRuleMismatchCount\":" << track.range_divider_marker_rule_mismatch_count
               << ",\"lyricShiftMarkerRuleMismatchCount\":" << track.lyric_shift_marker_rule_mismatch_count
               << ",\"unmatchedRbmidPitches\":[";
        for (std::size_t value = 0; value < track.unmatched_rbmid_pitches.size(); ++value)
            output << (value == 0 ? "" : ",") << track.unmatched_rbmid_pitches[value];
        output << "],\"unmatchedRbmidPitchCounts\":[";
        for (std::size_t value = 0; value < track.unmatched_rbmid_pitch_counts.size(); ++value)
            output << (value == 0 ? "" : ",") << track.unmatched_rbmid_pitch_counts[value];
        output << "]"
               << ",\"unmatchedEmptyLyricCount\":" << track.unmatched_empty_lyric_count
               << ",\"unmatchedHiddenLyricCount\":" << track.unmatched_hidden_lyric_count
               << ",\"unmatchedUnpitchedCount\":" << track.unmatched_unpitched_count
               << ",\"unmatchedGenerousUnpitchedCount\":" << track.unmatched_generous_unpitched_count
               << ",\"unmatchedRangeDividerCount\":" << track.unmatched_range_divider_count
               << ",\"unmatchedPortamentoCount\":" << track.unmatched_portamento_count
               << ",\"unmatchedLyricShiftCount\":" << track.unmatched_lyric_shift_count
               << ",\"unmatchedLastNoteCount\":" << track.unmatched_last_note_count
               << ",\"unmatchedSecondPitchDifferenceCount\":" << track.unmatched_second_pitch_difference_count
               << ",\"portamentoStartAtMidiEndFirstPitchCount\":" << track.portamento_start_at_midi_end_first_pitch_count
               << ",\"portamentoEndAtMidiStartSecondPitchCount\":" << track.portamento_end_at_midi_start_second_pitch_count
               << ",\"portamentoEndpointPairCount\":" << track.portamento_endpoint_pair_count
               << ",\"portamentoStartAtMidiStartFirstPitchCount\":" << track.portamento_start_at_midi_start_first_pitch_count
               << ",\"portamentoEndAtMidiEndSecondPitchCount\":" << track.portamento_end_at_midi_end_second_pitch_count
               << ",\"adjacentMidiPairCount\":" << track.adjacent_midi_pair_count
               << ",\"adjacentMidiNonoverlapPairCount\":" << track.adjacent_midi_nonoverlap_pair_count
               << ",\"adjacentMidiDifferentPitchPairCount\":" << track.adjacent_midi_different_pitch_pair_count
               << ",\"adjacentPairExactPortamentoCount\":" << track.adjacent_pair_exact_portamento_count
               << ",\"minimumPortamentoGapTicks\":" << track.minimum_portamento_gap_ticks
               << ",\"maximumPortamentoGapTicks\":" << track.maximum_portamento_gap_ticks
               << ",\"midiPlusLyricCount\":" << track.midi_plus_lyric_count
               << ",\"plusLyricExactPortamentoCount\":" << track.plus_lyric_exact_portamento_count
               << ",\"portamentoWithoutPlusLyricCount\":" << track.portamento_without_plus_lyric_count
               << ",\"sourcePlusLyricExactPortamentoCount\":" << track.source_plus_lyric_exact_portamento_count
               << ",\"portamentoWithoutSourcePlusLyricCount\":" << track.portamento_without_source_plus_lyric_count
               << ",\"sourcePlusPredictedPairCount\":" << track.source_plus_predicted_pair_count
               << ",\"sourcePlusFalsePositiveCount\":" << track.source_plus_false_positive_count
               << ",\"startTickMismatchCount\":" << track.start_tick_mismatch_count
               << ",\"lengthMismatchCount\":" << track.length_mismatch_count
               << ",\"pitchMismatchCount\":" << track.pitch_mismatch_count
               << ",\"exactCountMatch\":" << (track.exact_count_match ? "true" : "false")
               << ",\"exactGeometryMatch\":" << (track.exact_geometry_match ? "true" : "false")
               << "}";
    }
    output << "\n  ]\n}\n";
    return output.str();
}

} // namespace rb4pc::runtime
