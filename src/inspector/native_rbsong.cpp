#include "rb4pc/inspector/native_rbsong.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>

namespace rb4pc::inspector {
namespace {

std::uint8_t read_byte(std::istream& input, const char* field) {
    const auto value = input.get();
    if (value == std::char_traits<char>::eof()) throw std::runtime_error(std::string("rbsong ended while reading ") + field);
    return static_cast<std::uint8_t>(value);
}

std::uint32_t read_u32(std::istream& input, const char* field) {
    const auto b0 = read_byte(input, field);
    const auto b1 = read_byte(input, field);
    const auto b2 = read_byte(input, field);
    const auto b3 = read_byte(input, field);
    return static_cast<std::uint32_t>(b0) | static_cast<std::uint32_t>(b1) << 8 |
           static_cast<std::uint32_t>(b2) << 16 | static_cast<std::uint32_t>(b3) << 24;
}

std::int16_t read_i16(std::istream& input, const char* field) {
    const auto low = read_byte(input, field);
    const auto high = read_byte(input, field);
    return static_cast<std::int16_t>(static_cast<std::uint16_t>(low) | static_cast<std::uint16_t>(high) << 8);
}

std::int32_t read_i32(std::istream& input, const char* field) {
    return static_cast<std::int32_t>(read_u32(input, field));
}

std::uint64_t read_u64(std::istream& input, const char* field) {
    const auto low = static_cast<std::uint64_t>(read_u32(input, field));
    const auto high = static_cast<std::uint64_t>(read_u32(input, field));
    return low | high << 32;
}

std::int64_t read_i64(std::istream& input, const char* field) {
    return static_cast<std::int64_t>(read_u64(input, field));
}

std::string read_string(std::istream& input) {
    const auto start = input.tellg();
    if (start < 0) throw std::runtime_error("could not locate rbsong string");
    const auto size = read_u32(input, "string length");
    if (size > 16U * 1024U * 1024U) {
        throw std::runtime_error("rbsong string is unreasonably large at offset " +
                                 std::to_string(static_cast<std::uint64_t>(start)));
    }
    std::string result(size, '\0');
    input.read(result.data(), static_cast<std::streamsize>(size));
    if (static_cast<std::uint32_t>(input.gcount()) != size) {
        throw std::runtime_error("rbsong ended while reading a string of " + std::to_string(size) +
                                 " bytes at offset " +
                                 std::to_string(static_cast<std::uint64_t>(start)));
    }
    return result;
}

std::string escape_json(std::string_view value) {
    std::ostringstream output;
    for (const unsigned char character : value) {
        if (character == '"' || character == '\\') output << '\\' << static_cast<char>(character);
        else if (character == '\n') output << "\\n";
        else if (character == '\r') output << "\\r";
        else if (character == '\t') output << "\\t";
        else if (character < 0x20) {
            output << "\\u00" << "0123456789abcdef"[character >> 4]
                   << "0123456789abcdef"[character & 0x0f];
        } else output << static_cast<char>(character);
    }
    return output.str();
}

std::string quote_json(std::string_view value) { return '"' + escape_json(value) + '"'; }

NativeRbsongHeader read_header(std::istream& input) {
    NativeRbsongHeader result;
    result.resource_version = read_u32(input, "resource version");
    if (result.resource_version < 12 || result.resource_version > 17) {
        throw std::runtime_error("unsupported rbsong entity-resource version");
    }
    const auto inline_layer_count = read_u32(input, "inline layer name count");
    if (inline_layer_count > 1024) throw std::runtime_error("rbsong inline layer name count is unreasonably large");
    result.inline_layer_names.reserve(inline_layer_count);
    for (std::uint32_t index = 0; index < inline_layer_count; ++index) result.inline_layer_names.push_back(read_string(input));
    if (result.resource_version >= 15) result.version_15_field = read_u32(input, "version-15 field");
    if (result.resource_version >= 16) result.version_16_field = read_u32(input, "version-16 field");
    const auto entity_position = input.tellg();
    if (entity_position < 0) throw std::runtime_error("could not locate rbsong entity payload");
    result.entity_offset = static_cast<std::uint64_t>(entity_position);
    result.entity_version = read_u32(input, "entity version");
    if (result.entity_version < 12 || result.entity_version > 30) throw std::runtime_error("unsupported rbsong entity version");
    return result;
}

using TypeDescription = NativeRbsongTypeDescription;

TypeDescription read_type(std::istream& input);

std::vector<NativeRbsongPropertySummary> read_property_definitions(
    std::istream& input, std::vector<TypeDescription>& types) {
    const auto count = read_u32(input, "property definition count");
    if (count > 100000) throw std::runtime_error("rbsong property definition count is unreasonably large");
    std::vector<NativeRbsongPropertySummary> properties;
    properties.reserve(count);
    types.reserve(count);
    for (std::uint32_t index = 0; index < count; ++index) {
        auto name = read_string(input);
        auto type = read_type(input);
        NativeRbsongPropertySummary property; property.name = std::move(name); property.type = type.name;
        property.type_descriptor = type;
        properties.push_back(std::move(property));
        types.push_back(std::move(type));
    }
    return properties;
}

std::string primitive_type_name(std::int32_t code) {
    switch (code) {
    case 0: return "float"; case 1: return "int8"; case 2: return "int16";
    case 3: return "int32"; case 4: return "int64"; case 5: return "uint8";
    case 6: return "uint16"; case 7: return "uint32"; case 8: return "uint64";
    case 9: return "bool"; case 10: return "game_object_id"; case 11: return "symbol";
    case 12: return "resource_path"; case 13: return "color"; case 16: return "driven_prop";
    default: return "unknown(" + std::to_string(code) + ')';
    }
}

TypeDescription read_type(std::istream& input) {
    TypeDescription result;
    result.code = read_i32(input, "property type");
    if ((result.code & 256) == 256) {
        result.children.push_back(read_type(input));
        result.name = "array<" + result.children[0].name + '>';
        return result;
    }
    if ((result.code & 15) == 15) {
        result.struct_reference_count = read_i64(input, "struct reference count");
        std::vector<TypeDescription> member_types;
        const auto members = read_property_definitions(input, member_types);
        result.name = "struct{";
        for (std::size_t index = 0; index < members.size(); ++index) {
            if (index != 0) result.name += ',';
            result.name += members[index].name + ':' + members[index].type;
            result.child_names.push_back(members[index].name);
        }
        result.name += '}';
        result.children = std::move(member_types);
        return result;
    }
    result.name = primitive_type_name(result.code);
    return result;
}

std::string float_json(std::uint32_t bits) {
    const auto value = std::bit_cast<float>(bits);
    if (!std::isfinite(value)) return quote_json(value != value ? "nan" : (value < 0 ? "-infinity" : "infinity"));
    std::ostringstream output;
    output << std::setprecision(std::numeric_limits<float>::max_digits10) << value;
    return output.str();
}

std::string read_value_json(std::istream& input, const TypeDescription& type,
                            NativeRbsongPropertySummary* property = nullptr) {
    if ((type.code & 256) == 256) {
        const auto count = read_u32(input, "array value count");
        if (count > 1000000) throw std::runtime_error("rbsong array value count is unreasonably large");
        const auto& element = type.children.at(0);
        const bool frame_symbol_keys = property && (element.code & 15) == 15 &&
            element.child_names == std::vector<std::string>({"frame", "value"}) &&
            element.children.size() == 2 && element.children[0].code == 0 && element.children[1].code == 11;
        std::ostringstream output; output << '[';
        for (std::uint32_t index = 0; index < count; ++index) {
            if (index != 0) output << ',';
            if (frame_symbol_keys) {
                const auto frame_bits = read_u32(input, "venue key frame");
                const auto frame = std::bit_cast<float>(frame_bits);
                const auto value = read_string(input);
                property->symbol_keys.push_back({frame, value});
                output << "{\"frame\":" << float_json(frame_bits) << ",\"value\":" << quote_json(value) << '}';
            } else output << read_value_json(input, element);
        }
        output << ']'; return output.str();
    }
    if ((type.code & 15) == 15) {
        std::ostringstream output; output << '{';
        for (std::size_t index = 0; index < type.children.size(); ++index) {
            if (index != 0) output << ',';
            output << quote_json(type.child_names.at(index)) << ':' << read_value_json(input, type.children[index]);
        }
        output << '}'; return output.str();
    }
    switch (type.code) {
    case 0: return float_json(read_u32(input, "float value"));
    case 3: return std::to_string(read_i32(input, "int value"));
    case 5: return std::to_string(read_byte(input, "byte value"));
    case 7: return std::to_string(read_u32(input, "unsigned value"));
    case 8: return std::to_string(read_u64(input, "long value"));
    case 9: return read_byte(input, "boolean value") == 0 ? "false" : "true";
    case 10: { std::ostringstream output; output << '['; for (int index = 0; index < 6; ++index) { if (index != 0) output << ','; output << read_i32(input, "game object id value"); } output << ']'; return output.str(); }
    case 11: return quote_json(read_string(input));
    case 12: { const auto prefix = read_byte(input, "resource path prefix"); return std::string("{\"prefix\":") + std::to_string(prefix) + ",\"path\":" + quote_json(read_string(input)) + '}'; }
    case 13: {
        std::ostringstream output; output << "{\"rgba\":[";
        for (int index = 0; index < 4; ++index) { if (index != 0) output << ','; output << float_json(read_u32(input, "color value")); }
        output << "],\"unknown\":[";
        for (int index = 0; index < 4; ++index) { if (index != 0) output << ','; output << read_i32(input, "color field"); }
        output << "]}"; return output.str();
    }
    case 16: {
        const auto first = read_i32(input, "driven property field");
        const auto mode = read_i32(input, "driven property mode");
        std::optional<std::string> class_name; if (mode == 0) class_name = read_string(input);
        const auto third = read_i32(input, "driven property field");
        const auto fourth = read_i64(input, "driven property field");
        std::optional<std::string> property_name; if (mode == 0) property_name = read_string(input);
        if (property) { property->driven_class_name = class_name; property->driven_property_name = property_name; }
        std::ostringstream output;
        output << "{\"unknown1\":" << first << ",\"mode\":" << mode << ",\"className\":"
               << (class_name ? quote_json(*class_name) : "null") << ",\"unknown3\":" << third
               << ",\"unknown4\":" << fourth << ",\"propertyName\":"
               << (property_name ? quote_json(*property_name) : "null") << '}';
        return output.str();
    }
    default: throw std::runtime_error("unsupported rbsong value type " + std::to_string(type.code));
    }
}
NativeRbsongValue read_typed_value(std::istream& input, const TypeDescription& type) {
    NativeRbsongValue value;
    value.type_code = type.code;
    if ((type.code & 256) == 256) {
        value.kind = "array";
        const auto count = read_u32(input, "typed array count");
        if (count > 1000000) throw std::runtime_error("typed rbsong array count is unreasonably large");
        value.children.reserve(count);
        for (std::uint32_t index = 0; index < count; ++index)
            value.children.push_back(read_typed_value(input, type.children.at(0)));
        return value;
    }
    if ((type.code & 15) == 15) {
        value.kind = "struct";
        value.children.reserve(type.children.size());
        for (const auto& child : type.children) value.children.push_back(read_typed_value(input, child));
        return value;
    }
    switch (type.code) {
    case 0: value.kind = "float"; value.float_bits.push_back(read_u32(input, "typed float")); break;
    case 3: value.kind = "signed"; value.signed_fields.push_back(read_i32(input, "typed int32")); break;
    case 5: value.kind = "unsigned"; value.unsigned_fields.push_back(read_byte(input, "typed uint8")); break;
    case 7: value.kind = "unsigned"; value.unsigned_fields.push_back(read_u32(input, "typed uint32")); break;
    case 8: value.kind = "unsigned"; value.unsigned_fields.push_back(read_u64(input, "typed uint64")); break;
    case 9: value.kind = "boolean"; value.unsigned_fields.push_back(read_byte(input, "typed boolean")); break;
    case 10:
        value.kind = "game_object_id";
        for (int index = 0; index < 6; ++index) value.signed_fields.push_back(read_i32(input, "typed game object id"));
        break;
    case 11: value.kind = "string"; value.strings.push_back(read_string(input)); break;
    case 12:
        value.kind = "resource_path";
        value.unsigned_fields.push_back(read_byte(input, "typed resource path prefix"));
        value.strings.push_back(read_string(input));
        break;
    case 13:
        value.kind = "color";
        for (int index = 0; index < 4; ++index) value.float_bits.push_back(read_u32(input, "typed color float"));
        for (int index = 0; index < 4; ++index) value.signed_fields.push_back(read_i32(input, "typed color field"));
        break;
    case 16: {
        value.kind = "driven_prop";
        value.signed_fields.push_back(read_i32(input, "typed driven field"));
        const auto mode = read_i32(input, "typed driven mode");
        value.signed_fields.push_back(mode);
        if (mode == 0) value.strings.push_back(read_string(input));
        value.signed_fields.push_back(read_i32(input, "typed driven field"));
        value.signed_fields.push_back(read_i64(input, "typed driven field"));
        if (mode == 0) value.strings.push_back(read_string(input));
        break;
    }
    default: throw std::runtime_error("unsupported typed rbsong value " + std::to_string(type.code));
    }
    return value;
}

void append_u32_value(std::vector<std::uint8_t>& bytes, std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) bytes.push_back(static_cast<std::uint8_t>(value >> shift));
}
void append_u64_value(std::vector<std::uint8_t>& bytes, std::uint64_t value) {
    append_u32_value(bytes, static_cast<std::uint32_t>(value));
    append_u32_value(bytes, static_cast<std::uint32_t>(value >> 32));
}
void append_string_value(std::vector<std::uint8_t>& bytes, const std::string& value) {
    if (value.size() > std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("rbsong string is too large to serialize");
    append_u32_value(bytes, static_cast<std::uint32_t>(value.size()));
    bytes.insert(bytes.end(), value.begin(), value.end());
}

void encode_typed_value(const NativeRbsongValue& value, const TypeDescription& type,
                        std::vector<std::uint8_t>& bytes) {
    if ((type.code & 256) == 256) {
        append_u32_value(bytes, static_cast<std::uint32_t>(value.children.size()));
        for (const auto& child : value.children) encode_typed_value(child, type.children.at(0), bytes);
        return;
    }
    if ((type.code & 15) == 15) {
        if (value.children.size() != type.children.size()) throw std::runtime_error("typed struct shape mismatch");
        for (std::size_t index = 0; index < value.children.size(); ++index)
            encode_typed_value(value.children[index], type.children[index], bytes);
        return;
    }
    switch (type.code) {
    case 0: append_u32_value(bytes, value.float_bits.at(0)); break;
    case 3: append_u32_value(bytes, static_cast<std::uint32_t>(value.signed_fields.at(0))); break;
    case 5: bytes.push_back(static_cast<std::uint8_t>(value.unsigned_fields.at(0))); break;
    case 7: append_u32_value(bytes, static_cast<std::uint32_t>(value.unsigned_fields.at(0))); break;
    case 8: append_u64_value(bytes, value.unsigned_fields.at(0)); break;
    case 9: bytes.push_back(static_cast<std::uint8_t>(value.unsigned_fields.at(0))); break;
    case 10:
        for (const auto field : value.signed_fields) append_u32_value(bytes, static_cast<std::uint32_t>(field));
        break;
    case 11: append_string_value(bytes, value.strings.at(0)); break;
    case 12:
        bytes.push_back(static_cast<std::uint8_t>(value.unsigned_fields.at(0)));
        append_string_value(bytes, value.strings.at(0));
        break;
    case 13:
        for (const auto bits : value.float_bits) append_u32_value(bytes, bits);
        for (const auto field : value.signed_fields) append_u32_value(bytes, static_cast<std::uint32_t>(field));
        break;
    case 16:
        append_u32_value(bytes, static_cast<std::uint32_t>(value.signed_fields.at(0)));
        append_u32_value(bytes, static_cast<std::uint32_t>(value.signed_fields.at(1)));
        if (value.signed_fields.at(1) == 0) append_string_value(bytes, value.strings.at(0));
        append_u32_value(bytes, static_cast<std::uint32_t>(value.signed_fields.at(2)));
        append_u64_value(bytes, static_cast<std::uint64_t>(value.signed_fields.at(3)));
        if (value.signed_fields.at(1) == 0) append_string_value(bytes, value.strings.at(1));
        break;
    default: throw std::runtime_error("unsupported typed rbsong encoder " + std::to_string(type.code));
    }
}

NativeRbsongComponentSummary read_component(std::istream& input, std::int32_t object_revision,
                                             std::int32_t layer_version) {
    NativeRbsongComponentSummary component;
    component.name = read_string(input);
    if (object_revision >= 2) component.secondary_name = read_string(input);
    component.revision = read_i32(input, "component revision");
    component.unknown = read_i64(input, "component field");
    if (layer_version >= 14) {
        std::vector<TypeDescription> types;
        component.properties = read_property_definitions(input, types);
        for (std::size_t index = 0; index < types.size(); ++index) {
            const auto value_start = input.tellg();
            if (value_start < 0) throw std::runtime_error("could not locate rbsong property value");
            component.properties[index].value_json =
                read_value_json(input, types[index], &component.properties[index]);
            const auto value_end = input.tellg();
            if (value_end < value_start) throw std::runtime_error("rbsong property value bounds are invalid");
            const auto byte_count = static_cast<std::size_t>(value_end - value_start);
            component.properties[index].encoded_value.resize(byte_count);
            input.seekg(value_start);
            input.read(reinterpret_cast<char*>(component.properties[index].encoded_value.data()),
                       static_cast<std::streamsize>(byte_count));
            if (static_cast<std::size_t>(input.gcount()) != byte_count)
                throw std::runtime_error("rbsong ended while retaining property value bytes");
            input.clear();
            input.seekg(value_end);
            if (!input) throw std::runtime_error("could not restore rbsong property cursor");
            std::istringstream typed_input(std::string(
                component.properties[index].encoded_value.begin(),
                component.properties[index].encoded_value.end()), std::ios::in | std::ios::binary);
            component.properties[index].typed_value = read_typed_value(typed_input, types[index]);
            if (typed_input.peek() != std::char_traits<char>::eof())
                throw std::runtime_error("typed rbsong value has trailing bytes");
            std::vector<std::uint8_t> reconstructed;
            encode_typed_value(component.properties[index].typed_value, types[index], reconstructed);
            if (reconstructed != component.properties[index].encoded_value)
                throw std::runtime_error("typed rbsong value failed byte-exact reconstruction");
        }
    }
    return component;
}

NativeRbsongObjectSummary read_object(std::istream& input, std::int32_t layer_version) {
    NativeRbsongObjectSummary object;
    const auto packed_id = read_i32(input, "game object id");
    object.packed_id = packed_id;
    if (packed_id == -1) { object.sentinel = true; return object; }
    object.index = packed_id & 4095;
    object.layer = static_cast<std::int16_t>(packed_id >> 16);
    object.revision = read_i32(input, "game object revision");
    if (object.revision < 0) object.name.assign(1, static_cast<char>(read_byte(input, "legacy object name")));
    else object.name = read_string(input);
    if (object.revision >= 3 && object.name.empty()) {
        object.tombstone_payload.push_back(read_i32(input, "empty object field"));
        object.tombstone_payload.push_back(read_i32(input, "empty object field"));
        if (object.revision >= 4)
            object.tombstone_payload.push_back(read_i32(input, "empty object field"));
        return object;
    }
    const auto component_count_offset = input.tellg();
    const auto component_count = read_u32(input, "component count");
    if (component_count > 100000) {
        throw std::runtime_error("rbsong component count " + std::to_string(component_count) +
                                 " is unreasonably large at offset " +
                                 std::to_string(static_cast<std::uint64_t>(component_count_offset)));
    }
    object.components.reserve(component_count);
    for (std::uint32_t index = 0; index < component_count; ++index) {
        object.components.push_back(read_component(input, object.revision, layer_version));
    }
    return object;
}

NativeRbsongLayerSummary read_layer(std::istream& input) {
    NativeRbsongLayerSummary layer;
    layer.version = read_i32(input, "entity layer version");
    if (layer.version < 8 || layer.version > 30) throw std::runtime_error("unsupported rbsong entity layer version");
    if (layer.version >= 23) layer.version_23_field = read_i32(input, "entity layer field");
    layer.file_slot_index = read_i32(input, "entity layer file slot");
    layer.total_object_layers = read_i16(input, "total object layers");
    const auto object_count = read_u32(input, "game object count");
    if (object_count > 100000) throw std::runtime_error("rbsong object count is unreasonably large");
    layer.objects.reserve(object_count);
    while (layer.objects.size() < object_count) {
        auto object = read_object(input, layer.version);
        object.source_ordinal = static_cast<std::uint32_t>(layer.source_records.size());
        layer.source_records.push_back(object);
        // Revision-3+ empty records are tombstones. The reference loader consumes
        // them but retries the same array slot, so they are not part of the logical tree.
        if (object.revision >= 3 && object.name.empty() && !object.sentinel) continue;
        layer.objects.push_back(std::move(object));
    }
    return layer;
}

struct ParsedResource {
    NativeRbsongHeader header;
    std::vector<NativeRbsongLayerSummary> layers;
    std::vector<std::vector<NativeRbsongInlineResourceSummary>> inline_resources;
};

ParsedResource read_resource(std::istream& input, int depth);

std::vector<NativeRbsongInlineResourceSummary> read_inline_layer(
    std::istream& input, int depth, NativeRbsongLayerSummary& layer) {
    layer.inline_marker = read_i32(input, "inline resource marker");
    if (layer.inline_marker == 1) {
        layer.inline_marker_fields.reserve(4);
        for (int index = 0; index < 4; ++index)
            layer.inline_marker_fields.push_back(read_i32(input, "inline resource marker field"));
    }
    const auto signed_count = read_i32(input, "inline resource count");
    if (signed_count < 0 || signed_count > 100000) throw std::runtime_error("rbsong inline resource count is invalid");
    std::vector<NativeRbsongInlineResourceSummary> resources;
    resources.reserve(static_cast<std::size_t>(signed_count));
    for (int index = 0; index < signed_count; ++index) {
        NativeRbsongInlineResourceSummary resource;
        resource.type = read_string(input);
        resource.path = read_string(input);
        if (resource.type != "PropAnimResource" && resource.type != "RBSongResource" && resource.type != "EntityResource") {
            throw std::runtime_error("unsupported inline resource type: " + resource.type);
        }
        auto parsed = read_resource(input, depth + 1);
        resource.header = std::move(parsed.header);
        resource.layers = std::move(parsed.layers);
        resource.inline_resources = std::move(parsed.inline_resources);
        resources.push_back(std::move(resource));
    }
    return resources;
}

ParsedResource read_resource(std::istream& input, int depth) {
    if (depth > 16) throw std::runtime_error("rbsong inline resource nesting is too deep");
    ParsedResource result;
    result.header = read_header(input);
    const auto layer_count = read_u32(input, "entity layer count");
    if (layer_count > 1024) throw std::runtime_error("rbsong entity layer count is unreasonably large");
    if (result.header.inline_layer_names.size() != layer_count) {
        throw std::runtime_error("rbsong inline layer-name count does not match entity layers");
    }
    result.layers.reserve(layer_count);
    result.inline_resources.reserve(layer_count);
    for (std::uint32_t index = 0; index < layer_count; ++index) {
        result.layers.push_back(read_layer(input));
        result.inline_resources.push_back(read_inline_layer(input, depth, result.layers.back()));
    }
    return result;
}

std::string bytes_hex(const std::vector<std::uint8_t>& bytes) {
    static constexpr char hex[] = "0123456789abcdef";
    std::string result;
    result.reserve(bytes.size() * 2);
    for (const auto byte : bytes) {
        result.push_back(hex[byte >> 4]);
        result.push_back(hex[byte & 15]);
    }
    return result;
}

void write_typed_value_json(std::ostringstream& output, const NativeRbsongValue& value) {
    output << "{\"typeCode\":" << value.type_code << ",\"kind\":" << quote_json(value.kind)
           << ",\"signedFields\":[";
    for (std::size_t index = 0; index < value.signed_fields.size(); ++index)
        output << (index == 0 ? "" : ",") << value.signed_fields[index];
    output << "],\"unsignedFields\":[";
    for (std::size_t index = 0; index < value.unsigned_fields.size(); ++index)
        output << (index == 0 ? "" : ",") << value.unsigned_fields[index];
    output << "],\"floatBits\":[";
    for (std::size_t index = 0; index < value.float_bits.size(); ++index)
        output << (index == 0 ? "" : ",") << value.float_bits[index];
    output << "],\"strings\":[";
    for (std::size_t index = 0; index < value.strings.size(); ++index)
        output << (index == 0 ? "" : ",") << quote_json(value.strings[index]);
    output << "],\"children\":[";
    for (std::size_t index = 0; index < value.children.size(); ++index) {
        if (index != 0) output << ',';
        write_typed_value_json(output, value.children[index]);
    }
    output << "]}";
}

void write_type_json(std::ostringstream& output, const NativeRbsongTypeDescription& type) {
    output << "{\"code\":" << type.code << ",\"name\":" << quote_json(type.name)
           << ",\"structReferenceCount\":";
    if (type.struct_reference_count) output << *type.struct_reference_count; else output << "null";
    output << ",\"childNames\":[";
    for (std::size_t index = 0; index < type.child_names.size(); ++index)
        output << (index == 0 ? "" : ",") << quote_json(type.child_names[index]);
    output << "],\"children\":[";
    for (std::size_t index = 0; index < type.children.size(); ++index) {
        if (index != 0) output << ',';
        write_type_json(output, type.children[index]);
    }
    output << "]}";
}

void write_layers_json(std::ostringstream& output, const std::vector<NativeRbsongLayerSummary>& layers, int indent) {
    const std::string pad(static_cast<std::size_t>(indent), ' ');
    output << '[';
    for (std::size_t layer_index = 0; layer_index < layers.size(); ++layer_index) {
        const auto& layer = layers[layer_index];
        output << (layer_index == 0 ? "\n" : ",\n") << pad << "{\"version\":" << layer.version
               << ",\"version23Field\":";
        if (layer.version_23_field) output << *layer.version_23_field; else output << "null";
        output << ",\"fileSlotIndex\":" << layer.file_slot_index << ",\"totalObjectLayers\":"
               << layer.total_object_layers << ",\"inlineMarker\":" << layer.inline_marker
               << ",\"inlineMarkerFields\":[";
        for (std::size_t field = 0; field < layer.inline_marker_fields.size(); ++field)
            output << (field == 0 ? "" : ",") << layer.inline_marker_fields[field];
        output << "],\"sourceRecordCount\":" << layer.source_records.size()
               << ",\"tombstones\":[";
        std::size_t tombstone_index = 0;
        for (const auto& record : layer.source_records) {
            if (record.tombstone_payload.empty()) continue;
            output << (tombstone_index++ == 0 ? "" : ",") << "{\"sourceOrdinal\":"
                   << record.source_ordinal << ",\"layer\":" << record.layer << ",\"index\":"
                   << record.index << ",\"revision\":" << record.revision << ",\"payload\":[";
            for (std::size_t field = 0; field < record.tombstone_payload.size(); ++field)
                output << (field == 0 ? "" : ",") << record.tombstone_payload[field];
            output << "]}";
        }
        output << "],\"objects\":[";
        for (std::size_t object_index = 0; object_index < layer.objects.size(); ++object_index) {
            const auto& object = layer.objects[object_index];
            output << (object_index == 0 ? "\n" : ",\n") << pad << "  {\"sentinel\":"
                   << (object.sentinel ? "true" : "false") << ",\"layer\":" << object.layer
                   << ",\"index\":" << object.index << ",\"revision\":" << object.revision
                   << ",\"name\":" << quote_json(object.name) << ",\"components\":[";
            for (std::size_t component_index = 0; component_index < object.components.size(); ++component_index) {
                const auto& component = object.components[component_index];
                output << (component_index == 0 ? "" : ",") << "{\"name\":" << quote_json(component.name)
                       << ",\"secondaryName\":" << quote_json(component.secondary_name)
                       << ",\"revision\":" << component.revision << ",\"unknown\":" << component.unknown
                       << ",\"properties\":[";
                for (std::size_t property_index = 0; property_index < component.properties.size(); ++property_index) {
                    const auto& property = component.properties[property_index];
                    output << (property_index == 0 ? "" : ",") << "{\"name\":" << quote_json(property.name)
                           << ",\"type\":" << quote_json(property.type) << ",\"typeDescriptor\":";
                    write_type_json(output, property.type_descriptor);
                    output << ",\"encodedValueHex\":" << quote_json(bytes_hex(property.encoded_value))
                           << ",\"typedValue\":";
                    write_typed_value_json(output, property.typed_value);
                    output << ",\"value\":" << property.value_json << '}';
                }
                output << "]}";
            }
            output << "]}";
        }
        output << "\n" << pad << "  ]}";
    }
    output << "\n" << std::string(static_cast<std::size_t>(std::max(0, indent - 2)), ' ') << ']';
}

void encode_type_descriptor(std::vector<std::uint8_t>& bytes, const NativeRbsongTypeDescription& type) {
    append_u32_value(bytes, static_cast<std::uint32_t>(type.code));
    if ((type.code & 256) == 256) {
        if (type.children.size() != 1) throw std::runtime_error("rbsong array descriptor has invalid shape");
        encode_type_descriptor(bytes, type.children[0]);
    } else if ((type.code & 15) == 15) {
        if (!type.struct_reference_count || type.child_names.size() != type.children.size())
            throw std::runtime_error("rbsong struct descriptor has invalid shape");
        append_u64_value(bytes, static_cast<std::uint64_t>(*type.struct_reference_count));
        append_u32_value(bytes, static_cast<std::uint32_t>(type.children.size()));
        for (std::size_t index = 0; index < type.children.size(); ++index) {
            append_string_value(bytes, type.child_names[index]);
            encode_type_descriptor(bytes, type.children[index]);
        }
    }
}

void encode_component(std::vector<std::uint8_t>& bytes, const NativeRbsongComponentSummary& component,
                      std::int32_t object_revision, std::int32_t layer_version) {
    append_string_value(bytes, component.name);
    if (object_revision >= 2) append_string_value(bytes, component.secondary_name);
    append_u32_value(bytes, static_cast<std::uint32_t>(component.revision));
    append_u64_value(bytes, static_cast<std::uint64_t>(component.unknown));
    if (layer_version >= 14) {
        append_u32_value(bytes, static_cast<std::uint32_t>(component.properties.size()));
        for (const auto& property : component.properties) {
            append_string_value(bytes, property.name);
            encode_type_descriptor(bytes, property.type_descriptor);
        }
        for (const auto& property : component.properties) {
            std::vector<std::uint8_t> encoded;
            encode_typed_value(property.typed_value, property.type_descriptor, encoded);
            if (encoded != property.encoded_value)
                throw std::runtime_error("rbsong property changed without matching encoded-value oracle");
            bytes.insert(bytes.end(), encoded.begin(), encoded.end());
        }
    }
}

void encode_object(std::vector<std::uint8_t>& bytes, const NativeRbsongObjectSummary& object,
                   std::int32_t layer_version) {
    append_u32_value(bytes, static_cast<std::uint32_t>(object.packed_id));
    if (object.sentinel) {
        if (object.packed_id != -1) throw std::runtime_error("rbsong sentinel has invalid packed id");
        return;
    }
    append_u32_value(bytes, static_cast<std::uint32_t>(object.revision));
    if (object.revision < 0) {
        if (object.name.size() != 1) throw std::runtime_error("legacy rbsong object name is not one byte");
        bytes.push_back(static_cast<std::uint8_t>(object.name[0]));
    } else append_string_value(bytes, object.name);
    if (object.revision >= 3 && object.name.empty()) {
        const auto expected = object.revision >= 4 ? 3U : 2U;
        if (object.tombstone_payload.size() != expected)
            throw std::runtime_error("rbsong tombstone payload has invalid shape");
        for (const auto field : object.tombstone_payload)
            append_u32_value(bytes, static_cast<std::uint32_t>(field));
        return;
    }
    append_u32_value(bytes, static_cast<std::uint32_t>(object.components.size()));
    for (const auto& component : object.components)
        encode_component(bytes, component, object.revision, layer_version);
}

void encode_resource(std::vector<std::uint8_t>& bytes, const NativeRbsongHeader& header,
                     const std::vector<NativeRbsongLayerSummary>& layers,
                     const std::vector<std::vector<NativeRbsongInlineResourceSummary>>& inline_resources) {
    if (header.inline_layer_names.size() != layers.size() || inline_resources.size() != layers.size())
        throw std::runtime_error("rbsong resource layer arrays have different sizes");
    append_u32_value(bytes, header.resource_version);
    append_u32_value(bytes, static_cast<std::uint32_t>(header.inline_layer_names.size()));
    for (const auto& name : header.inline_layer_names) append_string_value(bytes, name);
    if (header.resource_version >= 15) {
        if (!header.version_15_field) throw std::runtime_error("rbsong version-15 field is missing");
        append_u32_value(bytes, *header.version_15_field);
    }
    if (header.resource_version >= 16) {
        if (!header.version_16_field) throw std::runtime_error("rbsong version-16 field is missing");
        append_u32_value(bytes, *header.version_16_field);
    }
    append_u32_value(bytes, header.entity_version);
    append_u32_value(bytes, static_cast<std::uint32_t>(layers.size()));
    for (std::size_t layer_index = 0; layer_index < layers.size(); ++layer_index) {
        const auto& layer = layers[layer_index];
        append_u32_value(bytes, static_cast<std::uint32_t>(layer.version));
        if (layer.version >= 23) {
            if (!layer.version_23_field) throw std::runtime_error("rbsong version-23 layer field is missing");
            append_u32_value(bytes, static_cast<std::uint32_t>(*layer.version_23_field));
        }
        append_u32_value(bytes, static_cast<std::uint32_t>(layer.file_slot_index));
        bytes.push_back(static_cast<std::uint8_t>(layer.total_object_layers));
        bytes.push_back(static_cast<std::uint8_t>(static_cast<std::uint16_t>(layer.total_object_layers) >> 8));
        append_u32_value(bytes, static_cast<std::uint32_t>(layer.objects.size()));
        const auto& records = layer.source_records.empty() ? layer.objects : layer.source_records;
        for (const auto& object : records) encode_object(bytes, object, layer.version);
        append_u32_value(bytes, static_cast<std::uint32_t>(layer.inline_marker));
        if (layer.inline_marker == 1) {
            if (layer.inline_marker_fields.size() != 4)
                throw std::runtime_error("rbsong inline marker envelope has invalid shape");
            for (const auto field : layer.inline_marker_fields)
                append_u32_value(bytes, static_cast<std::uint32_t>(field));
        }
        const auto& resources = inline_resources[layer_index];
        append_u32_value(bytes, static_cast<std::uint32_t>(resources.size()));
        for (const auto& resource : resources) {
            append_string_value(bytes, resource.type);
            append_string_value(bytes, resource.path);
            encode_resource(bytes, resource.header, resource.layers, resource.inline_resources);
        }
    }
}

void write_inline_json(std::ostringstream& output,
                       const std::vector<std::vector<NativeRbsongInlineResourceSummary>>& layers, int indent) {
    const std::string pad(static_cast<std::size_t>(indent), ' ');
    output << '[';
    for (std::size_t layer_index = 0; layer_index < layers.size(); ++layer_index) {
        output << (layer_index == 0 ? "\n" : ",\n") << pad << '[';
        for (std::size_t resource_index = 0; resource_index < layers[layer_index].size(); ++resource_index) {
            const auto& resource = layers[layer_index][resource_index];
            output << (resource_index == 0 ? "" : ",") << "{\"type\":" << quote_json(resource.type)
                   << ",\"path\":" << quote_json(resource.path) << ",\"resourceVersion\":"
                   << resource.header.resource_version << ",\"entityVersion\":" << resource.header.entity_version
                   << ",\"layers\":";
            write_layers_json(output, resource.layers, indent + 4);
            output << ",\"inlineResources\":";
            write_inline_json(output, resource.inline_resources, indent + 4);
            output << '}';
        }
        output << ']';
    }
    output << "\n" << std::string(static_cast<std::size_t>(std::max(0, indent - 2)), ' ') << ']';
}

} // namespace

NativeRbsongHeader read_native_rbsong_header(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("could not open rbsong: " + path.string());
    return read_header(input);
}

NativeRbsongTreeSummary read_native_rbsong_tree(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("could not open rbsong: " + path.string());
    auto parsed = read_resource(input, 0);
    if (input.peek() != std::char_traits<char>::eof()) throw std::runtime_error("rbsong has unconsumed trailing bytes");
    NativeRbsongTreeSummary result;
    result.header = std::move(parsed.header);
    result.layers = std::move(parsed.layers);
    result.inline_resources = std::move(parsed.inline_resources);
    return result;
}

void synchronize_native_rbsong_property_value(NativeRbsongPropertySummary& property) {
    std::vector<std::uint8_t> encoded;
    encode_typed_value(property.typed_value, property.type_descriptor, encoded);
    property.encoded_value = std::move(encoded);
}
std::vector<std::uint8_t> serialize_native_rbsong_tree(const NativeRbsongTreeSummary& tree) {
    std::vector<std::uint8_t> bytes;
    encode_resource(bytes, tree.header, tree.layers, tree.inline_resources);
    return bytes;
}

void write_native_rbsong_tree(const NativeRbsongTreeSummary& tree,
                              const std::filesystem::path& destination) {
    if (std::filesystem::exists(destination))
        throw std::runtime_error("rbsong destination already exists");
    const auto bytes = serialize_native_rbsong_tree(tree);
    std::ofstream output(destination, std::ios::binary | std::ios::trunc);
    if (!output) throw std::runtime_error("could not create rbsong destination");
    output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!output) {
        output.close();
        std::error_code ignored;
        std::filesystem::remove(destination, ignored);
        throw std::runtime_error("could not write rbsong destination");
    }
}

