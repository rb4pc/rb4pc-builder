#include "rb4pc/builder/pc_archive_builder.hpp"

#include "rb4pc/builder/song_layout.hpp"
#include "rb4pc/inspector/file_inspector.hpp"
#include "rb4pc/inspector/murmur_hash3.hpp"
#include "rb4pc/inspector/sha256.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>

namespace rb4pc::builder {
namespace {

constexpr std::uint32_t hdr_version = 10;
constexpr std::uint32_t path_hash_seed = 0x9520e3c4;
constexpr std::uint32_t deterministic_hdr_seed = 0x52423450;
constexpr std::uint32_t sentinel = std::numeric_limits<std::uint32_t>::max();

struct SourceRecord {
    std::filesystem::path source;
    std::string internal_path;
    std::uint64_t offset = 0;
    std::uint32_t size = 0;
    std::uint32_t previous_hash_index = sentinel;
    std::size_t archive_index = 0;
};
bool include_song_source(const std::filesystem::path& relative,
                         std::string_view short_name,
                         const PcArchiveBuildOptions options) {
    if (!options.production_assets_only) return true;
    if (relative.has_parent_path()) return false;
    const auto name = relative.filename().string();
    const auto prefix = std::string(short_name);
    static constexpr std::array<std::string_view, 2> optional_csv = {
        "gtrrhythm.csv_pc", "gtrrhythm_mutes.csv_pc"};
    if (std::find(optional_csv.begin(), optional_csv.end(), name) != optional_csv.end())
        return true;
    return name == prefix + ".mogg" ||
           name == prefix + ".mogg.dta_dta_pc" ||
           name == prefix + ".moggsong_dta_pc" ||
           name == prefix + ".rbmid_pc" ||
           name == prefix + ".rbsong" ||
           name == prefix + ".songdta_pc" ||
           name == prefix + ".png_pc";
}

int production_source_rank(const SourceRecord& record, std::string_view short_name) {
    const auto name = record.source.filename().string();
    const auto prefix = std::string(short_name);
    if (name == prefix + ".mogg.dta_dta_pc") return 0;
    if (name == prefix + ".moggsong_dta_pc") return 1;
    if (name == prefix + ".rbmid_pc") return 2;
    if (name == prefix + ".rbsong") return 3;
    if (name == prefix + ".songdta_pc") return 4;
    if (name == prefix + ".png_pc") return 5;
    if (name == prefix + ".mogg") return 6;
    if (name == "gtrrhythm.csv_pc") return 7;
    if (name == "gtrrhythm_mutes.csv_pc") return 8;
    return 9;
}
void append_u32(std::vector<unsigned char>& bytes, std::uint32_t value) {
    for (unsigned int shift = 0; shift < 32; shift += 8)
        bytes.push_back(static_cast<unsigned char>(value >> shift));
}

void append_u64(std::vector<unsigned char>& bytes, std::uint64_t value) {
    append_u32(bytes, static_cast<std::uint32_t>(value));
    append_u32(bytes, static_cast<std::uint32_t>(value >> 32));
}

void append_string(std::vector<unsigned char>& bytes, std::string_view value) {
    if (value.size() > std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("HDR string exceeds the format limit");
    append_u32(bytes, static_cast<std::uint32_t>(value.size()));
    bytes.insert(bytes.end(), value.begin(), value.end());
}

std::vector<unsigned char> encode_hdr(const std::vector<unsigned char>& plain) {
    std::vector<unsigned char> encoded;
    encoded.reserve(plain.size() + 4);
    append_u32(encoded, deterministic_hdr_seed);
    std::int64_t state = deterministic_hdr_seed;
    for (const auto value : plain) {
        const auto quotient = state / 127773;
        auto next = 16807 * (state % 127773) - 2836 * quotient;
        if (next <= 0) next += 2147483647;
        state = next;
        encoded.push_back(value ^ static_cast<unsigned char>(state & 0xff));
    }
    return encoded;
}

void copy_file(std::ofstream& output, const std::filesystem::path& source) {
    std::ifstream input(source, std::ios::binary);
    if (!input) throw std::runtime_error("could not open song payload: " + source.string());
    std::array<char, 64 * 1024> buffer{};
    while (input) {
        input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const auto count = input.gcount();
        if (count != 0) output.write(buffer.data(), count);
    }
    if (!input.eof() || !output) throw std::runtime_error("could not copy song payload into ARK");
}

} // namespace

PcArchiveVerification verify_pc_song_archive(const std::filesystem::path& song_directory,
                                              const std::filesystem::path& header,
                                              std::string_view short_name,
                                              PcArchiveBuildOptions options) {
    if (!std::filesystem::is_directory(song_directory))
        throw std::runtime_error("song verification source is not a directory");
    const auto package = custom_song_package_paths(short_name);
    if (header.filename() != package.header)
        throw std::runtime_error("PC archive verification header name does not match the song short name");

    std::map<std::string, std::filesystem::path> sources;
    const auto prefix = std::string("pc/songs_download/") + std::string(short_name) + '/';
    for (const auto& entry : std::filesystem::recursive_directory_iterator(song_directory)) {
        if (entry.is_symlink()) throw std::runtime_error("song verification source contains a symbolic link");
        if (!entry.is_regular_file()) continue;
        const auto relative_path = std::filesystem::relative(entry.path(), song_directory);
        const auto relative = relative_path.generic_string();
        if (relative.empty() || relative.starts_with("../"))
            throw std::runtime_error("song verification payload escapes the source directory");
        if (!include_song_source(relative_path, short_name, options)) continue;
        if (!sources.emplace(prefix + relative, entry.path()).second)
            throw std::runtime_error("song verification source contains a duplicate path");
    }
    if (sources.empty()) throw std::runtime_error("song verification source contains no files");

    const auto report = inspector::inspect_header_set(header);
    if (report.metadata.version != hdr_version || !report.metadata.hash_index_validated ||
        report.metadata.file_records.size() != sources.size() ||
        report.record_locations.size() != sources.size())
        throw std::runtime_error("PC archive verification structure does not match the source tree");

    PcArchiveVerification verification;
    std::set<std::string> present_extensions;
    for (std::size_t index = 0; index < report.metadata.file_records.size(); ++index) {
        const auto& record = report.metadata.file_records[index];
        const auto source = sources.find(record.path);
        if (source == sources.end() || !report.record_locations[index])
            throw std::runtime_error("PC archive verification found a missing or unexpected record");
        if (std::filesystem::file_size(source->second) != record.size)
            throw std::runtime_error("PC archive verification found a record-size mismatch");
        const auto location = *report.record_locations[index];
        std::ifstream archive(report.archives[location.archive_index].path, std::ios::binary);
        if (!archive) throw std::runtime_error("PC archive verification could not open an ARK volume");
        const auto archived_hash = inspector::sha256_range(archive, location.local_offset, record.size);
        if (archived_hash != inspector::sha256_file(source->second))
            throw std::runtime_error("PC archive verification found a payload hash mismatch");
        auto extension = std::filesystem::path(record.path).extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(), [](const unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        present_extensions.insert(extension.empty() ? "<none>" : extension);
        ++verification.verified_records;
        verification.verified_payload_bytes += record.size;
    }

    static constexpr std::array<std::string_view, 13> universal_observed = {
        ".dta_dta_pc", ".fusion_dta_pc", ".licks_pc", ".mid_pc", ".midisong_dta_pc",
        ".midisong_pc", ".mogg", ".moggsong_dta_pc", ".multifusion_pc", ".png_pc",
        ".rbmid_pc", ".rbsong", ".songdta_pc"};
    static constexpr std::array<std::string_view, 3> variable_observed = {
        ".csv_pc", ".lipsync_pc", ".wav"};
    for (const auto extension : universal_observed) {
        auto& destination = present_extensions.contains(std::string(extension))
            ? verification.universal_observed_present : verification.universal_observed_missing;
        destination.emplace_back(extension);
    }
    for (const auto extension : variable_observed)
        if (present_extensions.contains(std::string(extension)))
            verification.variable_observed_present.emplace_back(extension);

    // ForgeTool con2rbvr source commit 31208f52f6460e64bdf42893ed2157f895b0baae
    // emits these six records unconditionally and artwork only when album_art is enabled.
    static constexpr std::array<std::string_view, 6> forge_custom_required = {
        ".dta_dta_pc", ".mogg", ".moggsong_dta_pc", ".rbmid_pc", ".rbsong", ".songdta_pc"};
    static constexpr std::array<std::string_view, 1> forge_custom_conditional = {".png_pc"};
    for (const auto extension : forge_custom_required) {
        auto& destination = present_extensions.contains(std::string(extension))
            ? verification.forge_custom_required_present : verification.forge_custom_required_missing;
        destination.emplace_back(extension);
    }
    for (const auto extension : forge_custom_conditional) {
        auto& destination = present_extensions.contains(std::string(extension))
            ? verification.forge_custom_conditional_present : verification.forge_custom_conditional_missing;
        destination.emplace_back(extension);
    }
    if (options.production_assets_only && !verification.forge_custom_required_missing.empty())
        throw std::runtime_error("production PC archive is missing a Forge custom required family");
    verification.content_verified = verification.verified_records == sources.size();
    return verification;
}

PcArchiveBuildResult build_pc_song_archive(const std::filesystem::path& song_directory,
                                           const std::filesystem::path& output_directory,
                                           std::string_view short_name,
                                           PcArchiveBuildOptions options) {
    const auto package = custom_song_package_paths(short_name);
    if (options.maximum_archive_bytes == 0)
        throw std::runtime_error("maximum PC ARK size must be greater than zero");
    if (!std::filesystem::is_directory(song_directory))
        throw std::runtime_error("song source is not a directory");
    if (!std::filesystem::is_directory(output_directory))
        throw std::runtime_error("PC archive output directory does not exist");

    const auto header = output_directory / package.header;
    const auto header_temp = header.string() + ".tmp";
    if (std::filesystem::exists(header) || std::filesystem::exists(header_temp))
        throw std::runtime_error("PC archive destination already exists");

    std::vector<SourceRecord> records;
    const auto prefix = std::string("pc/songs_download/") + std::string(short_name) + '/';
    for (const auto& entry : std::filesystem::recursive_directory_iterator(song_directory)) {
        if (entry.is_symlink()) throw std::runtime_error("song source contains a symbolic link");
        if (!entry.is_regular_file()) continue;
        const auto relative = std::filesystem::relative(entry.path(), song_directory);
        const auto relative_name = relative.generic_string();
        if (relative_name.empty() || relative_name.starts_with("../"))
            throw std::runtime_error("song payload escapes the source directory");
        if (!include_song_source(relative, short_name, options)) continue;
        const auto size = entry.file_size();
        if (size > std::numeric_limits<std::uint32_t>::max())
            throw std::runtime_error("song payload exceeds the HDR record-size limit");
        records.push_back({entry.path(), prefix + relative_name, 0, static_cast<std::uint32_t>(size)});
    }
    if (records.empty()) throw std::runtime_error("song source contains no files");
    std::sort(records.begin(), records.end(), [&](const auto& left, const auto& right) {
        if (options.production_assets_only) {
            const auto left_rank = production_source_rank(left, short_name);
            const auto right_rank = production_source_rank(right, short_name);
            if (left_rank != right_rank) return left_rank < right_rank;
        }
        return left.internal_path < right.internal_path;
    });
    if (records.size() > std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("song source contains too many files");

    std::uint64_t payload_size = 0;
    std::vector<std::uint32_t> archive_sizes(1, 0);
    for (auto& record : records) {
        if (record.size > options.maximum_archive_bytes)
            throw std::runtime_error("song payload exceeds the configured PC ARK volume limit");
        if (archive_sizes.back() != 0 &&
            record.size > options.maximum_archive_bytes - archive_sizes.back())
            archive_sizes.push_back(0);
        record.archive_index = archive_sizes.size() - 1;
        record.offset = payload_size;
        payload_size += record.size;
        archive_sizes.back() += record.size;
    }

    std::vector<std::filesystem::path> archives;
    std::vector<std::filesystem::path> archive_temps;
    archives.reserve(archive_sizes.size());
    archive_temps.reserve(archive_sizes.size());
    for (std::size_t index = 0; index < archive_sizes.size(); ++index) {
        const auto name = std::string(short_name) + "_pc_" + std::to_string(index) + ".ark";
        const auto path = output_directory / name;
        const auto temporary = path.string() + ".tmp";
        if (std::filesystem::exists(path) || std::filesystem::exists(temporary))
            throw std::runtime_error("PC archive destination already exists");
        archives.push_back(path);
        archive_temps.emplace_back(temporary);
    }

    std::vector<std::uint32_t> buckets(records.size(), sentinel);
    for (std::uint32_t index = 0; index < records.size(); ++index) {
        const auto bucket = options.production_assets_only
            ? inspector::murmur_hash3_x86_32(records[index].internal_path, path_hash_seed) % records.size()
            : static_cast<std::uint32_t>(
                  inspector::murmur_hash3_x64_128(records[index].internal_path, path_hash_seed).low %
                  records.size());
        if (!options.production_assets_only)
            records[index].previous_hash_index = buckets[bucket];
        buckets[bucket] = index;
    }

    PcArchiveVerification verification;
    try {
        for (std::size_t archive_index = 0; archive_index < archive_temps.size(); ++archive_index) {
            std::ofstream ark_output(archive_temps[archive_index], std::ios::binary);
            if (!ark_output) throw std::runtime_error("could not create temporary PC ARK");
            for (const auto& record : records)
                if (record.archive_index == archive_index) copy_file(ark_output, record.source);
            ark_output.close();
            if (!ark_output || std::filesystem::file_size(archive_temps[archive_index]) != archive_sizes[archive_index])
                throw std::runtime_error("PC ARK size verification failed");
        }

        std::vector<unsigned char> plain;
        append_u32(plain, hdr_version);
        append_u32(plain, 1);
        std::array<unsigned char, 16> deterministic_guid = {
            'R','B','4','P','C','-','0','.','1','1','0','.','0',0,0,1};
        if (options.production_assets_only) {
            const auto package_hash = inspector::murmur_hash3_x64_128(short_name, path_hash_seed);
            for (unsigned int index = 0; index < 8; ++index) {
                deterministic_guid[index] = static_cast<unsigned char>(package_hash.low >> (index * 8));
                deterministic_guid[index + 8] = static_cast<unsigned char>(package_hash.high >> (index * 8));
            }
            deterministic_guid[6] = static_cast<unsigned char>((deterministic_guid[6] & 0x0fU) | 0x50U);
            deterministic_guid[8] = static_cast<unsigned char>((deterministic_guid[8] & 0x3fU) | 0x80U);
        }
        plain.insert(plain.end(), deterministic_guid.begin(), deterministic_guid.end());
        append_u32(plain, static_cast<std::uint32_t>(archives.size()));
        append_u32(plain, static_cast<std::uint32_t>(archive_sizes.size()));
        for (const auto size : archive_sizes) append_u32(plain, size);
        append_u32(plain, static_cast<std::uint32_t>(archives.size()));
        for (const auto& path : archives) append_string(plain, path.filename().generic_string());
        append_u32(plain, static_cast<std::uint32_t>(archives.size()));
        for (std::size_t index = 0; index < archives.size(); ++index) append_u32(plain, 0);
        append_u32(plain, static_cast<std::uint32_t>(records.size()));
        for (const auto& record : records) {
            append_u64(plain, record.offset);
            append_string(plain, record.internal_path);
            append_u32(plain, record.previous_hash_index);
            append_u32(plain, record.size);
        }
        append_u32(plain, static_cast<std::uint32_t>(buckets.size()));
        for (const auto head : buckets) append_u32(plain, head);

        const auto encoded = encode_hdr(plain);
        std::ofstream hdr_output(header_temp, std::ios::binary);
        if (!hdr_output) throw std::runtime_error("could not create temporary PC HDR");
        hdr_output.write(reinterpret_cast<const char*>(encoded.data()),
                         static_cast<std::streamsize>(encoded.size()));
        hdr_output.close();
        if (!hdr_output) throw std::runtime_error("could not finalize temporary PC HDR");

        const auto metadata = inspector::decode_hdr_prefix(header_temp);
        if (!metadata.hash_index_validated || metadata.archives.size() != archives.size() ||
            metadata.file_records.size() != records.size())
            throw std::runtime_error("generated PC HDR did not pass structural verification");
        for (std::size_t index = 0; index < archives.size(); ++index)
            if (metadata.archives[index].name != archives[index].filename().generic_string() ||
                metadata.archives[index].declared_size != archive_sizes[index])
                throw std::runtime_error("generated PC HDR archive table verification failed");

        for (std::size_t index = 0; index < archives.size(); ++index)
            std::filesystem::rename(archive_temps[index], archives[index]);
        std::filesystem::rename(header_temp, header);
        const auto report = inspector::inspect_header_set(header);
        if (report.archives.size() != archives.size() ||
            report.record_locations.size() != records.size() ||
            !std::all_of(report.record_locations.begin(), report.record_locations.end(),
                         [](const auto& location) { return location.has_value(); }))
            throw std::runtime_error("generated PC HDR/ARK set did not pass mount verification");
        verification = verify_pc_song_archive(song_directory, header, short_name, options);
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(header_temp, ignored);
        std::filesystem::remove(header, ignored);
        for (const auto& path : archive_temps) std::filesystem::remove(path, ignored);
        for (const auto& path : archives) std::filesystem::remove(path, ignored);
        throw;
    }

    std::vector<std::string> archive_hashes;
    archive_hashes.reserve(archives.size());
    for (const auto& archive : archives) archive_hashes.push_back(inspector::sha256_file(archive));
    return {header, archives, records.size(), payload_size,
            inspector::sha256_file(header), std::move(archive_hashes), verification};
}

} // namespace rb4pc::builder
