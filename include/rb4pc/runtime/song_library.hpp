#pragma once

#include "rb4pc/runtime/song_directory.hpp"

#include <array>
#include <filesystem>
#include <string>
#include <vector>

namespace rb4pc::runtime {

struct SongLibraryEntry {
    std::string short_name;
    std::filesystem::path directory;
    bool valid = false;
    std::string error;
    SongDirectoryFiles files;
    std::string title;
    std::string artist;
    bool has_guitar = false;
    bool has_bass = false;
    std::array<bool, 4> guitar_difficulties{};
    std::array<bool, 4> bass_difficulties{};
    std::string chart_error;
    bool has_drums = false;
    std::array<bool, 4> drum_difficulties{};
    bool has_vocals = false;
};

struct SongLibrary {
    std::filesystem::path root;
    std::vector<SongLibraryEntry> entries;
    std::size_t valid_entries = 0;
};

[[nodiscard]] SongLibrary scan_song_library(const std::filesystem::path& root);

} // namespace rb4pc::runtime