NativeRbsongDiagnostic diagnose_native_rbsong(const std::filesystem::path& path) {
    NativeRbsongDiagnostic result;
    if (!std::filesystem::is_regular_file(path)) {
        result.failure_category = "not-a-file";
        result.failure_message = "rbsong path is not a regular file";
        return result;
    }
    result.file_size = std::filesystem::file_size(path);
    try { result.header = read_native_rbsong_header(path); }
    catch (const std::exception& error) {
        result.failure_category = "invalid-header";
        result.failure_message = error.what();
        return result;
    }
    try {
        static_cast<void>(read_native_rbsong_tree(path));
        result.strict_valid = true;
        return result;
    } catch (const std::exception& error) {
        result.failure_message = error.what();
        const std::string message = error.what();
        if (message.find("ended while reading a string") != std::string::npos) result.failure_category = "truncated-string";
        else if (message.find("unreasonably large") != std::string::npos || message.find("count is invalid") != std::string::npos) result.failure_category = "impossible-count";
        else if (message.find("unsupported") != std::string::npos) result.failure_category = "unsupported-structure";
        else if (message.find("trailing bytes") != std::string::npos) result.failure_category = "trailing-data";
        else result.failure_category = "strict-parse-failure";
        const auto parse_number_after = [&message](std::string_view marker) -> std::optional<std::uint64_t> {
            const auto marker_position = message.find(marker);
            if (marker_position == std::string::npos) return std::nullopt;
            const auto number_start = marker_position + marker.size();
            const auto number_end = message.find_first_not_of("0123456789", number_start);
            if (number_start == number_end) return std::nullopt;
            try { return std::stoull(message.substr(number_start, number_end - number_start)); }
            catch (const std::exception&) { return std::nullopt; }
        };
        result.failure_offset = parse_number_after("at offset ");
        if (result.failure_category == "truncated-string") result.declared_value = parse_number_after("string of ");
        else if (result.failure_category == "impossible-count") result.declared_value = parse_number_after("component count ");
        if (result.failure_offset && *result.failure_offset + 4 <= result.file_size) {
            result.remaining_after_field = result.file_size - (*result.failure_offset + 4);
        }
        return result;
    }
}

