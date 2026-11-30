#pragma once

#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace rb4pc::builder {
struct CustomSongEntry {
    std::string short_name;
    std::filesystem::path header;
    std::filesystem::path archive;
    std::size_t record_count = 0;
    bool header_valid = false;
    bool archive_present = false;
    bool archive_usable = false;
    bool ready = false;
    std::size_t midi_records = 0;
    std::size_t midi_song_records = 0;
    std::size_t rbmid_records = 0;
    std::size_t mogg_records = 0;
    std::size_t compiled_mogg_dta_records = 0;
    std::size_t moggsong_records = 0;
    std::size_t rbsong_records = 0;
    std::size_t songdata_records = 0;
    std::size_t song_metadata_records = 0;
    bool core_content_complete = false;
    std::size_t download_namespace_records = 0;
    std::map<std::string, std::size_t> extension_records;
    std::string error;
};
struct AssetFamilyPrevalence {
    std::string extension;
    std::size_t songs_present = 0;
    std::size_t total_records = 0;
    std::size_t minimum_records_per_song = 0;
    std::size_t maximum_records_per_song = 0;
    bool universal_observed = false;
};
struct CustomSongCatalog {
    std::filesystem::path installation;
    std::vector<CustomSongEntry> songs;
    std::size_t ready_songs = 0;
    std::size_t audited_songs = 0;
    std::vector<AssetFamilyPrevalence> asset_families;
};
[[nodiscard]] CustomSongCatalog scan_custom_songs(const std::filesystem::path& installation);
[[nodiscard]] std::string format_json(const CustomSongCatalog& catalog);
} // namespace rb4pc::builder
