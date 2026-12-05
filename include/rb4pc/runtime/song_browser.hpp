#pragma once

#include "rb4pc/runtime/song_library.hpp"
#include "rb4pc/runtime/window.hpp"
#include "rb4pc/runtime/artwork_texture.hpp"

#include <cstddef>
#include <optional>
#include <vector>

namespace rb4pc::runtime {

class SongBrowserModel {
public:
    explicit SongBrowserModel(const SongLibrary& library);
    void move(int delta);
    void set_query(std::string query);
    void cycle_sort();
    [[nodiscard]] std::string_view sort_label() const;
    [[nodiscard]] const std::string& query() const { return query_; }
    [[nodiscard]] const std::vector<std::size_t>& visible_indices() const { return visible_indices_; }
    [[nodiscard]] bool empty() const;
    [[nodiscard]] std::size_t selected_library_index() const;
    [[nodiscard]] const SongLibraryEntry& selected() const;
    [[nodiscard]] std::size_t valid_count() const;
private:
    const SongLibrary* library_ = nullptr;
    std::vector<std::size_t> valid_indices_;
    void refresh();
    std::vector<std::size_t> visible_indices_;
    std::optional<std::size_t> preferred_index_;
    std::string query_;
    unsigned sort_ = 0;
    std::size_t selected_ = 0;
};

struct DifficultyArtworkBounds {
    std::uint32_t x, y, width, height;
};

struct CatalogArtwork {
    DecodedArtwork texture;
    std::uint32_t size;
    std::optional<DifficultyArtworkBounds> difficulty_bounds;
    std::optional<DecodedArtwork> cover_frame;
    std::optional<DecodedArtwork> default_cover;
    std::optional<DecodedArtwork> row_default;
    std::optional<DecodedArtwork> row_focused;
};

[[nodiscard]] CatalogArtwork load_catalog_artwork(const ArchiveFileSystem& archive, std::string_view manifest);

void render_song_browser(SoftwareFramebuffer& framebuffer, const SongLibrary& library,
                         const SongBrowserModel& browser, bool controller_connected,
                         const CatalogArtwork* catalog_artwork = nullptr,
                         const DecodedArtwork* archived_cover = nullptr);

} // namespace rb4pc::runtime