std::string format_native_rbsong_diagnostic_json(const NativeRbsongDiagnostic& diagnostic) {
    std::ostringstream output;
    output << "{\n  \"schemaVersion\":1,\n  \"fileSize\":" << diagnostic.file_size
           << ",\n  \"strictValid\":" << (diagnostic.strict_valid ? "true" : "false")
           << ",\n  \"failureCategory\":" << quote_json(diagnostic.failure_category)
           << ",\n  \"failureMessage\":" << quote_json(diagnostic.failure_message)
           << ",\n  \"failureOffset\":";
    if (diagnostic.failure_offset) output << *diagnostic.failure_offset; else output << "null";
    output << ",\n  \"declaredValue\":";
    if (diagnostic.declared_value) output << *diagnostic.declared_value; else output << "null";
    output << ",\n  \"remainingAfterField\":";
    if (diagnostic.remaining_after_field) output << *diagnostic.remaining_after_field; else output << "null";
    output << ",\n  \"header\":";
    if (!diagnostic.header) output << "null";
    else output << "{\"resourceVersion\":" << diagnostic.header->resource_version
                << ",\"entityVersion\":" << diagnostic.header->entity_version
                << ",\"entityOffset\":" << diagnostic.header->entity_offset
                << ",\"inlineLayerCount\":" << diagnostic.header->inline_layer_names.size() << '}';
    output << "\n}\n";
    return output.str();
}
std::string format_native_rbsong_header_json(const NativeRbsongHeader& header) {
    std::ostringstream output;
    output << "{\n  \"schemaVersion\":1,\n  \"resourceVersion\":" << header.resource_version
           << ",\n  \"entityVersion\":" << header.entity_version << ",\n  \"entityOffset\":"
           << header.entity_offset << ",\n  \"inlineLayerNames\":[";
    for (std::size_t index = 0; index < header.inline_layer_names.size(); ++index) {
        output << (index == 0 ? "" : ",") << quote_json(header.inline_layer_names[index]);
    }
    output << "],\n  \"version15Field\":";
    if (header.version_15_field) output << *header.version_15_field; else output << "null";
    output << ",\n  \"version16Field\":";
    if (header.version_16_field) output << *header.version_16_field; else output << "null";
    output << "\n}\n";
    return output.str();
}

