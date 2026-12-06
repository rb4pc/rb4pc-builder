#pragma once

#include "rb4pc/runtime/window.hpp"
#include "rb4pc/runtime/archive_file_system.hpp"

#include <cstdint>
#include <filesystem>
#include <unordered_map>
#include <vector>

namespace rb4pc::runtime {

struct DecodedArtwork {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint32_t> pixels;
};

[[nodiscard]] DecodedArtwork decode_artwork_texture(const std::filesystem::path& path);
[[nodiscard]] DecodedArtwork decode_artwork_texture(const ArchiveFileSystem& archive, std::string_view internal_path,
                                                     std::size_t mip_level = 0);
void render_artwork(SoftwareFramebuffer& framebuffer, const DecodedArtwork& artwork,
                    std::uint32_t x, std::uint32_t y,
                    std::uint32_t width, std::uint32_t height, std::uint8_t opacity = 255);

struct AtlasGlyph {
    std::uint32_t x, y, width, height;
    int bearing, advance;
};

struct ArtworkFont {
    DecodedArtwork atlas;
    std::unordered_map<std::uint32_t, AtlasGlyph> glyphs;
};

struct AtlasTextResult {
    unsigned replacements = 0;
    bool truncated = false;
};

[[nodiscard]] ArtworkFont load_artwork_font(const ArchiveFileSystem& archive, std::string_view prefix);
AtlasTextResult render_atlas_text(SoftwareFramebuffer& framebuffer, const ArtworkFont& font, std::string_view text,
                                 std::uint32_t x, std::uint32_t y, std::uint32_t max_width,
                                 std::uint32_t color);

} // namespace rb4pc::runtime
