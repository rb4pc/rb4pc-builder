#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace rb4pc::inspector {

struct NativeCsv {
    std::uint32_t version = 0;
    std::uint32_t encoding = 0;
    std::uint8_t separator = 0;
    std::vector<std::uint8_t> string_table;
    std::vector<std::uint32_t> header_offsets;
    std::vector<std::vector<std::uint32_t>> row_offsets;
    std::vector<std::string> headers;
    std::vector<std::vector<std::string>> rows;
};

[[nodiscard]] NativeCsv read_native_csv(const std::filesystem::path& path);
[[nodiscard]] std::vector<std::uint8_t> serialize_native_csv(const NativeCsv& csv);
void write_native_csv(const NativeCsv& csv, const std::filesystem::path& destination);
[[nodiscard]] std::string format_native_csv_summary_json(const NativeCsv& csv);

} // namespace rb4pc::inspector