#include "rb4pc/builder/native_dta.hpp"

#include "rb4pc/inspector/sha256.hpp"

#include <bit>
#include <charconv>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace rb4pc::builder {
namespace {

constexpr std::size_t maximum_nodes = 1'000'000;
constexpr std::size_t maximum_depth = 128;
constexpr std::size_t maximum_string_bytes = 1'048'576;

class TextParser {
public:
    explicit TextParser(std::string bytes) : bytes_(std::move(bytes)) {}

    NativeDtaDocument parse() {
        NativeDtaDocument document;
        document.roots = parse_sequence('\0', 0);
        skip_space_and_comments();
        if (position_ != bytes_.size()) throw std::runtime_error("unexpected trailing plaintext DTA data");
        return document;
    }

private:
    void skip_space_and_comments() {
        while (position_ < bytes_.size()) {
            const auto value = static_cast<unsigned char>(bytes_[position_]);
            if (value == 0xef && position_ + 2 < bytes_.size() &&
                static_cast<unsigned char>(bytes_[position_ + 1]) == 0xbb &&
                static_cast<unsigned char>(bytes_[position_ + 2]) == 0xbf) {
                position_ += 3;
            } else if (bytes_[position_] == ';') {
                while (position_ < bytes_.size() && bytes_[position_] != '\n') ++position_;
            } else if (bytes_[position_] == ' ' || bytes_[position_] == '\t' ||
                       bytes_[position_] == '\r' || bytes_[position_] == '\n') {
                ++position_;
            } else break;
        }
    }

    std::vector<NativeDtaNode> parse_sequence(char closing, std::size_t depth) {
        if (depth > maximum_depth) throw std::runtime_error("plaintext DTA nesting exceeds safety limit");
        std::vector<NativeDtaNode> nodes;
        while (true) {
            skip_space_and_comments();
            if (position_ == bytes_.size()) {
                if (closing != '\0') throw std::runtime_error("unterminated plaintext DTA container");
                break;
            }
            if (closing != '\0' && bytes_[position_] == closing) { ++position_; break; }
            if (bytes_[position_] == ')' || bytes_[position_] == '}' || bytes_[position_] == ']')
                throw std::runtime_error("mismatched plaintext DTA closing delimiter");
            nodes.push_back(parse_node(depth));
            if (++node_count_ > maximum_nodes) throw std::runtime_error("plaintext DTA node count exceeds safety limit");
        }
        return nodes;
    }

    NativeDtaNode parse_node(std::size_t depth) {
        const auto value = bytes_[position_];
        if (value == '(' || value == '{' || value == '[') {
            ++position_;
            NativeDtaNode node;
            node.type = value == '(' ? NativeDtaNodeType::array :
                        (value == '{' ? NativeDtaNodeType::command : NativeDtaNodeType::macro);
            node.children = parse_sequence(value == '(' ? ')' : (value == '{' ? '}' : ']'), depth + 1);
            return node;
        }
        if (value == '"') return parse_quoted(NativeDtaNodeType::string, '"');
        if (value == '\'') return parse_quoted(NativeDtaNodeType::symbol, '\'');

        const auto begin = position_;
        while (position_ < bytes_.size()) {
            const auto current = bytes_[position_];
            if (current == ' ' || current == '\t' || current == '\r' || current == '\n' ||
                current == ';' || current == '(' || current == ')' || current == '{' ||
                current == '}' || current == '[' || current == ']') break;
            ++position_;
        }
        if (position_ == begin) throw std::runtime_error("empty plaintext DTA token");
        const std::string token = bytes_.substr(begin, position_ - begin);
        std::int32_t integer = 0;
        const auto int_result = std::from_chars(token.data(), token.data() + token.size(), integer, 10);
        if (int_result.ec == std::errc{} && int_result.ptr == token.data() + token.size())
            { NativeDtaNode node; node.type = NativeDtaNodeType::integer; node.integer = integer; return node; }
        float floating = 0.0F;
        const auto float_result = std::from_chars(
            token.data(), token.data() + token.size(), floating, std::chars_format::general);
        if (float_result.ec == std::errc{} && float_result.ptr == token.data() + token.size() &&
            std::isfinite(floating)) {
            NativeDtaNode node; node.type = NativeDtaNodeType::floating; node.floating = floating; return node;
        }
        NativeDtaNode node;
        if (token.front() == '$') {
            if (token.size() == 1) throw std::runtime_error("empty plaintext DTA variable");
            node.type = NativeDtaNodeType::variable;
            node.text = token.substr(1);
        } else {
            node.type = NativeDtaNodeType::symbol;
            node.text = token;
        }
        return node;
    }

