#pragma once

#include <filesystem>
#include <optional>
#include <vector>

namespace rb4pc::runtime {

struct SongDirectoryFiles {
    std::filesystem::path directory;
    std::filesystem::path midi;
    std::filesystem::path mogg;
    std::filesystem::path mix_metadata;
    std::filesystem::path manifest;
    std::optional<std::filesystem::path> native_rbmid;
    std::optional<std::filesystem::path> native_moggsong_metadata;
    std::optional<std::filesystem::path> native_moggsong_manifest;
    std::optional<std::filesystem::path> native_songdata;
    std::optional<std::filesystem::path> native_songdata_manifest;
    std::optional<std::filesystem::path> native_rbsong;
    std::vector<std::filesystem::path> native_csv;
    std::optional<std::filesystem::path> native_mix_metadata;
    std::optional<std::filesystem::path> native_mix_manifest;
    std::optional<std::filesystem::path> native_audio_report;
    std::optional<std::filesystem::path> artwork;
    std::optional<std::filesystem::path> artwork_conversion_manifest;
    bool integrity_verified = false;
    bool native_integrity_verified = false;
    bool songdata_integrity_verified = false;
    bool rbsong_integrity_verified = false;
    bool csv_integrity_verified = false;
    bool native_mix_integrity_verified = false;
    bool audio_integrity_verified = false;
    bool artwork_integrity_verified = false;
};

[[nodiscard]] SongDirectoryFiles resolve_song_directory(const std::filesystem::path& directory);

} // namespace rb4pc::runtime