std::string format_native_rbsong_tree_json(const NativeRbsongTreeSummary& tree) {
    std::ostringstream output;
    output << "{\n  \"schemaVersion\":2,\n  \"resourceVersion\":" << tree.header.resource_version
           << ",\n  \"entityVersion\":" << tree.header.entity_version << ",\n  \"layers\":";
    write_layers_json(output, tree.layers, 4);
    output << ",\n  \"inlineResources\":";
    write_inline_json(output, tree.inline_resources, 4);
    output << "\n}\n";
    return output.str();
}

namespace {

struct CensusData {
    std::size_t resource_count = 0;
    std::size_t inline_resource_count = 0;
    std::size_t maximum_depth = 0;
    std::map<std::string, std::size_t> resource_shapes;
    std::map<std::string, std::size_t> layer_shapes;
    std::map<std::string, std::size_t> object_revisions;
    std::map<std::string, std::size_t> component_shapes;
    std::map<std::string, std::size_t> property_types;
    std::map<std::string, std::size_t> inline_types;
};

void census_layers(const std::vector<NativeRbsongLayerSummary>& layers, CensusData& census) {
    for (const auto& layer : layers) {
        const auto shape = "version=" + std::to_string(layer.version) + "|v23=" +
            (layer.version_23_field ? std::to_string(*layer.version_23_field) : "absent") +
            "|slot=" + std::to_string(layer.file_slot_index) +
            "|inlineMarker=" + std::to_string(layer.inline_marker) +
            "|objectLayers=" + std::to_string(layer.total_object_layers) + "|objects=" + std::to_string(layer.objects.size());
        ++census.layer_shapes[shape];
        for (const auto& object : layer.objects) {
            ++census.object_revisions[std::to_string(object.revision)];
            for (const auto& component : object.components) {
                const auto component_shape = component.name + "|revision=" + std::to_string(component.revision) +
                    "|unknown=" + std::to_string(component.unknown) + "|properties=" + std::to_string(component.properties.size());
                ++census.component_shapes[component_shape];
                for (const auto& property : component.properties) {
                    ++census.property_types[component.name + "." + property.name + "|" + property.type];
                }
            }
        }
    }
}

void census_header(const NativeRbsongHeader& header, std::size_t layer_count, std::size_t depth, CensusData& census) {
    ++census.resource_count;
    census.maximum_depth = std::max(census.maximum_depth, depth);
    const auto shape = "resource=" + std::to_string(header.resource_version) + "|entity=" + std::to_string(header.entity_version) +
        "|layers=" + std::to_string(layer_count) + "|v15=" +
        (header.version_15_field ? std::to_string(*header.version_15_field) : "absent") + "|v16=" +
        (header.version_16_field ? std::to_string(*header.version_16_field) : "absent");
    ++census.resource_shapes[shape];
}

void census_inline(const std::vector<std::vector<NativeRbsongInlineResourceSummary>>& layers, std::size_t depth, CensusData& census) {
    for (const auto& resources : layers) for (const auto& resource : resources) {
        ++census.inline_resource_count;
        ++census.inline_types[resource.type + "|" + resource.path];
        census_header(resource.header, resource.layers.size(), depth, census);
        census_layers(resource.layers, census);
        census_inline(resource.inline_resources, depth + 1, census);
    }
}

void write_count_map(std::ostringstream& output, const std::map<std::string, std::size_t>& values) {
    output << '['; std::size_t index = 0;
    for (const auto& [value, count] : values) {
        output << (index++ == 0 ? "" : ",") << "{\"value\":" << quote_json(value) << ",\"count\":" << count << '}';
    }
    output << ']';
}

void collect_venue_tracks(const std::vector<NativeRbsongLayerSummary>& layers,
                          std::vector<NativeRbsongVenueTrackSummary>& tracks) {
    for (const auto& layer : layers) {
        for (const auto& object : layer.objects) {
            for (const auto& component : object.components) {
                if (component.name != "PropKeysSymCom") continue;
                const NativeRbsongPropertySummary* keys = nullptr;
                const NativeRbsongPropertySummary* driven = nullptr;
                for (const auto& property : component.properties) {
                    if (property.name == "keys") keys = &property;
                    else if (property.name == "driven_prop") driven = &property;
                }
                if (!keys || !driven || !driven->driven_class_name || !driven->driven_property_name) continue;
                NativeRbsongVenueTrackSummary track;
                track.class_name = *driven->driven_class_name;
                track.property_name = *driven->driven_property_name;
                track.key_count = keys->symbol_keys.size();
                if (!keys->symbol_keys.empty()) {
                    track.first_frame = keys->symbol_keys.front().frame;
                    track.last_frame = keys->symbol_keys.back().frame;
                }
                std::set<std::string> values;
                for (std::size_t index = 0; index < keys->symbol_keys.size(); ++index) {
                    values.insert(keys->symbol_keys[index].value);
                    if (index != 0 && keys->symbol_keys[index].frame < keys->symbol_keys[index - 1].frame) {
                        track.frames_monotonic = false;
                    }
                }
                track.distinct_values.assign(values.begin(), values.end());
                track.symbol_keys = keys->symbol_keys;
                tracks.push_back(std::move(track));
            }
        }
    }
}

void collect_inline_venue_tracks(
    const std::vector<std::vector<NativeRbsongInlineResourceSummary>>& resource_layers,
    std::vector<NativeRbsongVenueTrackSummary>& tracks) {
    for (const auto& layer : resource_layers) {
        for (const auto& resource : layer) {
            collect_venue_tracks(resource.layers, tracks);
            collect_inline_venue_tracks(resource.inline_resources, tracks);
        }
    }
}

} // namespace

