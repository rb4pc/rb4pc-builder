#include <sstream>
#include "rb4pc/runtime/song_browser.hpp"

#include "rb4pc/runtime/artwork_texture.hpp"
#include "rb4pc/runtime/controller_icons.hpp"
#include "rb4pc/runtime/text.hpp"
#include "rb4pc/runtime/ui.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <tuple>
#include <utility>
#include <stdexcept>

namespace rb4pc::runtime {

SongBrowserModel::SongBrowserModel(const SongLibrary& library) : library_(&library) {
    refresh();
}
namespace {
std::string search_key(std::string value) {
    for (auto& character : value) {
        if (character == '_') character = ' ';
        else character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    }
    return value;
}
} // namespace

void SongBrowserModel::set_query(std::string query) {
    query_ = std::move(query);
    refresh();
}

void SongBrowserModel::cycle_sort() {
    sort_ = (sort_ + 1) % 3;
    refresh();
}

std::string_view SongBrowserModel::sort_label() const {
    constexpr std::array labels{"FILE NAME", "TITLE", "ARTIST"};
    return labels[sort_];
}

void SongBrowserModel::refresh() {
    visible_indices_.clear();
    valid_indices_.clear();
    const auto query = search_key(query_);
    for (std::size_t index = 0; index < library_->entries.size(); ++index) {
        const auto& entry = library_->entries[index];
        if (search_key(entry.short_name + " " + entry.title + " " + entry.artist).find(query) != std::string::npos)
            visible_indices_.push_back(index);
    }
    const auto key = [&](std::size_t index) {
        const auto& entry = library_->entries[index];
        const auto title = search_key(entry.title.empty() ? entry.short_name : entry.title);
        return std::tuple{sort_ == 2 ? search_key(entry.artist) : title, title, entry.short_name};
    };
    if (sort_ != 0)
        std::stable_sort(visible_indices_.begin(), visible_indices_.end(), [&](auto a, auto b) { return key(a) < key(b); });
    for (const auto index : visible_indices_)
        if (library_->entries[index].valid) valid_indices_.push_back(index);
    const auto match = preferred_index_ ? std::find(valid_indices_.begin(), valid_indices_.end(), *preferred_index_)
                                        : valid_indices_.end();
    selected_ = match == valid_indices_.end() ? 0 : static_cast<std::size_t>(match - valid_indices_.begin());
    if (!preferred_index_ && !empty()) preferred_index_ = selected_library_index();
}

void SongBrowserModel::move(int delta) {
    if (valid_indices_.empty()) return;
    const auto count = static_cast<long long>(valid_indices_.size());
    auto next = (static_cast<long long>(selected_) + delta) % count;
    if (next < 0) next += count;
    selected_ = static_cast<std::size_t>(next);
    preferred_index_ = selected_library_index();
}
bool SongBrowserModel::empty() const { return valid_indices_.empty(); }
std::size_t SongBrowserModel::selected_library_index() const {
    if (empty()) throw std::runtime_error("song browser has no valid selection");
    return valid_indices_[selected_];
}
const SongLibraryEntry& SongBrowserModel::selected() const {
    return library_->entries[selected_library_index()];
}
std::size_t SongBrowserModel::valid_count() const { return valid_indices_.size(); }

CatalogArtwork load_catalog_artwork(const ArchiveFileSystem& archive, std::string_view manifest) {
    constexpr std::string_view prefix = "pc/songs_download/catalog/";
    const auto size = archive.file_size(manifest);
    if (!size || *size == 0 || *size > 1024)
        throw std::runtime_error("missing or invalid catalog resource: " + std::string(manifest));
    const auto bytes = archive.read(manifest, 0, static_cast<std::size_t>(*size));
    std::istringstream input(std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    std::string signature, texture, trailing;
    unsigned pixels = 0;
    std::optional<DifficultyArtworkBounds> bounds;
    input >> signature >> texture;
    if (signature == "RB4PC-DIFFICULTY-1" && manifest == "pc/songs_download/catalog/difficulty.panel") {
        DifficultyArtworkBounds box{};
        if (!(input >> box.x >> box.y >> box.width >> box.height) ||
            box.x < 980 || box.x > 1248 || box.y < 64 || box.y > 400 ||
            box.width < 32 || box.width > 128 || box.height < 32 || box.height > 128 ||
            box.width > 1280 - box.x)
            throw std::runtime_error("invalid difficulty panel bounds: " + std::string(manifest));
        pixels = box.width;
        bounds = box;
    } else if (signature != "RB4PC-CATALOG-1" || !(input >> pixels)) {
        throw std::runtime_error("invalid catalog layout: " + std::string(manifest));
    }
    if (pixels < 32 || pixels > 128 || (input >> trailing) ||
        !texture.ends_with(".png_pc") || texture.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-.") != std::string::npos)
        throw std::runtime_error("invalid catalog layout: " + std::string(manifest));
    const auto internal_path = std::string(prefix) + texture;
    CatalogArtwork artwork{decode_artwork_texture(archive, internal_path), pixels, bounds, {}, {}, {}, {}};
    if (signature == "RB4PC-CATALOG-1") {
        const auto frame = std::string(prefix) + "song_list_albumborder_ui.png";
        const auto cover = std::string(prefix) + "album_generic_ui.png";
        if (archive.contains(frame) || archive.contains(cover)) {
            artwork.cover_frame = decode_artwork_texture(archive, frame);
            artwork.default_cover = decode_artwork_texture(archive, cover);
        }
        const auto normal = std::string(prefix) + "rows/row_default.png_pc";
        const auto focused = std::string(prefix) + "rows/row_focused.png_pc";
        if (archive.contains(normal) || archive.contains(focused)) {
            artwork.row_default = decode_artwork_texture(archive, normal);
            artwork.row_focused = decode_artwork_texture(archive, focused);
        }
    }
    return artwork;
}

void render_song_browser(SoftwareFramebuffer& framebuffer, const SongLibrary& library,
                         const SongBrowserModel& browser, bool controller_connected, const CatalogArtwork* catalog_artwork,
                         const DecodedArtwork* archived_cover) {
    framebuffer.clear(0xff0e1219);
    fill_rect(framebuffer, {0, 0, framebuffer.width(), 10},
              controller_connected ? 0xff2a9d50 : 0xffb43b3b);
    render_text(framebuffer, "RB4PC SONG LIBRARY", 24, 28, 0xfff4f6f8, 3);
    if (framebuffer.width() >= 960)
        render_text(framebuffer, "SORT " + std::string(browser.sort_label()), framebuffer.width() - 220, 30, 0xffa9b8c7, 2);
    if (!browser.query().empty())
        render_text(framebuffer, "SEARCH " + browser.query(), 440, 30, 0xffa9b8c7, 2);
    const auto selected = browser.empty() ? library.entries.size() : browser.selected_library_index();
    auto list_x = 80U;
    if (framebuffer.width() >= 360) {
        std::optional<DecodedArtwork> local_cover;
        if (!browser.empty() && browser.selected().files.artwork) {
            try {
                local_cover = decode_artwork_texture(*browser.selected().files.artwork);
            } catch (const std::exception&) {
            }
        }
        const auto* cover = local_cover ? &*local_cover : archived_cover;
        const auto size = local_cover && (!catalog_artwork || !catalog_artwork->cover_frame)
            ? 128U : catalog_artwork ? catalog_artwork->size : 128U;
        if (!cover && catalog_artwork)
            cover = catalog_artwork->default_cover ? &*catalog_artwork->default_cover : &catalog_artwork->texture;
        if (cover) {
            render_artwork(framebuffer, *cover, 24, 80, size, size);
            if (catalog_artwork && catalog_artwork->cover_frame)
                render_artwork(framebuffer, *catalog_artwork->cover_frame, 24, 80, size, size);
            else
                stroke_rect(framebuffer, {24, 80, size, size}, 0xff88a3bd, 2);
            list_x = size + 48;
        }
    }
    const auto available_width = framebuffer.width() > list_x ? framebuffer.width() - list_x : 0U;
    const auto width = available_width > 80 ? available_width - 80 : available_width;
    const auto& indices = browser.visible_indices();
    const auto active = std::find(indices.begin(), indices.end(), selected);
    const auto position = static_cast<std::size_t>(active - indices.begin());
    const auto rows = framebuffer.height() > 160 ? (framebuffer.height() - 160) / 52 : 1U;
    const auto first = active != indices.end() && position >= rows ? position - rows + 1 : 0;
    for (auto row = first; row < std::min(indices.size(), first + rows); ++row) {
        const auto index = indices[row];
        const auto y = static_cast<std::uint32_t>(80 + (row - first) * 52);
        if (y + 36 >= framebuffer.height()) break;
        const auto color = !library.entries[index].valid ? 0xff6c2730
                         : index == selected ? 0xffd08a28 : 0xff263d52;
        fill_rect(framebuffer, {list_x, y, width, 36}, color);
        if (library.entries[index].valid && catalog_artwork && catalog_artwork->row_default && catalog_artwork->row_focused) {
            const auto& backing = index == selected ? *catalog_artwork->row_focused : *catalog_artwork->row_default;
            render_artwork(framebuffer, backing, list_x, y, width, 36);
        }
        stroke_rect(framebuffer, {list_x, y, width, 36}, 0xff88a3bd, 1);
        const auto& entry = library.entries[index];
                const auto display = entry.title.empty() ? entry.short_name : entry.artist.empty() ? entry.title : entry.title + " - " + entry.artist;
        render_text(framebuffer, display, list_x + 12, y + 11, 0xfff4f6f8, 2);
        if (entry.valid && width > 400) {
            std::string instruments;
            if (entry.has_guitar) instruments += "GUITAR ";
            if (entry.has_bass) instruments += "BASS ";
            if (entry.has_drums) instruments += "DRUMS ";
            if (entry.has_vocals) instruments += "VOCALS";
            render_text(framebuffer, instruments, list_x + width - 280, y + 11, 0xffa9b8c7, 2);
        }
        if (!entry.chart_error.empty() && width > 480)
            render_text(framebuffer, "CHART UNAVAILABLE", list_x + width - 220, y + 11, 0xffffc1c6, 2);
        if (!entry.valid && width > 240)
            render_text(framebuffer, "INVALID", list_x + width - 100, y + 11, 0xffffc1c6, 2);
        const auto& error = entry.valid ? entry.chart_error : entry.error;
        if (!error.empty() && width > 320)
            render_text(framebuffer, std::string_view(error).substr(0, (width - 24) / 6),
                        list_x + 12, y + 38, 0xffffc1c6, 1);
    }
    if (browser.empty() && browser.visible_indices().empty()) {
        render_text(framebuffer, browser.query().empty() ? "NO VALID SONGS" : "NO MATCHING SONGS", 80, 120, 0xffffc1c6, 3);
        if (browser.query().empty()) render_text(framebuffer, "ADD SONGS TO THE SONGS FOLDER", 80, 160, 0xffa9b8c7, 2);
    }
    if (framebuffer.width() >= 120 && framebuffer.height() >= 60) {
        render_controller_icon(framebuffer, ControllerPrompt::a,
                               {framebuffer.width() - 100, framebuffer.height() - 48, 32, 32});
        render_controller_icon(framebuffer, ControllerPrompt::b,
                               {framebuffer.width() - 52, framebuffer.height() - 48, 32, 32});
        if (framebuffer.width() >= 760) {
            render_text(framebuffer, "F SEARCH    O SORT    C CALIBRATE    K CONTROLS    Q QUEUE", 24, framebuffer.height() - 38, 0xfff4f6f8, 2);
        }
        if (framebuffer.width() >= 520) {
            render_text(framebuffer, "ENTER/A SELECT", framebuffer.width() - 420,
                        framebuffer.height() - 38, 0xfff4f6f8, 2);
            render_text(framebuffer, "ESC/B BACK", framebuffer.width() - 230,
                        framebuffer.height() - 38, 0xfff4f6f8, 2);
        }
    }
}

} // namespace rb4pc::runtime
