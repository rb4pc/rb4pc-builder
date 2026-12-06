#include "rb4pc/runtime/artwork_texture.hpp"

#include "rb4pc/inspector/texture_container.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include <memory>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 4096
#include <stb_image.h>

namespace rb4pc::runtime {
namespace {
struct Color {
    std::uint8_t red = 0;
    std::uint8_t green = 0;
    std::uint8_t blue = 0;
    std::uint8_t alpha = 255;
};

std::uint16_t read_u16(const unsigned char* bytes) {
    return static_cast<std::uint16_t>(bytes[0]) |
           static_cast<std::uint16_t>(bytes[1]) << 8U;
}

Color rgb565(std::uint16_t value) {
    const auto red = static_cast<std::uint8_t>((value >> 11U) & 0x1fU);
    const auto green = static_cast<std::uint8_t>((value >> 5U) & 0x3fU);
    const auto blue = static_cast<std::uint8_t>(value & 0x1fU);
    return {static_cast<std::uint8_t>((red << 3U) | (red >> 2U)),
            static_cast<std::uint8_t>((green << 2U) | (green >> 4U)),
            static_cast<std::uint8_t>((blue << 3U) | (blue >> 2U)), 255};
}

Color interpolate(const Color& left, const Color& right, unsigned left_weight,
                  unsigned right_weight, unsigned divisor) {
    return {static_cast<std::uint8_t>((left.red * left_weight + right.red * right_weight) / divisor),
            static_cast<std::uint8_t>((left.green * left_weight + right.green * right_weight) / divisor),
            static_cast<std::uint8_t>((left.blue * left_weight + right.blue * right_weight) / divisor), 255};
}

std::array<Color, 4> color_table(const unsigned char* block, bool allow_transparency) {
    const auto color0 = read_u16(block);
    const auto color1 = read_u16(block + 2);
    std::array<Color, 4> colors{rgb565(color0), rgb565(color1), {}, {}};
    if (!allow_transparency || color0 > color1) {
        colors[2] = interpolate(colors[0], colors[1], 2, 1, 3);
        colors[3] = interpolate(colors[0], colors[1], 1, 2, 3);
    } else {
        colors[2] = interpolate(colors[0], colors[1], 1, 1, 2);
        colors[3] = {0, 0, 0, 0};
    }
    return colors;
}

void store_block(DecodedArtwork& output, std::uint32_t block_x, std::uint32_t block_y,
                 const std::array<Color, 16>& colors) {
    for (std::uint32_t pixel_y = 0; pixel_y < 4; ++pixel_y) {
        for (std::uint32_t pixel_x = 0; pixel_x < 4; ++pixel_x) {
            const auto x = block_x * 4 + pixel_x;
            const auto y = block_y * 4 + pixel_y;
            if (x >= output.width || y >= output.height) continue;
            const auto& color = colors[pixel_y * 4 + pixel_x];
            output.pixels[static_cast<std::size_t>(y) * output.width + x] =
                static_cast<std::uint32_t>(color.alpha) << 24U |
                static_cast<std::uint32_t>(color.red) << 16U |
                static_cast<std::uint32_t>(color.green) << 8U |
                color.blue;
        }
    }
}

void decode_bc1_block(DecodedArtwork& output, std::uint32_t block_x, std::uint32_t block_y,
                      const unsigned char* block) {
    const auto palette = color_table(block, true);
    const auto indices = static_cast<std::uint32_t>(block[4]) |
                         static_cast<std::uint32_t>(block[5]) << 8U |
                         static_cast<std::uint32_t>(block[6]) << 16U |
                         static_cast<std::uint32_t>(block[7]) << 24U;
    std::array<Color, 16> colors{};
    for (std::uint32_t index = 0; index < 16; ++index)
        colors[index] = palette[(indices >> (index * 2U)) & 3U];
    store_block(output, block_x, block_y, colors);
}

void decode_bc3_block(DecodedArtwork& output, std::uint32_t block_x, std::uint32_t block_y,
                      const unsigned char* block) {
    std::array<std::uint8_t, 8> alpha{block[0], block[1]};
    if (alpha[0] > alpha[1]) {
        for (unsigned index = 1; index <= 6; ++index)
            alpha[index + 1] = static_cast<std::uint8_t>(((7 - index) * alpha[0] + index * alpha[1]) / 7);
    } else {
        for (unsigned index = 1; index <= 4; ++index)
            alpha[index + 1] = static_cast<std::uint8_t>(((5 - index) * alpha[0] + index * alpha[1]) / 5);
        alpha[6] = 0;
        alpha[7] = 255;
    }
    std::uint64_t alpha_indices = 0;
    for (unsigned index = 0; index < 6; ++index)
        alpha_indices |= static_cast<std::uint64_t>(block[2 + index]) << (index * 8U);
    const auto palette = color_table(block + 8, false);
    const auto color_indices = static_cast<std::uint32_t>(block[12]) |
                               static_cast<std::uint32_t>(block[13]) << 8U |
                               static_cast<std::uint32_t>(block[14]) << 16U |
                               static_cast<std::uint32_t>(block[15]) << 24U;
    std::array<Color, 16> colors{};
    for (std::uint32_t index = 0; index < 16; ++index) {
        colors[index] = palette[(color_indices >> (index * 2U)) & 3U];
        colors[index].alpha = alpha[(alpha_indices >> (index * 3U)) & 7U];
    }
    store_block(output, block_x, block_y, colors);
}
std::uint32_t composite_artwork_pixel(std::uint32_t source, std::uint32_t destination) {
    const auto source_alpha = source >> 24U;
    if (source_alpha == 0) return destination;
    if (source_alpha == 255) return source;

    const auto source_weight = source_alpha * 255U;
    const auto destination_weight = (destination >> 24U) * (255U - source_alpha);
    const auto weight = source_weight + destination_weight;
    std::uint32_t result = ((weight + 127U) / 255U) << 24U;
    for (const auto shift : {0U, 8U, 16U}) {
        const auto source_channel = (source >> shift) & 255U;
        const auto destination_channel = (destination >> shift) & 255U;
        const auto mixed = source_weight * source_channel + destination_weight * destination_channel;
        result |= ((mixed + weight / 2U) / weight) << shift;
    }
    return result;
}

DecodedArtwork decode_png_artwork(const std::vector<std::byte>& bytes, std::string_view path) {
    const auto* image = reinterpret_cast<const stbi_uc*>(bytes.data());
    const auto length = static_cast<int>(bytes.size());
    int width = 0, height = 0, channels = 0;
    if (!stbi_info_from_memory(image, length, &width, &height, &channels) ||
        width <= 0 || height <= 0 || width > 4096 || height > 4096)
        throw std::runtime_error("invalid PNG artwork dimensions: " + std::string(path));
    const auto rgba = std::unique_ptr<stbi_uc, decltype(&stbi_image_free)>(
        stbi_load_from_memory(image, length, &width, &height, &channels, STBI_rgb_alpha), stbi_image_free);
    if (!rgba) throw std::runtime_error("could not decode PNG artwork: " + std::string(path));
    DecodedArtwork output{static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), {}};
    output.pixels.resize(static_cast<std::size_t>(width) * height);
    for (std::size_t i = 0; i < output.pixels.size(); ++i) {
        const auto* pixel = rgba.get() + i * 4;
        output.pixels[i] = static_cast<std::uint32_t>(pixel[3]) << 24U |
                           static_cast<std::uint32_t>(pixel[0]) << 16U |
                           static_cast<std::uint32_t>(pixel[1]) << 8U | pixel[2];
    }
    return output;
}

DecodedArtwork decode_artwork(std::istream& input, std::size_t mip_level) {
    const auto texture = inspector::inspect_texture_container(input);
    if (texture.magic != 6 || texture.platform_version != 9 || texture.marker != 6 ||
        !texture.individual_mipmap_payloads || texture.mipmaps.empty())
        throw std::runtime_error("artwork is not a supported linear PC texture");
    if (mip_level >= texture.mipmaps.size()) throw std::runtime_error("artwork mipmap index is out of range");
    const auto& mip = texture.mipmaps[mip_level];
    const auto block_count = static_cast<std::uint64_t>((mip.width + 3) / 4) * ((mip.height + 3) / 4);
    const auto bc1_size = block_count * 8;
    const auto bc3_size = block_count * 16;
    if (mip.data_size != bc1_size && mip.data_size != bc3_size)
        throw std::runtime_error("artwork uses an unsupported texture compression");
    std::vector<unsigned char> payload(mip.data_size);
    input.clear();
    input.seekg(static_cast<std::streamoff>(mip.data_offset));
    input.read(reinterpret_cast<char*>(payload.data()), static_cast<std::streamsize>(payload.size()));
    if (!input) throw std::runtime_error("could not read artwork texture payload");
    DecodedArtwork output;
    output.width = static_cast<std::uint32_t>(mip.width);
    output.height = static_cast<std::uint32_t>(mip.height);
    output.pixels.resize(static_cast<std::size_t>(output.width) * output.height);
    const auto bytes_per_block = mip.data_size == bc1_size ? 8U : 16U;
    const auto blocks_wide = (output.width + 3) / 4;
    const auto blocks_high = (output.height + 3) / 4;
    for (std::uint32_t y = 0; y < blocks_high; ++y) {
        for (std::uint32_t x = 0; x < blocks_wide; ++x) {
            const auto* block = payload.data() + (static_cast<std::size_t>(y) * blocks_wide + x) * bytes_per_block;
            if (bytes_per_block == 8) decode_bc1_block(output, x, y, block);
            else decode_bc3_block(output, x, y, block);
        }
    }
    return output;
}

} // namespace

