#pragma once

#include "rb4pc/builder/custom_song_catalog.hpp"

#include <string>
#include <vector>

namespace rb4pc::builder {

struct InstallOperation {
    std::filesystem::path source;
    std::filesystem::path destination;
    std::uintmax_t size = 0;
    std::string sha256;
    bool collision = false;
};

struct InstallPlan {
    std::filesystem::path target;
    std::vector<InstallOperation> operations;
    std::size_t collisions = 0;
    std::uintmax_t total_bytes = 0;
};

struct SongInstallResult {
    std::filesystem::path target;
    std::vector<std::filesystem::path> installed_files;
    std::vector<std::string> installed_sha256;
    std::uintmax_t installed_bytes = 0;
    std::size_t verified_songs = 0;
    bool post_install_verified = false;
};

[[nodiscard]] InstallPlan create_install_plan(
    const CustomSongCatalog& catalog, const std::filesystem::path& target);
[[nodiscard]] SongInstallResult install_song_packages(
    const CustomSongCatalog& catalog, const std::filesystem::path& target);
[[nodiscard]] std::string format_json(const InstallPlan& plan);

} // namespace rb4pc::builder