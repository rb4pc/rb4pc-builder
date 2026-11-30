#include "rb4pc/runtime/rbmid_parser.hpp"
#include "rb4pc/runtime/rbmid_midi_correlation.hpp"
#include "rb4pc/runtime/rbmid_writer.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    try {
        if (argc == 4 && (std::string(argv[2]) == "--write-rb4-lyric-prefix" ||
                          std::string(argv[2]) == "--write-rb4-drum-fill-prefix" ||
                          std::string(argv[2]) == "--write-rb4-animation-prefix" ||
                          std::string(argv[2]) == "--write-rb4-pro-marker-prefix" ||
                          std::string(argv[2]) == "--write-rb4-lane-marker-prefix" ||
                          std::string(argv[2]) == "--write-rb4-trill-marker-prefix" ||
                          std::string(argv[2]) == "--write-rb4-drum-mix-prefix" ||
                          std::string(argv[2]) == "--write-rb4-gem-track-prefix" ||
                          std::string(argv[2]) == "--write-rb4-section-prefix" ||
                          std::string(argv[2]) == "--write-rb4-vocal-prefix" ||
                          std::string(argv[2]) == "--write-rb4-global-prefix" ||
                          std::string(argv[2]) == "--write-rb4-map-prefix" ||
                          std::string(argv[2]) == "--write-rb4-markup-prefix" ||
                          std::string(argv[2]) == "--write-rb4-embedded-midi-prefix" ||
                          std::string(argv[2]) == "--write-rb4-native" ||
                          std::string(argv[2]) == "--write-rbvr-native")) {
            const auto midi = rb4pc::runtime::parse_standard_midi(argv[1]);
            const std::string command = argv[2];
            const auto prefix = command == "--write-rbvr-native"
                ? rb4pc::runtime::build_rbvr_native(midi)
                : command == "--write-rb4-native"
                ? rb4pc::runtime::build_rb4_native(midi)
                : command == "--write-rb4-embedded-midi-prefix"
                ? rb4pc::runtime::build_rb4_embedded_midi_prefix(midi)
                : command == "--write-rb4-markup-prefix"
                ? rb4pc::runtime::build_rb4_markup_prefix(midi)
                : command == "--write-rb4-map-prefix"
                ? rb4pc::runtime::build_rb4_map_prefix(midi)
                : command == "--write-rb4-global-prefix"
                ? rb4pc::runtime::build_rb4_global_prefix(midi)
                : command == "--write-rb4-vocal-prefix"
                ? rb4pc::runtime::build_rb4_vocal_prefix(midi)
                : command == "--write-rb4-section-prefix"
                ? rb4pc::runtime::build_rb4_section_prefix(midi)
                : command == "--write-rb4-gem-track-prefix"
                ? rb4pc::runtime::build_rb4_gem_track_prefix(midi)
                : command == "--write-rb4-drum-mix-prefix"
                    ? rb4pc::runtime::build_rb4_drum_mix_prefix(midi)
                : command == "--write-rb4-trill-marker-prefix"
                    ? rb4pc::runtime::build_rb4_trill_marker_prefix(midi)
                : command == "--write-rb4-lane-marker-prefix"
                    ? rb4pc::runtime::build_rb4_lane_marker_prefix(midi)
                : command == "--write-rb4-pro-marker-prefix"
                    ? rb4pc::runtime::build_rb4_pro_marker_prefix(midi)
                : command == "--write-rb4-animation-prefix"
                    ? rb4pc::runtime::build_rb4_animation_prefix(midi)
                : command == "--write-rb4-drum-fill-prefix"
                    ? rb4pc::runtime::build_rb4_drum_fill_prefix(midi)
                    : rb4pc::runtime::build_rb4_lyric_prefix(midi);
            rb4pc::runtime::write_rb4_lyric_prefix(argv[3], prefix);
            const char* label = command == "--write-rbvr-native" ? "Native RBVR RBMID: "
                : command == "--write-rb4-native" ? "Native RB4 RBMID: "
                : command == "--write-rb4-embedded-midi-prefix" ? "RB4 embedded MIDI prefix: "
                : command == "--write-rb4-markup-prefix" ? "RB4 markup prefix: "
                : command == "--write-rb4-map-prefix" ? "RB4 map prefix: "
                : command == "--write-rb4-global-prefix" ? "RB4 global prefix: "
                : command == "--write-rb4-vocal-prefix" ? "RB4 vocal prefix: "
                : command == "--write-rb4-section-prefix" ? "RB4 overdrive/solo prefix: "
                : command == "--write-rb4-gem-track-prefix" ? "RB4 gem-track prefix: "
                : command == "--write-rb4-drum-mix-prefix" ? "RB4 drum-mix prefix: "
                : command == "--write-rb4-trill-marker-prefix" ? "RB4 trill-marker prefix: "
                : command == "--write-rb4-lane-marker-prefix" ? "RB4 lane-marker prefix: "
                : command == "--write-rb4-pro-marker-prefix" ? "RB4 pro-marker prefix: "
                : command == "--write-rb4-animation-prefix" ? "RB4 animation prefix: "
                : command == "--write-rb4-drum-fill-prefix" ? "RB4 drum-fill prefix: "
                : "RB4 lyric prefix: ";
            std::cout << label << argv[3]
                      << "\nTracks: " << prefix.track_count
                      << "\nLyrics: " << prefix.lyric_count
                      << "\nDrum lane markers: " << prefix.drum_lane_marker_count
                      << "\nDrum fills: " << prefix.drum_fill_count
                      << "\nBig Rock Endings: " << prefix.big_rock_ending_count
                      << "\nPro markers: " << prefix.pro_marker_count
                      << "\nLane markers: " << prefix.lane_marker_count
                      << "\nTrill markers: " << prefix.trill_marker_count
                      << "\nDrum mix events: " << prefix.drum_mix_event_count
                      << "\nGems: " << prefix.gem_count
                      << "\nOverdrive/solo sections: " << prefix.section_count
                      << "\nVocal tracks: " << prefix.vocal_track_count
                      << "\nVocal phrases: " << prefix.vocal_phrase_count
                      << "\nVocal notes: " << prefix.vocal_note_count
                      << "\nVocal percussion: " << prefix.vocal_percussion_count
                      << "\nVocal freestyle regions: " << prefix.vocal_freestyle_count
                      << "\nHand-map events: " << prefix.hand_map_event_count
                      << "\nLeft-hand positions: " << prefix.left_hand_position_count
                      << "\nStrum-map events: " << prefix.strum_map_event_count
                      << "\nMarkup records: " << prefix.markup_record_count
                      << "\nMarkup pitches: " << prefix.markup_pitch_count
                      << "\nEmbedded MIDI tracks: " << prefix.embedded_midi_track_count
                      << "\nEmbedded MIDI events: " << prefix.embedded_midi_event_count
                      << "\nEmbedded MIDI strings: " << prefix.embedded_midi_string_count
                      << "\nMIDI tempos: " << prefix.midi_tempo_count
                      << "\nMIDI time signatures: " << prefix.midi_time_signature_count
                      << "\nMIDI beats: " << prefix.midi_beat_count
                      << "\nBytes: " << prefix.bytes.size() << '\n';
            return 0;
        }
        if (argc == 2) {
            const auto header = rb4pc::runtime::parse_rbmid_header(argv[1]);
            const auto format = header.format == rb4pc::runtime::RBMidFormat::rb4 ? "RB4" : "RBVR";
            std::cout << "RBMID size: " << header.file_size << " bytes\nFormat: " << format << '\n';
            return 0;
        }
        if (argc == 5 && std::string(argv[2]) == "--correlate-midi") {
            const std::filesystem::path output_path = argv[4];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("RBMID/MIDI correlation report already exists");
            const auto structure = rb4pc::runtime::parse_rbmid_structural_prefix(argv[1]);
            const auto midi = rb4pc::runtime::parse_standard_midi(argv[3]);
            const auto report = rb4pc::runtime::correlate_rbmid_instruments(structure, midi);
            std::ofstream output(output_path, std::ios::binary);
            output << rb4pc::runtime::format_rbmid_midi_correlation_json(report);
            if (!output) throw std::runtime_error("could not write RBMID/MIDI correlation report");
            std::cout << "RBMID/MIDI instrument correlation report: " << output_path.string()
                      << "\nEligible RBMID tracks: " << report.eligible_rbmid_track_count
                      << "\nPaired tracks: " << report.paired_track_count
                      << "\nExact tracks: " << report.exact_track_count
                      << "\nExact geometry tracks: " << report.exact_geometry_track_count
                      << "\nCompared gem/chord geometry: " << report.compared_geometry_count << '\n';
            return 0;
        }
        if (argc == 4 && std::string(argv[2]) == "--inspect-semantics") {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("RBMID semantic report already exists");
            const auto structure = rb4pc::runtime::parse_rbmid_structural_prefix(argv[1]);
            const auto audit = rb4pc::runtime::audit_rbmid_semantics(structure);
            std::ofstream output(output_path, std::ios::binary);
            output << rb4pc::runtime::format_rbmid_semantic_audit_json(structure, audit);
            if (!output) throw std::runtime_error("could not write RBMID semantic report");
            std::cout << "RBMID semantic baseline report: " << output_path.string()
                      << "\nComplete file: " << (audit.complete_file ? "yes" : "no")
                      << "\nPlayable/gem-track count match: "
                      << (audit.playable_track_count_matches_gem_tracks ? "yes" : "no")
                      << "\nFinal tick covers global event: "
                      << (audit.final_tick_covers_global_event ? "yes" : "no") << '\n';
            return 0;
        }
        if (argc == 4 && (std::string(argv[2]) == "--inspect-structure" || std::string(argv[2]) == "--inspect-prefix")) {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("RBMID structure report already exists");
            const auto prefix = rb4pc::runtime::parse_rbmid_structural_prefix(argv[1]);
            std::ofstream output(output_path, std::ios::binary);
            output << rb4pc::runtime::format_rbmid_structural_prefix_json(prefix);
            if (!output) throw std::runtime_error("could not write RBMID structure report");
            std::cout << "RBMID structure report: " << output_path.string()
                      << "\nLyric tracks: " << prefix.lyric_tracks.size()
                      << "\nLyrics: " << prefix.total_lyric_count
                      << "\nDrum-fill tracks: " << prefix.drum_fill_tracks.size()
                      << "\nAnimation tracks: " << prefix.animation_tracks.size()
                      << "\nAnimation events: " << prefix.total_animation_event_count
                      << "\nPro-marker tracks: " << prefix.pro_marker_tracks.size()
                      << "\nPro markers: " << prefix.total_pro_marker_count
                      << "\nLane-marker tracks: " << prefix.lane_marker_tracks.size()
                      << "\nLane markers: " << prefix.total_lane_marker_count
                      << "\nTrill-marker tracks: " << prefix.trill_marker_tracks.size()
                      << "\nTrill markers: " << prefix.total_trill_marker_count
                      << "\nDrum-mix tracks: " << prefix.drum_mix_tracks.size()
                      << "\nDrum-mix events: " << prefix.total_drum_mix_event_count
                      << "\nGem tracks: " << prefix.gem_tracks.size()
                      << "\nGems: " << prefix.total_gem_count
                      << "\nSection tracks: " << prefix.section_tracks.size()
                      << "\nOverdrive/solo sections: " << prefix.total_section_count
                      << "\nVocal tracks: " << prefix.vocal_tracks.size()
                      << "\nVocal notes: " << prefix.total_vocal_note_count
                      << "\nGlobal tick/float records: " << prefix.global_fields.tick_float_record_count
                      << "\nVocal ranges: " << prefix.global_fields.vocal_range_count
                      << "\nFinal event tick: " << prefix.global_fields.final_event_tick
                      << "\nHand-map events: " << prefix.total_hand_map_event_count
                      << "\nLeft-hand positions: " << prefix.total_left_hand_position_count
                      << "\nStrum-map events: " << prefix.total_strum_map_event_count
                      << "\nMarkup records: " << prefix.total_markup_record_count
                      << "\nMarkup pitches: " << prefix.total_markup_pitch_count
                      << "\nRBVR event records: " << prefix.total_vr_event_record_count
                      << "\nEmbedded MIDI tracks: " << prefix.midi_tracks.size()
                      << "\nEmbedded MIDI events: " << prefix.total_midi_event_count
                      << "\nTempos: " << prefix.midi_timing.tempo_count
                      << "\nTime signatures: " << prefix.midi_timing.time_signature_count
                      << "\nBeats: " << prefix.midi_timing.beat_count
                      << "\nComplete file offset: " << prefix.file_end_offset << '\n';
            return 0;
        }
        std::cerr << "Usage: " << argv[0] << " <input.mid> --write-rb4-lyric-prefix <output.bin>\n"
                  << "   or: " << argv[0] << " <input.mid> --write-rb4-drum-fill-prefix <output.bin>\n"
                  << "   or: " << argv[0] << " <input.mid> --write-rb4-animation-prefix <output.bin>\n"
                  << "   or: " << argv[0] << " <input.mid> --write-rb4-pro-marker-prefix <output.bin>\n"
                  << "   or: " << argv[0] << " <input.mid> --write-rb4-lane-marker-prefix <output.bin>\n"
                  << "   or: " << argv[0] << " <input.mid> --write-rb4-trill-marker-prefix <output.bin>\n"
                  << "   or: " << argv[0] << " <input.mid> --write-rb4-drum-mix-prefix <output.bin>\n"
                  << "   or: " << argv[0] << " <input.mid> --write-rb4-gem-track-prefix <output.bin>\n"
                  << "   or: " << argv[0] << " <input.mid> --write-rb4-section-prefix <output.bin>\n"
                  << "   or: " << argv[0] << " <input.mid> --write-rb4-vocal-prefix <output.bin>\n"
                  << "   or: " << argv[0] << " <input.mid> --write-rb4-global-prefix <output.bin>\n"
                  << "   or: " << argv[0] << " <input.mid> --write-rb4-map-prefix <output.bin>\n"
                  << "   or: " << argv[0] << " <input.mid> --write-rb4-markup-prefix <output.bin>\n"
                  << "   or: " << argv[0] << " <input.mid> --write-rb4-embedded-midi-prefix <output.bin>\n"
                  << "   or: " << argv[0] << " <input.mid> --write-rb4-native <output.rbmid_pc>\n"
                  << "   or: " << argv[0] << " <input.mid> --write-rbvr-native <output.rbmid_pc>\n"
                  << "   or: " << argv[0] << " <input.rbmid_pc>\n"
                  << "   or: " << argv[0] << " <input.rbmid_pc> --inspect-structure <report.json>\n"
                  << "   or: " << argv[0] << " <input.rbmid_pc> --inspect-semantics <report.json>\n"
                  << "   or: " << argv[0] << " <input.rbmid_pc> --correlate-midi <notes.mid> <report.json>\n";
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "rb4pc-rbmid-probe: " << error.what() << '\n';
        return 1;
    }
}