DecodedArtwork decode_artwork_texture(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("could not open artwork texture: " + path.string());
    return decode_artwork(input, 0);
}

DecodedArtwork decode_artwork_texture(const ArchiveFileSystem& archive, std::string_view internal_path,
                                      std::size_t mip_level) {
    const auto size = archive.file_size(internal_path);
    if (!size || *size > 64 * 1024 * 1024)
        throw std::runtime_error("missing or oversized artwork texture: " + std::string(internal_path));
    const auto bytes = archive.read(internal_path, 0, static_cast<std::size_t>(*size));
    if (internal_path.ends_with(".png")) {
        if (mip_level != 0) throw std::runtime_error("artwork mipmap index is out of range");
        return decode_png_artwork(bytes, internal_path);
    }
    std::istringstream input(std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size()), std::ios::binary);
    return decode_artwork(input, mip_level);
}

void render_artwork(SoftwareFramebuffer& framebuffer, const DecodedArtwork& artwork,
                    std::uint32_t x, std::uint32_t y,
                    std::uint32_t width, std::uint32_t height, std::uint8_t opacity) {
    if (artwork.width == 0 || artwork.height == 0 || artwork.pixels.empty() || width == 0 || height == 0)
        return;
    const auto clipped_width = std::min(width, framebuffer.width() > x ? framebuffer.width() - x : 0U);
    const auto clipped_height = std::min(height, framebuffer.height() > y ? framebuffer.height() - y : 0U);
    for (std::uint32_t destination_y = 0; destination_y < clipped_height; ++destination_y) {
        const auto source_y = static_cast<std::uint32_t>(
            static_cast<std::uint64_t>(destination_y) * artwork.height / height);
        for (std::uint32_t destination_x = 0; destination_x < clipped_width; ++destination_x) {
            const auto source_x = static_cast<std::uint32_t>(
                static_cast<std::uint64_t>(destination_x) * artwork.width / width);
            const auto texel = artwork.pixels[static_cast<std::size_t>(source_y) * artwork.width + source_x];
            const auto alpha = (texel >> 24) * opacity / 255;
            const auto source = (texel & 0xffffffU) | (alpha << 24);
            const auto index = static_cast<std::size_t>(y + destination_y) * framebuffer.width() + x + destination_x;
            const auto pixel = composite_artwork_pixel(source, framebuffer.pixels()[index]);
            framebuffer.set_pixel(x + destination_x, y + destination_y, pixel);
        }
    }
}

