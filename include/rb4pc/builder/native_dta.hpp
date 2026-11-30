#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace rb4pc::builder {

enum class NativeDtaNodeType : std::uint32_t {
    integer = 0x00,
    floating = 0x01,
    variable = 0x02,
    symbol = 0x05,
    array = 0x10,
    command = 0x11,
    string = 0x12,
    macro = 0x13,
};

struct NativeDtaNode {
    NativeDtaNodeType type = NativeDtaNodeType::symbol;
    std::int32_t integer = 0;
    float floating = 0.0F;
    std::string text;
    std::vector<NativeDtaNode> children;
    bool operator==(const NativeDtaNode&) const = default;
};

struct NativeDtaDocument {
    std::vector<NativeDtaNode> roots;
    bool operator==(const NativeDtaDocument&) const = default;
};

struct NativeDtaWriteResult {
    std::filesystem::path source;
    std::filesystem::path destination;
    std::filesystem::path manifest;
    std::size_t node_count = 0;
    std::string source_sha256;
    std::string destination_sha256;
};

[[nodiscard]] NativeDtaDocument parse_plaintext_dta(const std::filesystem::path& path);
[[nodiscard]] NativeDtaDocument parse_native_dta_v3(const std::filesystem::path& path);
[[nodiscard]] std::vector<unsigned char> serialize_native_dta_v3(const NativeDtaDocument& document);
[[nodiscard]] NativeDtaWriteResult write_native_dta_v3(
    const std::filesystem::path& source,
    const std::filesystem::path& destination);

} // namespace rb4pc::builder
