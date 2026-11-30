#include "rb4pc/inspector/native_csv.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace rb4pc::inspector {
namespace {

std::uint32_t take_u32(const std::vector<std::uint8_t>& bytes, std::size_t& position) {
    if (position > bytes.size() || bytes.size() - position < 4)
        throw std::runtime_error("native CSV ended while reading a 32-bit field");
    const auto value = static_cast<std::uint32_t>(bytes[position]) |
                       static_cast<std::uint32_t>(bytes[position + 1]) << 8 |
                       static_cast<std::uint32_t>(bytes[position + 2]) << 16 |
                       static_cast<std::uint32_t>(bytes[position + 3]) << 24;
    position += 4;
    return value;
}

void append_u32(std::vector<std::uint8_t>& bytes, const std::uint32_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8));
    bytes.push_back(static_cast<std::uint8_t>(value >> 16));
    bytes.push_back(static_cast<std::uint8_t>(value >> 24));
}

std::string string_at(const std::vector<std::uint8_t>& table, const std::uint32_t offset) {
    if (offset >= table.size()) throw std::runtime_error("native CSV string offset is outside the table");
    const auto begin = table.begin() + offset;
    const auto end = std::find(begin, table.end(), 0);
    if (end == table.end()) throw std::runtime_error("native CSV string is not NUL terminated");
    return {begin, end};
}

std::string escape_json(std::string_view value) {
    std::ostringstream output;
    for (const unsigned char character : value) {
        if (character == '"' || character == '\\') output << '\\' << static_cast<char>(character);
        else if (character == '\n') output << "\\n";
        else if (character == '\r') output << "\\r";
        else if (character == '\t') output << "\\t";
        else if (character < 0x20) output << "\\u00" << "0123456789abcdef"[character >> 4]
                                         << "0123456789abcdef"[character & 0x0f];
        else output << static_cast<char>(character);
    }
    return output.str();
}

void validate_model(const NativeCsv& csv) {
    if (csv.version != 1 || csv.encoding != 2 || csv.separator != ',')
        throw std::runtime_error("unsupported native CSV version, encoding, or separator");
    if (csv.string_table.size() > std::numeric_limits<std::uint32_t>::max() ||
        csv.header_offsets.size() > std::numeric_limits<std::uint32_t>::max() ||
        csv.row_offsets.size() > std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("native CSV model exceeds 32-bit limits");
    if (csv.headers.size() != csv.header_offsets.size() || csv.rows.size() != csv.row_offsets.size())
        throw std::runtime_error("native CSV decoded and offset models disagree");
    for (std::size_t index = 0; index < csv.header_offsets.size(); ++index)
        if (string_at(csv.string_table, csv.header_offsets[index]) != csv.headers[index])
            throw std::runtime_error("native CSV header text does not match its retained offset");
    for (std::size_t row = 0; row < csv.row_offsets.size(); ++row) {
        if (csv.rows[row].size() != csv.row_offsets[row].size())
            throw std::runtime_error("native CSV row text and offset counts disagree");
        if (csv.row_offsets[row].size() > std::numeric_limits<std::uint32_t>::max())
            throw std::runtime_error("native CSV row exceeds 32-bit limits");
        for (std::size_t cell = 0; cell < csv.row_offsets[row].size(); ++cell)
            if (string_at(csv.string_table, csv.row_offsets[row][cell]) != csv.rows[row][cell])
                throw std::runtime_error("native CSV cell text does not match its retained offset");
    }
}

} // namespace

