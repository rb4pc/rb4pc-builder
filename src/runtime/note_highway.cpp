#include "rb4pc/runtime/note_highway.hpp"

#include "rb4pc/runtime/ui.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace rb4pc::runtime {
namespace {
constexpr std::array<std::uint32_t, 5> lane_colors = {
    0xff36b45a, 0xffd93a3a, 0xffe2c23a, 0xff3b78dc, 0xffe88735};
constexpr std::array drum_colors{0xffe88735U, 0xffd93a3aU, 0xffe2c23aU, 0xff3b78dcU, 0xff36b45aU};
}

std::optional<HighwayArtwork> load_highway_artwork(const ArchiveFileSystem& archive) {
    constexpr std::string_view track = "pc/songs_download/catalog/gameplay/track_surface.png_pc";
    constexpr std::string_view fret = "pc/songs_download/catalog/gameplay/fret_target.png_pc";
    if (!archive.contains(track) && !archive.contains(fret)) return std::nullopt;
    HighwayArtwork artwork{decode_artwork_texture(archive, track), {}};
    const auto atlas = decode_artwork_texture(archive, fret);
    if (atlas.width != 512 || atlas.height != 512)
        throw std::runtime_error("Unsupported fret-target atlas dimensions");
    // The first horizontal target band supplies the silhouette and
    // shading. Lane colors belong to the RB4PC gameplay palette.
    constexpr std::uint32_t band_y = 120, band_height = 112;
    for (std::size_t lane = 0; lane < artwork.targets.size(); ++lane) {
        auto& target = artwork.targets[lane];
        target.width = atlas.width;
        target.height = band_height;
        target.pixels.reserve(target.width * target.height);
        for (std::uint32_t y = band_y; y < band_y + band_height; ++y) {
            for (std::uint32_t x = 0; x < atlas.width; ++x) {
                const auto pixel = atlas.pixels[y * atlas.width + x];
                const auto shade = 96U + ((pixel >> 16) & 255U) * 159U / 255U;
                const auto tint = [&](unsigned shift) {
                    return (((lane_colors[lane] >> shift) & 255U) * shade / 255U) << shift;
                };
                target.pixels.push_back((pixel & 0xff000000U) | tint(16) | tint(8) | tint(0));
            }
        }
    }
    return artwork;
}

