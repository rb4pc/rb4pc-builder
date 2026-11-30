#include "rb4pc/builder/install_plan.hpp"

#include "rb4pc/inspector/sha256.hpp"
#include "rb4pc/inspector/file_inspector.hpp"

#include <algorithm>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace rb4pc::builder {
namespace {
std::string escape_json(const std::string& value) {
    std::string output;
    for (const char character : value) {
        if (character == '"' || character == '\\') output += '\\';
        output += character;
    }
    return output;
}
} // namespace

InstallPlan create_install_plan(const CustomSongCatalog& catalog,
                                const std::filesystem::path& target) {
    if (target.empty()) throw std::runtime_error("install-plan target is empty");
    InstallPlan plan;
    plan.target = target;
    std::set<std::filesystem::path> destinations;
    for (const auto& song : catalog.songs) {
        if (!song.ready || !song.core_content_complete) continue;
        for (const auto& source : {song.header, song.archive}) {
            if (!std::filesystem::is_regular_file(source))
                throw std::runtime_error("install-plan source is not a regular file");
            InstallOperation operation;
            operation.source = source;
            operation.destination = target / source.filename();
            operation.size = std::filesystem::file_size(source);
            operation.sha256 = inspector::sha256_file(source);
            operation.collision = std::filesystem::exists(operation.destination) ||
                                  !destinations.insert(operation.destination).second;
            if (operation.collision) ++plan.collisions;
            plan.total_bytes += operation.size;
            plan.operations.push_back(std::move(operation));
        }
    }
    return plan;
}

SongInstallResult install_song_packages(const CustomSongCatalog& catalog,
                                        const std::filesystem::path& target) {
    if (!std::filesystem::is_directory(target))
        throw std::runtime_error("song install target is not a directory");
    const auto plan = create_install_plan(catalog, target);
    if (plan.operations.empty()) throw std::runtime_error("song install plan has no ready packages");
    if (plan.collisions != 0)
        throw std::runtime_error("song install refuses to overwrite existing destinations");

    const auto staging = target / ".rb4pc-song-install-part";
    if (std::filesystem::exists(staging))
        throw std::runtime_error("song install staging destination already exists");

    SongInstallResult result;
    result.target = target;
    std::vector<std::filesystem::path> published;
    std::filesystem::create_directory(staging);
    try {
        for (const auto& operation : plan.operations) {
            const auto staged = staging / operation.destination.filename();
            std::filesystem::copy_file(operation.source, staged);
            if (std::filesystem::file_size(staged) != operation.size ||
                inspector::sha256_file(staged) != operation.sha256)
                throw std::runtime_error("staged song package does not match its source");
        }
        for (const auto& operation : plan.operations) {
            const auto staged = staging / operation.destination.filename();
            if (std::filesystem::exists(operation.destination))
                throw std::runtime_error("song install destination changed after preflight");
            std::filesystem::rename(staged, operation.destination);
            published.push_back(operation.destination);
        }
        std::filesystem::remove(staging);

        const auto installed_catalog = scan_custom_songs(target);
        std::set<std::string> expected_songs;
        for (const auto& song : catalog.songs)
            if (song.ready && song.core_content_complete) expected_songs.insert(song.short_name);
        for (const auto& song : installed_catalog.songs)
            if (expected_songs.contains(song.short_name) && song.ready && song.core_content_complete)
                ++result.verified_songs;
        if (result.verified_songs != expected_songs.size())
            throw std::runtime_error("installed HDR/ARK packages failed post-install remount validation");
        for (const auto& short_name : expected_songs) {
            const auto report = inspector::inspect_header_set(target / (short_name + "_pc.hdr"));
            if (!report.metadata.hash_index_validated || report.archives.empty() ||
                report.record_locations.size() != report.metadata.file_records.size() ||
                !std::all_of(report.record_locations.begin(), report.record_locations.end(),
                             [](const auto& location) { return location.has_value(); }))
                throw std::runtime_error("installed HDR/ARK package failed bounded record remount validation");
        }

        for (std::size_t index = 0; index < plan.operations.size(); ++index) {
            const auto& operation = plan.operations[index];
            if (!std::filesystem::is_regular_file(operation.destination) ||
                std::filesystem::file_size(operation.destination) != operation.size ||
                inspector::sha256_file(operation.destination) != operation.sha256)
                throw std::runtime_error("installed song package failed post-install hash validation");
            result.installed_files.push_back(operation.destination);
            result.installed_sha256.push_back(operation.sha256);
            result.installed_bytes += operation.size;
        }
        result.post_install_verified = true;
    } catch (...) {
        std::error_code ignored;
        for (const auto& path : published) std::filesystem::remove(path, ignored);
        std::filesystem::remove_all(staging, ignored);
        throw;
    }
    return result;
}

std::string format_json(const InstallPlan& plan) {
    std::ostringstream out;
    out << "{\n  \"schemaVersion\": 2,\n  \"target\": \"" << escape_json(plan.target.string())
        << "\",\n  \"operationCount\": " << plan.operations.size()
        << ",\n  \"collisionCount\": " << plan.collisions
        << ",\n  \"totalBytes\": " << plan.total_bytes << ",\n  \"operations\": [";
    for (std::size_t index = 0; index < plan.operations.size(); ++index) {
        const auto& operation = plan.operations[index];
        out << (index ? ",\n" : "\n") << "    {\"source\": \""
            << escape_json(operation.source.string()) << "\", \"destination\": \""
            << escape_json(operation.destination.string()) << "\", \"size\": " << operation.size
            << ", \"sha256\": \"" << operation.sha256 << "\", \"collision\": "
            << (operation.collision ? "true" : "false") << '}';
    }
    if (!plan.operations.empty()) out << '\n';
    out << "  ]\n}\n";
    return out.str();
}

} // namespace rb4pc::builder