NativeCsv read_native_csv(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("could not open native CSV: " + path.string());
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    std::size_t position = 0;
    NativeCsv result;
    result.version = take_u32(bytes, position);
    result.encoding = take_u32(bytes, position);
    if (result.version != 1 || result.encoding != 2)
        throw std::runtime_error("unsupported native CSV version or encoding");
    if (position >= bytes.size()) throw std::runtime_error("native CSV separator is missing");
    result.separator = bytes[position++];
    if (result.separator != ',') throw std::runtime_error("unsupported native CSV separator");

    const auto table_size = static_cast<std::size_t>(take_u32(bytes, position));
    if (table_size > bytes.size() - position) throw std::runtime_error("native CSV string table exceeds the file");
    result.string_table.assign(bytes.begin() + position, bytes.begin() + position + table_size);
    position += table_size;

    const auto header_count = static_cast<std::size_t>(take_u32(bytes, position));
    if (header_count > (bytes.size() - position) / 4) throw std::runtime_error("native CSV header count exceeds the file");
    result.header_offsets.reserve(header_count); result.headers.reserve(header_count);
    for (std::size_t index = 0; index < header_count; ++index) {
        const auto offset = take_u32(bytes, position);
        result.header_offsets.push_back(offset); result.headers.push_back(string_at(result.string_table, offset));
    }

    const auto row_count = static_cast<std::size_t>(take_u32(bytes, position));
    if (row_count > (bytes.size() - position) / 4) throw std::runtime_error("native CSV row count exceeds the file");
    result.row_offsets.reserve(row_count); result.rows.reserve(row_count);
    for (std::size_t row_index = 0; row_index < row_count; ++row_index) {
        const auto cell_count = static_cast<std::size_t>(take_u32(bytes, position));
        if (cell_count > (bytes.size() - position) / 4) throw std::runtime_error("native CSV cell count exceeds the file");
        auto& offsets = result.row_offsets.emplace_back(); auto& row = result.rows.emplace_back();
        offsets.reserve(cell_count); row.reserve(cell_count);
        for (std::size_t cell_index = 0; cell_index < cell_count; ++cell_index) {
            const auto offset = take_u32(bytes, position);
            offsets.push_back(offset); row.push_back(string_at(result.string_table, offset));
        }
    }
    if (position != bytes.size()) throw std::runtime_error("native CSV has unconsumed trailing bytes");
    validate_model(result);
    return result;
}

std::vector<std::uint8_t> serialize_native_csv(const NativeCsv& csv) {
    validate_model(csv);
    std::vector<std::uint8_t> bytes;
    append_u32(bytes, csv.version); append_u32(bytes, csv.encoding); bytes.push_back(csv.separator);
    append_u32(bytes, static_cast<std::uint32_t>(csv.string_table.size()));
    bytes.insert(bytes.end(), csv.string_table.begin(), csv.string_table.end());
    append_u32(bytes, static_cast<std::uint32_t>(csv.header_offsets.size()));
    for (const auto offset : csv.header_offsets) append_u32(bytes, offset);
    append_u32(bytes, static_cast<std::uint32_t>(csv.row_offsets.size()));
    for (const auto& row : csv.row_offsets) {
        append_u32(bytes, static_cast<std::uint32_t>(row.size()));
        for (const auto offset : row) append_u32(bytes, offset);
    }
    return bytes;
}

void write_native_csv(const NativeCsv& csv, const std::filesystem::path& destination) {
    if (std::filesystem::exists(destination)) throw std::runtime_error("native CSV destination already exists");
    const auto bytes = serialize_native_csv(csv);
    std::ofstream output(destination, std::ios::binary | std::ios::trunc);
    if (!output) throw std::runtime_error("could not create native CSV destination");
    output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!output) {
        output.close(); std::error_code ignored; std::filesystem::remove(destination, ignored);
        throw std::runtime_error("could not write native CSV destination");
    }
}

std::string format_native_csv_summary_json(const NativeCsv& csv) {
    std::size_t minimum_columns = csv.rows.empty() ? 0 : std::numeric_limits<std::size_t>::max();
    std::size_t maximum_columns = 0;
    for (const auto& row : csv.rows) { minimum_columns = std::min(minimum_columns, row.size()); maximum_columns = std::max(maximum_columns, row.size()); }
    std::ostringstream output;
    output << "{\n  \"schemaVersion\": 2,\n  \"formatVersion\": " << csv.version
           << ",\n  \"encoding\": " << csv.encoding << ",\n  \"separator\": \"" << static_cast<char>(csv.separator)
           << "\",\n  \"stringTableBytes\": " << csv.string_table.size()
           << ",\n  \"headerCount\": " << csv.headers.size() << ",\n  \"rowCount\": " << csv.rows.size()
           << ",\n  \"minimumRowColumns\": " << minimum_columns << ",\n  \"maximumRowColumns\": " << maximum_columns << ",\n  \"losslessModel\": true,\n  \"headers\": [";
    for (std::size_t index = 0; index < csv.headers.size(); ++index)
        output << (index == 0 ? "" : ", ") << '"' << escape_json(csv.headers[index]) << '"';
    output << "]\n}\n";
    return output.str();
}

} // namespace rb4pc::inspector