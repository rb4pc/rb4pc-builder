#include "rb4pc/builder/song_assembler.hpp"

#include "rb4pc/builder/song_layout.hpp"
#include "rb4pc/builder/rbsong_writer.hpp"
#include "rb4pc/inspector/sha256.hpp"
#include "rb4pc/inspector/native_csv.hpp"
#include "rb4pc/inspector/native_rbsong.hpp"
#include "rb4pc/runtime/midi_parser.hpp"
#include "rb4pc/runtime/rbmid_parser.hpp"
#include "rb4pc/runtime/rbmid_writer.hpp"
#include "rb4pc/runtime/song_directory.hpp"

#include <algorithm>
#include <fstream>
#include <set>
#include <stdexcept>
#include <utility>

namespace rb4pc::builder {
namespace {
SongAssemblyResult assemble_song_directory_impl(
    const std::filesystem::path& midi_path, const std::filesystem::path& mogg_path,
    const std::filesystem::path& mix_metadata_path,
    const std::optional<std::filesystem::path>& song_ini_path,
    const std::optional<std::filesystem::path>& rbsong_path,
    bool generate_forge_rbsong,
    std::vector<std::filesystem::path> csv_paths,
    bool require_audio_audit,
    const std::optional<std::filesystem::path>& artwork_path,
    const std::filesystem::path& output_root, std::string short_name) {
    static_cast<void>(custom_song_package_paths(short_name));
    if (rbsong_path && generate_forge_rbsong)
        throw std::runtime_error("song assembly cannot preserve and generate rbsong simultaneously");
    if (!csv_paths.empty() && !rbsong_path && !generate_forge_rbsong)
        throw std::runtime_error("native CSV resources require a preserved or generated rbsong");
    std::sort(csv_paths.begin(), csv_paths.end(), [](const auto& left, const auto& right) {
        return left.filename().string() < right.filename().string();
    });
    std::set<std::string> csv_names;
    for (const auto& csv_path : csv_paths) {
        const auto name = csv_path.filename().string();
        if (name != "gtrrhythm.csv_pc" && name != "gtrrhythm_mutes.csv_pc")
            throw std::runtime_error("song native CSV must be gtrrhythm.csv_pc or gtrrhythm_mutes.csv_pc");
        if (!csv_names.insert(name).second)
            throw std::runtime_error("duplicate song native CSV filename");
    }
    if (output_root.empty()) throw std::runtime_error("song assembly output root is empty");
    const auto session = create_song_session_plan(midi_path, mogg_path, mix_metadata_path);
    if (!session.ready) throw std::runtime_error("source files are not ready for a complete song session");

    const auto destination = output_root / "songs" / short_name;
    auto staging = destination;
    staging += ".rb4pc-part";
    if (std::filesystem::exists(destination))
        throw std::runtime_error("song assembly destination already exists");
    if (std::filesystem::exists(staging))
        throw std::runtime_error("song assembly staging destination already exists");

    const auto staging_midi = staging / "notes.mid";
    const auto staging_mogg = staging / (short_name + ".mogg");
    const auto staging_mix = staging / (short_name + ".mogg.dta");
    const auto staging_native_mix = staging / (short_name + ".mogg.dta_dta_pc");
    const auto staging_rbmid = staging / (short_name + ".rbmid_pc");
    const auto staging_moggsong = staging / (short_name + ".moggsong_dta_pc");
    const auto staging_songdata = staging / (short_name + ".songdta_pc");
    const auto staging_rbsong = staging / (short_name + ".rbsong");
    const auto staging_artwork = staging / (short_name + ".png_pc");
    const auto staging_audio_report = staging / (short_name + ".native-audio.json");
    const auto staging_manifest = staging / "session.json";

    std::optional<inspector::TextureConversionResult> artwork_conversion;
    std::optional<NativeMoggsongWriteResult> native_moggsong;
    std::optional<NativeDtaWriteResult> native_mix;
    std::optional<NativeSongDataConversionResult> native_songdata;
    std::string rbsong_sha256;
    std::vector<std::string> csv_sha256;
    std::optional<NativeAudioAudit> native_audio_audit;
    std::string native_audio_report_sha256;
    std::string rbmid_sha256;
    std::uintmax_t published_bytes = 0;
    std::filesystem::create_directories(staging);
    try {
        std::filesystem::copy_file(midi_path, staging_midi);
        std::filesystem::copy_file(mogg_path, staging_mogg);
        std::filesystem::copy_file(mix_metadata_path, staging_mix);
        native_mix = write_native_dta_v3(staging_mix, staging_native_mix);
        if (parse_native_dta_v3(staging_native_mix) != parse_plaintext_dta(staging_mix))
            throw std::runtime_error("generated native mix metadata failed semantic round-trip validation");

        const auto midi = runtime::parse_standard_midi(midi_path);
        const auto native = runtime::build_rbvr_native(midi);
        runtime::write_rb4_lyric_prefix(staging_rbmid, native);
        const auto strict = runtime::parse_rbmid_structural_prefix(staging_rbmid);
        if (strict.header.format != runtime::RBMidFormat::rbvr || strict.remaining_bytes != 0 ||
            strict.file_end_offset != strict.header.file_size)
            throw std::runtime_error("generated native RBMID failed strict exact-EOF validation");
        rbmid_sha256 = inspector::sha256_file(staging_rbmid);

        native_moggsong = write_native_moggsong_metadata(
            {short_name + ".mogg", short_name + ".rbmid"}, staging_moggsong);
        if (read_native_moggsong_metadata(staging_moggsong) != native_moggsong->metadata)
            throw std::runtime_error("generated native moggsong metadata failed round-trip validation");
        if (song_ini_path) {
            native_songdata = convert_song_ini_to_native_songdata(*song_ini_path, staging_songdata);
            if (native_songdata->write.metadata.short_name != short_name)
                throw std::runtime_error("song.ini shortname does not match the assembly short name");
            if (read_native_songdata(staging_songdata) != native_songdata->write.metadata)
                throw std::runtime_error("generated native songdata failed round-trip validation");
        }

        if (generate_forge_rbsong) {
            const auto generated = write_forge_rbsong(midi, staging_rbsong);
            rbsong_sha256 = generated.sha256;
            if (generated.intensity_track_count == 0 || generated.venue_track_count < 18)
                throw std::runtime_error("generated Forge rbsong has no instrument intensity or complete venue defaults");
        } else if (rbsong_path) {
            const auto tree = inspector::read_native_rbsong_tree(*rbsong_path);
            inspector::write_native_rbsong_tree(tree, staging_rbsong);
            rbsong_sha256 = inspector::sha256_file(staging_rbsong);
            if (rbsong_sha256 != inspector::sha256_file(*rbsong_path))
                throw std::runtime_error("generated native rbsong is not byte-identical to its preserved source");
            static_cast<void>(inspector::read_native_rbsong_tree(staging_rbsong));
        }

        for (const auto& csv_path : csv_paths) {
            const auto csv = inspector::read_native_csv(csv_path);
            const auto staging_csv = staging / csv_path.filename();
            inspector::write_native_csv(csv, staging_csv);
            const auto output_hash = inspector::sha256_file(staging_csv);
            if (output_hash != inspector::sha256_file(csv_path))
                throw std::runtime_error("generated native CSV is not byte-identical to its preserved source");
            static_cast<void>(inspector::read_native_csv(staging_csv));
            csv_sha256.push_back(output_hash);
        }

        if (require_audio_audit) {
            native_audio_audit = audit_native_audio(staging_mogg, staging_mix);
            if (!native_audio_audit->native_audio_ready)
                throw std::runtime_error("native audio audit did not reach ready state");
            std::ofstream audio_report(staging_audio_report, std::ios::binary);
            audio_report << format_json(*native_audio_audit);
            audio_report.close();
            if (!audio_report) throw std::runtime_error("could not write native audio audit report");
            native_audio_report_sha256 = inspector::sha256_file(staging_audio_report);
        }

        if (artwork_path)
            artwork_conversion = inspector::convert_linear_ps4_texture_to_pc(*artwork_path, staging_artwork);

        std::ofstream output(staging_manifest, std::ios::binary);
        const auto base_schema_version = !csv_paths.empty() ? (artwork_conversion ? 10 : 9) :
                                         (rbsong_path || generate_forge_rbsong) ? (artwork_conversion ? 8 : 7) :
                                         native_songdata ? (artwork_conversion ? 6 : 5) :
                                                           (artwork_conversion ? 4 : 3);
        const auto schema_version = base_schema_version +
            (generate_forge_rbsong ? (require_audio_audit ? 52 : 44) :
                                     (require_audio_audit ? 40 : 32));
        output << "{\n  \"schemaVersion\": " << schema_version
               << ",\n  \"shortName\": \"" << short_name
               << "\",\n  \"files\": {\"midi\": \"notes.mid\", \"mogg\": \""
               << short_name << ".mogg\", \"mixMetadata\": \"" << short_name
               << ".mogg.dta\"},\n  \"hashes\": {\"midi\": \"" << session.midi.source_sha256
               << "\", \"mogg\": \"" << session.mogg_sha256
               << "\", \"mixMetadata\": \"" << session.mix_metadata_sha256 << "\"},\n"
               << "  \"native\": {\"rbmid\": \"" << staging_rbmid.filename().string()
               << "\", \"rbmidSha256\": \"" << rbmid_sha256
               << "\", \"rbmidFormat\": 47, \"moggsongMetadata\": \""
               << staging_moggsong.filename().string()
               << "\", \"moggsongMetadataSha256\": \"" << native_moggsong->destination_sha256
               << "\", \"moggsongManifest\": \"" << native_moggsong->manifest.filename().string()
               << "\", \"moggsongManifestSha256\": \""
               << inspector::sha256_file(native_moggsong->manifest) << "\"}";
        output << ",\n  \"nativeMix\": {\"file\": \"" << staging_native_mix.filename().string()
               << "\", \"sha256\": \"" << native_mix->destination_sha256
               << "\", \"manifest\": \"" << native_mix->manifest.filename().string()
               << "\", \"manifestSha256\": \"" << inspector::sha256_file(native_mix->manifest)
               << "\", \"sourceSha256\": \"" << native_mix->source_sha256 << "\"}";
        if (native_songdata) {
            output << ",\n  \"songData\": {\"file\": \"" << staging_songdata.filename().string()
                   << "\", \"sha256\": \"" << native_songdata->write.destination_sha256
                   << "\", \"manifest\": \"" << native_songdata->write.manifest.filename().string()
                   << "\", \"manifestSha256\": \""
                   << inspector::sha256_file(native_songdata->write.manifest)
                   << "\", \"sourceSha256\": \"" << native_songdata->source_sha256 << "\"}";
        }
        if (generate_forge_rbsong) {
            output << ",\n  \"rbsong\": {\"file\": \"" << staging_rbsong.filename().string()
                   << "\", \"sha256\": \"" << rbsong_sha256
                   << "\", \"contract\": \"forge-custom-v14-20\", \"generatedFromMidi\": true"
                   << ", \"midiSha256\": \"" << session.midi.source_sha256 << "\"}";
        } else if (rbsong_path) {
            output << ",\n  \"rbsong\": {\"file\": \"" << staging_rbsong.filename().string()
                   << "\", \"sha256\": \"" << rbsong_sha256
                   << "\", \"sourceSha256\": \"" << inspector::sha256_file(*rbsong_path) << "\"}";
        }
        if (!csv_paths.empty()) {
            output << ",\n  \"nativeCsv\": {\"files\": [";
            for (std::size_t index = 0; index < csv_paths.size(); ++index) {
                if (index != 0) output << ", ";
                output << "{\"file\": \"" << csv_paths[index].filename().string()
                       << "\", \"sha256\": \"" << csv_sha256[index]
                       << "\", \"sourceSha256\": \"" << inspector::sha256_file(csv_paths[index]) << "\"}";
            }
            output << "]}";
        }
        if (native_audio_audit) {
            output << ",\n  \"nativeAudio\": {\"report\": \"" << staging_audio_report.filename().string()
                   << "\", \"reportSha256\": \"" << native_audio_report_sha256
                   << "\", \"moggSha256\": \"" << native_audio_audit->mogg_sha256
                   << "\", \"mixSha256\": \"" << native_audio_audit->mix_sha256
                   << "\", \"decodedFrames\": " << native_audio_audit->decoded_frames
                   << ", \"nativeAudioReady\": true}";
        }
        if (artwork_conversion) {
            output << ",\n  \"artwork\": {\"file\": \"" << staging_artwork.filename().string()
                   << "\", \"sha256\": \"" << artwork_conversion->destination_sha256
                   << "\", \"conversionManifest\": \"" << artwork_conversion->manifest.filename().string()
                   << "\", \"conversionManifestSha256\": \""
                   << inspector::sha256_file(artwork_conversion->manifest) << "\"}";
        }
        output << ",\n  \"readyForSongSession\": true,\n"
               << "  \"nativeConversionComplete\": false\n}\n";
        output.close();
        if (!output) throw std::runtime_error("could not write assembled song manifest");

        for (const auto& item : std::filesystem::directory_iterator(staging))
            if (item.is_regular_file()) published_bytes += item.file_size();
        std::filesystem::rename(staging, destination);
        const auto published = runtime::resolve_song_directory(destination);
        if (!published.integrity_verified || !published.native_integrity_verified ||
            !published.native_mix_integrity_verified ||
            (song_ini_path.has_value() && !published.songdata_integrity_verified) ||
            ((rbsong_path.has_value() || generate_forge_rbsong) && !published.rbsong_integrity_verified) ||
            (!csv_paths.empty() && !published.csv_integrity_verified) ||
            (require_audio_audit && !published.audio_integrity_verified) ||
            (artwork_path.has_value() && !published.artwork_integrity_verified))
            throw std::runtime_error("published song directory failed integrated validation");
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove_all(staging, ignored);
        std::filesystem::remove_all(destination, ignored);
        throw;
    }

    SongAssemblyResult result;
    result.directory = destination;
    result.manifest = destination / staging_manifest.filename();
    result.native_rbmid = destination / staging_rbmid.filename();
    result.native_moggsong_metadata = destination / staging_moggsong.filename();
    result.native_moggsong_manifest = destination / native_moggsong->manifest.filename();
    result.native_mix_metadata = destination / staging_native_mix.filename();
    result.native_mix_manifest = destination / native_mix->manifest.filename();
    native_mix->destination = *result.native_mix_metadata;
    native_mix->manifest = *result.native_mix_manifest;
    result.native_mix_conversion = std::move(native_mix);
    if (native_songdata) {
        result.native_songdata = destination / staging_songdata.filename();
        result.native_songdata_manifest = destination / native_songdata->write.manifest.filename();
        native_songdata->write.destination = *result.native_songdata;
        native_songdata->write.manifest = *result.native_songdata_manifest;
        result.native_songdata_conversion = std::move(native_songdata);
    }
    if (rbsong_path || generate_forge_rbsong) {
        result.native_rbsong = destination / staging_rbsong.filename();
        result.native_rbsong_sha256 = rbsong_sha256;
    }
    for (std::size_t index = 0; index < csv_paths.size(); ++index) {
        result.native_csv.push_back(destination / csv_paths[index].filename());
        result.native_csv_sha256.push_back(csv_sha256[index]);
    }
    if (native_audio_audit) {
        result.native_audio_report = destination / staging_audio_report.filename();
        result.native_audio_report_sha256 = native_audio_report_sha256;
        result.native_audio_audit = std::move(native_audio_audit);
    }
    result.session = session;
    result.copied_bytes = published_bytes;
    result.native_rbmid_sha256 = std::move(rbmid_sha256);
    result.native_rbmid_strictly_valid = true;
    native_moggsong->destination = result.native_moggsong_metadata;
    native_moggsong->manifest = result.native_moggsong_manifest;
    result.native_moggsong = std::move(native_moggsong);
    if (artwork_conversion) {
        artwork_conversion->destination = destination / artwork_conversion->destination.filename();
        artwork_conversion->manifest = destination / artwork_conversion->manifest.filename();
        result.artwork_conversion = std::move(artwork_conversion);
    }
    return result;
}
} // namespace

SongAssemblyResult assemble_song_directory(const std::filesystem::path& midi_path,
                                            const std::filesystem::path& mogg_path,
                                            const std::filesystem::path& mix_metadata_path,
                                            const std::filesystem::path& output_root,
                                            std::string short_name) {
    return assemble_song_directory_impl(
        midi_path, mogg_path, mix_metadata_path, std::nullopt, std::nullopt, false, {}, false, std::nullopt, output_root, std::move(short_name));
}

SongAssemblyResult assemble_song_directory_with_artwork(
    const std::filesystem::path& midi_path, const std::filesystem::path& mogg_path,
    const std::filesystem::path& mix_metadata_path, const std::filesystem::path& artwork_path,
    const std::filesystem::path& output_root, std::string short_name) {
    return assemble_song_directory_impl(
        midi_path, mogg_path, mix_metadata_path, std::nullopt, std::nullopt, false, {}, false, artwork_path, output_root, std::move(short_name));
}

SongAssemblyResult assemble_native_song_directory(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& output_root) {
    const auto metadata = parse_song_ini(song_ini_path);
    return assemble_song_directory_impl(midi_path, mogg_path, mix_metadata_path, song_ini_path,
                                        std::nullopt, false, {}, false, std::nullopt, output_root, metadata.short_name);
}

SongAssemblyResult assemble_native_song_directory_with_generated_rbsong(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& output_root) {
    const auto metadata = parse_song_ini(song_ini_path);
    return assemble_song_directory_impl(midi_path, mogg_path, mix_metadata_path, song_ini_path,
                                        std::nullopt, true, {}, false, std::nullopt,
                                        output_root, metadata.short_name);
}

SongAssemblyResult assemble_verified_native_song_directory_with_generated_rbsong(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::vector<std::filesystem::path>& csv_paths,
    const std::filesystem::path& output_root) {
    const auto metadata = parse_song_ini(song_ini_path);
    return assemble_song_directory_impl(midi_path, mogg_path, mix_metadata_path, song_ini_path,
                                        std::nullopt, true, csv_paths, true, std::nullopt,
                                        output_root, metadata.short_name);
}

SongAssemblyResult assemble_verified_native_song_directory_with_generated_rbsong_and_artwork(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::vector<std::filesystem::path>& csv_paths, const std::filesystem::path& artwork_path,
    const std::filesystem::path& output_root) {
    const auto metadata = parse_song_ini(song_ini_path);
    return assemble_song_directory_impl(midi_path, mogg_path, mix_metadata_path, song_ini_path,
                                        std::nullopt, true, csv_paths, true, artwork_path,
                                        output_root, metadata.short_name);
}
SongAssemblyResult assemble_native_song_directory_with_rbsong(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& rbsong_path, const std::filesystem::path& output_root) {
    const auto metadata = parse_song_ini(song_ini_path);
    return assemble_song_directory_impl(midi_path, mogg_path, mix_metadata_path, song_ini_path,
                                        rbsong_path, false, {}, false, std::nullopt, output_root, metadata.short_name);
}

SongAssemblyResult assemble_native_song_directory_with_rbsong_and_artwork(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& rbsong_path, const std::filesystem::path& artwork_path,
    const std::filesystem::path& output_root) {
    const auto metadata = parse_song_ini(song_ini_path);
    return assemble_song_directory_impl(midi_path, mogg_path, mix_metadata_path, song_ini_path,
                                        rbsong_path, false, {}, false, artwork_path, output_root, metadata.short_name);
}

SongAssemblyResult assemble_native_song_directory_with_resources(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& rbsong_path,
    const std::vector<std::filesystem::path>& csv_paths, const std::filesystem::path& output_root) {
    const auto metadata = parse_song_ini(song_ini_path);
    return assemble_song_directory_impl(midi_path, mogg_path, mix_metadata_path, song_ini_path,
                                        rbsong_path, false, csv_paths, false, std::nullopt, output_root, metadata.short_name);
}

SongAssemblyResult assemble_native_song_directory_with_resources_and_artwork(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& rbsong_path,
    const std::vector<std::filesystem::path>& csv_paths, const std::filesystem::path& artwork_path,
    const std::filesystem::path& output_root) {
    const auto metadata = parse_song_ini(song_ini_path);
    return assemble_song_directory_impl(midi_path, mogg_path, mix_metadata_path, song_ini_path,
                                        rbsong_path, false, csv_paths, false, artwork_path, output_root, metadata.short_name);
}

SongAssemblyResult assemble_verified_native_song_directory_with_resources(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& rbsong_path,
    const std::vector<std::filesystem::path>& csv_paths, const std::filesystem::path& output_root) {
    const auto metadata = parse_song_ini(song_ini_path);
    return assemble_song_directory_impl(midi_path, mogg_path, mix_metadata_path, song_ini_path,
                                        rbsong_path, false, csv_paths, true, std::nullopt, output_root, metadata.short_name);
}

SongAssemblyResult assemble_verified_native_song_directory_with_resources_and_artwork(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& rbsong_path,
    const std::vector<std::filesystem::path>& csv_paths, const std::filesystem::path& artwork_path,
    const std::filesystem::path& output_root) {
    const auto metadata = parse_song_ini(song_ini_path);
    return assemble_song_directory_impl(midi_path, mogg_path, mix_metadata_path, song_ini_path,
                                        rbsong_path, false, csv_paths, true, artwork_path, output_root, metadata.short_name);
}

SongAssemblyResult assemble_native_song_directory_with_artwork(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& artwork_path, const std::filesystem::path& output_root) {
    const auto metadata = parse_song_ini(song_ini_path);
    return assemble_song_directory_impl(midi_path, mogg_path, mix_metadata_path, song_ini_path,
                                        std::nullopt, false, {}, false, artwork_path, output_root, metadata.short_name);
}
} // namespace rb4pc::builder