std::optional<DecodedArtwork> load_static_gameplay_scene(const ArchiveFileSystem& archive) {
    constexpr std::string_view mesh_path = "pc/songs_download/catalog/gameplay/scene_mesh.txt";
    constexpr std::string_view material_path = "pc/songs_download/catalog/gameplay/scene_material.png";
    if (!archive.contains(mesh_path) && !archive.contains(material_path)) return std::nullopt;
    const auto size = archive.file_size(mesh_path);
    if (!size || *size > 512 * 1024)
        throw std::runtime_error("Missing or oversized static scene mesh: " + std::string(mesh_path));
    const auto bytes = archive.read(mesh_path, 0, static_cast<std::size_t>(*size));
    std::istringstream input(std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    input.imbue(std::locale::classic());
    std::size_t vertices = 0, triangles = 0;
    std::string signature;
    if (!(input >> signature >> vertices >> triangles) || signature != "RB4PC-STATIC-MESH-1" ||
        vertices < 3 || vertices > 4096 || triangles < 1 || triangles > 8192)
        throw std::runtime_error("Invalid static scene mesh header");
    const auto texture = decode_artwork_texture(archive, material_path);
    constexpr int width = 180, height = 160;
    DecodedArtwork image{width, height, std::vector<std::uint32_t>(width * height)};
    std::vector<double> depths(width * height, std::numeric_limits<double>::infinity());
    struct Vertex { double x, y, depth, u, v; };
    std::vector<Vertex> points;
    points.reserve(vertices);
    for (std::size_t i = 0; i < vertices; ++i) {
        double x, y, z, u, v;
        if (!(input >> x >> y >> z >> u >> v) ||
            !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
            std::abs(x) > 10000 || std::abs(y) > 10000 || std::abs(z) > 10000 ||
            !(u >= 0 && u <= 1 && v >= 0 && v <= 1))
            throw std::runtime_error("Invalid static scene mesh vertex");
        // Fixed orthographic test camera. Rotate around the vertical axis
        // and then tilt the camera so the ground plane has visible depth.
        const auto forward = -0.342 * x + 0.940 * z;
        points.push_back({90 + 0.940 * x + 0.342 * z, 80 - 0.6 * forward - 0.8 * y,
                          0.8 * forward - 0.6 * y, u, v});
    }
    const auto edge = [](const Vertex& a, const Vertex& b, double x, double y) {
        return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
    };
    for (std::size_t i = 0; i < triangles; ++i) {
        std::size_t ia, ib, ic;
        if (!(input >> ia >> ib >> ic) || ia >= vertices || ib >= vertices || ic >= vertices)
            throw std::runtime_error("Invalid static scene mesh triangle");
        const auto& a = points[ia];
        const auto& b = points[ib];
        const auto& c = points[ic];
        const auto area = edge(a, b, c.x, c.y);
        if (std::abs(area) < 0.000001) continue;
        const int left = std::max(0, static_cast<int>(std::floor(std::min({a.x, b.x, c.x}))));
        const int right = std::min(width - 1, static_cast<int>(std::ceil(std::max({a.x, b.x, c.x}))));
        const int top = std::max(0, static_cast<int>(std::floor(std::min({a.y, b.y, c.y}))));
        const int bottom = std::min(height - 1, static_cast<int>(std::ceil(std::max({a.y, b.y, c.y}))));
        for (int y = top; y <= bottom; ++y) {
            for (int x = left; x <= right; ++x) {
                const auto wa = edge(b, c, x + 0.5, y + 0.5) / area;
                const auto wb = edge(c, a, x + 0.5, y + 0.5) / area;
                const auto wc = 1 - wa - wb;
                if (wa < 0 || wb < 0 || wc < 0) continue;
                const auto index = static_cast<std::size_t>(y * width + x);
                const auto depth = wa * a.depth + wb * b.depth + wc * c.depth;
                if (depth >= depths[index]) continue;
                const auto u = std::clamp(wa * a.u + wb * b.u + wc * c.u, 0.0, 1.0);
                const auto v = std::clamp(wa * a.v + wb * b.v + wc * c.v, 0.0, 1.0);
                const auto tx = static_cast<unsigned>(u * (texture.width - 1));
                const auto ty = static_cast<unsigned>(v * (texture.height - 1));
                const auto color = texture.pixels[ty * texture.width + tx];
                if (color >> 24) {
                    image.pixels[index] = color;
                    depths[index] = depth;
                }
            }
        }
    }
    if (input >> signature) throw std::runtime_error("Unexpected static scene mesh data");
    return image;
}

HighwayRenderStats render_note_highway(
    SoftwareFramebuffer& fb,
    const TimedFiveFretChart& chart,
    const HighwayRenderOptions& options) {
    if (options.current_seconds < 0 || options.past_window_seconds <= 0 || options.future_window_seconds <= 0)
        throw std::runtime_error("invalid note-highway time window");
    fb.clear(0xff0d1016);
    const auto& colors = options.drums ? drum_colors : lane_colors;
    const auto highway_width = std::min<std::uint32_t>(fb.width(), 300);
    const auto lane_width = highway_width / 5;
    if (lane_width == 0 || fb.height() < 16) return {};
    const auto highway_x = (fb.width() - lane_width * 5) / 2;
    const auto hit_y = fb.height() - 24;
    const auto* artwork = options.drums ? nullptr : options.artwork;
    fill_rect(fb, {highway_x, 0, lane_width * 5, fb.height()}, 0xff181d27);
    if (artwork)
        render_artwork(fb, artwork->surface, highway_x, 0, lane_width * 5, fb.height());
    for (std::uint32_t lane = 0; lane <= 5; ++lane)
        fill_rect(fb, {highway_x + std::min(lane, 5U) * lane_width, 0, 1, fb.height()}, 0xff424b5c);
    fill_rect(fb, {highway_x, hit_y, lane_width * 5, 3}, 0xfff0f2f5);
    if (artwork) {
        for (std::uint32_t lane = 0; lane < artwork->targets.size(); ++lane)
            render_artwork(fb, artwork->targets[lane], highway_x + lane * lane_width + 1,
                           hit_y > 8 ? hit_y - 8 : 0, lane_width - 1, 18);
    }

    if (options.hit_effect) {
        for (std::uint32_t lane = 0; lane < options.hit_effect->intensity.size(); ++lane) {
            const auto opacity = options.hit_effect->intensity[lane];
            if (opacity)
                render_artwork(fb, options.hit_effect->texture, highway_x + lane * lane_width + 1,
                               hit_y > 12 ? hit_y - 12 : 0, lane_width - 1, 24, opacity);
        }
    }
    const auto y_for_time = [&](double seconds) {
        const auto delta = seconds - options.current_seconds;
        const auto pixels = delta >= 0
            ? delta / options.future_window_seconds * static_cast<double>(hit_y)
            : delta / options.past_window_seconds * 21.0;
        return static_cast<int>(std::lround(static_cast<double>(hit_y) - pixels));
    };
    const auto visible = visible_five_fret_chords(chart, options.current_seconds,
                                                   options.past_window_seconds,
                                                   options.future_window_seconds);
    HighwayRenderStats stats; stats.visible_chords = visible.size();
    for (const auto index : visible) {
        const auto& chord = chart.chords[index];
        const bool in_overdrive_phrase = std::any_of(
            chart.overdrive_phrases.begin(), chart.overdrive_phrases.end(),
            [index](const auto& phrase) { return index >= phrase.first && index < phrase.second; });
        const auto gem_y = std::clamp(y_for_time(chord.start_seconds), 0, static_cast<int>(fb.height()) - 1);
        const auto end_y = std::clamp(y_for_time(chord.end_seconds), 0, static_cast<int>(fb.height()) - 1);
        for (std::uint32_t lane = 0; lane < 5; ++lane) {
            if ((chord.lane_mask & (1U << lane)) == 0) continue;
            const auto x = highway_x + lane * lane_width;
            if (chord.end_seconds > chord.start_seconds) {
                const auto top = static_cast<std::uint32_t>(std::min(gem_y, end_y));
                const auto height = static_cast<std::uint32_t>(std::abs(end_y - gem_y) + 1);
                fill_rect(fb, {x + lane_width / 2 - 3, top, 6, height}, colors[lane] & 0xff9f9f9fU);
                ++stats.rendered_sustains;
            }
            const auto y = static_cast<std::uint32_t>(gem_y > 4 ? gem_y - 4 : 0);
            const auto gem_width = lane_width > 6 ? lane_width - 6 : lane_width;
            fill_rect(fb, {x + 3, y, gem_width, 9}, colors[lane]);
            if (options.drums && (chord.cymbal_mask & (1U << lane)) != 0)
                fill_rect(fb, {x + lane_width / 2 - 5, y - std::min(y, 3U), 10, 3}, 0xfff0f2f5);
            if (in_overdrive_phrase) fill_rect(fb, {x + 3, y, gem_width, 2}, 0xffffd166);
            if (chart.is_solo_note(index)) {
                fill_rect(fb, {x + 3, y + 7, gem_width, 2}, 0xff7adfff);
            } else if (chord.hopo) {
                fill_rect(fb, {x + lane_width / 2 - 3, y + 2, 6, 5}, 0xfff0f2f5);
            }
            ++stats.rendered_gems;
        }
    }
    return stats;
}

} // namespace rb4pc::runtime
