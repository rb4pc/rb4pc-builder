#pragma once

#include "rb4pc/runtime/artwork_texture.hpp"
#include "rb4pc/runtime/timed_chart.hpp"
#include "rb4pc/runtime/window.hpp"

#include <array>
#include <cstddef>
#include <optional>

namespace rb4pc::runtime {

struct HighwayArtwork {
    DecodedArtwork surface;
    std::array<DecodedArtwork, 5> targets;
};

[[nodiscard]] std::optional<HighwayArtwork> load_highway_artwork(const ArchiveFileSystem& archive);

[[nodiscard]] std::optional<DecodedArtwork> load_static_gameplay_scene(const ArchiveFileSystem& archive);

struct HighwayHitEffect {
    const DecodedArtwork& texture;
    std::array<std::uint8_t, 5> intensity;
};

struct HighwayRenderOptions {
    double current_seconds = 0;
    double past_window_seconds = 0.15;
    double future_window_seconds = 2.0;
    bool drums = false;
    const HighwayArtwork* artwork = nullptr;
    const HighwayHitEffect* hit_effect = nullptr;
};

struct HighwayRenderStats {
    std::size_t visible_chords = 0;
    std::size_t rendered_gems = 0;
    std::size_t rendered_sustains = 0;
};

[[nodiscard]] HighwayRenderStats render_note_highway(
    SoftwareFramebuffer& framebuffer,
    const TimedFiveFretChart& chart,
    const HighwayRenderOptions& options);

} // namespace rb4pc::runtime
