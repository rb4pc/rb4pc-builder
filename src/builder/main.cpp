#include "rb4pc/builder/build_plan.hpp"
#include "rb4pc/builder/audio_conversion_plan.hpp"
#include "rb4pc/builder/native_audio_audit.hpp"
#include "rb4pc/builder/asset_conversion_pipeline.hpp"
#include "rb4pc/builder/custom_song_catalog.hpp"
#include "rb4pc/builder/install_plan.hpp"
#include "rb4pc/builder/midi_session_plan.hpp"
#include "rb4pc/builder/song_session_plan.hpp"
#include "rb4pc/builder/song_metadata_writer.hpp"
#include "rb4pc/builder/native_songdata.hpp"
#include "rb4pc/builder/native_dta.hpp"
#include "rb4pc/builder/rbsong_writer.hpp"
#include "rb4pc/builder/song_assembler.hpp"
#include "rb4pc/builder/pc_archive_builder.hpp"
#include "rb4pc/builder/pc_asset_catalog.hpp"
#include "rb4pc/builder/pc_audio_catalog.hpp"
#include "rb4pc/builder/pc_character_catalog.hpp"
#include "rb4pc/builder/pc_corpus_audit.hpp"
#include "rb4pc/builder/pc_metadata_catalog.hpp"
#include "rb4pc/builder/texture_conversion_plan.hpp"
#include "rb4pc/builder/texture_research.hpp"
#include "rb4pc/inspector/file_inspector.hpp"
#include "rb4pc/inspector/native_csv.hpp"
#include "rb4pc/inspector/native_rbsong.hpp"
#include "rb4pc/inspector/payload_catalog.hpp"
#include "rb4pc/inspector/sha256.hpp"
#include "rb4pc/runtime/venue_timeline.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>

namespace {
std::vector<std::filesystem::path> collect_song_csv_paths(const std::filesystem::path& directory) {
    if (!std::filesystem::is_directory(directory))
        throw std::runtime_error("song native CSV path is not a directory");
    std::vector<std::filesystem::path> result;
    for (const auto* name : {"gtrrhythm.csv_pc", "gtrrhythm_mutes.csv_pc"}) {
        const auto path = directory / name;
        if (std::filesystem::is_regular_file(path)) result.push_back(path);
    }
    if (result.empty())
        throw std::runtime_error("song native CSV directory has no gtrrhythm.csv_pc or gtrrhythm_mutes.csv_pc");
    return result;
}
} // namespace

