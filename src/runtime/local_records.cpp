#include "rb4pc/runtime/local_records.hpp"

#include <array>
#include <charconv>
#include <chrono>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace rb4pc::runtime {
namespace {

std::filesystem::path record_directory(const std::filesystem::path& root, std::string_view song,
                                       ChartDifficulty difficulty, FiveFretInstrument instrument) {
    constexpr std::array names{"easy", "medium", "hard", "expert"};
    const auto component = std::filesystem::path(song);
    if (song.empty() || component != component.filename() || song == "." || song == ".." ||
        song.find_first_of("/\\:") != std::string_view::npos)
        throw std::invalid_argument("invalid song name for local records");
    const auto directory = root / component / names.at(static_cast<std::size_t>(difficulty));
    if (instrument == FiveFretInstrument::bass) return directory / "bass";
    if (instrument == FiveFretInstrument::drums) return directory / "drums";
    return directory;
}

std::optional<LocalRecord> read_record(const std::filesystem::path& path, std::uint64_t score) {
    std::ifstream input(path / "result.txt");
    LocalRecord record{score, 0, 0, 0, false};
    unsigned gold = 0;
    std::string trailing;
    if (!(input >> record.hits >> record.misses >> record.stars >> gold) ||
        record.stars > 5 || gold > 1 || (gold && record.stars != 5) || (input >> trailing))
        return std::nullopt;
    record.gold = gold != 0;
    return record;
}
} // namespace

LocalRecords::LocalRecords(std::filesystem::path root) : root_(std::move(root)) {}

std::optional<LocalRecord> LocalRecords::best(std::string_view song, ChartDifficulty difficulty, FiveFretInstrument instrument) const {
    const auto directory = record_directory(root_, song, difficulty, instrument);
    if (!std::filesystem::exists(directory)) return std::nullopt;
    std::optional<LocalRecord> best_record;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        const auto name = entry.path().filename().string();
        std::uint64_t score = 0;
        const auto end = name.data() + name.size();
        const auto [parsed_end, error] = std::from_chars(name.data(), end, score);
        if (error != std::errc{} || parsed_end != end || (best_record && score <= best_record->score))
            continue;
        if (const auto record = read_record(entry.path(), score)) best_record = record;
    }
    return best_record;
}

bool LocalRecords::submit(std::string_view song, ChartDifficulty difficulty,
                          const InteractiveSongResult& result, FiveFretInstrument instrument) const {
    if (result.cancelled || result.failed || !result.rating) return false;
    const auto previous = best(song, difficulty, instrument);
    if (previous && result.score <= previous->score) return false;

    const auto directory = record_directory(root_, song, difficulty, instrument);
    std::filesystem::create_directories(directory);
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto prefix = ".pending-" + std::to_string(stamp) + "-";
    std::filesystem::path pending;
    for (unsigned suffix = 0; ; ++suffix) {
        pending = directory / (prefix + std::to_string(suffix));
        if (std::filesystem::create_directory(pending)) break;
    }

    try {
        const auto file = pending / "result.txt";
        std::ofstream output(file);
        output.exceptions(std::ios::failbit | std::ios::badbit);
        output << result.hits << ' ' << result.misses << ' ' << result.rating->stars
               << ' ' << result.rating->gold << '\n';
        output.close();

        // Publish without replacing another process's result. Readers only inspect numeric directories.
        const auto destination = directory / std::to_string(result.score);
        std::error_code error;
        std::filesystem::rename(pending, destination, error);
        if (error) {
            if (!read_record(destination, result.score))
                throw std::filesystem::filesystem_error("could not save local record", destination, error);
            std::filesystem::remove_all(pending);
            return false;
        }
        const auto updated = best(song, difficulty, instrument);
        return updated && updated->score == result.score;
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove_all(pending, ignored);
        throw;
    }
}
} // namespace rb4pc::runtime
