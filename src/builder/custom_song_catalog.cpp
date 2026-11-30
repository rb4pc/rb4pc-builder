#include "rb4pc/builder/custom_song_catalog.hpp"
#include "rb4pc/builder/song_layout.hpp"
#include "rb4pc/inspector/hdr_decoder.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>

namespace rb4pc::builder {
namespace {
bool ends_with(const std::string& value, const std::string& suffix) { return value.size() >= suffix.size() && value.ends_with(suffix); }
std::string escape_json(const std::string& value) {
    std::string out; for (const char c : value) { if (c == '"' || c == '\\') out += '\\'; out += c; } return out;
}
std::string record_extension(const std::string& path) {
    auto extension = std::filesystem::path(path).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](const unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return extension.empty() ? "<none>" : extension;
}
}
CustomSongCatalog scan_custom_songs(const std::filesystem::path& installation) {
    if (!std::filesystem::is_directory(installation)) throw std::runtime_error("custom-song installation is not a directory");
    CustomSongCatalog catalog; catalog.installation = installation;
    for (const auto& item : std::filesystem::directory_iterator(installation)) {
        if (!item.is_regular_file()) continue;
        const auto name = item.path().filename().string();
        if (!ends_with(name, "_pc.hdr") || name == "main_pc.hdr") continue;
        CustomSongEntry entry; entry.short_name = name.substr(0, name.size() - 7); entry.header = item.path();
        try {
            const auto paths = custom_song_package_paths(entry.short_name);
            entry.archive = installation / paths.archive;
            const auto metadata = inspector::decode_hdr_prefix(entry.header);
            entry.record_count = metadata.file_records.size();
            for (const auto& record : metadata.file_records) {
                ++entry.extension_records[record_extension(record.path)];
                if (record.path.find("/songs_download/") != std::string::npos) ++entry.download_namespace_records;
                if (record.path.ends_with(".mid_pc")) ++entry.midi_records;
                else if (record.path.ends_with(".midisong_pc")) ++entry.midi_song_records;
                else if (record.path.ends_with(".rbmid_pc")) ++entry.rbmid_records;
                else if (record.path.ends_with(".mogg")) ++entry.mogg_records;
                else if (record.path.ends_with(".dta_dta_pc")) ++entry.compiled_mogg_dta_records;
                else if (record.path.ends_with(".moggsong_dta_pc")) {
                    ++entry.moggsong_records;
                    ++entry.song_metadata_records;
                } else if (record.path.ends_with(".songdta_pc")) {
                    ++entry.songdata_records;
                    ++entry.song_metadata_records;
                } else if (record.path.ends_with(".rbsong")) ++entry.rbsong_records;
            }
            entry.core_content_complete = entry.compiled_mogg_dta_records == 1 &&
                                          entry.mogg_records == 1 && entry.moggsong_records == 1 &&
                                          entry.rbmid_records == 1 && entry.rbsong_records == 1 &&
                                          entry.songdata_records == 1;
            entry.header_valid = metadata.version == 10 && metadata.hash_index_validated &&
                                 metadata.archives.size() == 1 && metadata.archives[0].name == paths.archive.generic_string();
            entry.archive_present = std::filesystem::is_regular_file(entry.archive);
            entry.archive_usable = entry.archive_present && !metadata.archives.empty() &&
                std::filesystem::file_size(entry.archive) >= metadata.archives[0].declared_size;
            entry.ready = entry.header_valid && entry.archive_usable;
        } catch (const std::exception& error) { entry.error = error.what(); }
        if (entry.ready) ++catalog.ready_songs;
        catalog.songs.push_back(std::move(entry));
    }
    std::sort(catalog.songs.begin(), catalog.songs.end(), [](const auto& a, const auto& b) { return a.short_name < b.short_name; });

    catalog.audited_songs = catalog.ready_songs;
    std::set<std::string> extensions;
    for (const auto& song : catalog.songs) if (song.ready)
        for (const auto& [extension, count] : song.extension_records) if (count != 0) extensions.insert(extension);
    for (const auto& extension : extensions) {
        AssetFamilyPrevalence family; family.extension = extension;
        family.minimum_records_per_song = std::numeric_limits<std::size_t>::max();
        for (const auto& song : catalog.songs) {
            if (!song.ready) continue;
            const auto found = song.extension_records.find(extension);
            const auto count = found == song.extension_records.end() ? 0U : found->second;
            family.total_records += count;
            if (count != 0) ++family.songs_present;
            family.minimum_records_per_song = std::min(family.minimum_records_per_song, count);
            family.maximum_records_per_song = std::max(family.maximum_records_per_song, count);
        }
        if (catalog.audited_songs == 0) family.minimum_records_per_song = 0;
        family.universal_observed = catalog.audited_songs != 0 && family.songs_present == catalog.audited_songs;
        catalog.asset_families.push_back(std::move(family));
    }
    return catalog;
}

std::string format_json(const CustomSongCatalog& catalog) {
    std::ostringstream out; out << "{\n  \"schemaVersion\": 2,\n  \"installation\": \""
        << escape_json(catalog.installation.string()) << "\",\n  \"songCount\": " << catalog.songs.size()
        << ",\n  \"readySongCount\": " << catalog.ready_songs
        << ",\n  \"assetCompletenessAudit\": {\n    \"population\": \"ready-packages\",\n    \"auditedSongCount\": "
        << catalog.audited_songs << ",\n    \"classificationNote\": \"universal-observed is corpus evidence, not a native-format requirement\",\n    \"families\": [";
    for (std::size_t i = 0; i < catalog.asset_families.size(); ++i) {
        const auto& family = catalog.asset_families[i];
        out << (i ? ",\n" : "\n") << "      {\"extension\": \"" << escape_json(family.extension)
            << "\", \"songsPresent\": " << family.songs_present << ", \"totalRecords\": " << family.total_records
            << ", \"minimumPerSong\": " << family.minimum_records_per_song
            << ", \"maximumPerSong\": " << family.maximum_records_per_song
            << ", \"classification\": \"" << (family.universal_observed ? "universal-observed" : "variable-observed") << "\"}";
    }
    if (!catalog.asset_families.empty()) out << '\n';
    out << "    ]\n  },\n  \"songs\": [";
    for (std::size_t i = 0; i < catalog.songs.size(); ++i) {
        const auto& s = catalog.songs[i]; out << (i ? ",\n" : "\n") << "    {\"shortName\": \""
            << escape_json(s.short_name) << "\", \"header\": \"" << escape_json(s.header.filename().string())
            << "\", \"archive\": \"" << escape_json(s.archive.filename().string()) << "\", \"records\": "
            << s.record_count << ", \"ready\": " << (s.ready ? "true" : "false")
            << ", \"content\": {\"mid\": " << s.midi_records
            << ", \"midiSong\": " << s.midi_song_records << ", \"rbmid\": " << s.rbmid_records
            << ", \"mogg\": " << s.mogg_records << ", \"compiledMoggDta\": " << s.compiled_mogg_dta_records
            << ", \"moggsong\": " << s.moggsong_records << ", \"rbsong\": " << s.rbsong_records
            << ", \"songdata\": " << s.songdata_records << ", \"songMetadata\": " << s.song_metadata_records
            << ", \"downloadNamespaceRecords\": " << s.download_namespace_records
            << ", \"coreComplete\": " << (s.core_content_complete ? "true" : "false")
            << ", \"extensionRecords\": {";
        std::size_t extension_index = 0;
        for (const auto& [extension, count] : s.extension_records) {
            if (extension_index++) out << ", ";
            out << '\"' << escape_json(extension) << "\": " << count;
        }
        out << "}}";
        if (!s.error.empty()) out << ", \"error\": \"" << escape_json(s.error) << "\"";
        out << '}';
    }
    if (!catalog.songs.empty()) out << '\n';
    out << "  ]\n}\n";
    return out.str();
}
} // namespace rb4pc::builder