ArtworkFont load_artwork_font(const ArchiveFileSystem& archive, std::string_view prefix) {
    const auto metrics = std::string(prefix) + "/glyphs.txt";
    const auto size = archive.file_size(metrics);
    if (!size || *size > 256 * 1024) throw std::runtime_error("missing or oversized font metrics: " + metrics);
    const auto bytes = archive.read(metrics, 0, static_cast<std::size_t>(*size));
    std::istringstream input(std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    std::string signature;
    std::uint32_t width = 0, height = 0, count = 0;
    if (!(input >> signature >> width >> height >> count) || signature != "RB4PC-FONT-1" ||
        width == 0 || height == 0 || width > 4096 || height > 4096 || count == 0 || count > 4096)
        throw std::runtime_error("invalid font metrics header: " + metrics);
    ArtworkFont font;
    for (std::uint32_t index = 0; index < count; ++index) {
        std::uint32_t code = 0;
        AtlasGlyph glyph{};
        if (!(input >> code >> glyph.x >> glyph.y >> glyph.width >> glyph.height >> glyph.bearing >> glyph.advance) ||
            code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff) ||
            glyph.x > width || glyph.y > height || glyph.width > width - glyph.x || glyph.height > height - glyph.y ||
            glyph.bearing < -4096 || glyph.bearing > 4096 || glyph.advance < 0 || glyph.advance > 4096 ||
            !font.glyphs.emplace(code, glyph).second)
            throw std::runtime_error("invalid font glyph metrics: " + metrics);
    }
    if (input >> signature || !font.glyphs.contains('?')) throw std::runtime_error("invalid font glyph table: " + metrics);
    font.atlas = decode_artwork_texture(archive, std::string(prefix) + "/atlas.png");
    if (font.atlas.width != width || font.atlas.height != height)
        throw std::runtime_error("font atlas dimensions differ from metrics: " + metrics);
    return font;
}