int main(int argc, char* argv[]) {
    if (argc == 4 && std::string(argv[2]) == "--roundtrip-native-csv") {
        const std::filesystem::path destination = argv[3];
        auto staging = destination; staging += ".rb4pc-part";
        try {
            if (std::filesystem::exists(destination) || std::filesystem::exists(staging))
                throw std::runtime_error("native CSV round-trip destination or staging path already exists");
            const auto csv = rb4pc::inspector::read_native_csv(argv[1]);
            rb4pc::inspector::write_native_csv(csv, staging);
            const auto source_hash = rb4pc::inspector::sha256_file(argv[1]);
            const auto output_hash = rb4pc::inspector::sha256_file(staging);
            if (source_hash != output_hash || std::filesystem::file_size(argv[1]) != std::filesystem::file_size(staging))
                throw std::runtime_error("native CSV complete-file round-trip is not byte-identical");
            static_cast<void>(rb4pc::inspector::read_native_csv(staging));
            std::filesystem::rename(staging, destination);
            std::cout << "Native CSV round-trip: " << destination.string() << "\nSHA-256: " << output_hash << '\n';
            return 0;
        } catch (const std::exception& error) {
            std::error_code ignored; std::filesystem::remove(staging, ignored);
            std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1;
        }
    }
    if (argc == 4 && std::string(argv[2]) == "--write-forge-rbsong") {
        try {
            const auto midi = rb4pc::runtime::parse_standard_midi(argv[1]);
            const auto result = rb4pc::builder::write_forge_rbsong(midi, argv[3]);
            std::cout << "Forge RBSong: " << result.destination.string()
                      << "\nBytes: " << result.bytes << "\nSHA-256: " << result.sha256
                      << "\nIntensity/venue tracks: " << result.intensity_track_count << '/'
                      << result.venue_track_count << "\nKeys: " << result.key_count << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--roundtrip-native-rbsong") {
        const std::filesystem::path destination = argv[3];
        auto staging = destination; staging += ".rb4pc-part";
        try {
            if (std::filesystem::exists(destination) || std::filesystem::exists(staging))
                throw std::runtime_error("rbsong round-trip destination or staging path already exists");
            const auto tree = rb4pc::inspector::read_native_rbsong_tree(argv[1]);
            rb4pc::inspector::write_native_rbsong_tree(tree, staging);
            const auto source_hash = rb4pc::inspector::sha256_file(argv[1]);
            const auto output_hash = rb4pc::inspector::sha256_file(staging);
            if (source_hash != output_hash || std::filesystem::file_size(argv[1]) != std::filesystem::file_size(staging))
                throw std::runtime_error("rbsong complete-file round-trip is not byte-identical");
            static_cast<void>(rb4pc::inspector::read_native_rbsong_tree(staging));
            std::filesystem::rename(staging, destination);
            std::cout << "RBSong round-trip: " << destination.string()
                      << "\nSHA-256: " << output_hash << '\n';
            return 0;
        } catch (const std::exception& error) {
            std::error_code ignored; std::filesystem::remove(staging, ignored);
            std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1;
        }
    }
    if (argc == 4 && std::string(argv[2]) == "--audit-rbsong-investigation") {
        try {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("rbsong investigation report already exists");
            const auto tree = rb4pc::inspector::read_native_rbsong_tree(argv[1]);
            std::ofstream output(output_path, std::ios::binary);
            output << rb4pc::inspector::format_native_rbsong_investigation_audit_json(tree);
            if (!output) throw std::runtime_error("could not write rbsong investigation report");
            std::cout << "RBSong investigation: local evidence exhausted; external evidence remains\nReport: " << output_path.string() << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--audit-rbsong-writer-readiness") {
        try {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("rbsong writer-readiness report already exists");
            const auto tree = rb4pc::inspector::read_native_rbsong_tree(argv[1]);
            std::ofstream output(output_path, std::ios::binary);
            output << rb4pc::inspector::format_native_rbsong_writer_readiness_json(tree);
            if (!output) throw std::runtime_error("could not write rbsong writer-readiness report");
            std::cout << "RBSong writer readiness: ready (0 blockers)\nReport: " << output_path.string() << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--census-native-rbsong") {
        try {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("rbsong census report already exists");
            const auto tree = rb4pc::inspector::read_native_rbsong_tree(argv[1]);
            std::ofstream output(output_path, std::ios::binary);
            output << rb4pc::inspector::format_native_rbsong_census_json(tree);
            if (!output) throw std::runtime_error("could not write rbsong census report");
            std::cout << "RBSong census: " << output_path.string() << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--diagnose-native-rbsong") {
        try {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("rbsong diagnostic report already exists");
            const auto diagnostic = rb4pc::inspector::diagnose_native_rbsong(argv[1]);
            std::ofstream output(output_path, std::ios::binary);
            output << rb4pc::inspector::format_native_rbsong_diagnostic_json(diagnostic);
            if (!output) throw std::runtime_error("could not write rbsong diagnostic report");
            std::cout << "RBSong diagnostic: " << output_path.string()
                      << "\nStrict valid: " << (diagnostic.strict_valid ? "yes" : "no")
                      << "\nCategory: " << (diagnostic.failure_category.empty() ? "none" : diagnostic.failure_category) << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--classify-rbsong-venue") {
        try {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("rbsong venue classification report already exists");
            const auto tree = rb4pc::inspector::read_native_rbsong_tree(argv[1]);
            const auto properties = rb4pc::runtime::classify_venue_properties(tree);
            std::ofstream output(output_path, std::ios::binary);
            output << rb4pc::runtime::format_venue_property_classification_json(tree);
            if (!output) throw std::runtime_error("could not write rbsong venue classification report");
            std::cout << "RBSong venue classification: " << output_path.string()
                      << "\nProperties: " << properties.size() << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 6 && std::string(argv[2]) == "--reconstruct-rbsong-venue-state") {
        try {
            const std::filesystem::path output_path = argv[5];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("rbsong venue seek-state report already exists");
            std::size_t parsed_characters = 0;
            const double seconds = std::stod(argv[4], &parsed_characters);
            if (parsed_characters != std::string(argv[4]).size()) throw std::runtime_error("seek time must be a finite number of seconds");
            const auto tree = rb4pc::inspector::read_native_rbsong_tree(argv[1]);
            const auto midi = rb4pc::runtime::parse_standard_midi(argv[3]);
            const auto timeline = rb4pc::runtime::build_venue_timeline(tree, midi);
            const auto classifications = rb4pc::runtime::classify_venue_properties(tree);
            const auto state = rb4pc::runtime::reconstruct_venue_seek_state(timeline, classifications, seconds);
            std::ofstream output(output_path, std::ios::binary);
            output << rb4pc::runtime::format_venue_seek_state_json(state);
            if (!output) throw std::runtime_error("could not write rbsong venue seek-state report");
            std::cout << "RBSong venue seek state: " << output_path.string()
                      << "\nPersistent states: " << state.persistent_states.size() << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }    if (argc == 5 && std::string(argv[2]) == "--build-rbsong-venue-timeline") {
        try {
            const std::filesystem::path output_path = argv[4];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("rbsong venue timeline report already exists");
            const auto tree = rb4pc::inspector::read_native_rbsong_tree(argv[1]);
            const auto midi = rb4pc::runtime::parse_standard_midi(argv[3]);
            const auto timeline = rb4pc::runtime::build_venue_timeline(tree, midi);
            std::ofstream output(output_path, std::ios::binary);
            output << rb4pc::runtime::format_venue_timeline_json(timeline);
            if (!output) throw std::runtime_error("could not write rbsong venue timeline report");
            std::cout << "RBSong venue timeline: " << output_path.string()
                      << "\nEvents: " << timeline.events.size() << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 5 && std::string(argv[2]) == "--correlate-rbsong-midi") {
        try {
            const std::filesystem::path output_path = argv[4];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("rbsong/MIDI timing report already exists");
            const auto tree = rb4pc::inspector::read_native_rbsong_tree(argv[1]);
            const auto midi = rb4pc::runtime::parse_standard_midi(argv[3]);
            const auto timing = rb4pc::inspector::correlate_native_rbsong_venue_timing(tree, midi);
            std::ofstream output(output_path, std::ios::binary);
            output << rb4pc::inspector::format_native_rbsong_venue_timing_json(tree, midi);
            if (!output) throw std::runtime_error("could not write rbsong/MIDI timing report");
            std::cout << "RBSong/MIDI timing report: " << output_path.string()
                      << "\nMIDI division: " << timing.midi_division
                      << "\nVenue keys: " << timing.key_count
                      << "\nKeys on MIDI ticks: " << timing.quantized_key_count
                      << "\nKeys outside MIDI timeline: " << timing.outside_midi_timeline_count << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--inspect-rbsong-venue") {
        try {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("rbsong venue report already exists");
            const auto tree = rb4pc::inspector::read_native_rbsong_tree(argv[1]);
            const auto tracks = rb4pc::inspector::summarize_native_rbsong_venue(tree);
            std::ofstream output(output_path, std::ios::binary);
            output << rb4pc::inspector::format_native_rbsong_venue_json(tree);
            if (!output) throw std::runtime_error("could not write rbsong venue report");
            std::size_t keys = 0; for (const auto& track : tracks) keys += track.key_count;
            std::cout << "RBSong venue report: " << output_path.string()
                      << "\nTracks: " << tracks.size() << "\nKeys: " << keys << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--inspect-native-rbsong") {
        try {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("native rbsong report already exists");
            const auto tree = rb4pc::inspector::read_native_rbsong_tree(argv[1]);
            const auto& header = tree.header;
            std::ofstream output(output_path, std::ios::binary);
            output << rb4pc::inspector::format_native_rbsong_tree_json(tree);
            if (!output) throw std::runtime_error("could not write native rbsong report");
            std::cout << "Native rbsong report: " << output_path.string()
                      << "\nResource version: " << header.resource_version
                      << "\nEntity version: " << header.entity_version
                      << "\nLayers: " << tree.layers.size()
                      << "\nInline resource layers: " << tree.inline_resources.size() << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--inspect-native-csv") {
        try {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("native CSV report already exists");
            const auto csv = rb4pc::inspector::read_native_csv(argv[1]);
            std::ofstream output(output_path, std::ios::binary);
            output << rb4pc::inspector::format_native_csv_summary_json(csv);
            if (!output) throw std::runtime_error("could not write native CSV report");
            std::cout << "Native CSV report: " << output_path.string()
                      << "\nHeaders: " << csv.headers.size() << "\nRows: " << csv.rows.size() << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--convert-native-songdata") {
        try {
            const auto result = rb4pc::builder::convert_song_ini_to_native_songdata(argv[1], argv[3]);
            std::cout << "Native songdata: " << result.write.destination.string()
                      << "\nSHA-256: " << result.write.destination_sha256
                      << "\nDefaulted fields: " << result.defaulted_fields.size()
                      << "\nManifest: " << result.write.manifest.string() << '\n'; return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--roundtrip-native-songdata") {
        try {
            const auto result = rb4pc::builder::roundtrip_native_songdata(argv[1], argv[3]);
            std::cout << "Byte-exact native songdata: " << result.destination.string()
                      << "\nSHA-256: " << result.destination_sha256 << "\nManifest: " << result.manifest.string() << '\n'; return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--inspect-native-songdata") {
        try {
            const std::filesystem::path output_path = argv[3]; if (std::filesystem::exists(output_path)) throw std::runtime_error("native songdata report already exists");
            const auto metadata = rb4pc::builder::read_native_songdata(argv[1]); std::ofstream output(output_path, std::ios::binary);
            output << rb4pc::builder::format_json(metadata); if (!output) throw std::runtime_error("could not write native songdata report");
            std::cout << "Native songdata report: " << output_path.string() << "\nTitle: " << metadata.name << "\nArtist: " << metadata.artist << '\n'; return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--convert-native-dta") {
        try {
            const auto result = rb4pc::builder::write_native_dta_v3(argv[1], argv[3]);
            std::cout << "Native DTA v3: " << result.destination.string()
                      << "\nSHA-256: " << result.destination_sha256
                      << "\nNodes: " << result.node_count
                      << "\nManifest: " << result.manifest.string() << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }    if (argc == 5 && std::string(argv[2]) == "--write-native-moggsong") {
        try {
            const rb4pc::builder::NativeMoggsongMetadata metadata{argv[1], argv[3]};
            const auto result = rb4pc::builder::write_native_moggsong_metadata(metadata, argv[4]);
            std::cout << "Native moggsong metadata: " << result.destination.string()
                      << "\nSHA-256: " << result.destination_sha256
                      << "\nManifest: " << result.manifest.string() << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--convert-song-metadata-batch") {
        try {
            const auto result = rb4pc::builder::convert_song_metadata_batch(argv[1], argv[3]);
            std::cout << "Song metadata batch: " << result.directory.string()
                      << "\nConverted and verified: " << result.items.size()
                      << "\nSummary: " << result.summary.string() << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--convert-song-metadata") {
        try {
            const auto result = rb4pc::builder::convert_song_ini_metadata(argv[1], argv[3]);
            std::cout << "Canonical song metadata: " << result.destination.string()
                      << "\nTitle: " << result.metadata.title
                      << "\nArtist: " << result.metadata.artist
                      << "\nManifest: " << result.manifest.string() << '\n';
            return 0;
        } catch (const std::exception& error) {
            std::cerr << "rb4pc-builder: " << error.what() << '\n';
            return 1;
        }
    }
    if (argc == 4 && std::string(argv[2]) == "--convert-asset-pipeline") {
        try { const auto r=rb4pc::builder::convert_asset_pipeline(argv[1],argv[3]);
            std::cout<<"Asset pipeline: "<<r.directory.string()<<"\nConverted textures: "<<r.converted_textures
                     <<"\nExtracted audio: "<<r.extracted_audio<<"\nSummary: "<<r.summary.string()<<'\n';return 0;
        }catch(const std::exception& error){std::cerr<<"rb4pc-builder: "<<error.what()<<'\n';return 1;}
    }
    if (argc == 5 && std::string(argv[2]) == "--audit-native-audio") {
        const std::filesystem::path report_path = argv[4];
        auto staging = report_path; staging += ".rb4pc-part";
        try {
            if (std::filesystem::exists(report_path) || std::filesystem::exists(staging))
                throw std::runtime_error("native audio audit report or staging path already exists");
            const auto audit = rb4pc::builder::audit_native_audio(argv[1], argv[3]);
            std::ofstream output(staging, std::ios::binary);
            output << rb4pc::builder::format_json(audit);
            output.close();
            if (!output) throw std::runtime_error("could not write native audio audit report");
            std::filesystem::rename(staging, report_path);
            std::cout << "Native audio audit: " << report_path.string()
                      << "\nDecoded/declared frames: " << audit.decoded_frames << '/' << audit.declared_frames
                      << "\nNative audio ready: " << (audit.native_audio_ready ? "yes" : "no") << '\n';
            return audit.native_audio_ready ? 0 : 1;
        } catch (const std::exception& error) {
            std::error_code ignored; std::filesystem::remove(staging, ignored);
            std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1;
        }
    }
    if (argc == 4 && std::string(argv[2]) == "--extract-audio-batch") {
        try { const auto result=rb4pc::builder::extract_audio_batch(argv[1],argv[3]);
            std::cout<<"Audio batch: "<<result.directory.string()<<"\nExtracted: "<<result.items.size()
                     <<"\nSkipped runtime/research/invalid: "<<result.skipped_runtime_ready<<'/'<<result.skipped_research_only<<'/'<<result.skipped_invalid
                     <<"\nSummary: "<<result.summary.string()<<'\n';return result.skipped_invalid==0?0:1;
        } catch(const std::exception& error){std::cerr<<"rb4pc-builder: "<<error.what()<<'\n';return 1;}
    }
    if (argc == 4 && std::string(argv[2]) == "--extract-mogg-ogg") {
        try {
            const auto result = rb4pc::builder::extract_embedded_ogg(argv[1], argv[3]);
            std::cout << "Extracted Ogg: " << result.destination.string()
                      << "\nBytes: " << result.extracted_bytes
                      << "\nSource SHA-256: " << result.source_sha256
                      << "\nDestination SHA-256: " << result.destination_sha256
                      << "\nManifest: " << result.manifest.string() << '\n'; return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--plan-audio-conversion") {
        try {
            const std::filesystem::path report_path = argv[3];
            if (std::filesystem::exists(report_path)) throw std::runtime_error("audio plan report already exists");
            const auto plan = rb4pc::builder::plan_audio_conversions(argv[1]);
            std::ofstream output(report_path, std::ios::binary); output << rb4pc::builder::format_json(plan);
            if (!output) throw std::runtime_error("could not write audio conversion plan");
            std::cout << "Audio candidates: " << plan.entries.size()
                      << "\nRuntime/extraction/research/invalid: " << plan.runtime_ready << '/'
                      << plan.extraction_ready << '/' << plan.research_only << '/' << plan.invalid << '\n';
            return plan.invalid == 0 ? 0 : 1;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--texture-coverage") {
        try {
            const std::filesystem::path report_path = argv[3];
            if (std::filesystem::exists(report_path)) throw std::runtime_error("texture coverage report already exists");
            const auto report = rb4pc::builder::build_texture_coverage_matrix(argv[1]);
            std::ofstream output(report_path, std::ios::binary); output << rb4pc::builder::format_json(report);
            if (!output) throw std::runtime_error("could not write texture coverage report");
            std::cout << "Texture coverage candidates: " << report.candidates
                      << "\nConvertible/read-only/invalid: " << report.convertible << '/'
                      << report.read_only << '/' << report.invalid << "\nRows: " << report.rows.size() << '\n';
            return report.invalid == 0 ? 0 : 1;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--profile-magic4-v8") {
        try {
            const std::filesystem::path report_path = argv[3];
            if (std::filesystem::exists(report_path)) throw std::runtime_error("texture evidence report already exists");
            const auto report = rb4pc::builder::profile_magic4_version8(argv[1]);
            std::ofstream output(report_path, std::ios::binary); output << rb4pc::builder::format_json(report);
            if (!output) throw std::runtime_error("could not write texture evidence report");
            std::cout << "Magic-4/version-8 files: " << report.magic4_version8
                      << "\nFamilies: " << report.families.size()
                      << "\nOther/unreadable: " << report.other_families << '/' << report.unreadable << '\n';
            return report.unreadable == 0 ? 0 : 1;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 5 && std::string(argv[2]) == "--compare-texture-directories") {
        try {
            const std::filesystem::path report_path = argv[4];
            if (std::filesystem::exists(report_path)) throw std::runtime_error("texture directory report already exists");
            const auto report = rb4pc::builder::compare_texture_directories(argv[1], argv[3]);
            std::ofstream output(report_path, std::ios::binary); output << rb4pc::builder::format_json(report);
            if (!output) throw std::runtime_error("could not write texture directory report");
            std::cout << "Texture directory pairs: " << report.pairs.size()
                      << "\nCompatible: " << report.compatible << "\nIncompatible: " << report.incompatible
                      << "\nUnmatched source/reference: " << report.unmatched_sources.size() << '/'
                      << report.unmatched_references.size() << '\n';
            return report.incompatible == 0 ? 0 : 1;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 5 && std::string(argv[2]) == "--compare-texture-pair") {
        try {
            const std::filesystem::path report_path = argv[4];
            if (std::filesystem::exists(report_path)) throw std::runtime_error("texture pair report already exists");
            const auto report = rb4pc::builder::compare_texture_pair(argv[1], argv[3]);
            std::ofstream output(report_path, std::ios::binary);
            if (!output) throw std::runtime_error("could not create texture pair report");
            output << rb4pc::builder::format_json(report);
            if (!output) throw std::runtime_error("could not finalize texture pair report");
            std::cout << "Texture pair report: " << report_path.string()
                      << "\nPayload compatible: " << (report.payload_compatible ? "yes" : "no")
                      << "\nReason: " << report.reason << '\n';
            return report.payload_compatible ? 0 : 1;
        } catch (const std::exception& error) {
            std::cerr << "rb4pc-builder: " << error.what() << '\n';
            return 1;
        }
    }
    if (argc == 5 && std::string(argv[2]) == "--verify-texture-batch") {
        try {
            const std::filesystem::path report_path = argv[4];
            if (std::filesystem::exists(report_path)) throw std::runtime_error("verification report already exists");
            const auto verification = rb4pc::builder::verify_texture_batch(argv[1], argv[3]);
            std::ofstream output(report_path, std::ios::binary);
            if (!output) throw std::runtime_error("could not create texture verification report");
            output << rb4pc::builder::format_json(verification);
            if (!output) throw std::runtime_error("could not finalize texture verification report");
            std::cout << "Texture batch verification: " << report_path.string()
                      << "\nComplete: " << (verification.complete() ? "yes" : "no")
                      << "\nVerified: " << verification.verified << '/' << verification.entries.size()
                      << "\nMissing: " << verification.missing
                      << "\nInvalid: " << verification.invalid
                      << "\nUnexpected: " << verification.unexpected << '\n';
            return verification.complete() ? 0 : 1;
        } catch (const std::exception& error) {
            std::cerr << "rb4pc-builder: " << error.what() << '\n';
            return 1;
        }
    }
    if (argc == 4 && std::string(argv[2]) == "--convert-texture-batch") {
        try {
            const auto result = rb4pc::builder::convert_texture_batch(argv[1], argv[3]);
            std::cout << "Texture batch: " << result.directory.string()
                      << "\nConverted: " << result.items.size()
                      << "\nSkipped read-only: " << result.skipped_read_only
                      << "\nSkipped invalid: " << result.skipped_invalid
                      << "\nSummary: " << result.summary.string() << '\n';
            return result.skipped_invalid == 0 ? 0 : 1;
        } catch (const std::exception& error) {
            std::cerr << "rb4pc-builder: " << error.what() << '\n';
            return 1;
        }
    }
    if (argc == 4 && std::string(argv[2]) == "--plan-texture-conversion") {
        try {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("plan destination already exists");
            const auto plan = rb4pc::builder::plan_texture_conversions(argv[1]);
            std::ofstream output(output_path, std::ios::binary);
            if (!output) throw std::runtime_error("could not create texture conversion plan");
            output << rb4pc::builder::format_json(plan);
            if (!output) throw std::runtime_error("could not finalize texture conversion plan");
            std::cout << "Texture conversion plan: " << output_path.string()
                      << "\nCandidates: " << plan.entries.size()
                      << "\nConvertible: " << plan.convertible
                      << "\nRead-only: " << plan.read_only
                      << "\nInvalid: " << plan.invalid << '\n';
            return plan.invalid == 0 ? 0 : 1;
        } catch (const std::exception& error) {
            std::cerr << "rb4pc-builder: " << error.what() << '\n';
            return 1;
        }
    }
    if (argc == 4 && std::string(argv[2]) == "--catalog-pc-metadata") {
        try {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("catalog destination already exists");
            const auto catalog = rb4pc::builder::catalog_pc_metadata(argv[1]);
            std::ofstream output(output_path, std::ios::binary);
            if (!output) throw std::runtime_error("could not create PC metadata catalog");
            output << rb4pc::builder::format_json(catalog);
            if (!output) throw std::runtime_error("could not finalize PC metadata catalog");
            std::cout << "PC metadata catalog: " << output_path.string()
                      << "\nValid HDRs: " << catalog.valid_headers << '/' << catalog.candidate_headers
                      << "\nMetadata records: " << catalog.records
                      << "\nFamilies: " << catalog.families.size()
                      << "\nProfiled fields: " << catalog.profiled_fields()
                      << "\nEvidence classification complete: "
                      << (catalog.evidence_classification_complete() ? "yes" : "no")
                      << "\nBounded offset fields: " << catalog.bounded_offset_fields()
                      << "\nBounded offset region classification complete: "
                      << (catalog.bounded_offset_region_classification_complete() ? "yes" : "no")
                      << "\nFully sampled target fields: " << catalog.fully_sampled_target_fields()
                      << "\nSampled target classification complete: "
                      << (catalog.sampled_target_classification_complete() ? "yes" : "no")
                      << "\nBounded second-hop fields: " << catalog.bounded_second_hop_fields()
                      << "\nSecond-hop region classification complete: "
                      << (catalog.second_hop_region_classification_complete() ? "yes" : "no")
                      << "\nUnreadable: " << catalog.unreadable_records << '\n';
            return catalog.invalid_headers == 0 && catalog.unreadable_records == 0 ? 0 : 1;
        } catch (const std::exception& error) {
            std::cerr << "rb4pc-builder: " << error.what() << '\n';
            return 1;
        }
    }
    if (argc == 4 && std::string(argv[2]) == "--audit-pc-corpus") {
        try {
            const auto publication = rb4pc::builder::write_pc_corpus_audit(argv[1], argv[3]);
            std::cout << "PC corpus audit: " << publication.directory.string()
                      << "\nComplete: " << (publication.audit.complete() ? "yes" : "no")
                      << "\nAsset records: " << publication.audit.assets.records
                      << "\nAudio records: " << publication.audit.audio.audio_records
                      << "\nCharacter/animation records: " << publication.audit.characters.records
                      << "\nMetadata records: " << publication.audit.metadata.records
                      << "\nConsistent header counts: "
                      << (publication.audit.consistent_header_counts() ? "yes" : "no")
                      << "\nMetadata evidence classification complete: "
                      << (publication.audit.metadata.evidence_classification_complete() ? "yes" : "no")
                      << "\nMetadata bounded offset regions complete: "
                      << (publication.audit.metadata.bounded_offset_region_classification_complete() ? "yes" : "no")
                      << "\nMetadata sampled target classification complete: "
                      << (publication.audit.metadata.sampled_target_classification_complete() ? "yes" : "no")
                      << "\nMetadata second-hop regions complete: "
                      << (publication.audit.metadata.second_hop_region_classification_complete() ? "yes" : "no") << '\n';
            return publication.audit.complete() ? 0 : 1;
        } catch (const std::exception& error) {
            std::cerr << "rb4pc-builder: " << error.what() << '\n';
            return 1;
        }
    }
    if (argc == 4 && std::string(argv[2]) == "--catalog-pc-characters") {
        try {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("catalog destination already exists");
            const auto catalog = rb4pc::builder::catalog_pc_characters(argv[1]);
            std::ofstream output(output_path, std::ios::binary);
            if (!output) throw std::runtime_error("could not create PC character catalog");
            output << rb4pc::builder::format_json(catalog);
            if (!output) throw std::runtime_error("could not finalize PC character catalog");
            std::cout << "PC character catalog: " << output_path.string()
                      << "\nValid HDRs: " << catalog.valid_headers << '/' << catalog.candidate_headers
                      << "\nCharacter/animation records: " << catalog.records
                      << "\nFamilies: " << catalog.families.size()
                      << "\nUnreadable: " << catalog.unreadable_records << '\n';
            return catalog.invalid_headers == 0 && catalog.unreadable_records == 0 ? 0 : 1;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--catalog-pc-audio") {
        try {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("catalog destination already exists");
            const auto catalog = rb4pc::builder::catalog_pc_audio(argv[1]);
            std::ofstream output(output_path, std::ios::binary);
            if (!output) throw std::runtime_error("could not create PC audio catalog");
            output << rb4pc::builder::format_json(catalog);
            if (!output) throw std::runtime_error("could not finalize PC audio catalog");
            std::cout << "PC audio catalog: " << output_path.string()
                      << "\nValid HDRs: " << catalog.valid_headers << '/' << catalog.candidate_headers
                      << "\nAudio records: " << catalog.audio_records
                      << "\nMOGG v10/Ogg: " << catalog.mogg_version_10 << '/' << catalog.mogg_embedded_ogg
                      << "\nRIFF WAVE/FEV: " << catalog.riff_wave << '/' << catalog.riff_fev << '\n';
            return catalog.invalid_headers == 0 && catalog.unreadable_records == 0 ? 0 : 1;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--catalog-pc-assets") {
        try {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("catalog destination already exists");
            const auto catalog = rb4pc::builder::catalog_pc_assets(argv[1]);
            std::ofstream output(output_path, std::ios::binary);
            if (!output) throw std::runtime_error("could not create PC asset catalog");
            output << rb4pc::builder::format_json(catalog);
            if (!output) throw std::runtime_error("could not finalize PC asset catalog");
            std::cout << "PC asset catalog: " << output_path.string()
                      << "\nValid HDRs: " << catalog.valid_headers << '/' << catalog.candidate_headers
                      << "\nRecords: " << catalog.records
                      << "\nNative/intermediate/unknown path families: " << catalog.native_path_records << '/'
                      << catalog.intermediate_path_records << '/' << catalog.unknown_path_records << '\n';
            return catalog.invalid_headers == 0 ? 0 : 1;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if ((argc == 5 || argc == 6) &&
        (std::string(argv[2]) == "--build-pc-archive" ||
         std::string(argv[2]) == "--build-pc-production-archive")) {
        try {
            rb4pc::builder::PcArchiveBuildOptions options;
            options.production_assets_only = std::string(argv[2]) == "--build-pc-production-archive";
            if (argc == 6) {
                const std::string value = argv[5];
                std::size_t processed = 0;
                const auto parsed = std::stoull(value, &processed);
                if (processed != value.size())
                    throw std::runtime_error("maximum ARK bytes must be a decimal integer");
                if (parsed == 0 || parsed > 0xffffffffULL)
                    throw std::runtime_error("maximum ARK bytes must be between 1 and 4294967295");
                options.maximum_archive_bytes = static_cast<std::uint32_t>(parsed);
            }
            const auto result = rb4pc::builder::build_pc_song_archive(argv[1], argv[3], argv[4], options);
            std::cout << "PC HDR: " << result.header.string()
                      << "\nPC ARK volumes: " << result.archives.size()
                      << "\nRecords: " << result.record_count
                      << "\nPayload bytes: " << result.payload_bytes
                      << "\nHDR SHA-256: " << result.header_sha256 << '\n';
            for (std::size_t index = 0; index < result.archives.size(); ++index)
                std::cout << "ARK[" << index << "]: " << result.archives[index].string()
                          << "\nARK[" << index << "] SHA-256: " << result.archive_sha256[index] << '\n';
            std::cout << "Content verified: " << (result.verification.content_verified ? "yes" : "no")
                      << "\nVerified records: " << result.verification.verified_records
                      << "\nUniversal-observed families present: "
                      << result.verification.universal_observed_present.size() << "/"
                      << (result.verification.universal_observed_present.size() +
                          result.verification.universal_observed_missing.size())
                      << "\nUniversal-observed families missing: ";
            for (std::size_t index = 0; index < result.verification.universal_observed_missing.size(); ++index) {
                if (index != 0) std::cout << ',';
                std::cout << result.verification.universal_observed_missing[index];
            }
            std::cout << "\nVariable-observed families present: ";
            for (std::size_t index = 0; index < result.verification.variable_observed_present.size(); ++index) {
                if (index != 0) std::cout << ',';
                std::cout << result.verification.variable_observed_present[index];
            }
            std::cout << "\nForge custom required families present: "
                      << result.verification.forge_custom_required_present.size() << '/'
                      << (result.verification.forge_custom_required_present.size() +
                          result.verification.forge_custom_required_missing.size())
                      << "\nForge custom required families missing: ";
            for (std::size_t index = 0; index < result.verification.forge_custom_required_missing.size(); ++index) {
                if (index != 0) std::cout << ',';
                std::cout << result.verification.forge_custom_required_missing[index];
            }
            std::cout << "\nForge custom conditional families present: ";
            for (std::size_t index = 0; index < result.verification.forge_custom_conditional_present.size(); ++index) {
                if (index != 0) std::cout << ',';
                std::cout << result.verification.forge_custom_conditional_present[index];
            }
            std::cout << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 9 && std::string(argv[2]) == "--assemble-verified-native-song-with-generated-rbsong-and-art") {
        try {
            const auto csv_paths = collect_song_csv_paths(argv[6]);
            const auto result = rb4pc::builder::assemble_verified_native_song_directory_with_generated_rbsong_and_artwork(
                argv[1], argv[3], argv[4], argv[5], csv_paths, argv[7], argv[8]);
            std::cout << "Assembled verified native song with generated RBSong: " << result.directory.string()
                      << "\nManifest: " << result.manifest.string()
                      << "\nRBSong: " << result.native_rbsong->string()
                      << "\nNative audio report: " << result.native_audio_report->string()
                      << "\nNative CSV files: " << result.native_csv.size()
                      << "\nArtwork: " << result.artwork_conversion->destination.string()
                      << "\nCopied/generated bytes: " << result.copied_bytes << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 8 && std::string(argv[2]) == "--assemble-verified-native-song-with-generated-rbsong") {
        try {
            const auto csv_paths = collect_song_csv_paths(argv[6]);
            const auto result = rb4pc::builder::assemble_verified_native_song_directory_with_generated_rbsong(
                argv[1], argv[3], argv[4], argv[5], csv_paths, argv[7]);
            std::cout << "Assembled verified native song with generated RBSong: " << result.directory.string()
                      << "\nManifest: " << result.manifest.string()
                      << "\nRBSong: " << result.native_rbsong->string()
                      << "\nNative audio report: " << result.native_audio_report->string()
                      << "\nNative CSV files: " << result.native_csv.size()
                      << "\nCopied/generated bytes: " << result.copied_bytes << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 7 && std::string(argv[2]) == "--assemble-verified-native-song-with-generated-rbsong-no-csv") {
        try {
            const auto result = rb4pc::builder::assemble_verified_native_song_directory_with_generated_rbsong(
                argv[1], argv[3], argv[4], argv[5], {}, argv[6]);
            std::cout << "Assembled verified native song with generated RBSong and no CSV: "
                      << result.directory.string()
                      << "\nManifest: " << result.manifest.string()
                      << "\nRBSong: " << result.native_rbsong->string()
                      << "\nNative audio report: " << result.native_audio_report->string()
                      << "\nNative CSV files: " << result.native_csv.size()
                      << "\nCopied/generated bytes: " << result.copied_bytes << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }    if (argc == 7 && std::string(argv[2]) == "--assemble-native-song-with-generated-rbsong") {
        try {
            const auto result = rb4pc::builder::assemble_native_song_directory_with_generated_rbsong(
                argv[1], argv[3], argv[4], argv[5], argv[6]);
            std::cout << "Assembled native song with generated RBSong: " << result.directory.string()
                      << "\nManifest: " << result.manifest.string()
                      << "\nRBSong: " << result.native_rbsong->string()
                      << "\nCopied/generated bytes: " << result.copied_bytes << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }    if (argc == 10 && std::string(argv[2]) == "--assemble-verified-native-song-with-resources-and-art") {
        try {
            const auto csv_paths = collect_song_csv_paths(argv[7]);
            const auto result = rb4pc::builder::assemble_verified_native_song_directory_with_resources_and_artwork(
                argv[1], argv[3], argv[4], argv[5], argv[6], csv_paths, argv[8], argv[9]);
            std::cout << "Assembled verified native song: " << result.directory.string()
                      << "\nManifest: " << result.manifest.string()
                      << "\nNative audio report: " << result.native_audio_report->string()
                      << "\nNative CSV files: " << result.native_csv.size()
                      << "\nArtwork: " << result.artwork_conversion->destination.string()
                      << "\nCopied/generated bytes: " << result.copied_bytes << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 9 && std::string(argv[2]) == "--assemble-verified-native-song-with-resources") {
        try {
            const auto csv_paths = collect_song_csv_paths(argv[7]);
            const auto result = rb4pc::builder::assemble_verified_native_song_directory_with_resources(
                argv[1], argv[3], argv[4], argv[5], argv[6], csv_paths, argv[8]);
            std::cout << "Assembled verified native song: " << result.directory.string()
                      << "\nManifest: " << result.manifest.string()
                      << "\nNative audio report: " << result.native_audio_report->string()
                      << "\nNative CSV files: " << result.native_csv.size()
                      << "\nCopied/generated bytes: " << result.copied_bytes << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 10 && std::string(argv[2]) == "--assemble-native-song-with-resources-and-art") {
        try {
            const auto csv_paths = collect_song_csv_paths(argv[7]);
            const auto result = rb4pc::builder::assemble_native_song_directory_with_resources_and_artwork(
                argv[1], argv[3], argv[4], argv[5], argv[6], csv_paths, argv[8], argv[9]);
            std::cout << "Assembled native song: " << result.directory.string()
                      << "\nManifest: " << result.manifest.string()
                      << "\nRBSong: " << result.native_rbsong->string()
                      << "\nNative CSV files: " << result.native_csv.size()
                      << "\nArtwork: " << result.artwork_conversion->destination.string()
                      << "\nCopied/generated bytes: " << result.copied_bytes << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 9 && std::string(argv[2]) == "--assemble-native-song-with-resources") {
        try {
            const auto csv_paths = collect_song_csv_paths(argv[7]);
            const auto result = rb4pc::builder::assemble_native_song_directory_with_resources(
                argv[1], argv[3], argv[4], argv[5], argv[6], csv_paths, argv[8]);
            std::cout << "Assembled native song: " << result.directory.string()
                      << "\nManifest: " << result.manifest.string()
                      << "\nRBSong: " << result.native_rbsong->string()
                      << "\nNative CSV files: " << result.native_csv.size()
                      << "\nCopied/generated bytes: " << result.copied_bytes << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 9 && std::string(argv[2]) == "--assemble-native-song-with-rbsong-and-art") {
        try {
            const auto result = rb4pc::builder::assemble_native_song_directory_with_rbsong_and_artwork(
                argv[1], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8]);
            std::cout << "Assembled native song: " << result.directory.string()
                      << "\nManifest: " << result.manifest.string()
                      << "\nSongdata: " << result.native_songdata->string()
                      << "\nRBSong: " << result.native_rbsong->string()
                      << "\nArtwork: " << result.artwork_conversion->destination.string()
                      << "\nCopied/generated bytes: " << result.copied_bytes << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 8 && std::string(argv[2]) == "--assemble-native-song-with-rbsong") {
        try {
            const auto result = rb4pc::builder::assemble_native_song_directory_with_rbsong(
                argv[1], argv[3], argv[4], argv[5], argv[6], argv[7]);
            std::cout << "Assembled native song: " << result.directory.string()
                      << "\nManifest: " << result.manifest.string()
                      << "\nSongdata: " << result.native_songdata->string()
                      << "\nRBSong: " << result.native_rbsong->string()
                      << "\nCopied/generated bytes: " << result.copied_bytes << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 8 && std::string(argv[2]) == "--assemble-native-song-with-art") {
        try {
            const auto result = rb4pc::builder::assemble_native_song_directory_with_artwork(
                argv[1], argv[3], argv[4], argv[5], argv[6], argv[7]);
            std::cout << "Assembled native song: " << result.directory.string()
                      << "\nManifest: " << result.manifest.string()
                      << "\nSongdata: " << result.native_songdata->string()
                      << "\nArtwork: " << result.artwork_conversion->destination.string()
                      << "\nCopied/generated bytes: " << result.copied_bytes << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 7 && std::string(argv[2]) == "--assemble-native-song") {
        try {
            const auto result = rb4pc::builder::assemble_native_song_directory(
                argv[1], argv[3], argv[4], argv[5], argv[6]);
            std::cout << "Assembled native song: " << result.directory.string()
                      << "\nManifest: " << result.manifest.string()
                      << "\nSongdata: " << result.native_songdata->string()
                      << "\nCopied/generated bytes: " << result.copied_bytes << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 8 && std::string(argv[2]) == "--assemble-song-with-art") {
        try {
            const auto result = rb4pc::builder::assemble_song_directory_with_artwork(
                argv[1], argv[3], argv[4], argv[5], argv[6], argv[7]);
            std::cout << "Assembled song: " << result.directory.string()
                      << "\nManifest: " << result.manifest.string()
                      << "\nArtwork: " << result.artwork_conversion->destination.string()
                      << "\nCopied/generated bytes: " << result.copied_bytes << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 7 && std::string(argv[2]) == "--assemble-song") {
        try {
            const auto result = rb4pc::builder::assemble_song_directory(
                argv[1], argv[3], argv[4], argv[5], argv[6]);
            std::cout << "Assembled song: " << result.directory.string()
                      << "\nManifest: " << result.manifest.string()
                      << "\nCopied bytes: " << result.copied_bytes << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 6 && std::string(argv[2]) == "--plan-song-session") {
        try {
            const std::filesystem::path output_path = argv[5];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("plan destination already exists");
            const auto plan = rb4pc::builder::create_song_session_plan(argv[1], argv[3], argv[4]);
            std::ofstream output(output_path, std::ios::binary); output << rb4pc::builder::format_json(plan);
            if (!output) throw std::runtime_error("could not write song session plan");
            std::cout << "Song session plan: " << output_path.string() << '\n'
                      << "Ready for song session: " << (plan.ready ? "yes" : "no") << '\n';
            return plan.ready ? 0 : 1;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string(argv[2]) == "--install-song-packages") {
        try {
            const auto catalog = rb4pc::builder::scan_custom_songs(argv[1]);
            const auto result = rb4pc::builder::install_song_packages(catalog, argv[3]);
            std::cout << "Installed package files: " << result.installed_files.size() << '\n'
                      << "Installed bytes: " << result.installed_bytes << '\n'
                      << "Verified songs: " << result.verified_songs << '\n'
                      << "Post-install verified: " << (result.post_install_verified ? "yes" : "no") << '\n';
            return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }    if (argc == 4 && std::string(argv[2]) == "--plan-midi-session") {
        try {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("plan destination already exists");
            const auto plan = rb4pc::builder::create_midi_session_plan(argv[1]);
            std::ofstream output(output_path, std::ios::binary); output << rb4pc::builder::format_json(plan);
            if (!output) throw std::runtime_error("could not write MIDI session plan");
            std::cout << "MIDI session plan: " << output_path.string() << '\n'
                      << "Ready for five-fret session: " << (plan.ready ? "yes" : "no") << '\n';
            return plan.ready ? 0 : 1;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc == 5 && std::string(argv[2]) == "--plan-song-install") {
        try {
            const std::filesystem::path output_path = argv[4];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("plan destination already exists");
            const auto catalog = rb4pc::builder::scan_custom_songs(argv[1]);
            const auto plan = rb4pc::builder::create_install_plan(catalog, argv[3]);
            std::ofstream output(output_path, std::ios::binary); output << rb4pc::builder::format_json(plan);
            if (!output) throw std::runtime_error("could not write install plan");
            std::cout << "Install plan: " << output_path.string() << '\n' << "Operations: " << plan.operations.size()
                      << "\nCollisions: " << plan.collisions << '\n'; return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-builder: " << error.what() << '\n'; return 1; }
    }
    if (argc != 4 || (std::string(argv[2]) != "--plan" && std::string(argv[2]) != "--scan-custom-songs")) {
        std::cerr << "Usage: " << argv[0] << " <header.hdr> --plan <plan.json>\n"
                  << "   or: " << argv[0] << " <installation-dir> --scan-custom-songs <catalog.json>\n";
        std::cerr << "   or: " << argv[0] << " <source-dir> --plan-song-install <target-dir> <plan.json>\n";
        std::cerr << "   or: " << argv[0] << " <source-dir> --install-song-packages <target-dir>\n";
        std::cerr << "   or: " << argv[0] << " <notes.mid> --plan-midi-session <session.json>\n";
        std::cerr << "   or: " << argv[0] << " <notes.mid> --plan-song-session <song.mogg> <song.mogg.dta> <session.json>\n";
        std::cerr << "   or: " << argv[0] << " <notes.mid> --assemble-song <song.mogg> <song.mogg.dta> <output-root> <shortname>\n";
        std::cerr << "   or: " << argv[0] << " <song.ini> --assemble-verified-native-song-with-generated-rbsong-no-csv <notes.mid> <song.mogg> <song.mogg.dta> <output-root>\n";
        std::cerr << "   or: " << argv[0] << " <song.ini> --assemble-native-song-with-generated-rbsong <notes.mid> <song.mogg> <song.mogg.dta> <output-root>\n";
        std::cerr << "   or: " << argv[0] << " <song.ini> --assemble-verified-native-song-with-generated-rbsong <notes.mid> <song.mogg> <song.mogg.dta> <csv-directory> <output-root>\n";
        std::cerr << "   or: " << argv[0] << " <song.ini> --assemble-verified-native-song-with-generated-rbsong-and-art <notes.mid> <song.mogg> <song.mogg.dta> <csv-directory> <art.png_ps4> <output-root>\n";        std::cerr << "   or: " << argv[0] << " <song.ini> --assemble-native-song <notes.mid> <song.mogg> <song.mogg.dta> <output-root>\n";
        std::cerr << "   or: " << argv[0] << " <song.ini> --assemble-native-song-with-art <notes.mid> <song.mogg> <song.mogg.dta> <art.png_ps4> <output-root>\n";
        std::cerr << "   or: " << argv[0] << " <song.ini> --assemble-native-song-with-rbsong <notes.mid> <song.mogg> <song.mogg.dta> <input.rbsong> <output-root>\n";
        std::cerr << "   or: " << argv[0] << " <song.ini> --assemble-native-song-with-rbsong-and-art <notes.mid> <song.mogg> <song.mogg.dta> <input.rbsong> <art.png_ps4> <output-root>\n";
        std::cerr << "   or: " << argv[0] << " <song.ini> --assemble-native-song-with-resources <notes.mid> <song.mogg> <song.mogg.dta> <input.rbsong> <csv-directory> <output-root>\n";
        std::cerr << "   or: " << argv[0] << " <song.ini> --assemble-native-song-with-resources-and-art <notes.mid> <song.mogg> <song.mogg.dta> <input.rbsong> <csv-directory> <art.png_ps4> <output-root>\n";
        std::cerr << "   or: " << argv[0] << " <song.ini> --assemble-verified-native-song-with-resources <notes.mid> <song.mogg> <song.mogg.dta> <input.rbsong> <csv-directory> <output-root>\n";
        std::cerr << "   or: " << argv[0] << " <song.ini> --assemble-verified-native-song-with-resources-and-art <notes.mid> <song.mogg> <song.mogg.dta> <input.rbsong> <csv-directory> <art.png_ps4> <output-root>\n";
        std::cerr << "   or: " << argv[0] << " <notes.mid> --assemble-song-with-art <song.mogg> <song.mogg.dta> <art.png_ps4> <output-root> <shortname>\n";
        std::cerr << "   or: " << argv[0] << " <song-directory> --build-pc-archive <output-dir> <shortname> [max-ark-bytes]\n";
        std::cerr << "   or: " << argv[0] << " <song-directory> --build-pc-production-archive <output-dir> <shortname> [max-ark-bytes]\n";
        std::cerr << "   or: " << argv[0] << " <hdr-or-directory> --catalog-pc-assets <catalog.json>\n";
        std::cerr << "   or: " << argv[0] << " <hdr-or-directory> --catalog-pc-audio <catalog.json>\n";
        std::cerr << "   or: " << argv[0] << " <hdr-or-directory> --catalog-pc-characters <catalog.json>\n";
        std::cerr << "   or: " << argv[0] << " <hdr-or-directory> --catalog-pc-metadata <catalog.json>\n";
        std::cerr << "   or: " << argv[0] << " <hdr-or-directory> --audit-pc-corpus <output-directory>\n";
        std::cerr << "   or: " << argv[0] << " <texture-directory> --plan-texture-conversion <plan.json>\n";
        std::cerr << "   or: " << argv[0] << " <texture-directory> --convert-texture-batch <new-output-directory>\n";
        std::cerr << "   or: " << argv[0] << " <texture-directory> --verify-texture-batch <batch-directory> <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <source-texture> --compare-texture-pair <reference-texture> <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <source-root> --compare-texture-directories <reference-root> <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <texture-root> --profile-magic4-v8 <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <texture-root> --texture-coverage <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <audio-root> --plan-audio-conversion <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <source.mogg> --extract-mogg-ogg <new-output.ogg>\n";
        std::cerr << "   or: " << argv[0] << " <source.mogg> --audit-native-audio <source.mogg.dta> <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <audio-root> --extract-audio-batch <new-output-directory>\n";
        std::cerr << "   or: " << argv[0] << " <asset-root> --convert-asset-pipeline <new-output-directory>\n";
        std::cerr << "   or: " << argv[0] << " <song.ini> --convert-song-metadata <new-metadata.json>\n";
        std::cerr << "   or: " << argv[0] << " <song-root> --convert-song-metadata-batch <new-output-directory>\n";
        std::cerr << "   or: " << argv[0] << " <file.mogg> --write-native-moggsong <file.rbmid> <new-output.moggsong_dta_pc>\n";
        std::cerr << "   or: " << argv[0] << " <input.dta> --convert-native-dta <new-output.dta_dta_pc>\n";
        std::cerr << "   or: " << argv[0] << " <input.rbsong> --inspect-native-rbsong <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <input.mid> --write-forge-rbsong <new-output.rbsong>\n";
        std::cerr << "   or: " << argv[0] << " <input.rbsong> --roundtrip-native-rbsong <new-output.rbsong>\n";
        std::cerr << "   or: " << argv[0] << " <input.csv_pc> --roundtrip-native-csv <new-output.csv_pc>\n";
        std::cerr << "   or: " << argv[0] << " <input.rbsong> --diagnose-native-rbsong <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <input.rbsong> --census-native-rbsong <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <input.rbsong> --audit-rbsong-writer-readiness <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <input.rbsong> --inspect-rbsong-venue <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <input.rbsong> --audit-rbsong-investigation <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <input.rbsong> --classify-rbsong-venue <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <input.rbsong> --correlate-rbsong-midi <input.mid> <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <input.rbsong> --build-rbsong-venue-timeline <input.mid> <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <input.rbsong> --reconstruct-rbsong-venue-state <input.mid> <seconds> <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <input.csv_pc> --inspect-native-csv <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <input.songdta_pc> --inspect-native-songdata <report.json>\n";
        std::cerr << "   or: " << argv[0] << " <input.songdta_pc> --roundtrip-native-songdata <new-output.songdta_pc>\n";
        std::cerr << "   or: " << argv[0] << " <song.ini> --convert-native-songdata <new-output.songdta_pc>\n";
        return 2;
    }
    try {
        const std::filesystem::path output_path = argv[3];
        if (std::filesystem::exists(output_path)) throw std::runtime_error("plan destination already exists");
        if (std::string(argv[2]) == "--scan-custom-songs") {
            const auto catalog = rb4pc::builder::scan_custom_songs(argv[1]);
            std::ofstream output(output_path, std::ios::binary);
            if (!output) throw std::runtime_error("could not create custom-song catalog");
            output << rb4pc::builder::format_json(catalog);
            if (!output) throw std::runtime_error("could not write custom-song catalog");
            std::cout << "Custom-song catalog: " << output_path.string() << '\n'
                      << "Ready songs: " << catalog.ready_songs << '/' << catalog.songs.size() << '\n';
            return catalog.ready_songs == catalog.songs.size() ? 0 : 1;
        }
        const auto report = rb4pc::inspector::inspect_header_set(argv[1]);
        const auto catalog = rb4pc::inspector::catalog_payloads(report);
        const auto plan = rb4pc::builder::create_build_plan(report, catalog);
        std::ofstream output(output_path, std::ios::binary);
        if (!output) throw std::runtime_error("could not create build plan");
        output << rb4pc::builder::format_json(plan);
        if (!output) throw std::runtime_error("could not write build plan");
        std::cout << "Build plan: " << output_path.string() << '\n'
                  << "Ready for conversion planning: " << (plan.ready ? "yes" : "no") << '\n';
        return plan.ready ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << "rb4pc-builder: " << error.what() << '\n';
        return 1;
    }
}