    NativeDtaNode parse_quoted(NativeDtaNodeType type, char quote) {
        ++position_;
        const auto begin = position_;
        while (position_ < bytes_.size() && bytes_[position_] != quote) ++position_;
        if (position_ == bytes_.size()) throw std::runtime_error("unterminated plaintext DTA quoted value");
        NativeDtaNode node; node.type = type; node.text = bytes_.substr(begin, position_ - begin); ++position_;
        if (type == NativeDtaNodeType::string) {
            std::size_t escaped = 0;
            while ((escaped = node.text.find("\\q", escaped)) != std::string::npos) {
                node.text.replace(escaped, 2, "\"");
                ++escaped;
            }
        }
        if (node.text.size() > maximum_string_bytes) throw std::runtime_error("plaintext DTA string exceeds safety limit");
        return node;
    }

    std::string bytes_;
    std::size_t position_ = 0;
    std::size_t node_count_ = 0;
};

void append_u16(std::vector<unsigned char>& bytes, std::uint16_t value) {
    bytes.push_back(static_cast<unsigned char>(value));
    bytes.push_back(static_cast<unsigned char>(value >> 8));
}
void append_u32(std::vector<unsigned char>& bytes, std::uint32_t value) {
    for (unsigned int shift = 0; shift < 32; shift += 8)
        bytes.push_back(static_cast<unsigned char>(value >> shift));
}
void append_text(std::vector<unsigned char>& bytes, std::string_view text) {
    if (text.size() > maximum_string_bytes || text.size() > std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("native DTA string exceeds safety limit");
    for (const auto value : text)
        if (static_cast<unsigned char>(value) >= 0x80)
            throw std::runtime_error("native DTA writer currently requires ASCII strings");
    append_u32(bytes, static_cast<std::uint32_t>(text.size()));
    bytes.insert(bytes.end(), text.begin(), text.end());
}
void append_container_header(std::vector<unsigned char>& bytes, std::size_t count) {
    if (count > std::numeric_limits<std::int16_t>::max())
        throw std::runtime_error("native DTA container exceeds v3 child-count limit");
    append_u32(bytes, 1);
    append_u16(bytes, static_cast<std::uint16_t>(count));
    append_u16(bytes, 1);
}
void serialize_nodes(const std::vector<NativeDtaNode>& nodes, std::vector<unsigned char>& bytes,
                     std::size_t depth, std::size_t& count) {
    if (depth > maximum_depth) throw std::runtime_error("native DTA nesting exceeds safety limit");
    for (const auto& node : nodes) {
        if (++count > maximum_nodes) throw std::runtime_error("native DTA node count exceeds safety limit");
        append_u32(bytes, static_cast<std::uint32_t>(node.type));
        switch (node.type) {
        case NativeDtaNodeType::integer: append_u32(bytes, static_cast<std::uint32_t>(node.integer)); break;
        case NativeDtaNodeType::floating: append_u32(bytes, std::bit_cast<std::uint32_t>(node.floating)); break;
        case NativeDtaNodeType::variable:
        case NativeDtaNodeType::symbol:
        case NativeDtaNodeType::string: append_text(bytes, node.text); break;
        case NativeDtaNodeType::array:
        case NativeDtaNodeType::command:
        case NativeDtaNodeType::macro:
            append_container_header(bytes, node.children.size());
            serialize_nodes(node.children, bytes, depth + 1, count);
            break;
        default: throw std::runtime_error("unsupported native DTA node type");
        }
    }
}

class BinaryReader {
public:
    explicit BinaryReader(std::vector<unsigned char> bytes) : bytes_(std::move(bytes)) {}
    std::uint8_t u8() { require(1); return bytes_[position_++]; }
    std::uint16_t u16() { require(2); const auto value = static_cast<std::uint16_t>(bytes_[position_]) |
        static_cast<std::uint16_t>(bytes_[position_ + 1] << 8); position_ += 2; return value; }
    std::uint32_t u32() {
        require(4);
        std::uint32_t value = 0;
        for (unsigned int shift = 0; shift < 32; shift += 8)
            value |= static_cast<std::uint32_t>(bytes_[position_++]) << shift;
        return value;
    }
    std::string text() { const auto size = u32(); if (size > maximum_string_bytes) throw std::runtime_error("native DTA string exceeds safety limit");
        require(size); std::string value(bytes_.begin() + static_cast<std::ptrdiff_t>(position_),
            bytes_.begin() + static_cast<std::ptrdiff_t>(position_ + size)); position_ += size; return value; }
    bool eof() const { return position_ == bytes_.size(); }
private:
    void require(std::size_t size) { if (size > bytes_.size() - position_) throw std::runtime_error("truncated native DTA"); }
    std::vector<unsigned char> bytes_; std::size_t position_ = 0;
};

std::vector<NativeDtaNode> read_nodes(BinaryReader& reader, std::size_t node_count,
                                      std::size_t depth, std::size_t& total) {
    if (depth > maximum_depth) throw std::runtime_error("native DTA nesting exceeds safety limit");
    std::vector<NativeDtaNode> nodes; nodes.reserve(node_count);
    for (std::size_t index = 0; index < node_count; ++index) {
        if (++total > maximum_nodes) throw std::runtime_error("native DTA node count exceeds safety limit");
        NativeDtaNode node; node.type = static_cast<NativeDtaNodeType>(reader.u32());
        switch (node.type) {
        case NativeDtaNodeType::integer: node.integer = static_cast<std::int32_t>(reader.u32()); break;
        case NativeDtaNodeType::floating: node.floating = std::bit_cast<float>(reader.u32());
            if (!std::isfinite(node.floating)) throw std::runtime_error("native DTA contains non-finite float"); break;
        case NativeDtaNodeType::variable:
        case NativeDtaNodeType::symbol:
        case NativeDtaNodeType::string: node.text = reader.text(); break;
        case NativeDtaNodeType::array:
        case NativeDtaNodeType::command:
        case NativeDtaNodeType::macro: {
            if (reader.u32() != 1) throw std::runtime_error("unsupported native DTA v3 container marker");
            const auto children = reader.u16();
            if (reader.u16() != 1) throw std::runtime_error("unsupported native DTA v3 container trailer");
            node.children = read_nodes(reader, children, depth + 1, total);
            break;
        }
        default: throw std::runtime_error("unsupported native DTA node type");
        }
        nodes.push_back(std::move(node));
    }
    return nodes;
}

std::size_t count_nodes(const std::vector<NativeDtaNode>& nodes) {
    std::size_t total = nodes.size();
    for (const auto& node : nodes) total += count_nodes(node.children);
    return total;
}

} // namespace

NativeDtaDocument parse_plaintext_dta(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("could not open plaintext DTA");
    return TextParser(std::string(std::istreambuf_iterator<char>(input), {})).parse();
}

std::vector<unsigned char> serialize_native_dta_v3(const NativeDtaDocument& document) {
    std::vector<unsigned char> bytes; bytes.push_back(1); append_container_header(bytes, document.roots.size());
    std::size_t count = 0; serialize_nodes(document.roots, bytes, 0, count); return bytes;
}

NativeDtaDocument parse_native_dta_v3(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("could not open native DTA");
    BinaryReader reader(std::vector<unsigned char>(std::istreambuf_iterator<char>(input), {}));
    if (reader.u8() != 1 || reader.u32() != 1) throw std::runtime_error("unsupported native DTA v3 header");
    const auto roots = reader.u16();
    if (reader.u16() != 1) throw std::runtime_error("unsupported native DTA v3 header trailer");
    std::size_t count = 0; NativeDtaDocument document{read_nodes(reader, roots, 0, count)};
    if (!reader.eof()) throw std::runtime_error("native DTA contains trailing bytes");
    return document;
}

NativeDtaWriteResult write_native_dta_v3(const std::filesystem::path& source,
                                         const std::filesystem::path& destination) {
    if (!std::filesystem::is_regular_file(source)) throw std::runtime_error("plaintext DTA source is not a file");
    if (destination.empty() || std::filesystem::exists(destination))
        throw std::runtime_error("native DTA destination is empty or already exists");
    const auto parent = destination.parent_path().empty() ? std::filesystem::current_path() : destination.parent_path();
    if (!std::filesystem::is_directory(parent)) throw std::runtime_error("native DTA destination parent does not exist");
    auto temporary = destination; temporary += ".rb4pc-part";
    auto manifest = destination; manifest += ".rb4pc-conversion.json";
    auto manifest_temporary = manifest; manifest_temporary += ".rb4pc-part";
    if (std::filesystem::exists(temporary) || std::filesystem::exists(manifest) || std::filesystem::exists(manifest_temporary))
        throw std::runtime_error("native DTA staging or manifest destination already exists");

    const auto document = parse_plaintext_dta(source);
    const auto bytes = serialize_native_dta_v3(document);
    try {
        std::ofstream output(temporary, std::ios::binary);
        output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        output.close(); if (!output) throw std::runtime_error("could not write native DTA staging file");
        if (parse_native_dta_v3(temporary) != document) throw std::runtime_error("native DTA semantic round-trip failed");
        const auto reparsed = serialize_native_dta_v3(parse_native_dta_v3(temporary));
        if (reparsed != bytes) throw std::runtime_error("native DTA byte round-trip failed");
        const auto source_hash = inspector::sha256_file(source);
        const auto destination_hash = inspector::sha256_file(temporary);
        std::ofstream report(manifest_temporary, std::ios::binary);
        report << "{\n  \"schemaVersion\": 1,\n  \"operation\": \"plaintext-dta-to-native-v3\",\n"
               << "  \"sourceSha256\": \"" << source_hash << "\",\n  \"destinationSha256\": \""
               << destination_hash << "\",\n  \"nodeCount\": " << count_nodes(document.roots)
               << ",\n  \"roundTripVerified\": true\n}\n";
        report.close(); if (!report) throw std::runtime_error("could not write native DTA manifest");
        std::filesystem::rename(temporary, destination);
        std::filesystem::rename(manifest_temporary, manifest);
        return {source, destination, manifest, count_nodes(document.roots), source_hash, destination_hash};
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        std::filesystem::remove(destination, ignored);
        std::filesystem::remove(manifest_temporary, ignored);
        std::filesystem::remove(manifest, ignored);
        throw;
    }
}

} // namespace rb4pc::builder
