#pragma once

#include "rb4pc/runtime/interactive_song.hpp"

#include <filesystem>
#include <optional>
#include <string_view>

namespace rb4pc::runtime {

struct LocalRecord {
    std::uint64_t score;
    std::size_t hits;
    std::size_t misses;
    unsigned stars;
    bool gold;
};

class LocalRecords {
public:
    explicit LocalRecords(std::filesystem::path root);
    [[nodiscard]] std::optional<LocalRecord> best(std::string_view song, ChartDifficulty difficulty, FiveFretInstrument instrument = FiveFretInstrument::guitar) const;
    [[nodiscard]] bool submit(std::string_view song, ChartDifficulty difficulty,
                              const InteractiveSongResult& result, FiveFretInstrument instrument = FiveFretInstrument::guitar) const;

private:
    std::filesystem::path root_;
};

} // namespace rb4pc::runtime