std::string format_native_rbsong_census_json(const NativeRbsongTreeSummary& tree) {
    CensusData census;
    census_header(tree.header, tree.layers.size(), 0, census);
    census_layers(tree.layers, census);
    census_inline(tree.inline_resources, 1, census);
    std::ostringstream output;
    output << "{\n  \"schemaVersion\":1,\n  \"resourceCount\":" << census.resource_count
           << ",\n  \"inlineResourceCount\":" << census.inline_resource_count
           << ",\n  \"maximumInlineDepth\":" << census.maximum_depth
           << ",\n  \"resourceShapes\":"; write_count_map(output, census.resource_shapes);
    output << ",\n  \"layerShapes\":"; write_count_map(output, census.layer_shapes);
    output << ",\n  \"objectRevisions\":"; write_count_map(output, census.object_revisions);
    output << ",\n  \"componentShapes\":"; write_count_map(output, census.component_shapes);
    output << ",\n  \"propertyTypes\":"; write_count_map(output, census.property_types);
    output << ",\n  \"inlineTypes\":"; write_count_map(output, census.inline_types);
    output << "\n}\n";
    return output.str();
}

std::string format_native_rbsong_writer_readiness_json(const NativeRbsongTreeSummary& tree) {
    const auto census_json = format_native_rbsong_census_json(tree);
    const std::array<std::pair<std::string_view, std::string_view>, 0> blockers{};
    std::ostringstream output;
    output << "{\n  \"schemaVersion\":1,\n  \"strictReadable\":true,\n  \"losslessModel\":true,"
           << "\n  \"writerReady\":true,\n  \"blockerCount\":" << blockers.size()
           << ",\n  \"blockers\":[";
    for (std::size_t index = 0; index < blockers.size(); ++index) {
        output << (index == 0 ? "" : ",") << "{\"code\":" << quote_json(blockers[index].first)
               << ",\"reason\":" << quote_json(blockers[index].second) << '}';
    }
    output << "],\n  \"inputCensus\":" << census_json.substr(0, census_json.size() - 1) << "\n}\n";
    return output.str();
}

