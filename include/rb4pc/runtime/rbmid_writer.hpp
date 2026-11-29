#pragma once

#include "rb4pc/runtime/midi_parser.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace rb4pc::runtime {

struct RB4LyricPrefix {
    std::vector<std::uint8_t> bytes;
    std::size_t track_count = 0;
    std::size_t lyric_count = 0;
};

[[nodiscard]] RB4LyricPrefix build_rb4_lyric_prefix(const MidiFileSummary& midi);
void write_rb4_lyric_prefix(const std::filesystem::path& output_path,
                            const RB4LyricPrefix& prefix);

} // namespace rb4pc::runtime