namespace {
std::uint32_t next_artwork_codepoint(std::string_view& text) {
    const auto lead = static_cast<unsigned char>(text.front());
    text.remove_prefix(1);
    if (lead < 0x80) return lead;
    if (lead < 0xc2 || lead > 0xf4) return 0xfffd;
    const unsigned count = lead < 0xe0 ? 1U : lead < 0xf0 ? 2U : 3U;
    const std::uint32_t minimum = count == 1 ? 0x80U : count == 2 ? 0x800U : 0x10000U;
    auto code = static_cast<std::uint32_t>(lead & (0x7fU >> (count + 1U)));
    if (text.size() < count) return 0xfffd;
    for (unsigned i = 0; i < count; ++i) {
        const auto next = static_cast<unsigned char>(text[i]);
        if ((next & 0xc0U) != 0x80U) return 0xfffd;
        code = (code << 6U) | (next & 0x3fU);
    }
    text.remove_prefix(count);
    if (code < minimum || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) return 0xfffd;
    return code;
}
} // namespace

AtlasTextResult render_atlas_text(SoftwareFramebuffer& framebuffer, const ArtworkFont& font, std::string_view text,
                                 std::uint32_t x, std::uint32_t y, std::uint32_t max_width,
                                 std::uint32_t color) {
    AtlasTextResult result;
    const auto left = static_cast<std::int64_t>(x);
    const auto right = std::min<std::int64_t>(left + max_width, framebuffer.width());
    auto pen = left;
    while (!text.empty()) {
        const auto code = next_artwork_codepoint(text);
        const auto match = font.glyphs.find(code);
        const auto& glyph = match == font.glyphs.end() ? font.glyphs.at('?') : match->second;
        const auto start = pen + glyph.bearing;
        if (std::max(pen + glyph.advance, start + glyph.width) > right) {
            result.truncated = true;
            break;
        }
        if (match == font.glyphs.end()) ++result.replacements;
        for (std::uint32_t row = 0; row < glyph.height && static_cast<std::uint64_t>(y) + row < framebuffer.height(); ++row) {
            for (std::uint32_t column = 0; column < glyph.width; ++column) {
                const auto destination_x = start + column;
                if (destination_x < left) continue;
                const auto alpha = font.atlas.pixels[(static_cast<std::size_t>(glyph.y) + row) * font.atlas.width + glyph.x + column] >> 24U;
                if (alpha == 0) continue;
                const auto index = (static_cast<std::size_t>(y) + row) * framebuffer.width() + static_cast<std::size_t>(destination_x);
                const auto pixel = composite_artwork_pixel((color & 0xffffffU) | (alpha << 24U), framebuffer.pixels()[index]);
                framebuffer.set_pixel(static_cast<std::uint32_t>(destination_x), y + row, pixel);
            }
        }
        pen += glyph.advance;
    }
    return result;
}

} // namespace rb4pc::runtime
