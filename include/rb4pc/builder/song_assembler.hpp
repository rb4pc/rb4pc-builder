#pragma once

#include "rb4pc/builder/native_songdata.hpp"
#include "rb4pc/builder/native_audio_audit.hpp"
#include "rb4pc/builder/native_dta.hpp"
#include "rb4pc/builder/song_metadata_writer.hpp"
#include "rb4pc/builder/song_session_plan.hpp"
#include "rb4pc/inspector/texture_container.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace rb4pc::builder {

struct SongAssemblyResult {
    std::filesystem::path directory;
    std::filesystem::path manifest;
    std::filesystem::path native_rbmid;
    std::filesystem::path native_moggsong_metadata;
    std::filesystem::path native_moggsong_manifest;
    std::optional<std::filesystem::path> native_songdata;
    std::optional<std::filesystem::path> native_songdata_manifest;
    std::optional<std::filesystem::path> native_rbsong;
    std::string native_rbsong_sha256;
    std::vector<std::filesystem::path> native_csv;
    std::vector<std::string> native_csv_sha256;
    std::optional<std::filesystem::path> native_mix_metadata;
    std::optional<std::filesystem::path> native_mix_manifest;
    std::optional<NativeDtaWriteResult> native_mix_conversion;
    std::optional<std::filesystem::path> native_audio_report;
    std::string native_audio_report_sha256;
    std::optional<NativeAudioAudit> native_audio_audit;
    SongSessionPlan session;
    std::uintmax_t copied_bytes = 0;
    std::string native_rbmid_sha256;
    bool native_rbmid_strictly_valid = false;
    std::optional<NativeMoggsongWriteResult> native_moggsong;
    std::optional<NativeSongDataConversionResult> native_songdata_conversion;
    std::optional<inspector::TextureConversionResult> artwork_conversion;
};

[[nodiscard]] SongAssemblyResult assemble_song_directory(
    const std::filesystem::path& midi_path, const std::filesystem::path& mogg_path,
    const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& output_root, std::string short_name);
[[nodiscard]] SongAssemblyResult assemble_song_directory_with_artwork(
    const std::filesystem::path& midi_path, const std::filesystem::path& mogg_path,
    const std::filesystem::path& mix_metadata_path, const std::filesystem::path& artwork_path,
    const std::filesystem::path& output_root, std::string short_name);

[[nodiscard]] SongAssemblyResult assemble_native_song_directory(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& output_root);
[[nodiscard]] SongAssemblyResult assemble_native_song_directory_with_generated_rbsong(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& output_root);
[[nodiscard]] SongAssemblyResult assemble_verified_native_song_directory_with_generated_rbsong(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::vector<std::filesystem::path>& csv_paths,
    const std::filesystem::path& output_root);
[[nodiscard]] SongAssemblyResult assemble_verified_native_song_directory_with_generated_rbsong_and_artwork(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::vector<std::filesystem::path>& csv_paths, const std::filesystem::path& artwork_path,
    const std::filesystem::path& output_root);
[[nodiscard]] SongAssemblyResult assemble_native_song_directory_with_rbsong(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& rbsong_path, const std::filesystem::path& output_root);
[[nodiscard]] SongAssemblyResult assemble_native_song_directory_with_rbsong_and_artwork(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& rbsong_path, const std::filesystem::path& artwork_path,
    const std::filesystem::path& output_root);
[[nodiscard]] SongAssemblyResult assemble_native_song_directory_with_resources(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& rbsong_path,
    const std::vector<std::filesystem::path>& csv_paths, const std::filesystem::path& output_root);
[[nodiscard]] SongAssemblyResult assemble_native_song_directory_with_resources_and_artwork(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& rbsong_path,
    const std::vector<std::filesystem::path>& csv_paths, const std::filesystem::path& artwork_path,
    const std::filesystem::path& output_root);
[[nodiscard]] SongAssemblyResult assemble_verified_native_song_directory_with_resources(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& rbsong_path,
    const std::vector<std::filesystem::path>& csv_paths, const std::filesystem::path& output_root);
[[nodiscard]] SongAssemblyResult assemble_verified_native_song_directory_with_resources_and_artwork(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& rbsong_path,
    const std::vector<std::filesystem::path>& csv_paths, const std::filesystem::path& artwork_path,
    const std::filesystem::path& output_root);

[[nodiscard]] SongAssemblyResult assemble_native_song_directory_with_artwork(
    const std::filesystem::path& song_ini_path, const std::filesystem::path& midi_path,
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path,
    const std::filesystem::path& artwork_path, const std::filesystem::path& output_root);
} // namespace rb4pc::builder
