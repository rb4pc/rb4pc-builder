#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "rb4pc/runtime/midi_parser.hpp"

namespace rb4pc::inspector {

struct NativeRbsongHeader {
    std::uint32_t resource_version = 0;
    std::vector<std::string> inline_layer_names;
    std::optional<std::uint32_t> version_15_field;
    std::optional<std::uint32_t> version_16_field;
    std::uint32_t entity_version = 0;
    std::uint64_t entity_offset = 0;
};

struct NativeRbsongSymbolKey {
    float frame = 0.0F;
    std::string value;
};

struct NativeRbsongTypeDescription {
    std::int32_t code = 0;
    std::string name;
    std::optional<std::int64_t> struct_reference_count;
    std::vector<std::string> child_names;
    std::vector<NativeRbsongTypeDescription> children;
};

struct NativeRbsongValue {
    std::int32_t type_code = 0;
    std::string kind;
    std::vector<std::int64_t> signed_fields;
    std::vector<std::uint64_t> unsigned_fields;
    std::vector<std::uint32_t> float_bits;
    std::vector<std::string> strings;
    std::vector<NativeRbsongValue> children;
};

struct NativeRbsongPropertySummary {
    std::string name;
    std::string type;
    NativeRbsongTypeDescription type_descriptor;
    std::vector<std::uint8_t> encoded_value;
    NativeRbsongValue typed_value;
    std::string value_json;
    std::vector<NativeRbsongSymbolKey> symbol_keys;
    std::optional<std::string> driven_class_name;
    std::optional<std::string> driven_property_name;
};

struct NativeRbsongComponentSummary {
    std::string name;
    std::string secondary_name;
    std::int32_t revision = 0;
    std::int64_t unknown = 0;
    std::vector<NativeRbsongPropertySummary> properties;
};

struct NativeRbsongObjectSummary {
    bool sentinel = false;
    std::int32_t packed_id = -1;
    std::int16_t layer = 0;
    std::int32_t index = 0;
    std::int32_t revision = 0;
    std::string name;
    std::uint32_t source_ordinal = 0;
    std::vector<std::int32_t> tombstone_payload;
    std::vector<NativeRbsongComponentSummary> components;
};

struct NativeRbsongLayerSummary {
    std::int32_t version = 0;
    std::optional<std::int32_t> version_23_field;
    std::int32_t file_slot_index = 0;
    std::int16_t total_object_layers = 0;
    std::int32_t inline_marker = 0;
    std::vector<std::int32_t> inline_marker_fields;
    std::vector<NativeRbsongObjectSummary> source_records;
    std::vector<NativeRbsongObjectSummary> objects;
};

struct NativeRbsongInlineResourceSummary {
    std::string type;
    std::string path;
    NativeRbsongHeader header;
    std::vector<NativeRbsongLayerSummary> layers;
    std::vector<std::vector<NativeRbsongInlineResourceSummary>> inline_resources;
};

struct NativeRbsongVenueTrackSummary {
    std::string class_name;
    std::string property_name;
    std::size_t key_count = 0;
    float first_frame = 0.0F;
    float last_frame = 0.0F;
    bool frames_monotonic = true;
    std::vector<std::string> distinct_values;
    std::vector<NativeRbsongSymbolKey> symbol_keys;
};

struct NativeRbsongVenueTimingTrackSummary {
    std::string property_name;
    std::size_t key_count = 0;
    std::size_t quantized_key_count = 0;
    std::size_t outside_midi_timeline_count = 0;
    std::size_t before_midi_start_count = 0;
    std::size_t after_midi_end_count = 0;
    std::size_t midi_event_tick_match_count = 0;
    std::size_t midi_text_tick_match_count = 0;
    std::int64_t first_tick = 0;
    std::int64_t last_tick = 0;
    double maximum_tick_residual = 0.0;
    double first_seconds = 0.0;
    double last_seconds = 0.0;
};

struct NativeRbsongVenueTimingSummary {
    std::uint16_t midi_division = 0;
    std::uint64_t midi_end_tick = 0;
    std::size_t key_count = 0;
    std::size_t quantized_key_count = 0;
    std::size_t outside_midi_timeline_count = 0;
    std::size_t before_midi_start_count = 0;
    std::size_t after_midi_end_count = 0;
    std::size_t midi_event_tick_match_count = 0;
    std::size_t midi_text_tick_match_count = 0;
    double maximum_tick_residual = 0.0;
    std::vector<NativeRbsongVenueTimingTrackSummary> tracks;
};

struct NativeRbsongDiagnostic {
    std::uintmax_t file_size = 0;
    std::optional<NativeRbsongHeader> header;
    bool strict_valid = false;
    std::string failure_category;
    std::string failure_message;
    std::optional<std::uint64_t> failure_offset;
    std::optional<std::uint64_t> declared_value;
    std::optional<std::uint64_t> remaining_after_field;
};

struct NativeRbsongTreeSummary {
    NativeRbsongHeader header;
    std::vector<NativeRbsongLayerSummary> layers;
    std::vector<std::vector<NativeRbsongInlineResourceSummary>> inline_resources;
};

[[nodiscard]] NativeRbsongHeader read_native_rbsong_header(const std::filesystem::path& path);
[[nodiscard]] NativeRbsongTreeSummary read_native_rbsong_tree(const std::filesystem::path& path);
[[nodiscard]] std::vector<std::uint8_t> serialize_native_rbsong_tree(const NativeRbsongTreeSummary& tree);
void synchronize_native_rbsong_property_value(NativeRbsongPropertySummary& property);
void write_native_rbsong_tree(const NativeRbsongTreeSummary& tree, const std::filesystem::path& destination);
[[nodiscard]] NativeRbsongDiagnostic diagnose_native_rbsong(const std::filesystem::path& path);
[[nodiscard]] std::string format_native_rbsong_diagnostic_json(const NativeRbsongDiagnostic& diagnostic);
[[nodiscard]] std::string format_native_rbsong_header_json(const NativeRbsongHeader& header);
[[nodiscard]] std::string format_native_rbsong_tree_json(const NativeRbsongTreeSummary& tree);
[[nodiscard]] std::string format_native_rbsong_census_json(const NativeRbsongTreeSummary& tree);
[[nodiscard]] std::string format_native_rbsong_writer_readiness_json(const NativeRbsongTreeSummary& tree);
[[nodiscard]] std::string format_native_rbsong_investigation_audit_json(const NativeRbsongTreeSummary& tree);
[[nodiscard]] std::vector<NativeRbsongVenueTrackSummary> summarize_native_rbsong_venue(const NativeRbsongTreeSummary& tree);
[[nodiscard]] std::string format_native_rbsong_venue_json(const NativeRbsongTreeSummary& tree);
[[nodiscard]] NativeRbsongVenueTimingSummary correlate_native_rbsong_venue_timing(
    const NativeRbsongTreeSummary& tree, const runtime::MidiFileSummary& midi);
[[nodiscard]] std::string format_native_rbsong_venue_timing_json(
    const NativeRbsongTreeSummary& tree, const runtime::MidiFileSummary& midi);

} // namespace rb4pc::inspector
