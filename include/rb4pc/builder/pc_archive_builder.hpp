#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace rb4pc::builder {

struct PcArchiveVerification {
    std::size_t verified_records = 0;
    std::uint64_t verified_payload_bytes = 0;
    bool content_verified = false;
    std::vector<std::string> universal_observed_present;
    std::vector<std::string> universal_observed_missing;
    std::vector<std::string> variable_observed_present;
    std::vector<std::string> forge_custom_required_present;
    std::vector<std::string> forge_custom_required_missing;
    std::vector<std::string> forge_custom_conditional_present;
    std::vector<std::string> forge_custom_conditional_missing;
};

struct PcArchiveBuildResult {
    std::filesystem::path header;
    std::vector<std::filesystem::path> archives;
    std::size_t record_count = 0;
    std::uint64_t payload_bytes = 0;
    std::string header_sha256;
    std::vector<std::string> archive_sha256;
    PcArchiveVerification verification;
};

struct PcArchiveBuildOptions {
    std::uint32_t maximum_archive_bytes = 0xffffffffU;
    bool production_assets_only = false;
};

[[nodiscard]] PcArchiveVerification verify_pc_song_archive(
    const std::filesystem::path& song_directory,
    const std::filesystem::path& header,
    std::string_view short_name,
    PcArchiveBuildOptions options = {});

[[nodiscard]] PcArchiveBuildResult build_pc_song_archive(
    const std::filesystem::path& song_directory,
    const std::filesystem::path& output_directory,
    std::string_view short_name,
    PcArchiveBuildOptions options = {});

} // namespace rb4pc::builder
