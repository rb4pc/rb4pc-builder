#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "rb4pc/inspector/native_rbsong.hpp"
#include "rb4pc/runtime/midi_parser.hpp"

namespace rb4pc::builder {

struct ForgeRbsongMetadata {
    std::uint64_t vocal_tonic_note = 0;
    std::uint64_t vocal_track_scroll_duration_ms = 2300;
    float global_tuning_offset = 0.0F;
    std::string drum_kit_patch = "fusion/patches/kit01.fusion";
};

struct ForgeRbsongWriteResult {
    std::filesystem::path destination;
    std::uintmax_t bytes = 0;
    std::string sha256;
    std::size_t intensity_track_count = 0;
    std::size_t venue_track_count = 0;
    std::size_t key_count = 0;
};

[[nodiscard]] inspector::NativeRbsongTreeSummary build_forge_rbsong(
    const runtime::MidiFileSummary& midi,
    const ForgeRbsongMetadata& metadata = {});
[[nodiscard]] ForgeRbsongWriteResult write_forge_rbsong(
    const runtime::MidiFileSummary& midi,
    const std::filesystem::path& destination,
    const ForgeRbsongMetadata& metadata = {});

} // namespace rb4pc::builder