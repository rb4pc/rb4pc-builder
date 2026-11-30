#include "rb4pc/builder/rbsong_writer.hpp"

#include <bit>
#include <limits>
#include <map>
#include <stdexcept>
#include <utility>

#include "rb4pc/inspector/sha256.hpp"

namespace rb4pc::builder {
namespace {
using inspector::NativeRbsongComponentSummary;
using inspector::NativeRbsongHeader;
using inspector::NativeRbsongInlineResourceSummary;
using inspector::NativeRbsongLayerSummary;
using inspector::NativeRbsongObjectSummary;
using inspector::NativeRbsongPropertySummary;
using inspector::NativeRbsongTreeSummary;
using inspector::NativeRbsongTypeDescription;
using inspector::NativeRbsongValue;

NativeRbsongTypeDescription primitive(std::int32_t code, std::string name) {
    NativeRbsongTypeDescription type;
    type.code = code;
    type.name = std::move(name);
    return type;
}

NativeRbsongTypeDescription structure(std::vector<std::string> names,
                                      std::vector<NativeRbsongTypeDescription> children) {
    NativeRbsongTypeDescription type;
    type.code = 15;
    type.name = "struct";
    type.struct_reference_count = 0;
    type.child_names = std::move(names);
    type.children = std::move(children);
    return type;
}

NativeRbsongTypeDescription array_of(NativeRbsongTypeDescription child) {
    NativeRbsongTypeDescription type;
    type.code = 256 | child.code;
    type.name = "array<" + child.name + ">";
    type.children.push_back(std::move(child));
    return type;
}

NativeRbsongValue unsigned_value(std::int32_t code, std::uint64_t value) {
    NativeRbsongValue result;
    result.type_code = code;
    result.kind = "unsigned";
    result.unsigned_fields.push_back(value);
    return result;
}

NativeRbsongValue signed_value(std::int32_t code, std::int64_t value) {
    NativeRbsongValue result;
    result.type_code = code;
    result.kind = "signed";
    result.signed_fields.push_back(value);
    return result;
}

NativeRbsongValue float_value(float value) {
    NativeRbsongValue result;
    result.type_code = 0;
    result.kind = "float";
    result.float_bits.push_back(std::bit_cast<std::uint32_t>(value));
    return result;
}

NativeRbsongValue string_value(std::string value) {
    NativeRbsongValue result;
    result.type_code = 11;
    result.kind = "string";
    result.strings.push_back(std::move(value));
    return result;
}

NativeRbsongValue resource_path_value(std::string value) {
    NativeRbsongValue result;
    result.type_code = 12;
    result.kind = "resource_path";
    result.unsigned_fields.push_back(0);
    result.strings.push_back(std::move(value));
    return result;
}

NativeRbsongValue struct_value(std::vector<NativeRbsongValue> children) {
    NativeRbsongValue result;
    result.type_code = 15;
    result.kind = "struct";
    result.children = std::move(children);
    return result;
}

NativeRbsongValue array_value(std::int32_t code, std::vector<NativeRbsongValue> children) {
    NativeRbsongValue result;
    result.type_code = code;
    result.kind = "array";
    result.children = std::move(children);
    return result;
}

NativeRbsongPropertySummary property(std::string name, std::string display_type,
                                     NativeRbsongTypeDescription type,
                                     NativeRbsongValue value) {
    NativeRbsongPropertySummary result;
    result.name = std::move(name);
    result.type = std::move(display_type);
    result.type_descriptor = std::move(type);
    result.typed_value = std::move(value);
    inspector::synchronize_native_rbsong_property_value(result);
    return result;
}

NativeRbsongComponentSummary component(std::string name, std::int64_t unknown,
                                       std::vector<NativeRbsongPropertySummary> properties) {
    NativeRbsongComponentSummary result;
    result.name = name;
    result.secondary_name = std::move(name);
    result.revision = 3;
    result.unknown = unknown;
    result.properties = std::move(properties);
    return result;
}

NativeRbsongPropertySummary uint32_property(std::string name, std::uint32_t value) {
    return property(std::move(name), "uint32", primitive(7, "uint32"), unsigned_value(7, value));
}
NativeRbsongPropertySummary uint64_property(std::string name, std::uint64_t value) {
    return property(std::move(name), "uint64", primitive(8, "uint64"), unsigned_value(8, value));
}
NativeRbsongPropertySummary int_property(std::string name, std::int32_t value) {
    return property(std::move(name), "int32", primitive(3, "int32"), signed_value(3, value));
}
NativeRbsongPropertySummary bool_property(std::string name, bool value) {
    return property(std::move(name), "bool", primitive(9, "bool"), unsigned_value(9, value ? 1 : 0));
}
NativeRbsongPropertySummary float_property(std::string name, float value) {
    return property(std::move(name), "float", primitive(0, "float"), float_value(value));
}
NativeRbsongPropertySummary symbol_property(std::string name, std::string value) {
    return property(std::move(name), "symbol", primitive(11, "symbol"), string_value(std::move(value)));
}
NativeRbsongPropertySummary resource_property(std::string name, std::string value) {
    return property(std::move(name), "resource_path", primitive(12, "resource_path"),
                    resource_path_value(std::move(value)));
}

NativeRbsongTypeDescription vec3_type() {
    return structure({"x", "y", "z"},
                     {primitive(0, "float"), primitive(0, "float"), primitive(0, "float")});
}

NativeRbsongValue vec3_value(float x, float y, float z) {
    return struct_value({float_value(x), float_value(y), float_value(z)});
}

NativeRbsongPropertySummary identity_transform_property() {
    auto type = structure({"basis_x", "basis_y", "basis_z", "translate"},
                          {vec3_type(), vec3_type(), vec3_type(), vec3_type()});
    auto value = struct_value({vec3_value(1, 0, 0), vec3_value(0, 1, 0),
                               vec3_value(0, 0, 1), vec3_value(0, 0, 0)});
    return property("icon_cam_xfm",
                    "struct{basis_x:struct{x:float,y:float,z:float},basis_y:struct{x:float,y:float,z:float},basis_z:struct{x:float,y:float,z:float},translate:struct{x:float,y:float,z:float}}",
                    std::move(type), std::move(value));
}

NativeRbsongComponentSummary editor_component(std::uint32_t capabilities) {
    return component("Editor", 2, {uint32_property("capabilities", capabilities)});
}

NativeRbsongComponentSummary entity_header_component() {
    auto byte = primitive(5, "uint8");
    auto icon_type = array_of(byte);
    return component("EntityHeader", 1, {
        bool_property("copy_on_instance", true), bool_property("drives_parent", false),
        bool_property("static", false), int_property("instance_polling_mode", 0),
        int_property("num_instances", 0), int_property("num_meshes", 0),
        int_property("num_particles", 0), int_property("num_propanims", 0),
        int_property("num_lights", 0), int_property("num_verts", 0),
        int_property("num_faces", 0), int_property("changelist", 0),
        bool_property("icon_cam_initialized", false), float_property("icon_cam_near", 0.1F),
        float_property("icon_cam_far", 1000.0F), identity_transform_property(),
        property("icon_data", "array<uint8>", std::move(icon_type), array_value(261, {}))
    });
}

NativeRbsongObjectSummary object(std::int16_t layer, std::int32_t index, std::string name,
                                 std::vector<NativeRbsongComponentSummary> components) {
    NativeRbsongObjectSummary result;
    result.packed_id = (static_cast<std::int32_t>(layer) << 16) | (index & 4095);
    result.layer = layer;
    result.index = index;
    result.revision = 2;
    result.name = std::move(name);
    result.components = std::move(components);
    return result;
}

NativeRbsongValue frame_symbol_value(float frame, const std::string& symbol) {
    return struct_value({float_value(frame), string_value(symbol)});
}

NativeRbsongPropertySummary keys_property(
    const std::vector<std::pair<float, std::string>>& keys) {
    auto item_type = structure({"frame", "value"},
                               {primitive(0, "float"), primitive(11, "symbol")});
    auto type = array_of(std::move(item_type));
    std::vector<NativeRbsongValue> values;
    values.reserve(keys.size());
    for (const auto& [frame, symbol] : keys) values.push_back(frame_symbol_value(frame, symbol));
    return property("keys", "array<struct{frame:float,value:symbol}>", std::move(type),
                    array_value(271, std::move(values)));
}

NativeRbsongPropertySummary driven_property(const std::string& target) {
    NativeRbsongValue value;
    value.type_code = 16;
    value.kind = "driven_prop";
    value.signed_fields = {0, 0, 0, 1};
    value.strings = {"RBVenueAuthoring", target};
    return property("driven_prop", "driven_prop", primitive(16, "driven_prop"), std::move(value));
}

NativeRbsongObjectSummary animation_object(std::int16_t index, const std::string& target,
                                           const std::vector<std::pair<float, std::string>>& keys) {
    auto prop_keys = component("PropKeysSymCom", 0, {
        keys_property(keys), int_property("interpolation", 0), driven_property(target)
    });
    prop_keys.secondary_name = "PropKeys";
    return object(index, index, "Keys type 11", {
        editor_component(62), std::move(prop_keys)
    });
}

std::vector<std::pair<float, std::string>> intensity_keys(
    const runtime::MidiTrackSummary& track, std::uint16_t division) {
    static const std::map<std::string, std::string> values{
        {"[idle_realtime]", "idle_realtime"}, {"[idle]", "idle"},
        {"[idle_intense]", "idle_intense"}, {"[play]", "play"},
        {"[mellow]", "mellow"}, {"[intense]", "intense"},
        {"[play_solo]", "play_solo"}, {"[tambourine_start]", "tambourine_start"},
        {"[tambourine_end]", "tambourine_end"}, {"[cowbell_start]", "cowbell_start"},
        {"[cowbell_end]", "cowbell_end"}, {"[clap_start]", "clap_start"},
        {"[clap_end]", "clap_end"}, {"[ride_side_true]", "ride_side_true"},
        {"[ride_side_false]", "ride_side_false"}
    };
    std::vector<std::pair<float, std::string>> result;
    for (const auto& event : track.text_events) {
        const auto found = values.find(event.text);
        if (found != values.end())
            result.emplace_back(static_cast<float>(event.tick) / division, found->second);
    }
    return result;
}

NativeRbsongHeader header() {
    NativeRbsongHeader result;
    result.resource_version = 14;
    result.inline_layer_names = {""};
    result.entity_version = 20;
    return result;
}

NativeRbsongLayerSummary layer(std::vector<NativeRbsongObjectSummary> objects) {
    NativeRbsongLayerSummary result;
    result.version = 20;
    result.file_slot_index = 0;
    result.total_object_layers = static_cast<std::int16_t>(objects.size());
    result.inline_marker = 14;
    result.objects = std::move(objects);
    return result;
}

} // namespace

NativeRbsongTreeSummary build_forge_rbsong(const runtime::MidiFileSummary& midi,
                                           const ForgeRbsongMetadata& metadata) {
    if (midi.header.division == 0) throw std::runtime_error("Forge RBSong writer requires a nonzero MIDI division");
    if (metadata.drum_kit_patch.empty()) throw std::runtime_error("Forge RBSong drum kit patch is empty");

    NativeRbsongObjectSummary outer_root = object(0, 0, "root", {
        editor_component(50), entity_header_component(),
        component("RBSongMetadata", 4, {
            symbol_property("tempo", "medium"),
            uint64_property("vocal_tonic_note", metadata.vocal_tonic_note),
            uint64_property("vocal_track_scroll_duration_ms", metadata.vocal_track_scroll_duration_ms),
            float_property("global_tuning_offset", metadata.global_tuning_offset),
            symbol_property("band_fail_sound_event", ""),
            resource_property("vocal_percussion_patch", "fusion/patches/vox_perc_tambourine.fusion"),
            resource_property("drum_kit_patch", metadata.drum_kit_patch),
            symbol_property("improv_solo_patch", "gtrsolo_amer_03"),
            int_property("dynamic_drum_fill_override", 10),
            float_property("improv_solo_volume_db", -9.0F)
        }),
        component("RBVenueAuthoring", 0, {
            int_property("part2_instrument", 2), int_property("part3_instrument", 0),
            int_property("part4_instrument", 1)
        })
    });

    std::vector<NativeRbsongObjectSummary> animations;
    animations.push_back(object(0, 0, "root", {
        editor_component(50), entity_header_component(),
        component("PropAnim", 0, {
            float_property("frame_range_start", std::bit_cast<float>(0x7f7ffffdU)),
            float_property("frame_range_end", std::bit_cast<float>(0xff7ffffdU)),
            int_property("time_units", 0), bool_property("is_looping", false)
        })
    }));

    static const std::map<std::string, std::string> part_map{
        {"PART BASS", "bass_intensity"}, {"PART GUITAR", "guitar_intensity"},
        {"PART DRUMS", "drum_intensity"}, {"PART VOCALS", "mic_intensity"}
    };
    std::map<std::string, std::size_t> inserted;
    std::vector<std::pair<std::string, std::vector<std::pair<float, std::string>>>> intensities;
    for (const auto& track : midi.tracks) {
        const auto mapped = part_map.find(track.name);
        if (mapped == part_map.end()) continue;
        auto keys = intensity_keys(track, midi.header.division);
        const auto existing = inserted.find(mapped->second);
        if (existing == inserted.end()) {
            inserted[mapped->second] = intensities.size();
            intensities.emplace_back(mapped->second, std::move(keys));
        } else intensities[existing->second].second = std::move(keys);
    }
    std::int16_t index = 1;
    for (const auto& [target, keys] : intensities)
        animations.push_back(animation_object(index++, target, keys));

    const std::vector<std::pair<std::string, std::string>> defaults{
        {"shot_bg", "coop_all_far"}, {"shot_bk", "coop_all_far"},
        {"shot_gk", "coop_all_far"}, {"crowd", "crowd_realtime"},
        {"world_event", "none"}, {"part2_sing", "singalong_off"},
        {"part3_sing", "singalong_off"}, {"part4_sing", "singalong_off"},
        {"lightpreset", "silhouettes"}, {"postproc", "profilm_a"},
        {"lightpreset_keyframe", "next"}, {"spot_bass", "off"},
        {"spot_guitar", "off"}, {"spot_drums", "off"},
        {"spot_keyboard", "off"}, {"spot_vocal", "off"},
        {"shot_5", "coop_all_far"}, {"stagekit_fog", "off"}
    };
    for (const auto& [target, value] : defaults)
        animations.push_back(animation_object(index++, target, {{0.0F, value}}));

    NativeRbsongInlineResourceSummary venue;
    venue.type = "PropAnimResource";
    venue.path = "venue_authoring_data";
    venue.header = header();
    venue.layers = {layer(std::move(animations))};
    venue.inline_resources = {{}};

    NativeRbsongTreeSummary result;
    result.header = header();
    result.layers = {layer({std::move(outer_root)})};
    result.inline_resources = {{std::move(venue)}};
    return result;
}

ForgeRbsongWriteResult write_forge_rbsong(const runtime::MidiFileSummary& midi,
                                           const std::filesystem::path& destination,
                                           const ForgeRbsongMetadata& metadata) {
    auto tree = build_forge_rbsong(midi, metadata);
    auto staging = destination;
    staging += ".rb4pc-part";
    if (destination.empty() || std::filesystem::exists(destination) || std::filesystem::exists(staging))
        throw std::runtime_error("Forge RBSong destination or staging path is invalid or already exists");
    try {
        inspector::write_native_rbsong_tree(tree, staging);
        const auto strict = inspector::read_native_rbsong_tree(staging);
        if (inspector::serialize_native_rbsong_tree(strict) != inspector::serialize_native_rbsong_tree(tree))
            throw std::runtime_error("Forge RBSong strict round-trip mismatch");
        std::filesystem::rename(staging, destination);
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(staging, ignored);
        throw;
    }
    ForgeRbsongWriteResult result;
    result.destination = destination;
    result.bytes = std::filesystem::file_size(destination);
    result.sha256 = inspector::sha256_file(destination);
    const auto& objects = tree.inline_resources.at(0).at(0).layers.at(0).objects;
    result.venue_track_count = objects.size() - 1;
    for (std::size_t i = 1; i < objects.size(); ++i) {
        const auto& properties = objects[i].components.at(1).properties;
        result.key_count += properties.at(0).typed_value.children.size();
        const auto& target = properties.at(2).typed_value.strings.at(1);
        if (target.ends_with("_intensity")) ++result.intensity_track_count;
    }
    return result;
}

} // namespace rb4pc::builder