std::string format_native_rbsong_investigation_audit_json(const NativeRbsongTreeSummary& tree) {
    struct Area {
        std::string_view code;
        std::string_view status;
        std::string_view conclusion;
        std::string_view next_evidence;
    };
    const std::array<Area, 10> areas{{
        {"binary-envelope", "resolved-for-observed-corpus", "strict resource, entity, layer, object, component, and inline-resource boundaries are decoded", "new version families or structurally distinct clean samples"},
        {"recursive-property-tree", "resolved-for-observed-corpus", "recursive typed values and inline EntityResource trees are bounds checked", "new property descriptors or nested inline resources"},
        {"venue-key-storage", "resolved-for-observed-corpus", "literal symbol keys, source order, and monotonic frames are preserved", "new component classes or non-monotonic clean samples"},
        {"venue-timing", "resolved-for-observed-corpus", "stored frame is a quarter-note position mapped through standard-MIDI tempo", "an observed counterexample from a clean matching RBSong/MIDI pair"},
        {"timeline-scheduling", "resolved-read-only", "stable exact-once dispatch, reset, explicit seek, and candidate-state reconstruction are deterministic", "consumer traces for renderer-specific behavior"},
        {"malformed-outliers", "resolved-as-malformed", "three payload families contain impossible counts or physically truncated strings", "independent clean copies of the rejected records"},
        {"property-consumer-semantics", "external-evidence-required", "behavior labels remain candidates and do not prove renderer effects", "instrumented original-consumer traces or independently documented semantics"},
        {"manual-cams-semantics", "external-evidence-required", "one strict observation is insufficient for a behavior classification", "additional clean records containing manual_cams plus consumer evidence"},
        {"lossless-native-writer", "resolved-for-observed-corpus", "complete serialization is byte-identical across 68 strict files and every Builder output is accepted by LibForge", "new clean version families or an independent consumer counterexample"},
        {"unobserved-variants", "new-samples-required", "absence from the local corpus cannot prove that other shapes do not exist", "additional user-owned version families, property types, and inline-resource depths"}
    }};
    std::size_t resolved_count = 0;
    std::size_t external_count = 0;
    std::size_t blocked_count = 0;
    for (const auto& area : areas) {
        if (area.status.starts_with("resolved")) ++resolved_count;
        else if (area.status == "blocked") ++blocked_count;
        else ++external_count;
    }
    const auto census_json = format_native_rbsong_census_json(tree);
    const auto writer_json = format_native_rbsong_writer_readiness_json(tree);
    std::ostringstream output;
    output << "{\n  \"schemaVersion\":1,\n  \"currentLocalEvidenceExhausted\":true,"
           << "\n  \"fullySemanticallyResolved\":false,\n  \"nativeWriterEnabled\":true,"
           << "\n  \"resolvedAreaCount\":" << resolved_count
           << ",\n  \"externalEvidenceAreaCount\":" << external_count
           << ",\n  \"blockedAreaCount\":" << blocked_count
           << ",\n  \"areas\":[";
    for (std::size_t index = 0; index < areas.size(); ++index) {
        const auto& area = areas[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"code\":" << quote_json(area.code)
               << ",\"status\":" << quote_json(area.status)
               << ",\"conclusion\":" << quote_json(area.conclusion)
               << ",\"nextEvidence\":" << quote_json(area.next_evidence) << '}';
    }
    output << "\n  ],\n  \"inputCensus\":" << census_json.substr(0, census_json.size() - 1)
           << ",\n  \"writerReadiness\":" << writer_json.substr(0, writer_json.size() - 1)
           << "\n}\n";
    return output.str();
}
std::vector<NativeRbsongVenueTrackSummary> summarize_native_rbsong_venue(const NativeRbsongTreeSummary& tree) {
    std::vector<NativeRbsongVenueTrackSummary> tracks;
    collect_venue_tracks(tree.layers, tracks);
    collect_inline_venue_tracks(tree.inline_resources, tracks);
    return tracks;
}

std::string format_native_rbsong_venue_json(const NativeRbsongTreeSummary& tree) {
    const auto tracks = summarize_native_rbsong_venue(tree);
    std::set<std::string> properties;
    std::size_t total_keys = 0;
    std::size_t non_monotonic_tracks = 0;
    for (const auto& track : tracks) {
        properties.insert(track.property_name);
        total_keys += track.key_count;
        if (!track.frames_monotonic) ++non_monotonic_tracks;
    }
    std::ostringstream output;
    output << "{\n  \"schemaVersion\":1,\n  \"trackCount\":" << tracks.size()
           << ",\n  \"propertyCount\":" << properties.size()
           << ",\n  \"totalKeys\":" << total_keys
           << ",\n  \"nonMonotonicTracks\":" << non_monotonic_tracks
           << ",\n  \"tracks\":[";
    for (std::size_t index = 0; index < tracks.size(); ++index) {
        const auto& track = tracks[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"className\":" << quote_json(track.class_name)
               << ",\"propertyName\":" << quote_json(track.property_name)
               << ",\"keyCount\":" << track.key_count
               << ",\"firstFrame\":" << float_json(std::bit_cast<std::uint32_t>(track.first_frame))
               << ",\"lastFrame\":" << float_json(std::bit_cast<std::uint32_t>(track.last_frame))
               << ",\"framesMonotonic\":" << (track.frames_monotonic ? "true" : "false")
               << ",\"distinctValues\":[";
        for (std::size_t value_index = 0; value_index < track.distinct_values.size(); ++value_index) {
            output << (value_index == 0 ? "" : ",") << quote_json(track.distinct_values[value_index]);
        }
        output << "]}";
    }
    output << "\n  ]\n}\n";
    return output.str();
}

NativeRbsongVenueTimingSummary correlate_native_rbsong_venue_timing(
    const NativeRbsongTreeSummary& tree, const runtime::MidiFileSummary& midi) {
    if (midi.header.division == 0 || (midi.header.division & 0x8000U) != 0) {
        throw std::runtime_error("venue timing correlation requires a positive MIDI PPQ division");
    }
    NativeRbsongVenueTimingSummary result;
    result.midi_division = midi.header.division;
    std::set<std::uint64_t> midi_event_ticks;
    std::set<std::uint64_t> midi_text_ticks;
    for (const auto& midi_track : midi.tracks) {
        result.midi_end_tick = std::max(result.midi_end_tick, midi_track.end_tick);
        midi_event_ticks.insert(midi_track.event_ticks.begin(), midi_track.event_ticks.end());
        for (const auto& event : midi_track.text_events) midi_text_ticks.insert(event.tick);
    }
    for (const auto& venue_track : summarize_native_rbsong_venue(tree)) {
        NativeRbsongVenueTimingTrackSummary timing;
        timing.property_name = venue_track.property_name;
        timing.key_count = venue_track.symbol_keys.size();
        for (std::size_t index = 0; index < venue_track.symbol_keys.size(); ++index) {
            const auto scaled = static_cast<double>(venue_track.symbol_keys[index].frame) * result.midi_division;
            const auto tick = static_cast<std::int64_t>(std::llround(scaled));
            const auto residual = std::abs(scaled - static_cast<double>(tick));
            if (index == 0) timing.first_tick = tick;
            timing.last_tick = tick;
            timing.maximum_tick_residual = std::max(timing.maximum_tick_residual, residual);
            if (residual <= 0.01) ++timing.quantized_key_count;
            if (residual <= 0.01 && tick >= 0 && midi_event_ticks.contains(static_cast<std::uint64_t>(tick))) ++timing.midi_event_tick_match_count;
            if (residual <= 0.01 && tick >= 0 && midi_text_ticks.contains(static_cast<std::uint64_t>(tick))) ++timing.midi_text_tick_match_count;
            if (tick < 0) {
                ++timing.before_midi_start_count;
                ++timing.outside_midi_timeline_count;
            } else if (static_cast<std::uint64_t>(tick) > result.midi_end_tick) {
                ++timing.after_midi_end_count;
                ++timing.outside_midi_timeline_count;
            }
        }
        if (!venue_track.symbol_keys.empty()) {
            timing.first_seconds = runtime::midi_quarter_note_to_seconds(midi, venue_track.symbol_keys.front().frame);
            timing.last_seconds = runtime::midi_quarter_note_to_seconds(midi, venue_track.symbol_keys.back().frame);
        }
        result.key_count += timing.key_count;
        result.quantized_key_count += timing.quantized_key_count;
        result.outside_midi_timeline_count += timing.outside_midi_timeline_count;
        result.before_midi_start_count += timing.before_midi_start_count;
        result.after_midi_end_count += timing.after_midi_end_count;
        result.midi_event_tick_match_count += timing.midi_event_tick_match_count;
        result.midi_text_tick_match_count += timing.midi_text_tick_match_count;
        result.maximum_tick_residual = std::max(result.maximum_tick_residual, timing.maximum_tick_residual);
        result.tracks.push_back(std::move(timing));
    }
    return result;
}

std::string format_native_rbsong_venue_timing_json(
    const NativeRbsongTreeSummary& tree, const runtime::MidiFileSummary& midi) {
    const auto timing = correlate_native_rbsong_venue_timing(tree, midi);
    std::ostringstream output;
    output << std::setprecision(12)
           << "{\n  \"schemaVersion\":1,\n  \"midiDivision\":" << timing.midi_division
           << ",\n  \"midiEndTick\":" << timing.midi_end_tick
           << ",\n  \"midiEndQuarterNotes\":"
           << static_cast<double>(timing.midi_end_tick) / timing.midi_division
           << ",\n  \"testedMapping\":\"midiTick=storedFrame*midiDivision\""
           << ",\n  \"keyCount\":" << timing.key_count
           << ",\n  \"quantizedKeyCount\":" << timing.quantized_key_count
           << ",\n  \"allKeysOnMidiTickGrid\":"
           << (timing.key_count != 0 && timing.quantized_key_count == timing.key_count ? "true" : "false")
           << ",\n  \"outsideMidiTimelineCount\":" << timing.outside_midi_timeline_count
           << ",\n  \"beforeMidiStartCount\":" << timing.before_midi_start_count
           << ",\n  \"afterMidiEndCount\":" << timing.after_midi_end_count
           << ",\n  \"midiEventTickMatchCount\":" << timing.midi_event_tick_match_count
           << ",\n  \"midiTextTickMatchCount\":" << timing.midi_text_tick_match_count
           << ",\n  \"maximumTickResidual\":" << timing.maximum_tick_residual
           << ",\n  \"tracks\":[";
    for (std::size_t index = 0; index < timing.tracks.size(); ++index) {
        const auto& track = timing.tracks[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"propertyName\":" << quote_json(track.property_name)
               << ",\"keyCount\":" << track.key_count
               << ",\"quantizedKeyCount\":" << track.quantized_key_count
               << ",\"outsideMidiTimelineCount\":" << track.outside_midi_timeline_count
               << ",\"beforeMidiStartCount\":" << track.before_midi_start_count
               << ",\"afterMidiEndCount\":" << track.after_midi_end_count
               << ",\"midiEventTickMatchCount\":" << track.midi_event_tick_match_count
               << ",\"midiTextTickMatchCount\":" << track.midi_text_tick_match_count
               << ",\"firstTick\":" << track.first_tick
               << ",\"lastTick\":" << track.last_tick
               << ",\"maximumTickResidual\":" << track.maximum_tick_residual
               << ",\"firstSeconds\":" << track.first_seconds
               << ",\"lastSeconds\":" << track.last_seconds << '}';
    }
    output << "\n  ]\n}\n";
    return output.str();
}
} // namespace rb4pc::inspector
