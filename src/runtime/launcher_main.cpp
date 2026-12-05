#include "rb4pc/inspector/sha256.hpp"
#include "rb4pc/runtime/five_fret_import.hpp"
#include <fstream>
#include <numbers>
#include <iomanip>
#include "rb4pc/runtime/vocal_session.hpp"
#include <atomic>
#include <thread>
#include "rb4pc/runtime/app_config.hpp"
#include "rb4pc/runtime/input.hpp"
#include "rb4pc/runtime/interactive_song.hpp"
#include "rb4pc/runtime/latency_calibration.hpp"
#include "rb4pc/runtime/local_records.hpp"
#include "rb4pc/runtime/mogg_parser.hpp"
#include "rb4pc/runtime/song_browser.hpp"
#include "rb4pc/runtime/song_library.hpp"
#include "rb4pc/runtime/text.hpp"
#include "rb4pc/runtime/ui.hpp"
#include "launcher_settings.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace rb4pc::runtime;

struct DifficultyChoice {
    ChartDifficulty value;
    const char* label;
};

constexpr std::array difficulties{
    DifficultyChoice{ChartDifficulty::easy, "EASY"},
    DifficultyChoice{ChartDifficulty::medium, "MEDIUM"},
    DifficultyChoice{ChartDifficulty::hard, "HARD"},
    DifficultyChoice{ChartDifficulty::expert, "EXPERT"},
};

constexpr std::uint16_t up = 0x0001;
constexpr std::uint16_t down = 0x0002;
constexpr std::uint16_t confirm = 0x1000;
constexpr std::uint16_t back = 0x2000;
constexpr std::uint32_t text_color = 0xfff4f6f8;

enum class MenuPage { catalog, difficulty, result };

using DifficultyRecords = std::array<std::optional<LocalRecord>, difficulties.size()>;

struct SongHeaderFonts {
    ArtworkFont title;
    ArtworkFont artist;
};

struct SongHeaderArtwork {
    DecodedArtwork background;
    DecodedArtwork strip;
};

void render_difficulty(SoftwareFramebuffer& framebuffer, std::string_view song, std::size_t selected,
                       const DifficultyRecords& records, std::size_t queued, FiveFretInstrument instrument, bool can_switch, const std::array<bool, 4>& available,
                       const SongHeaderArtwork* header = nullptr, const SongHeaderFonts* fonts = nullptr,
                       const SongLibraryEntry* metadata = nullptr, bool probe_text = false) {
    framebuffer.clear(0xff0e1219);
    if (header) {
        render_artwork(framebuffer, header->background, 0, 38, 1280, 116);
        render_artwork(framebuffer, header->strip, 0, 38, 1280, 32);
    }
    render_text(framebuffer, "SELECT DIFFICULTY", 80, 64, text_color, 4);
    if (fonts && metadata) {
        const auto title = render_atlas_text(framebuffer, fonts->title,
            metadata->title.empty() ? song : std::string_view(metadata->title), 80, 94, 780, text_color);
        const auto artist = render_atlas_text(framebuffer, fonts->artist, metadata->artist, 80, 143, 780, text_color);
        if (probe_text) {
            std::cout << "Difficulty font title: replacements=" << title.replacements << " truncated=" << title.truncated
                      << "\nDifficulty font artist: replacements=" << artist.replacements << " truncated=" << artist.truncated << '\n';
        }
    } else {
        render_text(framebuffer, song, 80, 124, text_color, 2);
    }
    render_text(framebuffer, std::string(instrument_label(instrument)) + (can_switch ? "  (I TO SWITCH)" : ""),
                fonts ? 880 : 520, 124, text_color, 2);
    for (std::size_t index = 0; index < difficulties.size(); ++index) {
        const auto y = static_cast<std::uint32_t>(186 + index * 58);
        fill_rect(framebuffer, {80, y, 400, 44}, index == selected ? 0xffd08a28 : 0xff263d52);
        render_text(framebuffer, difficulties[index].label, 94, y + 12, available[index] ? text_color : 0xff9ca5b1, 3);
        if (!available[index]) render_text(framebuffer, "UNAVAILABLE", 295, y + 14, 0xff9ca5b1, 2);
        if (const auto& record = records[index]) {
            render_text(framebuffer, "BEST " + std::to_string(record->score), 520, y + 12, text_color, 2);
            render_text(framebuffer, record->gold ? "5 GOLD STARS" :
                        std::to_string(record->stars) + "/5 STARS",
                        800, y + 12, record->gold ? 0xffffd166 : text_color, 2);
        }
    }
    if (queued != 0)
        render_text(framebuffer, "QUEUED " + std::to_string(queued), 80, 455, 0xff7adfff, 2);
    render_text(framebuffer, "UP/DOWN SELECT    ENTER/A PLAY    T PRACTICE    M MIXER    Q ADD    ESC BACK", 80, 635, text_color, 2);
}

InteractiveSongResult play_duo(const SongDirectoryFiles& files, const AppConfig& config, ChartDifficulty difficulty,
                               RuntimeWindow& window, LocalDuoOptions options, FiveFretInstrument primary = FiveFretInstrument::guitar,
                               std::optional<RecoveryProbe> probe = std::nullopt, ReplayAttempt* replay = nullptr) {
    return run_interactive_song(files, config, difficulty, std::nullopt, std::nullopt,
        false, false, false, false, std::nullopt, false, false, false, false, 0, false, false,
        std::nullopt, 0, false, &window, std::nullopt, std::nullopt, nullptr, primary, options,
        replay && options.simulate_bass_overdrive ? std::optional{SongExit::result} : std::nullopt, probe, replay);
}

struct ResultArtwork {
    DecodedArtwork guitar;
    DecodedArtwork divider;
};

void render_result(SoftwareFramebuffer& framebuffer, std::string_view song, const DifficultyChoice& choice,
                   const std::optional<InteractiveSongResult>& result, bool new_record,
                   std::string_view actions = "ENTER/A REPLAY    ESC/B SONG LIBRARY",
                   const SongHeaderArtwork* header = nullptr, const SongHeaderFonts* fonts = nullptr,
                   const SongLibraryEntry* metadata = nullptr, const ResultArtwork* artwork = nullptr) {
    framebuffer.clear(0xff0e1219);
    const auto* title = !result ? "COULD NOT START SONG" : result->failed ? "SONG FAILED" :
                        result->cancelled ? "SONG CANCELLED" : "RESULTS";
    if (header) {
        render_artwork(framebuffer, header->background, 0, 38, 1280, 116);
        render_artwork(framebuffer, header->strip, 0, 38, 1280, 32);
    }
    render_text(framebuffer, title, 80, 64, text_color, 4);
    const auto name = metadata && !metadata->title.empty() ? std::string_view(metadata->title) : song;
    const auto artist = metadata ? std::string_view(metadata->artist) : std::string_view{};
    if (fonts) {
        render_atlas_text(framebuffer, fonts->title, name, 80, 94, 780, text_color);
        render_atlas_text(framebuffer, fonts->artist, artist, 80, 143, 780, text_color);
    } else {
        render_text(framebuffer, name, 80, 124, text_color, 2);
        if (!artist.empty()) render_text(framebuffer, artist, 80, 152, text_color, 2);
    }
    render_text(framebuffer, std::string(choice.label) +
                " / " + std::string(instrument_label(result ? result->instrument : FiveFretInstrument::guitar)), 80, 192, 0xffa9b8c7, 2);
    if (result && artwork) {
        if (result->instrument == FiveFretInstrument::guitar)
            render_artwork(framebuffer, artwork->guitar, 312, 179, 36, 36);
        render_artwork(framebuffer, artwork->divider, 494, 212, 8, 164);
    }
    if (result) {
        render_text(framebuffer, "SCORE " + std::to_string(result->score), 80, 230, text_color, 3);
        render_text(framebuffer, "HITS " + std::to_string(result->hits) + "/" +
                    std::to_string(result->hits + result->misses), 80, 282, text_color, 3);
        if (result->rating) {
            render_text(framebuffer, result->rating->gold ? "5 GOLD STARS" :
                        "STARS " + std::to_string(result->rating->stars) + "/5",
                        80, 334, result->rating->gold ? 0xffffd166 : text_color, 3);
        }
    }
    if (result) {
        const auto total = result->hits + result->misses;
        if (total)
            render_text(framebuffer, "ACCURACY " + std::to_string(result->hits * 100 / total) + "%", 540, 230, text_color, 3);
        render_text(framebuffer, "LONGEST STREAK " + std::to_string(result->longest_streak), 540, 282, text_color, 3);
        std::size_t solo_hits = 0, solo_total = 0;
        std::uint64_t solo_bonus = 0;
        for (const auto& solo : result->solo_results) {
            solo_hits += solo.hits;
            solo_total += solo.total;
            solo_bonus += solo.bonus_score;
        }
        if (solo_total)
            render_text(framebuffer, "SOLO " + std::to_string(solo_hits) + "/" + std::to_string(solo_total) +
                        "  BONUS " + std::to_string(solo_bonus), 540, 334, text_color, 2);
    }
    if (result && result->duo_bass) {
        const auto& bass = *result->duo_bass;
        render_text(framebuffer, "BASS SCORE " + std::to_string(bass.score), 80, 407, text_color, 3);
        render_text(framebuffer, "BASS HITS " + std::to_string(bass.hits) + "/" + std::to_string(bass.hits + bass.misses) +
                    "  STARS " + std::to_string(bass.rating.stars) + "/5", 80, 455, text_color, 2);
    }
    if (result && (result->band_drums || result->band_vocals)) {
        std::string scores;
        if (result->band_drums) scores += "DRUMS " + std::to_string(result->band_drums->score);
        if (result->band_vocals) scores += "  VOCALS " + std::to_string(result->band_vocals->score);
        render_text(framebuffer, scores,
                    80, 508, text_color, 2);
        const auto total = result->score + (result->duo_bass ? result->duo_bass->score : 0) +
                           (result->band_drums ? result->band_drums->score : 0) +
                           (result->band_vocals ? result->band_vocals->score : 0);
        render_text(framebuffer, "BAND SCORE " + std::to_string(total), 80, 552, 0xffffd166, 3);
    }
    if (result && result->previous_best) {
        const auto previous = *result->previous_best;
        const auto delta = result->score >= previous ? "+" + std::to_string(result->score - previous)
                                                      : "-" + std::to_string(previous - result->score);
        render_text(framebuffer, "PREVIOUS BEST " + std::to_string(previous) + " (" + delta + ")",
                    80, 450, text_color, 2);
    }
    if (new_record) render_text(framebuffer, "NEW PERSONAL BEST", 80, 395, 0xffffd166, 3);
    render_text(framebuffer, actions, 80, 635, text_color, 2);
}

void print_result(std::string_view song, const AppConfig& config, const DifficultyChoice& choice,
                  const InteractiveSongResult& result) {
    std::cout << "Song: " << song << "\nDifficulty: " << choice.label
              << "\nInstrument: " << instrument_label(result.instrument)
              << "\nHits: " << result.hits << "\nMisses: " << result.misses
              << "\nLatency adjustment ms: " << config.latency(static_cast<InputPlayer>(result.instrument))
              << "\nNo Fail: " << (config.no_fail ? "yes" : "no")
              << "\nCancelled: " << (result.cancelled ? "yes" : "no")
              << "\nAudio source seconds: " << result.audio_source_seconds
              << "\nAudio elapsed seconds: " << result.audio_elapsed_seconds
              << "\nMax audio clock step ms: " << result.max_audio_step_ms
              << "\nLongest streak: " << result.longest_streak << "\nScore: " << result.score << '\n';
    if (result.duo_bass) {
        const auto& bass = *result.duo_bass;
        std::cout << "Duo bass hits: " << bass.hits << "\nDuo bass misses: " << bass.misses
                  << "\nDuo bass score: " << bass.score << "\nDuo bass performance: " << bass.performance << '\n';
    }
    std::uint64_t band_score = result.score;
    if (result.duo_bass) band_score += result.duo_bass->score;
    const auto print_band_part = [&](std::string_view name, const auto& player) {
        if (!player) return;
        std::cout << "Band " << name << " hits: " << player->hits << '\n'
                  << "Band " << name << " misses: " << player->misses << '\n'
                  << "Band " << name << " score: " << player->score << '\n';
        band_score += player->score;
    };
    print_band_part("drum", result.band_drums);
    print_band_part("vocal", result.band_vocals);
    if (result.band_drums || result.band_vocals) std::cout << "Band score: " << band_score << '\n';
    if (result.failed) std::cout << "Song failed\n";
    if (result.rating)
        std::cout << "Stars: " << result.rating->stars << "/5"
                  << (result.rating->gold ? " (gold)" : "") << '\n';
    std::cout << std::flush;
}

bool save_record(const LocalRecords& records, std::string_view song, ChartDifficulty difficulty,
                 InteractiveSongResult& result, FiveFretInstrument instrument = FiveFretInstrument::guitar) {
    try {
        if (const auto previous = records.best(song, difficulty, instrument))
            result.previous_best = previous->score;
        if (!records.submit(song, difficulty, result, instrument)) return false;
        std::cout << "New personal best: yes" << std::endl;
        return true;
    } catch (const std::exception& error) {
        std::cerr << "rb4pc-launcher: could not save the personal best: " << error.what() << '\n';
        return false;
    }
}

std::filesystem::path practice_history_path(const SongDirectoryFiles& files, std::string_view instrument,
                                           std::string_view difficulty) {
    return profile_file("practice-history") / files.directory.filename() /
           std::string(instrument) / (std::string(difficulty) + ".txt");
}

std::optional<PracticeInterval> load_practice_history(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) return std::nullopt;
    PracticeInterval result{};
    unsigned version = 0;
    std::size_t hits = 0, misses = 0, count = 0;
    if (!(input >> version >> result.start_seconds >> result.end_seconds >> result.speed_percent >>
          result.adaptive >> result.qualifying_loops >> hits >> misses >> count) ||
        (version != 1 && version != 2) || !std::isfinite(result.start_seconds) || !std::isfinite(result.end_seconds) ||
        result.start_seconds < 0 || result.end_seconds <= result.start_seconds ||
        (result.speed_percent != 50 && result.speed_percent != 75 && result.speed_percent != 100) ||
        count > 200000 || hits > count || misses != count - hits || result.qualifying_loops > 1)
        return std::nullopt;
    result.previous_notes.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        PracticeNoteJudgement note{};
        unsigned lanes = 0, feedback = 0;
        if (!(input >> note.source_tick >> note.chart_seconds >> lanes >> note.hit) ||
            (version == 2 && !(input >> feedback)) ||
            !std::isfinite(note.chart_seconds) || note.chart_seconds < 0 || lanes > 31 || feedback > 3)
            return std::nullopt;
        note.lanes = static_cast<std::uint8_t>(lanes);
        note.vocal_feedback = static_cast<std::uint8_t>(feedback);
        result.previous_notes.push_back(note);
    }
    if (count) result.previous_hits_and_misses = std::array{hits, misses};
    return result;
}

void save_practice_history(const std::filesystem::path& path, const PracticeInterval& interval) {
    std::filesystem::create_directories(path.parent_path());
    const auto pending = path.parent_path() /
        (path.filename().string() + "." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp");
    try {
        std::ofstream output(pending);
        output.exceptions(std::ios::failbit | std::ios::badbit);
        const auto hits = static_cast<std::size_t>(std::ranges::count(interval.previous_notes, true, &PracticeNoteJudgement::hit));
        output << std::setprecision(17) << "2 " << interval.start_seconds << ' ' << interval.end_seconds << ' '
               << interval.speed_percent << ' ' << interval.adaptive << ' ' << interval.qualifying_loops << ' '
               << hits << ' ' << interval.previous_notes.size() - hits << ' ' << interval.previous_notes.size() << '\n';
        for (const auto& note : interval.previous_notes)
            output << note.source_tick << ' ' << note.chart_seconds << ' ' << static_cast<unsigned>(note.lanes)
                   << ' ' << note.hit << ' ' << static_cast<unsigned>(note.vocal_feedback) << '\n';
        output.close();
        std::filesystem::rename(pending, path);
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(pending, ignored);
        throw;
    }
}

bool advance_practice_speed(PracticeInterval& interval, std::size_t hits, std::size_t total) {
    if (!interval.adaptive || interval.speed_percent == 100) return false;
    if (!total || hits * 100 < total * 90) {
        interval.qualifying_loops = 0;
        return false;
    }
    if (++interval.qualifying_loops < 2) return false;
    interval.qualifying_loops = 0;
    interval.speed_percent += 25;
    std::cout << "Adaptive practice next_speed=" << interval.speed_percent << "%\n" << std::flush;
    return true;
}

void report_practice_progress(PracticeInterval& interval, std::vector<PracticeNoteJudgement> notes, bool detail) {
    std::size_t gained = 0, lost = 0, still_missed = 0;
    if (!interval.previous_notes.empty() &&
        !std::ranges::equal(interval.previous_notes, notes, [](const auto& left, const auto& right) {
            return left.source_tick == right.source_tick && left.lanes == right.lanes;
        })) {
        std::cout << "Practice previous note identities no longer match this chart\n";
        interval.previous_notes.clear();
    }
    for (std::size_t i = 0; i < notes.size(); ++i) {
        const auto& note = notes[i];
        if (i < interval.previous_notes.size()) {
            const auto& previous = interval.previous_notes[i];
            gained += !previous.hit && note.hit;
            lost += previous.hit && !note.hit;
            still_missed += !previous.hit && !note.hit;
        }
        if (detail)
            std::cout << "Practice note attempt=" << interval.attempt << " tick=" << note.source_tick
                      << " chart_seconds=" << note.chart_seconds << " lanes=" << static_cast<unsigned>(note.lanes)
                      << " status=" << (note.hit ? "hit" : "miss") << '\n';
    }
    if (!interval.previous_notes.empty())
        std::cout << "Practice change gained=" << gained << " lost=" << lost << " still_missed=" << still_missed << '\n';
    interval.previous_notes = std::move(notes);
}

void write_replay(const std::filesystem::path& path, const SongDirectoryFiles& files, ChartDifficulty difficulty,
                  FiveFretInstrument instrument, const std::vector<ReplayAttempt>& attempts) {
    if (std::filesystem::exists(path)) throw std::runtime_error("Replay destination already exists");
    std::ofstream output(path, std::ios::binary);
    output.exceptions(std::ios::failbit | std::ios::badbit);
    output << std::setprecision(17) << "RB4PC-REPLAY 4 " << rb4pc::inspector::sha256_file(files.midi) << ' '
           << static_cast<unsigned>(difficulty) << ' ' << static_cast<unsigned>(instrument) << ' ' << attempts.size() << '\n';
    for (const auto& attempt : attempts) {
        output << attempt.practice.has_value() << ' ' << attempt.fail_on_empty << ' ' << attempt.synthetic_solo << ' ' << attempt.pauses << ' '
               << static_cast<unsigned>(attempt.exit) << ' ' << attempt.score << ' '
               << attempt.frames.size() << ' ' << attempt.states.size();
        if (attempt.practice) output << ' ' << attempt.practice->start_seconds << ' ' << attempt.practice->end_seconds
                                     << ' ' << attempt.practice->speed_percent;
        output << '\n';
        for (const auto state : attempt.states) output << static_cast<unsigned>(state) << ' ';
        output << '\n';
        const auto write_frames = [&](const auto& frames) {
            for (const auto& frame : frames) {
                const auto& input = frame.controller;
                output << frame.chart_seconds << ' ' << input.connected << ' ' << input.buttons << ' '
                       << static_cast<unsigned>(input.drum_cymbals) << ' ' << input.stratocaster.has_value();
                if (input.stratocaster) {
                    const auto& guitar = *input.stratocaster;
                    output << ' ' << static_cast<unsigned>(guitar.whammy) << ' ' << static_cast<unsigned>(guitar.tilt)
                           << ' ' << static_cast<unsigned>(guitar.upper_frets) << ' ' << static_cast<unsigned>(guitar.solo_frets);
                }
                output << '\n';
            }
        };
        write_frames(attempt.frames);
        output << attempt.recoveries.size();
        for (const auto time : attempt.recoveries) output << ' ' << time;
        output << ' ' << attempt.bass.has_value() << ' ' << attempt.drums.has_value()
               << ' ' << attempt.vocals.has_value() << '\n';
        for (const auto* track : {&attempt.bass, &attempt.drums}) {
            if (!*track) continue;
            const auto& value = **track;
            output << static_cast<unsigned>(value.difficulty) << ' ' << value.score << ' '
                   << value.states.size() << ' ' << value.frames.size() << '\n';
            for (const auto state : value.states) output << static_cast<unsigned>(state) << ' ';
            output << '\n';
            write_frames(value.frames);
        }
        if (attempt.vocals) {
            const auto& track = *attempt.vocals;
            output << static_cast<unsigned>(track.part) << ' ' << track.tolerance << ' '
                   << track.score << ' ' << track.hits << ' ' << track.samples.size() << '\n';
            for (const auto& sample : track.samples)
                output << sample.from << ' ' << sample.until << ' ' << sample.voiced << ' '
                       << sample.pitch.has_value() << ' ' << sample.pitch.value_or(0) << '\n';
        }
    }
}

std::filesystem::path save_result_replay(const SongDirectoryFiles& files, std::string_view song,
                                          ChartDifficulty difficulty, FiveFretInstrument instrument,
                                          const std::vector<ReplayAttempt>& attempts) {
    const auto directory = profile_file("replays") / song;
    std::filesystem::create_directories(directory);
    const auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
    const auto path = directory / ("quickplay-" + std::to_string(stamp) + ".replay");
    const auto pending = path.string() + ".tmp";
    try {
        write_replay(pending, files, difficulty, instrument, attempts);
        std::filesystem::rename(pending, path);
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(pending, ignored);
        throw;
    }
    return path;
}

struct ReplayLaneView {
    TimedFiveFretChart chart;
    std::vector<ReplayFrame> frames;
    std::string_view name;
    bool drums;
    std::uint64_t score;
    std::size_t hits, misses;
};

struct ReplayVocalView {
    VocalChart chart;
    std::vector<ReplayVocalSample> samples;
    double tolerance;
    std::uint64_t score;
    std::size_t hits;
};

class ReplayAudio {
public:
    ReplayAudio(const SongDirectoryFiles& files, double start, double duration, unsigned speed)
        : files_(files), config_(load_or_create_app_config(profile_file("rb4pc.ini"))) {
        const auto info = inspect_ogg_vorbis(files.mogg, parse_mogg_header(files.mogg).ogg_offset);
        rate_ = info.sample_rate;
        endpoint_ = find_mogg_output_device(config_.audio_output_name);
        source_start_ = std::min(info.final_granule, static_cast<std::uint64_t>(std::llround(start * rate_)));
        source_end_ = std::min(info.final_granule, source_start_ + static_cast<std::uint64_t>(std::llround(duration * rate_)));
        if (speed != 100 && source_start_ < source_end_)
            prepared_ = prepare_practice_audio(files.mogg, files.mix_metadata, {config_.stem_levels, config_.master_volume},
                                               {source_start_, source_end_, speed});
    }

    void start(double position) {
        stop();
        anchor_ = position;
        const auto first = std::min(source_end_, source_start_ + static_cast<std::uint64_t>(std::llround(position * rate_)));
        completed_.store(0);
        failure_ = {};
        done_.store(first == source_end_);
        if (done_.load()) return;
        worker_ = std::jthread([this, first](std::stop_token stop) {
            try {
                const auto progress = [&](std::uint64_t frames) { completed_.store(frames); };
                const auto cancelled = [&] { return stop.stop_requested(); };
                if (prepared_)
                    play_prepared_practice(*prepared_, progress, cancelled, [] { return false; }, first - source_start_, endpoint_);
                else
                    play_mogg_blocking(files_.mogg, files_.mix_metadata, {config_.stem_levels, config_.master_volume},
                        progress, cancelled, {}, {}, MoggPlaybackRange{first, source_end_}, endpoint_);
            } catch (...) { failure_ = std::current_exception(); }
            done_.store(true);
        });
    }

    [[nodiscard]] double position() const {
        return anchor_ + static_cast<double>(completed_.load()) / rate_;
    }

    [[nodiscard]] bool finished() const {
        if (!done_.load()) return false;
        if (failure_) std::rethrow_exception(failure_);
        return true;
    }

    void stop() {
        if (!worker_.joinable()) return;
        worker_.request_stop();
        worker_.join();
    }

private:
    const SongDirectoryFiles& files_;
    AppConfig config_;
    std::uint32_t rate_ = 0;
    std::uint64_t source_start_ = 0, source_end_ = 0;
    double anchor_ = 0;
    std::atomic<std::uint64_t> completed_ = 0;
    std::atomic<bool> done_ = true;
    std::exception_ptr failure_;
    std::optional<PreparedPracticeAudio> prepared_;
    std::optional<unsigned> endpoint_;
    std::jthread worker_;
};

void show_replay_frames(const TimedFiveFretChart& chart, const std::vector<ReplayFrame>& frames,
                        bool fail_on_empty, bool drums, const std::vector<double>& markers, bool probe,
                        std::string_view primary, const std::vector<ReplayLaneView>& band,
                        const std::optional<ReplayVocalView>& vocals, const SongDirectoryFiles& files,
                        double source_start, bool probe_audio, unsigned practice_speed) {
    if (frames.empty()) return;
    auto duration = frames.back().chart_seconds;
    for (const auto& track : band)
        if (!track.frames.empty()) duration = std::max(duration, track.frames.back().chart_seconds);
    if (vocals)
        for (const auto& sample : vocals->samples) duration = std::max(duration, sample.until);
    std::optional<FiveFretSession> session;
    std::size_t cursor = 0;
    double position = 0;
    bool paused = probe;
    const auto seek = [&](double point) {
        point = std::clamp(point, 0.0, duration);
        if (!session || point < position) {
            session.emplace(chart, default_xinput_five_fret_profile(), fail_on_empty, drums);
            cursor = 0;
        }
        while (cursor < frames.size() && frames[cursor].chart_seconds <= point) {
            const auto& frame = frames[cursor++];
            static_cast<void>(session->step_to(frame.chart_seconds, frame.controller));
        }
        position = point;
    };
    std::vector<std::optional<FiveFretSession>> band_sessions(band.size());
    std::vector<std::size_t> band_cursors(band.size());
    std::optional<VocalSession> vocal_session;
    std::size_t vocal_cursor = 0;
    std::size_t view = 0;
    const auto seek_band = [&](double point, bool rewind) {
        for (std::size_t i = 0; i < band.size(); ++i) {
            const auto& track = band[i];
            auto& player = band_sessions[i];
            auto& index = band_cursors[i];
            if (!player || rewind) {
                player.emplace(track.chart, default_xinput_five_fret_profile(), false, track.drums);
                index = 0;
            }
            while (index < track.frames.size() && track.frames[index].chart_seconds <= point) {
                const auto& frame = track.frames[index++];
                static_cast<void>(player->step_to(frame.chart_seconds, frame.controller));
            }
        }
        if (vocals) {
            if (!vocal_session || rewind) {
                vocal_session.emplace(vocals->chart, vocals->tolerance);
                vocal_cursor = 0;
            }
            while (vocal_cursor < vocals->samples.size() && vocals->samples[vocal_cursor].until <= point) {
                const auto& sample = vocals->samples[vocal_cursor++];
                vocal_session->sample(sample.from, sample.until, sample.pitch, sample.voiced);
            }
        }
    };
    const auto navigate = [&](double point) {
        const auto previous = position;
        seek(point);
        seek_band(position, position < previous);
    };
    const auto next_section = [&] {
        const auto found = std::ranges::upper_bound(markers, position + 0.001);
        navigate(found == markers.end() ? std::min(duration, position + 5) : *found);
    };
    navigate(0);
    std::optional<ReplayAudio> audio;
    if (!probe || probe_audio) audio.emplace(files, source_start, duration, practice_speed);
    if (probe_audio && duration > 0.4) {
        const auto check_clock = [&](double start) {
            navigate(start);
            audio->start(position);
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            while (audio->position() < start + 0.08 && !audio->finished()) {
                if (std::chrono::steady_clock::now() >= deadline) throw std::runtime_error("Replay audio clock did not advance");
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            audio->stop();
            if (audio->position() < start + 0.08) throw std::runtime_error("Replay audio stopped before expected media position");
            navigate(audio->position());
            if (std::abs(session->seconds() - position) > 0.05)
                throw std::runtime_error("Replay chart is over 50 ms from the stopped audio position");
            const auto frozen = position;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            if (frozen != audio->position()) throw std::runtime_error("Replay clock advanced after pause");
            std::cout << "Replay audio seek=" << start << " stopped=" << frozen << '\n';
        };
        check_clock(0);
        next_section();
        check_clock(std::min(position, duration - 0.25));
        check_clock(std::min(0.05, duration - 0.25));
        navigate(0);
        std::cout << "Replay audio pause, section seek and rewind verified at " << practice_speed << "%\n";
    }
    if (probe) {
        const auto initial_score = session->score();
        const auto initial_hits = session->gameplay().hit_count();
        next_section();
        navigate(duration);
        const auto score = session->score();
        const auto hits = session->gameplay().hit_count();
        navigate(0);
        if (position != 0 || session->score() != initial_score || session->gameplay().hit_count() != initial_hits)
            throw std::runtime_error("Replay visual seek did not reset state");
        navigate(duration);
        for (std::size_t i = 0; i < band.size(); ++i) {
            const auto& player = *band_sessions[i];
            if (player.score() != band[i].score || player.gameplay().hit_count() != band[i].hits ||
                player.gameplay().miss_count() != band[i].misses)
                throw std::runtime_error("Replay viewer changed the band result after seeking");
        }
        if (vocals && (vocal_session->score() != vocals->score || vocal_session->hits() != vocals->hits))
            throw std::runtime_error("Replay viewer changed the vocal result after seeking");
        if (session->score() != score || session->gameplay().hit_count() != hits)
            throw std::runtime_error("Replay visual seek changed its result");
    }
    SoftwareFramebuffer framebuffer(1280, 720);
    RuntimeWindow window("RB4PC Replay Viewer", 1280, 720);
    bool leave = false;
    if (!paused) audio->start(position);
    unsigned rendered = 0;
    window.run_frames("RB4PC Replay Viewer", framebuffer, [&] {
        const auto views = 1 + band.size() + static_cast<std::size_t>(vocals.has_value());
        if (leave || (probe && rendered >= std::max<std::size_t>(2, views))) return false;
        if (probe) view = rendered % views;
        if (!paused) {
            navigate(audio->position());
            if (position >= duration || audio->finished()) {
                if (audio->finished()) navigate(duration);
                audio->stop();
                paused = true;
            }
        }
        const auto* lanes = view == 0 ? &*session : view <= band.size() ? &*band_sessions[view - 1] : nullptr;
        const auto name = view == 0 ? primary : view <= band.size() ? band[view - 1].name : std::string_view{"VOCALS"};
        std::uint64_t score = 0;
        std::size_t hits = 0, misses = 0;
        if (lanes) {
            static_cast<void>(lanes->render(framebuffer));
            score = lanes->score();
            hits = lanes->gameplay().hit_count();
            misses = lanes->gameplay().miss_count();
        } else {
            framebuffer.clear(0xff0e1219);
            score = vocal_session->score();
            hits = vocal_session->hits();
            const auto& notes = vocals->chart.notes;
            const auto ended = std::ranges::count_if(notes, [&](const auto& note) { return note.end <= position; });
            misses = static_cast<std::size_t>(ended) > hits ? static_cast<std::size_t>(ended) - hits : 0;
            const auto phrase = std::ranges::find_if(vocals->chart.phrases, [&](const auto& item) {
                return item.start <= position && position < item.end;
            });
            if (phrase != vocals->chart.phrases.end())
                render_text(framebuffer, vocal_phrase_lyrics(vocals->chart, *phrase).substr(0, 65), 80, 305, text_color, 3);
        }
        render_text(framebuffer, std::string(name) + (paused ? "  PAUSED" : "  PLAYING"), 80, 65, text_color, 3);
        render_text(framebuffer, "SCORE " + std::to_string(score), 80, 130, text_color, 3);
        render_text(framebuffer, "HITS " + std::to_string(hits) + "    MISSES " + std::to_string(misses), 80, 185, text_color, 2);
        if (views > 1) render_text(framebuffer, "UP/DOWN CHANGE PART", 80, 595, text_color, 2);
        render_text(framebuffer, "SPACE PAUSE    RIGHT/LEFT STEP    R NEXT SECTION    ESC BACK", 80, 635, text_color, 2);
        ++rendered;
        return true;
    }, [&](MenuKey key) {
        if (key == MenuKey::back) leave = true;
        if (key == MenuKey::tap && audio) {
            if (paused) {
                if (position >= duration) navigate(0);
                audio->start(position);
            } else {
                audio->stop();
                navigate(audio->position());
            }
            paused = !paused;
        }
        if (key == MenuKey::left || key == MenuKey::right) {
            if (audio) audio->stop();
            paused = true;
            navigate(position + (key == MenuKey::left ? -0.05 : 0.05));
        }
        if (key == MenuKey::reset) {
            if (audio) audio->stop();
            next_section();
            if (!paused && position < duration) audio->start(position);
            else paused = true;
        }
        const auto views = 1 + band.size() + static_cast<std::size_t>(vocals.has_value());
        if (key == MenuKey::up) view = (view + views - 1) % views;
        if (key == MenuKey::down) view = (view + 1) % views;
    });
    if (probe) {
        const auto views = 1 + band.size() + static_cast<std::size_t>(vocals.has_value());
        std::cout << "Replay visual parts=" << views << '\n';
        if (rendered != std::max<std::size_t>(2, views) || !paused || position != duration) throw std::runtime_error("Replay viewer did not render paused frames");
        std::cout << "Replay visual pause, section jump, rewind and final score verified\n";
    }
}

void verify_replay(const std::filesystem::path& path, const SongDirectoryFiles& files, bool visual = false, bool probe_visual = false, bool probe_audio = false) {
    std::ifstream input(path);
    std::string signature, midi_hash;
    unsigned version = 0, chart = 0, part = 0;
    std::size_t attempts = 0;
    if (!(input >> signature >> version >> midi_hash >> chart >> part >> attempts) ||
        signature != "RB4PC-REPLAY" || version < 2 || version > 4 || chart >= 4 || part >= 3 ||
        attempts == 0 || attempts > 100 || midi_hash != rb4pc::inspector::sha256_file(files.midi))
        throw std::runtime_error("Replay header or matching MIDI is invalid");
    constexpr std::array tracks{"PART GUITAR", "PART BASS", "PART DRUMS"};
    const auto original = import_five_fret_midi(files.midi, tracks[part], static_cast<ChartDifficulty>(chart)).chart;
    std::vector<double> markers;
    if (visual) {
        const auto midi = parse_standard_midi(files.midi);
        for (const auto& track : midi.tracks)
            if (track.name == "EVENTS")
                for (const auto& event : track.text_events)
                    if (event.text.starts_with("[section ") || event.text.starts_with("[prc_"))
                        markers.push_back(midi_tick_to_seconds(midi, event.tick));
        std::ranges::sort(markers);
    }
    for (std::size_t attempt = 0; attempt < attempts; ++attempt) {
        bool practice = false, fail_on_empty = false, synthetic_solo = false;
        unsigned pauses = 0, exit = 0;
        std::uint64_t score = 0;
        std::size_t frames = 0, notes = 0;
        if (!(input >> practice >> fail_on_empty >> synthetic_solo >> pauses >> exit >> score >> frames >> notes) ||
            exit > 2 || frames > 1000000 || notes > 200000)
            throw std::runtime_error("Replay attempt is invalid");
        auto chart_data = original;
        double practice_start = 0;
        unsigned practice_speed = 100;
        if (practice) {
            double start = 0, end = 0;
            if (!(input >> start >> end)) throw std::runtime_error("Replay Practice interval is invalid");
            if (version >= 4 && (!(input >> practice_speed) ||
                (practice_speed != 50 && practice_speed != 75 && practice_speed != 100)))
                throw std::runtime_error("Bad Practice replay speed");
            practice_start = start;
            chart_data = slice_practice_chart(chart_data, start, end);
        }
        if (synthetic_solo) {
            if (!chart_data.solo_sections.empty()) throw std::runtime_error("Replay synthetic solo conflicts with the authored chart");
            chart_data.solo_sections.emplace_back(0, std::min<std::size_t>(32, chart_data.chords.size()));
        }
        if (notes != chart_data.chords.size()) throw std::runtime_error("Replay chart note count changed");
        std::vector<ChordState> expected;
        expected.reserve(notes);
        for (std::size_t i = 0; i < notes; ++i) {
            unsigned state = 0;
            if (!(input >> state) || state > 2) throw std::runtime_error("Bad replay judgement");
            expected.push_back(static_cast<ChordState>(state));
        }
        std::vector<ReplayFrame> viewer_frames;
        if (visual) viewer_frames.reserve(frames);
        FiveFretSession session(chart_data, default_xinput_five_fret_profile(), fail_on_empty, part == 2);
        double previous = 0;
        const auto read_frame = [&](double previous) {
            ControllerState controller;
            double time = 0;
            unsigned cymbals = 0;
            bool guitar = false;
            if (!(input >> time >> controller.connected >> controller.buttons >> cymbals >> guitar) ||
                !std::isfinite(time) || time < previous || cymbals > 31) throw std::runtime_error("Bad replay input frame");
            controller.drum_cymbals = static_cast<std::uint8_t>(cymbals);
            if (guitar) {
                unsigned whammy = 0, tilt = 0, upper = 0, solo = 0;
                if (!(input >> whammy >> tilt >> upper >> solo) || whammy > 255 || tilt > 255 || upper > 31 || solo > 31)
                    throw std::runtime_error("Bad replay GIP frame");
                controller.stratocaster = StratocasterControls{static_cast<std::uint8_t>(whammy),
                    static_cast<std::uint8_t>(tilt), static_cast<std::uint8_t>(upper), static_cast<std::uint8_t>(solo)};
            }
            return ReplayFrame{time, controller};
        };
        for (std::size_t i = 0; i < frames; ++i) {
            const auto frame = read_frame(previous);
            if (visual) viewer_frames.push_back(frame);
            static_cast<void>(session.step_to(frame.chart_seconds, frame.controller));
            previous = frame.chart_seconds;
        }
        if (session.score() != score || session.gameplay().states() != expected)
            throw std::runtime_error("Replay score or per-note judgements diverged");
        std::cout << "Replay attempt=" << attempt + 1 << " pauses=" << pauses << " exit=" << exit
                  << " hits=" << session.gameplay().hit_count() << " score=" << score << " verified\n";
        std::vector<ReplayLaneView> band_view;
        std::optional<ReplayVocalView> vocal_view;
        if (version >= 3) {
            std::size_t recoveries = 0;
            bool bass = false, drums = false, vocals = false;
            if (!(input >> recoveries) || recoveries > 10000) throw std::runtime_error("Bad replay recovery count");
            double last_recovery = 0;
            for (std::size_t i = 0; i < recoveries; ++i) {
                double time = 0;
                if (!(input >> time) || !std::isfinite(time) || time < last_recovery)
                    throw std::runtime_error("Bad replay recovery position");
                last_recovery = time;
            }
            if (!(input >> bass >> drums >> vocals)) throw std::runtime_error("Bad replay lineup");
            for (const auto index : {1, 2}) {
                if ((index == 1 && !bass) || (index == 2 && !drums)) continue;
                unsigned difficulty = 0;
                std::uint64_t track_score = 0;
                std::size_t count = 0, track_frames = 0;
                if (!(input >> difficulty >> track_score >> count >> track_frames) ||
                    difficulty >= 4 || count > 200000 || track_frames > 1000000)
                    throw std::runtime_error("Bad band replay track");
                const auto track = import_five_fret_midi(files.midi, tracks[index], static_cast<ChartDifficulty>(difficulty)).chart;
                if (count != track.chords.size()) throw std::runtime_error("Band replay chart changed");
                std::vector<ChordState> states;
                states.reserve(count);
                for (std::size_t i = 0; i < count; ++i) {
                    unsigned state = 0;
                    if (!(input >> state) || state > 2) throw std::runtime_error("Bad band replay judgement");
                    states.push_back(static_cast<ChordState>(state));
                }
                FiveFretSession player(track, default_xinput_five_fret_profile(), false, index == 2);
                std::vector<ReplayFrame> inputs;
                if (visual) inputs.reserve(track_frames);
                double last = 0;
                for (std::size_t i = 0; i < track_frames; ++i) {
                    const auto frame = read_frame(last);
                    if (visual) inputs.push_back(frame);
                    static_cast<void>(player.step_to(frame.chart_seconds, frame.controller));
                    last = frame.chart_seconds;
                }
                if (player.score() != track_score || player.gameplay().states() != states)
                    throw std::runtime_error("Band replay judgements diverged");
                if (visual) band_view.push_back({track, std::move(inputs), tracks[index], index == 2,
                    track_score, player.gameplay().hit_count(), player.gameplay().miss_count()});
                std::cout << tracks[index] << " hits=" << player.gameplay().hit_count() << " score=" << track_score << " verified\n";
            }
            if (vocals) {
                unsigned vocal_part = 0;
                double tolerance = 0;
                std::uint64_t vocal_score = 0;
                std::size_t hits = 0, samples = 0;
                if (!(input >> vocal_part >> tolerance >> vocal_score >> hits >> samples) ||
                    vocal_part >= 4 || !std::isfinite(tolerance) || tolerance <= 0 || tolerance > 12 || samples > 1000000)
                    throw std::runtime_error("Bad replay vocal track");
                VocalSession player(build_vocal_chart(parse_standard_midi(files.midi), static_cast<VocalPart>(vocal_part)), tolerance);
                if (visual) vocal_view.emplace(ReplayVocalView{player.chart(), {}, tolerance, vocal_score, hits});
                for (std::size_t i = 0; i < samples; ++i) {
                    double from = 0, until = 0, pitch = 0;
                    bool voiced = false, pitched = false;
                    if (!(input >> from >> until >> voiced >> pitched >> pitch) ||
                        !std::isfinite(from) || !std::isfinite(until) || !std::isfinite(pitch) || until < from)
                        throw std::runtime_error("Bad replay vocal sample");
                    const auto pitch_value = pitched ? std::optional{pitch} : std::nullopt;
                    player.sample(from, until, pitch_value, voiced);
                    if (vocal_view) vocal_view->samples.push_back({from, until, pitch_value, voiced});
                }
                if (player.score() != vocal_score || player.hits() != hits)
                    throw std::runtime_error("Vocal replay judgements diverged");
                std::cout << "VOCALS hits=" << hits << " score=" << vocal_score << " verified\n";
            }
            std::cout << "Replay recoveries=" << recoveries << '\n';
        }
        if (visual) {
            std::vector<double> sections;
            for (const auto position : markers)
                if (position >= practice_start && position - practice_start <= previous)
                    sections.push_back(position - practice_start);
            if (sections.empty())
                for (const auto& solo : chart_data.solo_sections)
                    sections.push_back(chart_data.chords[solo.first].start_seconds);
            show_replay_frames(chart_data, viewer_frames, fail_on_empty, part == 2, sections, probe_visual,
                               tracks[part], band_view, vocal_view, files, practice_start, probe_audio, practice_speed);
        }
    }
    std::string trailing;
    if (input >> trailing) throw std::runtime_error("Replay has unexpected trailing data");
}

bool run_practice(const SongDirectoryFiles& files, const AppConfig& config, ChartDifficulty difficulty,
                  PracticeInterval interval, RuntimeWindow* window, bool simulate, std::size_t loops, FiveFretInstrument instrument = FiveFretInstrument::guitar,
                  bool verify_hits = false, bool probe_pause = false, bool note_report = false,
                  std::optional<std::size_t> first_hit_limit = std::nullopt, std::vector<ReplayAttempt>* replays = nullptr) {
    std::optional<GameInputIdentity> input;
    if (simulate) input = GameInputIdentity{0x0738, 0x4161};
    const auto expected = interval.end_seconds - interval.start_seconds;
    if (interval.adaptive && interval.previous_notes.empty()) interval.speed_percent = 50;
    const auto history = practice_history_path(files, instrument_label(instrument),
                                               difficulties[static_cast<std::size_t>(difficulty)].label);
    auto prepared = prepare_practice(files, config, difficulty, interval, instrument);
    save_practice_history(history, interval);
    if (!simulate) prepared.guitar = std::make_unique<GameInputStratocaster>();
    std::optional<RuntimeWindow> owned_window;
    if (!window) {
        owned_window.emplace("RB4PC Practice", 1280, 720);
        window = &*owned_window;
    }
    while (window->is_open()) {
        const auto began = std::chrono::steady_clock::now();
        auto* replay = replays ? &replays->emplace_back() : nullptr;
        const auto result = run_interactive_song(files, config, difficulty, input, std::nullopt,
            false, false, false, simulate, interval.attempt == 1 ? first_hit_limit : std::nullopt,
            false, false, false, false, 0, false, false,
            std::nullopt, 0, false, window, std::nullopt, interval, &prepared, instrument, std::nullopt,
            probe_pause && interval.attempt == 1 ? std::optional{SongExit::result} : std::nullopt, std::nullopt, replay);
        if (result.exit == SongExit::restart) continue;
        if (result.cancelled) return false;
        if (probe_pause && interval.attempt == 1 && !result.pause_verified)
            throw std::runtime_error("practice pause probe did not finish");
        if (verify_hits && (result.hits == 0 || result.misses != 0))
            throw std::runtime_error("journey practice did not hit every note");
        const auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        std::cout << "Practice attempt: " << interval.attempt << " speed=" << interval.speed_percent
                  << "% hits=" << result.hits << " misses=" << result.misses
                  << " chart_seconds=" << result.seconds << " clip_seconds=" << expected
                  << " audio_elapsed_seconds=" << result.audio_elapsed_seconds
                  << " audio_source_seconds=" << result.audio_source_seconds
                  << " max_audio_step_ms=" << result.max_audio_step_ms
                  << " pause_verified=" << (result.pause_verified ? "yes" : "no")
                  << " elapsed_seconds=" << elapsed << '\n' << std::flush;
        interval.previous_hits_and_misses = std::array{result.hits, result.misses};
        report_practice_progress(interval, result.practice_notes, note_report);
        if (loops && interval.attempt == loops) {
            save_practice_history(history, interval);
            return true;
        }
        if (advance_practice_speed(interval, result.hits, result.hits + result.misses)) {
            auto next = prepare_practice(files, config, difficulty, interval, instrument);
            next.guitar = std::move(prepared.guitar);
            prepared = std::move(next);
        }
        save_practice_history(history, interval);
        ++interval.attempt;
    }
    return false;
}

std::optional<PracticeInterval> choose_practice(RuntimeWindow& window, SoftwareFramebuffer& framebuffer,
    const SongDirectoryFiles& files, std::string_view label, std::span<const VocalPhrase> phrases = {},
    std::optional<PracticeInterval> saved = std::nullopt) {
    const auto header = parse_mogg_header(files.mogg);
    const auto vorbis = inspect_ogg_vorbis(files.mogg, header.ogg_offset);
    const auto duration = static_cast<double>(vorbis.final_granule) / vorbis.sample_rate;
    const auto max_seconds = static_cast<int>(duration);
    if (max_seconds < 1) throw std::runtime_error("audio is too short for practice");
    int start = 0;
    int end = std::min(max_seconds, 15);
    constexpr std::array speeds{50U, 75U, 100U};
    std::size_t speed = speeds.size() - 1;
    std::size_t selected = 0;
    bool launch = false;
    bool close = false;
    std::size_t selected_phrase = 0;
    bool adaptive = false;
    std::optional<VocalPhrase> phrase;
    if (saved && saved->end_seconds <= duration) {
        start = std::clamp(static_cast<int>(saved->start_seconds), 0, max_seconds - 1);
        end = std::clamp(static_cast<int>(std::ceil(saved->end_seconds)), start + 1, max_seconds);
        speed = static_cast<std::size_t>(std::ranges::find(speeds, saved->speed_percent) - speeds.begin());
        adaptive = saved->adaptive;
        phrase = VocalPhrase{saved->start_seconds, saved->end_seconds};
    }
    window.run_frames("RB4PC Practice Setup", framebuffer, [&] {
        if (close || launch) return false;
        framebuffer.clear(0xff0e1219);
        render_text(framebuffer, "PRACTICE", 80, 64, text_color, 4);
        render_text(framebuffer, files.directory.filename().string() + "  " + std::string(label), 80, 124, text_color, 2);
        const std::array labels{"START " + std::to_string(phrase ? phrase->start : start) + " S",
                                "END " + std::to_string(phrase ? phrase->end : end) + " S",
                                "SPEED " + (adaptive ? std::string("ADAPTIVE FROM 50%") : std::to_string(speeds[speed]) + "%")};
        for (std::size_t index = 0; index < labels.size(); ++index) {
            const auto y = static_cast<std::uint32_t>(186 + index * 58);
            fill_rect(framebuffer, {80, y, 400, 44}, index == selected ? 0xffd08a28 : 0xff263d52);
            render_text(framebuffer, labels[index], 94, y + 12, text_color, 3);
        }
        if (saved && saved->previous_hits_and_misses) {
            const auto last = *saved->previous_hits_and_misses;
            render_text(framebuffer, "LAST ATTEMPT " + std::to_string(last[0]) + " HITS  " +
                        std::to_string(last[1]) + " MISSES", 80, 530, text_color, 2);
        }
        render_text(framebuffer, "SPACE TOGGLE ADAPTIVE SPEED", 80, 490, text_color, 2);
        if (!phrases.empty())
            render_text(framebuffer, label == "VOCALS" ? "R NEXT VOCAL PHRASE" : "R NEXT MIDI SECTION",
                        80, 450, text_color, 2);
        render_text(framebuffer, "UP/DOWN SELECT    LEFT/RIGHT ADJUST    ENTER PLAY    ESC BACK",
                    80, 635, text_color, 2);
        return true;
    }, [&](MenuKey key) {
        if (key == MenuKey::back) close = true;
        else if (key == MenuKey::confirm) launch = true;
        else if (key == MenuKey::up) selected = (selected + 2) % 3;
        else if (key == MenuKey::down) selected = (selected + 1) % 3;
        else if (key == MenuKey::tap) adaptive = !adaptive;
        else if (key == MenuKey::reset && !phrases.empty()) {
            phrase = phrases[selected_phrase];
            selected_phrase = (selected_phrase + 1) % phrases.size();
        } else if (key == MenuKey::left || key == MenuKey::right) {
            if (selected != 2) phrase.reset();
            const int delta = key == MenuKey::left ? -1 : 1;
            if (selected == 0) start = std::clamp(start + delta, 0, end - 1);
            else if (selected == 1) end = std::clamp(end + delta, start + 1, max_seconds);
            else speed = static_cast<std::size_t>(std::clamp(static_cast<int>(speed) + delta, 0, 2));
        }
    });
    if (!launch) return std::nullopt;
    PracticeInterval interval{phrase ? phrase->start : static_cast<double>(start),
                              phrase ? std::min(phrase->end, duration) : static_cast<double>(end), speeds[speed]};
    interval.adaptive = adaptive;
    if (saved && saved->start_seconds == interval.start_seconds && saved->end_seconds == interval.end_seconds) {
        interval.previous_notes = std::move(saved->previous_notes);
        interval.previous_hits_and_misses = saved->previous_hits_and_misses;
        if (saved->speed_percent == interval.speed_percent && saved->adaptive == interval.adaptive)
            interval.qualifying_loops = saved->qualifying_loops;
    }
    return interval;
}

void open_practice(RuntimeWindow& window, SoftwareFramebuffer& framebuffer, const SongDirectoryFiles& files,
                   const AppConfig& config, const DifficultyChoice& difficulty, FiveFretInstrument instrument) {
    const auto midi = parse_standard_midi(files.midi);
    std::vector<double> section_starts;
    for (const auto& track : midi.tracks) {
        if (track.name != "EVENTS") continue;
        for (const auto& event : track.text_events)
            if (event.text.starts_with("[section ") || event.text.starts_with("[prc_"))
                section_starts.push_back(midi_tick_to_seconds(midi, event.tick));
    }
    std::ranges::sort(section_starts);
    section_starts.erase(std::unique(section_starts.begin(), section_starts.end()), section_starts.end());
    const auto header = parse_mogg_header(files.mogg);
    const auto ogg = inspect_ogg_vorbis(files.mogg, header.ogg_offset);
    const auto last = static_cast<double>(ogg.final_granule) / ogg.sample_rate;
    std::vector<VocalPhrase> sections;
    for (std::size_t i = 0; i < section_starts.size(); ++i) {
        const auto end = i + 1 < section_starts.size() ? std::min(last, section_starts[i + 1]) : last;
        if (section_starts[i] < end) sections.push_back({section_starts[i], end});
    }
    if (const auto interval = choose_practice(window, framebuffer, files, difficulty.label, sections,
            load_practice_history(practice_history_path(files, instrument_label(instrument), difficulty.label))))
        run_practice(files, config, difficulty.value, *interval, &window, false, 0, instrument);
}

using BandSelection = std::array<std::optional<ChartDifficulty>, 4>;
std::optional<BandSelection> open_band_setup(RuntimeWindow& window, SoftwareFramebuffer& framebuffer,
                                             const SongLibraryEntry& song, std::size_t guitar_default,
                                             bool allow_single = false, const BandSelection* existing = nullptr);

struct QueueEntry {
    const SongLibraryEntry* song;
    DifficultyChoice difficulty;
    FiveFretInstrument instrument;
    std::optional<LocalDuoOptions> lineup;
    std::optional<RecoveryProbe> recovery_probe;
    std::shared_ptr<SongLibraryEntry> unavailable_song;
};

InteractiveSongResult play_queue_entry(const QueueEntry& entry, const AppConfig& config,
                                      RuntimeWindow& window, const LocalRecords& records,
                                      bool& new_record, std::optional<int> simulated_delay = std::nullopt,
                                      unsigned* restart_count = nullptr, bool simulate_restart = false,
                                      ReplayAttempt* replay = nullptr) {
    const auto files = resolve_song_directory(entry.song->directory);
    InteractiveSongResult result;
    do {
        if (replay) *replay = {};
        if (entry.lineup) {
            result = play_duo(files, config, entry.difficulty.value, window, *entry.lineup,
                              entry.instrument, entry.recovery_probe, replay);
        } else if (simulated_delay) {
            result = run_interactive_song(files, config, entry.difficulty.value, GameInputIdentity{0x0738, 0x4161},
                std::nullopt, false, false, false, true, std::nullopt, false, false, false, false, 0, false, false,
                std::nullopt, 0, false, &window, simulated_delay, std::nullopt, nullptr, entry.instrument, std::nullopt,
                simulate_restart ? std::optional{SongExit::restart} : std::nullopt, std::nullopt, replay);
        } else {
            result = run_launcher_song(files, config, entry.difficulty.value, window, entry.instrument, replay);
        }
        if (result.exit == SongExit::restart) {
            if (restart_count) ++*restart_count;
            simulate_restart = false;
        }
    } while (result.exit == SongExit::restart && window.is_open());
    if (result.exit == SongExit::result && window.is_open()) {
        if (!entry.lineup) new_record = save_record(records, entry.song->short_name, entry.difficulty.value, result, entry.instrument);
        print_result(entry.song->short_name, config, entry.difficulty, result);
    }
    return result;
}

bool edit_queue_lineup(RuntimeWindow& window, SoftwareFramebuffer& framebuffer, QueueEntry& entry) {
    if (!entry.song->valid) return false;
    BandSelection existing;
    existing[static_cast<std::size_t>(entry.instrument)] = entry.difficulty.value;
    if (entry.lineup) {
        if (entry.lineup->bass_enabled) existing[1] = entry.lineup->bass_difficulty.value_or(entry.difficulty.value);
        if (entry.lineup->drum_difficulty) existing[2] = entry.lineup->drum_difficulty;
        existing[3] = entry.lineup->vocal_difficulty;
    }
    const auto selection = open_band_setup(window, framebuffer, *entry.song,
        static_cast<std::size_t>(entry.difficulty.value), true, &existing);
    if (!selection) return false;
    const auto slot = (*selection)[0] ? 0U : (*selection)[1] ? 1U : 2U;
    entry.instrument = static_cast<FiveFretInstrument>(slot);
    entry.difficulty = difficulties[static_cast<std::size_t>(*(*selection)[slot])];
    if (std::ranges::count_if(*selection, [](const auto& part) { return part.has_value(); }) < 2) {
        entry.lineup.reset();
        return true;
    }
    LocalDuoOptions options;
    options.bass_difficulty = (*selection)[1];
    options.bass_enabled = options.bass_difficulty.has_value() && slot != 1;
    if (slot != 2) options.drum_difficulty = (*selection)[2];
    options.vocal_difficulty = (*selection)[3];
    entry.lineup = options;
    return true;
}

enum class QueueOutcome { complete, skipped, incomplete, unavailable };
struct QueueSummaryEntry {
    QueueEntry entry;
    QueueOutcome outcome;
    std::optional<InteractiveSongResult> result;
    unsigned restarts = 0;
    bool record = false;
};

struct SavedQueue {
    std::vector<QueueEntry> entries;
    std::vector<QueueSummaryEntry> summary;
    std::size_t next = 0;
};

void write_queue_part(std::ostream& output, const std::optional<LocalDuoPlayerResult>& player) {
    output << ' ' << player.has_value();
    if (player) output << ' ' << player->hits << ' ' << player->misses << ' ' << player->score;
}

bool read_queue_part(std::istream& input, std::optional<LocalDuoPlayerResult>& player) {
    bool present = false;
    if (!(input >> present)) return false;
    if (!present) return true;
    auto& part = player.emplace();
    return static_cast<bool>(input >> part.hits >> part.misses >> part.score);
}

void save_queue_checkpoint(const SavedQueue& queue, const std::function<void(bool)>& publish_probe = {}) {
    const auto path = profile_file("quickplay-queue.txt");
    const auto pending = path.parent_path() /
        (path.filename().string() + "." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp");
    try {
        std::ofstream output(pending);
        output.exceptions(std::ios::failbit | std::ios::badbit);
        output << "1 " << queue.entries.size() << ' ' << queue.next << '\n';
        const auto level = [](std::optional<ChartDifficulty> value) { return value ? static_cast<int>(*value) : -1; };
        for (const auto& entry : queue.entries) {
            output << std::quoted(entry.song->short_name) << ' ' << static_cast<unsigned>(entry.difficulty.value)
                   << ' ' << static_cast<unsigned>(entry.instrument) << ' ' << entry.lineup.has_value();
            if (entry.lineup) {
                const auto& band = *entry.lineup;
                output << ' ' << band.bass_enabled << ' ' << level(band.bass_difficulty) << ' '
                       << level(band.drum_difficulty) << ' ' << level(band.vocal_difficulty) << ' '
                       << static_cast<unsigned>(band.vocal_part);
            }
            output << '\n';
        }
        for (const auto& item : queue.summary) {
            output << static_cast<unsigned>(item.outcome) << ' ' << item.restarts << ' ' << item.record << ' '
                   << item.result.has_value();
            if (item.result) {
                const auto& result = *item.result;
                output << ' ' << result.score << ' ' << result.hits << ' ' << result.misses;
                write_queue_part(output, result.duo_bass);
                write_queue_part(output, result.band_drums);
                write_queue_part(output, result.band_vocals);
            }
            output << '\n';
        }
        output.close();
        if (publish_probe) publish_probe(false);
        std::filesystem::rename(pending, path);
        if (publish_probe) publish_probe(true);
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(pending, ignored);
        throw;
    }
}

void commit_queue_result(SavedQueue& saved, std::size_t index, QueueSummaryEntry summary,
                         const std::function<void(bool)>& publish_probe = {}) {
    if (index != saved.next || saved.summary.size() != index || index >= saved.entries.size())
        throw std::logic_error("Queue result does not match the pending entry");
    saved.summary.push_back(std::move(summary));
    ++saved.next;
    try {
        save_queue_checkpoint(saved, publish_probe);
    } catch (...) {
        --saved.next;
        saved.summary.pop_back();
        throw;
    }
}

SavedQueue load_queue_checkpoint(const SongLibrary& library) {
    std::ifstream input(profile_file("quickplay-queue.txt"));
    if (!input) return {};
    SavedQueue queue;
    unsigned version = 0;
    std::size_t count = 0;
    if (!(input >> version >> count >> queue.next) || version != 1 || count > 4096 || queue.next > count)
        throw std::runtime_error("Saved Quickplay queue header is invalid");
    for (std::size_t i = 0; i < count; ++i) {
        std::string name;
        unsigned difficulty = 0, instrument = 0;
        bool has_band = false;
        if (!(input >> std::quoted(name) >> difficulty >> instrument >> has_band) ||
            difficulty >= difficulties.size() || instrument > 2)
            throw std::runtime_error("Saved Quickplay entry is invalid");
        const auto found = std::ranges::find(library.entries, name, &SongLibraryEntry::short_name);
        QueueEntry entry{nullptr, difficulties[difficulty], static_cast<FiveFretInstrument>(instrument)};
        if (found == library.entries.end()) {
            entry.unavailable_song = std::make_shared<SongLibraryEntry>();
            entry.unavailable_song->short_name = name;
            entry.song = entry.unavailable_song.get();
        } else entry.song = &*found;
        if (has_band) {
            auto& band = entry.lineup.emplace();
            int bass = -1, drums = -1, vocal = -1;
            unsigned part = 0;
            if (!(input >> band.bass_enabled >> bass >> drums >> vocal >> part) || part > 3 ||
                bass < -1 || bass > 3 || drums < -1 || drums > 3 || vocal < -1 || vocal > 3)
                throw std::runtime_error("Saved band lineup is invalid");
            if (bass >= 0) band.bass_difficulty = static_cast<ChartDifficulty>(bass);
            if (drums >= 0) band.drum_difficulty = static_cast<ChartDifficulty>(drums);
            if (vocal >= 0) band.vocal_difficulty = static_cast<ChartDifficulty>(vocal);
            band.vocal_part = static_cast<VocalPart>(part);
        }
        queue.entries.push_back(entry);
    }
    for (std::size_t i = 0; i < queue.next; ++i) {
        unsigned outcome = 0, restarts = 0;
        bool record = false, has_result = false;
        if (!(input >> outcome >> restarts >> record >> has_result) || outcome > 3)
            throw std::runtime_error("Saved Quickplay summary is invalid");
        QueueSummaryEntry item{queue.entries[i], static_cast<QueueOutcome>(outcome), {}, restarts, record};
        if (has_result) {
            auto& result = item.result.emplace();
            result.instrument = item.entry.instrument;
            if (!(input >> result.score >> result.hits >> result.misses) ||
                !read_queue_part(input, result.duo_bass) || !read_queue_part(input, result.band_drums) ||
                !read_queue_part(input, result.band_vocals))
                throw std::runtime_error("Saved Quickplay scores are invalid");
        }
        queue.summary.push_back(std::move(item));
    }
    return queue;
}

std::string_view queue_outcome_text(QueueOutcome outcome) {
    switch (outcome) {
        case QueueOutcome::complete: return "COMPLETED";
        case QueueOutcome::skipped: return "SKIPPED";
        case QueueOutcome::incomplete: return "INCOMPLETE";
        case QueueOutcome::unavailable: return "UNAVAILABLE";
    }
    return {};
}

void print_queue_summary(const std::vector<QueueSummaryEntry>& summary) {
    for (const auto& row : summary) {
        std::cout << "Queue summary " << row.entry.song->short_name << ' ' << queue_outcome_text(row.outcome)
                  << " restarts=" << row.restarts << " record=" << (row.record ? "yes" : "no");
        if (row.result && row.outcome == QueueOutcome::complete)
            std::cout << " score=" << row.result->score << " hits=" << row.result->hits;
        std::cout << '\n';
    }
}

void show_queue_summary(RuntimeWindow& window, SoftwareFramebuffer& framebuffer,
                        const std::vector<QueueSummaryEntry>& summary) {
    if (summary.empty()) return;
    print_queue_summary(summary);
    if (!window.is_open()) return;
    bool close = false;
    std::size_t selected = 0;
    window.run_frames("RB4PC Queue Summary", framebuffer, [&] {
        if (close) return false;
        framebuffer.clear(0xff0e1219);
        render_text(framebuffer, "QUICKPLAY SUMMARY", 80, 64, text_color, 4);
        const auto first = selected >= 7 ? selected - 6 : 0U;
        for (std::size_t i = first; i < std::min(summary.size(), first + 7); ++i) {
            const auto& row = summary[i];
            const auto y = 125U + static_cast<unsigned>(i - first) * 53;
            fill_rect(framebuffer, {80, y, 1120, 45}, i == selected ? 0xffd08a28 : 0xff263d52);
            render_text(framebuffer, row.entry.song->short_name, 95, y + 12, text_color, 2);
            render_text(framebuffer, queue_outcome_text(row.outcome), 570, y + 12, text_color, 2);
            if (row.restarts) render_text(framebuffer, "RESTARTS " + std::to_string(row.restarts), 900, y + 12, text_color, 2);
        }
        const auto& row = summary[selected];
        if (row.result && row.outcome == QueueOutcome::complete) {
            const auto& result = *row.result;
            std::string totals = std::string(instrument_label(result.instrument)) + " " + row.entry.difficulty.label +
                                 " " + std::to_string(result.score);
            if (result.duo_bass) totals += "    BASS " + std::to_string(result.duo_bass->score);
            if (result.band_drums) totals += "    DRUMS " + std::to_string(result.band_drums->score);
            if (result.band_vocals) totals += "    VOCALS " + std::to_string(result.band_vocals->score);
            render_text(framebuffer, totals, 80, 545, text_color, 2);
            if (row.record) render_text(framebuffer, "PERSONAL BEST SAVED", 80, 607, 0xffffd166, 2);
        }
        render_text(framebuffer, "UP DOWN SELECT    ENTER OR ESC SONG LIBRARY", 80, 635, text_color, 2);
        return true;
    }, [&](MenuKey key) {
        if (key == MenuKey::confirm || key == MenuKey::back) close = true;
        if (key == MenuKey::up && selected) --selected;
        if (key == MenuKey::down && selected + 1 < summary.size()) ++selected;
    });
}

bool skip_unavailable_queue_song(SavedQueue& saved, std::size_t index) {
    const auto& entry = saved.entries.at(index);
    if (entry.song->valid) return false;
    saved.summary.push_back({entry, QueueOutcome::unavailable, std::nullopt});
    saved.next = index + 1;
    save_queue_checkpoint(saved);
    return true;
}

void open_queue(RuntimeWindow& window, SoftwareFramebuffer& framebuffer, SavedQueue& saved,
                const AppConfig& config, const LocalRecords& records) {
    auto& queue = saved.entries;
    if (!queue.empty() && saved.next == queue.size()) {
        show_queue_summary(window, framebuffer, saved.summary);
        return;
    }
    bool launch = false;
    bool close = false;
    std::size_t selected = saved.next;
    bool edit = false;
    do {
    edit = false;
    window.run_frames("RB4PC Quickplay Queue", framebuffer, [&] {
        if (close || launch || edit) return false;
        framebuffer.clear(0xff0e1219);
        render_text(framebuffer, "QUICKPLAY QUEUE", 80, 64, text_color, 4);
        if (queue.empty()) render_text(framebuffer, "ADD SONGS FROM THE DIFFICULTY SCREEN", 80, 140, text_color, 2);
        constexpr std::size_t visible = 8;
        const auto first = selected >= visible ? selected + 1 - visible : 0;
        for (auto index = first; index < std::min(queue.size(), first + visible); ++index) {
            const auto y = static_cast<std::uint32_t>(130 + (index - first) * 48);
            fill_rect(framebuffer, {80, y, 1120, 40}, index == selected ? 0xffd08a28 : 0xff263d52);
            render_text(framebuffer, std::to_string(index + 1) + " " + queue[index].song->short_name,
                        96, y + 12, text_color, 2);
            render_text(framebuffer, !queue[index].song->valid ? "UNAVAILABLE" : queue[index].lineup ? "BAND" : queue[index].difficulty.label, 960, y + 12, text_color, 2);
        }
        if (saved.next) render_text(framebuffer, "RESUME AT SONG " + std::to_string(saved.next + 1), 80, 550, text_color, 2);
        render_text(framebuffer, "ENTER START OR RESUME    B EDIT LINEUP    R REMOVE    ESC BACK", 80, 635, text_color, 2);
        return true;
    }, [&](MenuKey key) {
        if (key == MenuKey::back) close = true;
        else if (!queue.empty()) {
            if (key == MenuKey::confirm) launch = true;
            else if (key == MenuKey::up) selected = (selected + queue.size() - 1) % queue.size();
            else if (key == MenuKey::down) selected = (selected + 1) % queue.size();
            else if (key == MenuKey::reset && selected >= saved.next) {
                queue.erase(queue.begin() + selected);
                selected = queue.empty() ? 0 : std::min(selected, queue.size() - 1);
                save_queue_checkpoint(saved);
            }
        }
    }, [&](int key) { if (key == 'B' && !queue.empty() && selected >= saved.next) edit = true; });
    if (edit && window.is_open() && edit_queue_lineup(window, framebuffer, queue[selected])) save_queue_checkpoint(saved);
    } while (edit && window.is_open());
    if (!launch) return;
    auto& summary = saved.summary;
    for (std::size_t index = saved.next; index < queue.size() && window.is_open(); ++index) {
        if (skip_unavailable_queue_song(saved, index)) continue;
        const auto& entry = queue[index];
        std::optional<InteractiveSongResult> result;
        bool new_record = false;
        unsigned restarts = 0;
        std::vector<ReplayAttempt> trace(1);
        try {
            result = play_queue_entry(entry, config, window, records, new_record, std::nullopt, &restarts, false, &trace.front());
        } catch (const std::exception& error) {
            std::cerr << "rb4pc-launcher: queue: " << error.what() << '\n';
        }

        const bool completed = result && result->rating && !result->cancelled && !result->failed;
        if ((result && result->exit == SongExit::catalog) || !window.is_open()) break;
        commit_queue_result(saved, index, {entry, completed ? QueueOutcome::complete : QueueOutcome::incomplete,
                                          result, restarts, new_record});
        bool advance = false;
        bool skip_next = false;
        bool edit_next = false;
        bool leave = false;
        std::string replay_status;
        do {
        edit_next = false;
        window.run_frames("RB4PC Quickplay Results", framebuffer, [&] {
            if (advance || leave || edit_next) return false;
            render_result(framebuffer, entry.song->short_name, entry.difficulty, result, new_record,
                index + 1 < queue.size() ? "ENTER NEXT    B LINEUP    S SKIP NEXT    ESC SUMMARY" :
                                           "ENTER OR ESC SUMMARY");
            render_text(framebuffer, "QUEUE " + std::to_string(index + 1) + "/" + std::to_string(queue.size()),
                        80, 495, 0xff7adfff, 2);
            if (completed) render_text(framebuffer, replay_status.empty() ? "Y SAVE REPLAY" : replay_status, 80, 585, text_color, 2);
            return true;
        }, [&](MenuKey key) {
            if (key == MenuKey::confirm) advance = true;
            else if (key == MenuKey::back) leave = true;
        }, [&](int key) {
            if (key == 'Y' && completed && replay_status != "REPLAY SAVED") {
                try {
                    save_result_replay(entry.song->files, entry.song->short_name, entry.difficulty.value, entry.instrument, trace);
                    replay_status = "REPLAY SAVED";
                } catch (const std::exception& error) {
                    replay_status = "COULD NOT SAVE REPLAY";
                    std::cerr << "rb4pc-launcher: queue: " << error.what() << '\n';
                }
            }
            if (index + 1 >= queue.size()) return;
            if (key == 'B') edit_next = true;
            if (key == 'S') { skip_next = true; advance = true; }
        });
        if (edit_next && window.is_open() && edit_queue_lineup(window, framebuffer, queue[index + 1])) save_queue_checkpoint(saved);
        } while (edit_next && window.is_open());
        if (skip_next) {
            ++index;
            summary.push_back({queue[index], QueueOutcome::skipped, std::nullopt});
            saved.next = index + 1;
            save_queue_checkpoint(saved);
        }
        if (!advance) break;
    }
    show_queue_summary(window, framebuffer, summary);
}

void print_catalog_diagnostics(const SongLibrary& library) {
    for (const auto& entry : library.entries) {
        std::cout << entry.short_name;
        if (!entry.valid || !entry.chart_error.empty()) {
            std::cout << " | " << (entry.valid ? entry.chart_error : entry.error) << '\n';
            continue;
        }
        const auto print_difficulties = [&](std::string_view name, const auto& available) {
            std::cout << " | " << name;
            for (std::size_t index = 0; index < available.size(); ++index)
                if (available[index]) std::cout << ' ' << difficulties[index].label;
        };
        if (entry.has_guitar) print_difficulties("GUITAR", entry.guitar_difficulties);
        if (entry.has_bass) print_difficulties("BASS", entry.bass_difficulties);
        if (entry.has_drums) print_difficulties("DRUMS", entry.drum_difficulties);
        if (entry.has_vocals) std::cout << " | VOCALS";
        std::cout << '\n';
    }
}

bool validate_builder_library(const std::filesystem::path& root, bool launch_smoke = false) {
    const auto library = scan_song_library(root);
    bool all_valid = !library.entries.empty();
    for (const auto& entry : library.entries) {
        const auto midi_path = entry.directory / "notes.mid";
        const auto mogg_path = entry.directory / (entry.short_name + ".mogg");
        const auto mix_path = entry.directory / (entry.short_name + ".mogg.dta");
        const auto check = [&](std::string_view path, const auto& work) {
            try {
                work();
                std::cout << entry.short_name << " | " << path << " | OK\n";
                return true;
            } catch (const std::exception& error) {
                std::cout << entry.short_name << " | " << path << " | ERROR | " << error.what() << '\n';
                all_valid = false;
                return false;
            }
        };
        std::optional<MidiFileSummary> midi;
        const auto midi_ok = check("notes.mid", [&] { midi = parse_standard_midi(midi_path); });
        unsigned channels = 0, sample_rate = 0;
        double duration = 0;
        const auto audio_ok = check(mogg_path.filename().string(), [&] {
            const auto mogg = parse_mogg_header(mogg_path);
            VorbisPcmStream stream(mogg_path, mogg.ogg_offset);
            channels = stream.channels();
            sample_rate = stream.sample_rate();
            duration = static_cast<double>(stream.total_frames()) / sample_rate;
            std::uint64_t decoded = 0;
            while (!stream.exhausted()) {
                const auto block = stream.read_frames(16384);
                if (!block.frame_count()) throw std::runtime_error("Decoder stopped early");
                decoded += block.frame_count();
            }
            if (decoded != stream.total_frames()) throw std::runtime_error("Decoded duration does not match the stream");
            std::cout << entry.short_name << " | audio_seconds=" << duration << " channels=" << channels << '\n';
        });
        const auto mix_ok = check(mix_path.filename().string(), [&] {
            if (!audio_ok) throw std::runtime_error("Channel validation requires readable MOGG audio");
            static_cast<void>(parse_mogg_mix_metadata(mix_path, channels));
        });
        const auto manifest_ok = check("session.json", [&] {
            if (!entry.valid) throw std::runtime_error(entry.error.empty() ? "Package integrity failed" : entry.error);
        });
        if (!midi_ok || !audio_ok || !mix_ok || !manifest_ok) continue;
        const auto vocal = build_vocal_chart(*midi);
        check("notes.mid / Quickplay charts", [&] {
            bool playable = !vocal.notes.empty();
            for (const auto& track : midi->tracks) {
                if (track.name != "PART GUITAR" && track.name != "PART BASS" && track.name != "PART DRUMS") continue;
                for (const auto& level : difficulties) {
                    const auto chart = build_five_fret_chart(track, level.value, midi->header.division);
                    if (chart.chords.empty()) continue;
                    const auto timed = time_five_fret_chart(*midi, chart);
                    if (timed.chords.back().start_seconds > duration + 0.1)
                        throw std::runtime_error(track.name + " has a note after the audio");
                    playable = true;
                    std::cout << entry.short_name << " | " << track.name << ' ' << level.label
                              << " | chords=" << timed.chords.size() << '\n';
                }
            }
            if (!playable) throw std::runtime_error("No playable chart");
        });
        check("notes.mid + MOGG / Practice", [&] {
            bool prepared_any = false;
            const auto use = [&](const std::array<bool, 4>& levels, FiveFretInstrument instrument, const char* name) {
                for (auto i = levels.size(); i > 0; --i) {
                    if (!levels[i - 1]) continue;
                    const auto difficulty = difficulties[i - 1].value;
                    const auto source = import_five_fret_midi(midi_path, name, difficulty);
                    const auto start = std::max(0.0, source.chart.chords.front().start_seconds - 0.2);
                    if (start >= duration) throw std::runtime_error(std::string(name) + " starts after the audio");
                    const auto prepared = prepare_practice(entry.files, {}, difficulty,
                        {start, std::min(duration, start + 1.0), 75}, instrument);
                    if (prepared.chart.chords.empty() || prepared.audio.samples.empty())
                        throw std::runtime_error(std::string(name) + " produced an empty Practice interval");
                    return true;
                }
                return false;
            };
            prepared_any |= use(entry.guitar_difficulties, FiveFretInstrument::guitar, "PART GUITAR");
            prepared_any |= use(entry.bass_difficulties, FiveFretInstrument::bass, "PART BASS");
            prepared_any |= use(entry.drum_difficulties, FiveFretInstrument::drums, "PART DRUMS");
            if (!vocal.notes.empty()) {
                const auto start = vocal.notes.front().start;
                const auto end = std::min(duration, start + 1);
                if (slice_vocal_chart(vocal, start, end).notes.empty())
                    throw std::runtime_error("Vocal practice has no notes");
                static_cast<void>(prepare_practice_audio(mogg_path, mix_path, {},
                    {static_cast<std::uint64_t>(start * sample_rate), static_cast<std::uint64_t>(end * sample_rate), 75}));
                prepared_any = true;
            }
            if (!prepared_any) throw std::runtime_error("No playable Practice interval");
        });
        if (launch_smoke) check("Quickplay / launcher window", [&] {
            const auto choose = [&]() -> std::optional<std::pair<FiveFretInstrument, ChartDifficulty>> {
                for (auto i = difficulties.size(); i > 0; --i) {
                    if (entry.guitar_difficulties[i - 1])
                        return std::pair{FiveFretInstrument::guitar, difficulties[i - 1].value};
                    if (entry.bass_difficulties[i - 1])
                        return std::pair{FiveFretInstrument::bass, difficulties[i - 1].value};
                    if (entry.drum_difficulties[i - 1])
                        return std::pair{FiveFretInstrument::drums, difficulties[i - 1].value};
                }
                return std::nullopt;
            };
            const auto selected = choose();
            if (!selected) throw std::runtime_error("Window smoke requires a playable five-lane chart");
            const auto [instrument, difficulty] = *selected;
            RuntimeWindow window("RB4PC Library Smoke", 1280, 720);
            const auto result = run_interactive_song(entry.files, {}, difficulty, GameInputIdentity{0x0738, 0x4161},
                std::nullopt, false, false, false, true, std::nullopt, false, false, false, false, 0, false, false,
                std::nullopt, 0, false, &window, std::nullopt, std::nullopt, nullptr, instrument, std::nullopt,
                SongExit::catalog);
            if (result.exit != SongExit::catalog || !result.pause_verified || result.audio_source_seconds < 1)
                throw std::runtime_error("Quickplay did not reach playback and return through the catalog action");
        });
    }
    return all_valid;
}

int parse_integer(std::string_view text, int minimum, int maximum) {
    int value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size() || value < minimum || value > maximum)
        throw std::invalid_argument("numeric option is outside its supported range");
    return value;
}

int parse_delay(std::string_view text) {
    int value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size() || value < -250 || value > 250)
        throw std::invalid_argument("expected a delay between -250 and 250 ms");
    return value;
}

void validate_launcher_journey(const SongLibrary& library, AppConfig config,
                               const LocalRecords& records, std::string_view practice_song,
                               std::string_view bass_song) {
    SongBrowserModel browser(library);
    const auto matching_song = [&](std::string_view name) -> const SongLibraryEntry& {
        browser.set_query(std::string(name));
        if (browser.valid_count() != 1 || browser.selected().short_name != name)
            throw std::runtime_error("journey expected one catalog match for " + std::string(name));
        browser.move(0);
        browser.cycle_sort();
        browser.set_query({});
        if (browser.selected().short_name != name)
            throw std::runtime_error("journey failed to preserve the catalog selection");
        return browser.selected();
    };
    const auto& guitar = matching_song(practice_song);
    const auto& bass = matching_song(bass_song);
    if (!guitar.has_guitar || !bass.has_bass) throw std::runtime_error("journey needs guitar and bass charts");

    constexpr auto delay = 85;
    const auto offset = simulate_latency_samples(delay).suggested_offset();
    if (offset != -delay) throw std::runtime_error("journey calibration measured the wrong offset");
    config.latency_ms = *offset;
    save_app_config(profile_file("rb4pc.ini"), config);
    config = load_or_create_app_config(profile_file("rb4pc.ini"));
    if (config.latency_ms != -delay) throw std::runtime_error("journey lost the saved calibration");

    RuntimeWindow window("RB4PC Launcher Journey", 1280, 720);
    auto practice_config = config;
    practice_config.latency_ms = 0;
    if (!run_practice(guitar.files, practice_config, ChartDifficulty::expert, {5, 9, 75}, &window, true, 2, FiveFretInstrument::guitar, true))
        throw std::runtime_error("journey practice did not complete both loops");
    if (records.best(guitar.short_name, ChartDifficulty::expert))
        throw std::runtime_error("journey practice unexpectedly changed the quickplay record");

    const std::array queue{
        QueueEntry{&guitar, difficulties.back(), FiveFretInstrument::guitar},
        QueueEntry{&bass, difficulties.back(), FiveFretInstrument::bass},
    };
    for (const auto& entry : queue) {
        bool new_record = false;
        const auto result = play_queue_entry(entry, config, window, records, new_record, delay);
        const auto persisted = LocalRecords(profile_file("records")).best(entry.song->short_name, entry.difficulty.value, entry.instrument);
        if (!new_record || !result.rating || result.cancelled || result.failed || result.hits == 0 ||
            result.misses != 0 || result.longest_streak != result.hits ||
            !persisted || persisted->score != result.score || persisted->hits != result.hits)
            throw std::runtime_error("journey quickplay result or saved record did not match");
    }
    std::cout << "Launcher journey passed: catalog, calibration, practice, quickplay and persistence\n";
}

enum class VocalActivity { below_gate, unpitched, pitched };
VocalActivity vocal_activity(std::span<const float> samples, std::optional<double> pitch) {
    if (pitch) return VocalActivity::pitched;
    if (samples.empty()) return VocalActivity::below_gate;
    double sum = 0, squares = 0;
    for (const auto sample : samples) {
        sum += sample;
        squares += sample * sample;
    }
    const auto mean = sum / samples.size();
    return squares / samples.size() - mean * mean >= 0.000025 ?
        VocalActivity::unpitched : VocalActivity::below_gate;
}

struct VocalObservation { double start, end; std::optional<double> pitch; VocalActivity activity; };
struct VocalObservations { double audio_seconds; std::vector<VocalObservation> frames; };

VocalObservations read_vocal_observations(const SongDirectoryFiles& files, VocalDetector detector = VocalDetector::current) {
    const auto header = parse_mogg_header(files.mogg);
    VorbisPcmStream source(files.mogg, header.ogg_offset);
    const auto mix = parse_mogg_mix_metadata(files.mix_metadata, source.channels());
    const auto vocals = std::ranges::find(mix.stems, "vocals", &MoggStemChannels::name);
    if (vocals == mix.stems.end() || vocals->channels.empty())
        throw std::runtime_error("The package has no isolated vocals stem");
    std::vector<VocalObservation> observations;
    const auto rate = source.sample_rate();
    const auto decimation = std::max(1U, rate / 16000);
    const auto block_size = rate / 20;
    while (!source.exhausted()) {
        const auto block = source.read_frames(block_size);
        if (block.frame_count() == 0) break;
        std::vector<float> mono;
        mono.reserve(block.frame_count() / decimation + 1);
        for (std::size_t frame = 0; frame < block.frame_count(); frame += decimation) {
            float sum = 0;
            unsigned count = 0;
            for (const auto channel : vocals->channels) {
                for (std::size_t i = frame; i < std::min(block.frame_count(), frame + decimation); ++i) {
                    sum += block.samples[i * source.channels() + channel];
                    ++count;
                }
            }
            mono.push_back(sum / count);
        }
        const auto start = static_cast<double>(block.first_frame) / rate;
        const auto end = static_cast<double>(block.first_frame + block.frame_count()) / rate;
        const auto pitch = detect_vocal_pitch(mono, rate / decimation, detector);
        observations.push_back({start, end, pitch, vocal_activity(mono, pitch)});
    }
    return {static_cast<double>(source.total_frames()) / rate, std::move(observations)};
}

void audit_vocal_track(const SongDirectoryFiles& files, bool by_note, bool compare = false, bool regressions = false, bool octave_report = false, bool activity_report = false) {
    auto chart = build_vocal_chart(parse_standard_midi(files.midi));
    if (chart.notes.empty()) throw std::runtime_error("PART VOCALS contains no supported pitched notes");
    // Detector comparisons retain the same fixed MIDI targets used by the original audit.
    for (auto& note : chart.notes) note.slide_from.reset();
    const auto [audio_seconds, observations] = read_vocal_observations(files);
    const auto measure = [&](double offset) {
        VocalSession session(chart);
        for (const auto& frame : observations)
            session.sample(frame.start + offset, frame.end + offset, frame.pitch);
        return session;
    };
    if (activity_report) {
        constexpr unsigned rate = 16000;
        std::array<float, 800> silence{}, tone{}, noise{};
        std::uint32_t seed = 78;
        for (std::size_t i = 0; i < tone.size(); ++i) {
            tone[i] = static_cast<float>(0.3 * std::sin(2 * std::numbers::pi * 440 * i / rate));
            seed = seed * 1664525U + 1013904223U;
            noise[i] = (static_cast<int>(seed >> 24U) - 128) / 640.0F;
        }
        if (vocal_activity(silence, detect_vocal_pitch(silence, rate)) != VocalActivity::below_gate ||
            vocal_activity(noise, detect_vocal_pitch(noise, rate)) != VocalActivity::unpitched ||
            vocal_activity(tone, detect_vocal_pitch(tone, rate)) != VocalActivity::pitched)
            throw std::runtime_error("Activity controls did not classify as expected");

        const auto scoring = measure(0);
        std::array<double, 3> totals{};
        std::cout << std::fixed << std::setprecision(3)
                  << "phrase,start_s,end_s,below_gate_ms,signal_without_pitch_ms,detected_pitch_ms,"
                     "note_below_gate_ms,note_signal_without_pitch_ms,note_detected_pitch_ms,scored_notes,hits\n";
        for (std::size_t i = 0; i < chart.phrases.size(); ++i) {
            const auto& phrase = chart.phrases[i];
            std::array<double, 3> buckets{}, notes{};
            const auto collect = [&](double start, double end, auto& bins) {
                auto frame = std::ranges::lower_bound(observations, start, {}, &VocalObservation::end);
                double observed = 0;
                for (; frame != observations.end() && frame->start < end; ++frame) {
                    const auto overlap = std::max(0.0, std::min(frame->end, end) - std::max(frame->start, start));
                    bins[static_cast<std::size_t>(frame->activity)] += overlap;
                    observed += overlap;
                }
                bins[0] += std::max(0.0, end - start - observed);
            };
            collect(phrase.start, phrase.end, buckets);
            for (const auto& note : chart.notes)
                if (note.start >= phrase.start && note.start < phrase.end)
                    collect(note.start, std::min(note.end, phrase.end), notes);
            const auto result = scoring.phrase_result(i);
            std::cout << i + 1 << ',' << phrase.start << ',' << phrase.end;
            for (std::size_t n = 0; n < buckets.size(); ++n) {
                totals[n] += buckets[n];
                std::cout << ',' << buckets[n] * 1000;
            }
            for (const auto amount : notes) std::cout << ',' << amount * 1000;
            std::cout << ',' << result.notes << ',' << result.hits << '\n';
        }
        std::clog << "phrases=" << chart.phrases.size() << " below_gate_s=" << totals[0]
                  << " signal_without_pitch_s=" << totals[1] << " detected_pitch_s=" << totals[2]
                  << " scoring_hits=" << scoring.hits() << " tolerance_cents=75 hit_threshold_percent=65"
                  << " silence_noise_tone_controls=pass\n";
        return;
    }
    if (octave_report) {
        std::cout << std::fixed << std::setprecision(3)
                  << "phrase,midi_start_s,midi_end_s,first_pitch_s,last_pitch_s,lower_octave_ms,"
                     "same_register_ms,higher_octave_ms,other_pitch_ms,undetected_ms,pitched_notes,spoken_notes,"
                     "raw_pitched_hits,octave_diagnostic_hits\n";
        std::size_t spoken_total = 0, pitched_total = 0, recovered = 0, raw_total = 0;
        for (std::size_t i = 0; i < chart.phrases.size(); ++i) {
            const auto& phrase = chart.phrases[i];
            std::array<double, 4> bins{};
            double undetected = 0;
            std::optional<double> first, last;
            std::size_t pitched = 0, spoken = 0, raw_hits = 0, diagnostic_hits = 0;
            for (const auto& note : chart.notes) {
                if (note.start < phrase.start || note.start >= phrase.end) continue;
                if (note.spoken) { ++spoken; continue; }
                ++pitched;
                double hit_time = 0, corrected_time = 0, voiced_time = 0;
                auto observation = std::ranges::lower_bound(observations, note.start, {}, &VocalObservation::end);
                for (; observation != observations.end() && observation->start < note.end; ++observation) {
                    if (!observation->pitch) continue;
                    const auto start = std::max(note.start, observation->start);
                    const auto end = std::min(note.end, observation->end);
                    if (end <= start) continue;
                    const auto amount = end - start;
                    voiced_time += amount;
                    if (!first || start < *first) first = start;
                    if (!last || end > *last) last = end;
                    const auto error = *observation->pitch - note.pitch;
                    const auto octave = std::lround(error / 12.0);
                    if (std::abs(error - octave * 12.0) <= 0.75) {
                        const auto bin = octave < 0 ? 0 : octave == 0 ? 1 : 2;
                        bins[bin] += amount;
                        if (octave == 0) hit_time += amount;
                        corrected_time += amount;
                    } else bins[3] += amount;
                }
                const auto duration = note.end - note.start;
                undetected += std::max(0.0, duration - voiced_time);
                raw_hits += hit_time >= 0.65 * duration;
                diagnostic_hits += corrected_time >= 0.65 * duration;
            }
            pitched_total += pitched;
            spoken_total += spoken;
            raw_total += raw_hits;
            recovered += diagnostic_hits;
            std::cout << i + 1 << ',' << phrase.start << ',' << phrase.end << ',';
            if (first) std::cout << *first;
            std::cout << ',';
            if (last) std::cout << *last;
            for (const auto duration : bins) std::cout << ',' << duration * 1000;
            std::cout << ',' << undetected * 1000 << ',' << pitched << ',' << spoken
                      << ',' << raw_hits << ',' << diagnostic_hits << '\n';
        }
        std::clog << "phrases=" << chart.phrases.size() << " pitched=" << pitched_total << " spoken=" << spoken_total
                  << " raw_pitched_hits=" << raw_total << " octave_diagnostic_hits=" << recovered
                  << " tolerance_cents=75 hit_threshold_percent=65\n";
        return;
    }
    if (regressions) {
        const auto original = read_vocal_observations(files, VocalDetector::baseline);
        const auto previous = read_vocal_observations(files, VocalDetector::previous);
        VocalSession before(chart), after(chart);
        for (const auto& frame : original.frames) before.sample(frame.start, frame.end, frame.pitch);
        for (const auto& frame : previous.frames) after.sample(frame.start, frame.end, frame.pitch);
        const auto latest = measure(0);
        std::cout << std::fixed << std::setprecision(3)
                  << "phrase,note,tick,start_s,end_s,target_midi,baseline_pct,previous_pct,current_pct,"
                     "changed_voiced_ms,higher_octave_ms,lower_octave_ms,status\n";
        std::size_t recovered = 0, still_lost = 0, new_losses = 0;
        for (std::size_t i = 0; i < chart.notes.size(); ++i) {
            const auto& note = chart.notes[i];
            new_losses += before.accuracy(i) >= 0.65 && after.accuracy(i) >= 0.65 && latest.accuracy(i) < 0.65;
            if (before.accuracy(i) < 0.65 || after.accuracy(i) >= 0.65) continue;
            const auto phrase = std::ranges::find_if(chart.phrases, [&](const auto& part) {
                return note.start >= part.start && note.start < part.end;
            });
            double changed = 0, higher = 0, lower = 0;
            for (std::size_t frame = 0; frame < original.frames.size(); ++frame) {
                const auto& a = original.frames[frame];
                const auto& b = previous.frames[frame];
                if (a.start >= note.end) break;
                if (a.end <= note.start || !a.pitch || !b.pitch || std::abs(*a.pitch - *b.pitch) < 0.1) continue;
                const auto ms = 1000 * (std::min(a.end, note.end) - std::max(a.start, note.start));
                changed += ms;
                if (std::abs(*b.pitch - *a.pitch - 12) <= 0.75) higher += ms;
                if (std::abs(*b.pitch - *a.pitch + 12) <= 0.75) lower += ms;
            }
            const auto restored = latest.accuracy(i) >= 0.65;
            recovered += restored;
            still_lost += !restored;
            std::cout << (phrase == chart.phrases.end() ? 0 : phrase - chart.phrases.begin() + 1)
                      << ',' << i + 1 << ',' << note.source_tick << ',' << note.start << ',' << note.end << ','
                      << note.pitch << ',' << before.accuracy(i) * 100 << ',' << after.accuracy(i) * 100 << ','
                      << latest.accuracy(i) * 100 << ',' << changed << ',' << higher << ',' << lower << ','
                      << (restored ? "restored" : "still_lost") << '\n';
        }
        std::clog << "baseline_hits=" << before.hits() << " previous_hits=" << after.hits()
                  << " current_hits=" << latest.hits() << " recovered=" << recovered << " still_lost=" << still_lost
                  << " new_losses=" << new_losses << " tolerance_cents=75 hit_threshold_percent=65\n";
        return;
    }
    if (compare) {
        VocalSession legacy(chart);
        const auto older = read_vocal_observations(files, VocalDetector::baseline);
        for (const auto& frame : older.frames) legacy.sample(frame.start, frame.end, frame.pitch);
        const auto current = measure(0);
        std::size_t gained = 0, lost = 0;
        for (std::size_t i = 0; i < chart.notes.size(); ++i) {
            gained += current.accuracy(i) >= 0.65 && legacy.accuracy(i) < 0.65;
            lost += legacy.accuracy(i) >= 0.65 && current.accuracy(i) < 0.65;
        }
        std::cout << "notes=" << chart.notes.size() << " baseline_hits=" << legacy.hits()
                  << " current_hits=" << current.hits() << " gained=" << gained << " lost=" << lost
                  << " baseline_score=" << legacy.score() << " current_score=" << current.score()
                  << " tolerance_cents=75 hit_threshold_percent=65" << '\n';
        constexpr unsigned rate = 16000;
        constexpr std::array targets{48U, 57U, 60U, 65U, 72U, 81U};
        for (const auto kind : {"silence", "noise", "wrong_pitch", "quiet_in_tune"}) {
            VocalChart controls;
            std::vector<std::array<float, 800>> blocks;
            for (const auto target : targets) {
                const auto start = 0.05 * blocks.size();
                controls.notes.push_back({start, start + 0.05, target, {}});
                auto& samples = blocks.emplace_back();
                std::uint32_t seed = target;
                const bool wrong = std::string_view(kind) == "wrong_pitch";
                const auto hz = 440.0 * std::exp2((static_cast<double>(target) + (wrong ? 3 : 0) - 69) / 12);
                for (std::size_t frame = 0; frame < samples.size(); ++frame) {
                    if (std::string_view(kind) == "silence") samples[frame] = 0;
                    else if (std::string_view(kind) == "noise") {
                        seed = seed * 1664525U + 1013904223U;
                        samples[frame] = (static_cast<int>(seed >> 24) - 128) / 640.0F;
                    } else {
                        samples[frame] = static_cast<float>((wrong ? 0.18 : 0.004) *
                            std::sin(2 * std::numbers::pi * hz * frame / rate));
                    }
                }
            }
            VocalSession older_test(controls), latest_test(controls);
            for (std::size_t i = 0; i < blocks.size(); ++i) {
                const auto& note = controls.notes[i];
                older_test.sample(note.start, note.end, detect_vocal_pitch(blocks[i], rate, VocalDetector::baseline));
                latest_test.sample(note.start, note.end, detect_vocal_pitch(blocks[i], rate));
            }
            std::cout << kind << " notes=" << targets.size() << " baseline_hits=" << older_test.hits()
                      << " current_hits=" << latest_test.hits() << '\n';
            if (std::string_view(kind) == "quiet_in_tune" ? latest_test.hits() != targets.size() :
                latest_test.hits() != 0 || older_test.hits() != 0)
                throw std::runtime_error("Vocal detector failed a synthetic control");
        }
        return;
    }
    const auto baseline = measure(0);
    int best_offset = 0;
    auto best_score = baseline.score();
    for (int offset = -300; offset <= 300; offset += 10) {
        const auto score = measure(offset / 1000.0).score();
        if (score > best_score || (score == best_score && std::abs(offset) < std::abs(best_offset))) {
            best_score = score;
            best_offset = offset;
        }
    }
    const auto adjusted = measure(best_offset / 1000.0);
    std::clog << std::fixed << std::setprecision(3)
              << "audio_seconds=" << audio_seconds
              << " midi_phrases=" << chart.phrases.size() << " pitched_notes=" << chart.notes.size()
              << " hits=" << baseline.hits() << " raw_score=" << baseline.score()
              << " candidate_offset_ms=" << best_offset << " adjusted_score=" << best_score << '\n';
    if (by_note) {
        std::cout << std::fixed << std::setprecision(3)
                  << "phrase,note,source_tick,start_s,end_s,target_midi,voiced_ms,no_pitch_ms,"
                     "off_pitch_ms,edge_off_pitch_ms,mean_error_cents,raw_match_pct,adjusted_match_pct,status\n";
        for (std::size_t index = 0; index < chart.notes.size(); ++index) {
            const auto& note = chart.notes[index];
            const auto phrase = std::ranges::find_if(chart.phrases, [&](const auto& item) {
                return note.start >= item.start && note.start < item.end;
            });
            double voiced = 0, off_pitch = 0, edge_off_pitch = 0, error = 0;
            for (const auto& frame : observations) {
                if (frame.end <= note.start || !frame.pitch) continue;
                if (frame.start >= note.end) break;
                const auto start = std::max(note.start, frame.start);
                const auto end = std::min(note.end, frame.end);
                const auto overlap = end - start;
                if (overlap <= 0) continue;
                const auto distance = (*frame.pitch - note.pitch) * 100;
                voiced += overlap;
                error += distance * overlap;
                if (std::abs(distance) <= 75) continue;
                off_pitch += overlap;
                const auto edge = std::min(0.05, (note.end - note.start) / 4);
                edge_off_pitch += std::max(0.0, std::min(end, note.start + edge) - start) +
                                  std::max(0.0, end - std::max(start, note.end - edge));
            }
            const auto unvoiced = std::max(0.0, note.end - note.start - voiced);
            const auto raw = baseline.accuracy(index);
            std::cout << (phrase == chart.phrases.end() ? 0 : phrase - chart.phrases.begin() + 1) << ','
                      << index + 1 << ',' << note.source_tick << ',' << note.start << ',' << note.end << ','
                      << note.pitch << ',' << voiced * 1000 << ',' << unvoiced * 1000 << ','
                      << off_pitch * 1000 << ',' << edge_off_pitch * 1000 << ',';
            if (voiced > 0) std::cout << error / voiced;
            const char* status = raw >= 0.65 ? "hit" : unvoiced >= off_pitch ? "low_pitch_coverage" :
                                 edge_off_pitch * 2 >= off_pitch ? "edge_pitch_error" : "off_pitch";
            std::cout << ',' << raw * 100 << ',' << adjusted.accuracy(index) * 100 << ',' << status << '\n';
        }
        return;
    }
    std::cout << std::fixed << std::setprecision(3) << "phrase,midi_start_s,midi_end_s,first_detected_pitch_s,last_detected_pitch_s,notes,raw_hits,adjusted_hits\n";
    for (std::size_t id = 0; id < chart.phrases.size(); ++id) {
        const auto& phrase = chart.phrases[id];
        std::optional<double> first, last;
        for (const auto& frame : observations) {
            if (!frame.pitch || frame.end <= phrase.start || frame.start >= phrase.end) continue;
            if (!first) first = frame.start;
            last = frame.end;
        }
        std::size_t notes = 0, raw_hits = 0, adjusted_hits = 0;
        for (std::size_t i = 0; i < chart.notes.size(); ++i) {
            if (chart.notes[i].start < phrase.start || chart.notes[i].start >= phrase.end) continue;
            ++notes;
            raw_hits += baseline.accuracy(i) >= 0.65;
            adjusted_hits += adjusted.accuracy(i) >= 0.65;
        }
        std::cout << id + 1 << ',' << phrase.start << ',' << phrase.end << ',';
        if (first) std::cout << *first;
        std::cout << ',';
        if (last) std::cout << *last;
        std::cout << ',' << notes << ',' << raw_hits << ',' << adjusted_hits << '\n';
    }
}

bool play_vocals(const SongDirectoryFiles& files, const AppConfig& config, RuntimeWindow& window,
    const VocalChart& chart, PracticeInterval* practice = nullptr, const PreparedPracticeAudio* prepared = nullptr,
    const VocalObservations* reference = nullptr, bool note_report = false) {
    VocalSession vocals(chart);
    if (vocals.chart().notes.empty()) throw std::runtime_error("This song has no playable PART VOCALS");
    const auto ogg = inspect_ogg_vorbis(files.mogg, parse_mogg_header(files.mogg).ogg_offset);
    std::optional<VocalMicrophone> microphone;
    if (!reference) microphone.emplace(config.microphone_index);
    std::size_t observation = 0;
    const auto from = practice ? practice->start_seconds : 0.0;
    const auto rate = practice ? practice->speed_percent / 100.0 : 1.0;
    std::atomic<std::uint64_t> frames = 0;
    std::atomic<bool> done = false;
    std::exception_ptr error;
    std::jthread audio([&](std::stop_token stop) {
        try {
            const auto progress = [&](std::uint64_t position) { frames.store(position); };
            const auto cancelled = [&] { return stop.stop_requested(); };
            if (prepared) play_prepared_practice(*prepared, progress, cancelled, [] { return false; });
            else (void)play_mogg_blocking(files.mogg, files.mix_metadata,
                    {config.stem_levels, config.master_volume}, progress, cancelled);
        } catch (...) {
            error = std::current_exception();
        }
        done.store(true);
    });

    SoftwareFramebuffer framebuffer(1280, 720);
    bool cancelled = false;
    bool showing_result = false;
    std::optional<double> pitch;
    window.run_frames("RB4PC Vocals", framebuffer, [&] {
        if (cancelled) return false;
        const auto time = static_cast<double>(frames.load()) / ogg.sample_rate;
        if (reference) {
            while (observation < reference->frames.size() && reference->frames[observation].end <= time + from) {
                const auto& frame = reference->frames[observation++];
                pitch = frame.pitch;
                vocals.sample(frame.start - from, frame.end - from, frame.pitch);
            }
        }
        if (done.load()) {
            if (error) std::rethrow_exception(error);
            if (practice) {
                std::cout << "Vocal practice " << practice->attempt << ' ' << practice->speed_percent
                          << "% hits=" << vocals.hits() << '/' << chart.notes.size()
                          << " score=" << vocals.score() << " chart_seconds=" << time << '\n';
                std::vector<PracticeNoteJudgement> judgement;
                for (std::size_t i = 0; i < chart.notes.size(); ++i)
                    judgement.push_back({chart.notes[i].source_tick, chart.notes[i].start, 0, vocals.accuracy(i) >= 0.65,
                                         static_cast<std::uint8_t>(vocals.feedback(i))});
                report_practice_progress(*practice, std::move(judgement), note_report);
                for (std::size_t i = 0; i < chart.phrases.size(); ++i) {
                    const auto& phrase = chart.phrases[i];
                    const auto score = vocals.phrase_result(i);
                    if (!score.notes) continue;
                    std::cout << "Vocal practice phrase attempt=" << practice->attempt << " phrase=" << i + 1
                              << " hits=" << score.hits << '/' << score.notes;
                    for (std::size_t n = 0; n < chart.notes.size(); ++n) {
                        const auto& note = chart.notes[n];
                        if (note.start < phrase.start || note.start >= phrase.end) continue;
                        const auto result = vocals.feedback(n);
                        if (result != VocalNoteFeedback::hit)
                            std::cout << " [" << note.source_tick << ' ' << vocal_feedback_label(result) << ']';
                    }
                    std::cout << '\n';
                }
                return false;
            }
            showing_result = true;
        } else if (microphone) {
            const auto samples = microphone->poll();
            for (std::size_t i = 0; i < samples.size(); ++i) {
                pitch = samples[i].pitch;
                const auto block_seconds = vocal_capture_block_seconds * rate;
                const auto end = time + (config.latency(InputPlayer::vocals) - config.vocal_capture_ms) / 1000.0 * rate -
                    (samples.size() - i - 1) * block_seconds;
                vocals.sample(end - block_seconds, end, pitch, samples[i].voiced);
            }
        }

        framebuffer.clear(0xff0e1219);
        if (showing_result) {
            render_text(framebuffer, "VOCAL RESULTS", 80, 64, text_color, 4);
            render_text(framebuffer, "NOTES " + std::to_string(vocals.hits()) + "/" +
                        std::to_string(vocals.chart().notes.size()), 80, 165, text_color, 3);
            render_text(framebuffer, "SCORE " + std::to_string(vocals.score()), 80, 225, text_color, 3);
            render_text(framebuffer, "ENTER OR ESC SONG LIBRARY", 80, 635, text_color, 2);
            return true;
        }
        render_text(framebuffer, "VOCALS", 80, 64, text_color, 4);
        const auto phrase = std::ranges::find_if(vocals.chart().phrases, [&](const auto& item) {
            return item.end > time;
        });
        if (phrase != vocals.chart().phrases.end()) {
            render_text(framebuffer, vocal_phrase_lyrics(vocals.chart(), *phrase), 80, 185, text_color, 3);
        }
        const auto note = std::ranges::find_if(vocals.chart().notes, [&](const auto& item) {
            return item.start <= time && item.end > time;
        });
        if (note != vocals.chart().notes.end()) {
            render_text(framebuffer, note->lyric, 80, 310, 0xff7adfff, 4);
            render_text(framebuffer, note->spoken ? "SPOKEN" : (note->slide_from ? "SLIDE " : "TARGET ") + std::to_string(std::lround(note->target_at(time))), 80, 380, text_color, 2);
            if (!note->spoken && pitch) {
                const auto cents = std::lround((*pitch - note->target_at(time)) * 100);
                render_text(framebuffer, std::abs(cents) <= 75 ? "IN TUNE" :
                            std::to_string(std::abs(cents)) + (cents < 0 ? " CENTS LOW" : " CENTS HIGH"),
                            80, 470, std::abs(cents) <= 75 ? 0xff65cf8c : 0xffffd166, 3);
            }
        }
        const auto complete = static_cast<std::size_t>(phrase - vocals.chart().phrases.begin());
        if (complete != 0) {
            const auto result = vocals.phrase_result(complete - 1);
            if (practice && result.notes) {
                const auto& last = vocals.chart().phrases[complete - 1];
                std::string feedback_line;
                unsigned displayed = 0;
                for (std::size_t i = 0; i < vocals.chart().notes.size(); ++i) {
                    const auto& item = vocals.chart().notes[i];
                    if (item.start < last.start || item.start >= last.end || vocals.feedback(i) == VocalNoteFeedback::hit) continue;
                    feedback_line += (item.lyric.empty() ? std::to_string(item.source_tick) : item.lyric) +
                                     " " + std::string(vocal_feedback_label(vocals.feedback(i))) + "  ";
                    if (++displayed == 4) break;
                }
                render_text(framebuffer, feedback_line, 80, 548, 0xffffd166, 2);
            }
            if (result.notes)
                render_text(framebuffer, "LAST PHRASE " + std::to_string(std::lround(result.accuracy * 100)) +
                            "%   " + std::to_string(result.hits) + "/" + std::to_string(result.notes),
                            80, 515, text_color, 2);
        }
        render_text(framebuffer, pitch ? "PITCH " + std::to_string(std::lround(*pitch)) : "NO PITCH",
                    80, 425, text_color, 2);
        if (practice && !practice->previous_notes.empty()) {
            std::string missed = "LAST LOOP MISSED TICKS";
            std::size_t shown = 0;
            for (const auto& item : practice->previous_notes) {
                if (item.hit) continue;
                missed += " " + std::to_string(item.source_tick);
                if (item.vocal_feedback)
                    missed += " " + std::string(vocal_feedback_label(static_cast<VocalNoteFeedback>(item.vocal_feedback)));
                if (++shown == 5) break;
            }
            if (shown) render_text(framebuffer, missed, 80, 570, 0xffffd166, 2);
        }
        render_text(framebuffer, "ESC SONG LIBRARY", 80, 635, text_color, 2);
        return true;
    }, [&](MenuKey key) {
        if (key == MenuKey::back || (key == MenuKey::confirm && showing_result)) cancelled = true;
    });
    return !cancelled && done.load();
}

void score_vocal_input(VocalSession& player, std::span<const VocalCapture> samples, double end) {
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const auto until = end - (samples.size() - i - 1) * vocal_capture_block_seconds;
        player.sample(until - vocal_capture_block_seconds, until, samples[i].pitch, samples[i].voiced);
    }
}

void play_vocal_duet(const SongDirectoryFiles& files, const AppConfig& config, VocalPart first, VocalPart second,
                     unsigned first_device, unsigned second_device) {
    if (first == second || first_device == second_device)
        throw std::invalid_argument("Vocal duet requires two different vocal parts and input devices");
    const auto midi = parse_standard_midi(files.midi);
    VocalSession left(build_vocal_chart(midi, first)), right(build_vocal_chart(midi, second));
    if (left.chart().notes.empty() || right.chart().notes.empty())
        throw std::runtime_error("Requested duet chart is missing");
    const auto available = VocalMicrophone::devices();
    if (first_device >= available.size() || second_device >= available.size())
        throw std::runtime_error("Selected microphone index is unavailable");
    VocalMicrophone mic_left(first_device), mic_right(second_device);
    const auto rate = inspect_ogg_vorbis(files.mogg, parse_mogg_header(files.mogg).ogg_offset).sample_rate;
    std::atomic<std::uint64_t> frames = 0;
    std::atomic<bool> done = false;
    std::exception_ptr failure;
    std::jthread audio([&](std::stop_token stop) {
        try {
            (void)play_mogg_blocking(files.mogg, files.mix_metadata, {config.stem_levels, config.master_volume},
                [&](std::uint64_t frame) { frames.store(frame); }, [&] { return stop.stop_requested(); });
        } catch (...) {
            failure = std::current_exception();
        }
        done.store(true);
    });
    SoftwareFramebuffer framebuffer(1280, 720);
    RuntimeWindow window("RB4PC Vocal Duet", 1280, 720);
    bool leave = false;
    std::array<VocalCapture, 2> signal;
    window.run_frames("RB4PC Vocal Duet", framebuffer, [&] {
        if (leave) return false;
        const auto finished = done.load();
        if (finished && failure) std::rethrow_exception(failure);
        const auto clock = static_cast<double>(frames.load()) / rate;
        if (!finished) {
            const auto time = clock + config.latency(InputPlayer::vocals) / 1000.0;
            const auto left_samples = mic_left.poll();
            const auto right_samples = mic_right.poll();
            if (!left_samples.empty()) signal[0] = left_samples.back();
            if (!right_samples.empty()) signal[1] = right_samples.back();
            score_vocal_input(left, left_samples, time - config.duet_capture_ms[0].value_or(config.vocal_capture_ms) / 1000.0);
            score_vocal_input(right, right_samples, time - config.duet_capture_ms[1].value_or(config.vocal_capture_ms) / 1000.0);
        }
        framebuffer.clear(0xff0e1219);
        const auto draw = [&](const VocalSession& player, VocalPart part, unsigned x, std::size_t channel) {
            render_text(framebuffer, vocal_part_label(part), x, 72, text_color, 4);
            const auto phrase = std::ranges::find_if(player.chart().phrases, [&](const auto& item) {
                return item.start <= clock && clock < item.end;
            });
            if (!finished && phrase != player.chart().phrases.end())
                render_text(framebuffer, vocal_phrase_lyrics(player.chart(), *phrase).substr(0, 40), x, 184, text_color, 2);
            const auto& level = signal[channel];
            render_text(framebuffer, level.pitch ? "PITCH DETECTED" : level.voiced ? "SIGNAL / NO PITCH" : "BELOW GATE",
                        x, 270, level.pitch ? 0xff65cf8c : text_color, 2);
            render_text(framebuffer, "SCORE " + std::to_string(player.score()), x, 350, text_color, 3);
            render_text(framebuffer, "NOTES " + std::to_string(player.hits()) + "/" +
                        std::to_string(player.chart().notes.size()), x, 410, text_color, 2);
        };
        draw(left, first, 64, 0);
        draw(right, second, 688, 1);
        render_text(framebuffer, finished ? "ENTER OR ESC EXIT" : "ESC EXIT", 80, 635, text_color, 2);
        return true;
    }, [&](MenuKey key) { if (key == MenuKey::back || (key == MenuKey::confirm && done.load())) leave = true; });
    if (done.load() && !failure)
        std::cout << "Duet " << vocal_part_label(first) << " hits=" << left.hits() << " score=" << left.score()
                  << "; " << vocal_part_label(second) << " hits=" << right.hits() << " score=" << right.score() << '\n';
}

void probe_vocal_duet() {
    constexpr unsigned rate = 16000;
    constexpr std::array tracks{std::array{60U, 62U, 64U, 65U}, std::array{67U, 69U, 71U, 72U}};
    std::array<VocalChart, 2> charts;
    std::array<std::array<VocalCapture, 4>, 2> sources;
    for (std::size_t singer = 0; singer < tracks.size(); ++singer) {
        for (std::size_t note = 0; note < tracks[singer].size(); ++note) {
            const auto pitch = tracks[singer][note];
            charts[singer].notes.push_back({note * vocal_capture_block_seconds, (note + 1) * vocal_capture_block_seconds, pitch, {}});
            std::array<float, 800> tone{};
            const auto hz = 440.0 * std::exp2((static_cast<double>(pitch) - 69) / 12.0);
            for (std::size_t i = 0; i < tone.size(); ++i)
                tone[i] = static_cast<float>(0.4 * std::sin(2 * std::numbers::pi * hz * i / rate));
            sources[singer][note] = analyze_vocal_capture(tone, rate);
        }
    }
    for (const bool swapped : {false, true}) {
        VocalSession left(charts[0]), right(charts[1]);
        score_vocal_input(left, sources[swapped ? 1 : 0], 0.2);
        score_vocal_input(right, sources[swapped ? 0 : 1], 0.2);
        const auto expected = swapped ? 0U : 4U;
        if (left.hits() != expected || right.hits() != expected || left.score() != 100 * expected ||
            right.score() != 100 * expected) throw std::runtime_error("Duet inputs were mixed or assigned incorrectly");
        std::cout << "duet_inputs=" << (swapped ? "swapped" : "correct") << " left=" << left.hits()
                  << " right=" << right.hits() << '\n';
    }
}

void probe_duet_calibration(const std::array<int, 2>& delays, bool save) {
    constexpr unsigned rate = 16000;
    constexpr double end = 0.2;
    auto config = load_or_create_app_config(profile_file("rb4pc.ini"));
    std::array<float, 320> reference{};
    std::uint32_t seed = 105;
    for (auto& sample : reference) {
        seed = seed * 1664525U + 1013904223U;
        sample = (static_cast<int>(seed >> 24) - 128) / 300.0F;
    }
    for (std::size_t i = 0; i < delays.size(); ++i) {
        const auto delay = delays[i];
        const auto expected = static_cast<std::size_t>(delay * rate / 1000);
        std::vector<float> captured(rate / 2 + reference.size(), 0.001F);
        for (std::size_t j = 0; j < reference.size(); ++j) captured[expected + j] += reference[j] * 0.6F;
        const auto estimate = measure_vocal_capture_delay(reference, captured, rate / 2);
        if (estimate != expected) throw std::runtime_error("Duet calibration did not measure the injected delay");
        if (save) config.duet_capture_ms[i] = static_cast<int>(*estimate * 1000 / rate);
        if (config.duet_capture_ms[i] != delay) throw std::runtime_error("Duet calibration did not survive reload");
        VocalChart chart;
        std::array<VocalCapture, 4> blocks;
        for (std::size_t n = 0; n < blocks.size(); ++n) {
            const auto pitch = 60U + static_cast<unsigned>(i * 7 + n);
            chart.notes.push_back({n * .05, (n + 1) * .05, pitch, {}});
            blocks[n] = {static_cast<double>(pitch), true};
        }
        VocalSession raw(chart), corrected(chart);
        score_vocal_input(raw, blocks, end + delay / 1000.0);
        score_vocal_input(corrected, blocks, end + (delay - *config.duet_capture_ms[i]) / 1000.0);
        if (corrected.hits() != 4 || corrected.score() != 400)
            throw std::runtime_error("Independent duet offset did not restore the score");
        std::cout << "duet_input=" << i + 1 << " measured_ms=" << delay << " raw_score=" << raw.score()
                  << " corrected_score=" << corrected.score() << " hits=" << corrected.hits() << '\n';
    }
    if (save) save_app_config(profile_file("rb4pc.ini"), config);
}

void probe_duet_stream() {
    constexpr unsigned rate = 16000;
    constexpr std::size_t block = 800;
    constexpr std::array<unsigned, 2> delays{1, 3};
    constexpr std::array<unsigned, 2> pitches{69, 76};
    VocalChart lead, harmony;
    for (unsigned note = 0; note < 4; ++note) {
        const auto start = note * 0.2;
        const auto end = (note + 1) * 0.2;
        lead.notes.push_back({start, end, pitches[0], {}});
        harmony.notes.push_back({start, end, pitches[1], {}});
    }
    std::array players{VocalSession(lead), VocalSession(harmony)};
    std::array<std::size_t, 2> silence{};
    const auto draw = [](auto& player, auto samples, double now, unsigned delay) {
        const std::array capture{analyze_vocal_capture(samples, rate)};
        score_vocal_input(player, capture, now - delay * vocal_capture_block_seconds);
        return capture.front();
    };
    for (unsigned tick = 0; tick < 16 + delays.back(); ++tick) {
        for (unsigned channel = 0; channel < players.size(); ++channel) {
            if (tick < delays[channel] || tick - delays[channel] >= 16) continue;
            const auto block_index = tick - delays[channel];
            std::array<float, block> samples{};
            const bool muted = channel == 1 && block_index >= 4 && block_index < 12;
            if (!muted) {
                const auto frequency = 440.0 * std::exp2((static_cast<double>(pitches[channel]) - 69.0) / 12.0);
                for (std::size_t i = 0; i < samples.size(); ++i)
                    samples[i] = static_cast<float>(0.5 * std::sin(6.283185307179586 * frequency * i / rate));
            }
            const auto capture = draw(players[channel], std::span<const float>(samples),
                                      (tick + 1) * vocal_capture_block_seconds, delays[channel]);
            if (muted ? capture.voiced || capture.pitch.has_value() : !capture.pitch.has_value())
                throw std::runtime_error("Duet signal state diverged");
            if (muted) ++silence[channel];
        }
    }
    if (players[0].hits() != 4 || players[0].score() != 400 || players[1].hits() != 2 ||
        players[1].score() != 200 || silence[1] != 8)
        throw std::runtime_error("Duet stream scoring diverged");
    std::cout << "Duet lead 50 ms: 4/4, 400; harmony 150 ms: 2/4, 200; harmony silent blocks=8\n";
}

void probe_musical_duet(const SongDirectoryFiles& files) {
    constexpr unsigned rate = 16000;
    constexpr std::size_t block_size = 800;
    constexpr std::array<int, 2> delay_blocks{1, 3};
    const auto midi = parse_standard_midi(files.midi);
    const std::array charts{build_vocal_chart(midi, VocalPart::lead), build_vocal_chart(midi, VocalPart::harmony1)};
    for (const auto& chart : charts)
        if (chart.notes.empty() || chart.phrases.empty()) throw std::runtime_error("Duet needs lead and HARM1 notes and phrases");
    const auto recording = read_vocal_observations(files);
    std::array<std::vector<VocalCapture>, 2> sources;
    std::size_t note = 0;
    for (const auto& frame : recording.frames) {
        sources[0].push_back({frame.pitch, frame.activity != VocalActivity::below_gate});
        const auto center = (frame.start + frame.end) / 2;
        while (note < charts[1].notes.size() && charts[1].notes[note].end <= center) ++note;
        std::array<float, block_size> pcm{};
        if (note < charts[1].notes.size() && charts[1].notes[note].start <= center) {
            const auto frequency = 440.0 * std::exp2((static_cast<double>(charts[1].notes[note].pitch) - 69.0) / 12.0);
            for (std::size_t i = 0; i < pcm.size(); ++i)
                pcm[i] = static_cast<float>(0.5 * std::sin(6.283185307179586 * frequency * i / rate));
        }
        sources[1].push_back(analyze_vocal_capture(pcm, rate));
    }
    std::ofstream report("duet-phrases.csv");
    report.exceptions(std::ios::failbit | std::ios::badbit);
    report << "mode,channel,delay_ms,start,end,hits,raw_hits,targets,below_gate,signal_without_pitch,detected_pitch\n";
    std::array<std::array<std::size_t, 2>, 2> hits{};
    for (unsigned swapped = 0; swapped < 2; ++swapped) {
        std::array corrected{VocalSession(charts[0]), VocalSession(charts[1])};
        std::array raw{VocalSession(charts[0]), VocalSession(charts[1])};
        std::array undelayed{VocalSession(charts[0]), VocalSession(charts[1])};
        for (std::size_t tick = 0; tick < recording.frames.size() + delay_blocks[1]; ++tick) {
            for (unsigned channel = 0; channel < 2; ++channel) {
                const auto delay = static_cast<std::size_t>(delay_blocks[channel]);
                if (tick < delay || tick - delay >= recording.frames.size()) continue;
                const auto index = tick - delay;
                const auto end = recording.frames[index].end;
                const auto offset = delay * vocal_capture_block_seconds;
                const auto& capture = sources[channel ^ swapped][index];
                const auto arrival = end + offset;
                score_vocal_input(corrected[channel], std::span(&capture, 1), arrival - offset);
                score_vocal_input(raw[channel], std::span(&capture, 1), arrival);
                score_vocal_input(undelayed[channel], std::span(&capture, 1), end);
            }
        }
        for (unsigned channel = 0; channel < 2; ++channel) {
            const auto& player = corrected[channel];
            if (player.hits() != undelayed[channel].hits() || player.score() != undelayed[channel].score())
                throw std::runtime_error("Calibrated duet score diverged from undelayed input");
            hits[swapped][channel] = player.hits();
            for (const auto& phrase : charts[channel].phrases) {
                std::array<unsigned, 3> activity{};
                unsigned targets = 0, phrase_hits = 0, raw_hits = 0;
                for (std::size_t i = 0; i < player.chart().notes.size(); ++i) {
                    const auto& target = player.chart().notes[i];
                    if (target.start < phrase.start || target.start >= phrase.end) continue;
                    ++targets;
                    phrase_hits += player.accuracy(i) >= 0.65;
                    raw_hits += raw[channel].accuracy(i) >= 0.65;
                }
                for (std::size_t i = 0; i < recording.frames.size(); ++i) {
                    const auto& frame = recording.frames[i];
                    if (frame.start >= phrase.end || frame.end <= phrase.start) continue;
                    const auto& capture = sources[channel ^ swapped][i];
                    ++activity[capture.pitch ? 2 : capture.voiced ? 1 : 0];
                }
                report << (swapped ? "swapped" : "correct") << ',' << channel + 1 << ',' << delay_blocks[channel] * 50
                       << ',' << phrase.start << ',' << phrase.end << ',' << phrase_hits << ',' << raw_hits << ',' << targets
                       << ',' << activity[0] << ',' << activity[1] << ',' << activity[2] << '\n';
            }
            std::cout << (swapped ? "swapped" : "correct") << " channel=" << channel + 1
                      << " hits=" << player.hits() << " score=" << player.score() << " raw_hits=" << raw[channel].hits() << '\n';
        }
    }
    if (!hits[0][0] || hits[0][1] <= hits[1][1])
        throw std::runtime_error("Correct duet routing did not preserve the musical lead and improve harmony");
}

void run_vocal_practice(const SongDirectoryFiles& files, const AppConfig& config, RuntimeWindow& window,
                        const VocalChart& original, PracticeInterval interval, std::size_t loops,
                        const VocalObservations* reference = nullptr, bool note_report = false) {
    const auto ogg = inspect_ogg_vorbis(files.mogg, parse_mogg_header(files.mogg).ogg_offset);
    const auto start = static_cast<std::uint64_t>(std::llround(interval.start_seconds * ogg.sample_rate));
    const auto end = std::min(ogg.final_granule, static_cast<std::uint64_t>(std::llround(interval.end_seconds * ogg.sample_rate)));
    interval.start_seconds = static_cast<double>(start) / ogg.sample_rate;
    interval.end_seconds = static_cast<double>(end) / ogg.sample_rate;
    const auto chart = slice_vocal_chart(original, interval.start_seconds, interval.end_seconds);
    if (interval.adaptive && interval.previous_notes.empty()) interval.speed_percent = 50;
    const auto history = practice_history_path(files, "VOCALS", "STANDARD");
    const auto make_audio = [&] {
        return prepare_practice_audio(files.mogg, files.mix_metadata,
            {config.stem_levels, config.master_volume}, {start, end, interval.speed_percent});
    };
    auto prepared = make_audio();
    save_practice_history(history, interval);
    while (window.is_open() && play_vocals(files, config, window, chart, &interval, &prepared, reference, note_report)) {
        if (loops && interval.attempt >= loops) {
            save_practice_history(history, interval);
            return;
        }
        const auto hits = static_cast<std::size_t>(std::ranges::count(interval.previous_notes, true, &PracticeNoteJudgement::hit));
        if (advance_practice_speed(interval, hits, chart.notes.size())) prepared = make_audio();
        save_practice_history(history, interval);
        ++interval.attempt;
    }
}

void probe_missing_queue_song(const SongLibrary& library, std::string_view playable, std::string_view missing, bool resume) {
    const auto song = std::ranges::find(library.entries, playable, &SongLibraryEntry::short_name);
    if (song == library.entries.end() || !song->valid || !song->guitar_difficulties.back())
        throw std::runtime_error("Queue probe requires an Expert guitar song");
    if (!resume) {
        const auto original = std::ranges::find(library.entries, missing, &SongLibraryEntry::short_name);
        if (original == library.entries.end() || !original->valid)
            throw std::runtime_error("Place both songs into the library before the move test");
        SavedQueue saved;
        saved.entries = {{&*original, difficulties.back(), FiveFretInstrument::guitar},
                         {&*song, difficulties.back(), FiveFretInstrument::guitar}};
        save_queue_checkpoint(saved);
        std::cout << "Saved queue with " << missing << " ahead of " << playable << '\n';
        return;
    }
    auto saved = load_queue_checkpoint(library);
    if (saved.next != 0 || saved.entries.size() != 2 || saved.entries.front().song->short_name != missing ||
        !skip_unavailable_queue_song(saved, 0) || saved.next != 1)
        throw std::runtime_error("Queue did not skip the unavailable entry");
    RuntimeWindow window("RB4PC Queue Move Probe", 1280, 720);
    const LocalRecords records(profile_file("records"));
    bool record = false;
    const auto result = play_queue_entry(saved.entries[1], {}, window, records, record, 0);
    if (result.cancelled || result.failed || !result.rating || !result.hits || result.misses)
        throw std::runtime_error("Queue did not finish the next playable entry");
    saved.summary.push_back({saved.entries[1], QueueOutcome::complete, result, 0, record});
    ++saved.next;
    save_queue_checkpoint(saved);
    const auto reopened = load_queue_checkpoint(library);
    if (reopened.next != 2 || reopened.summary.size() != 2 || reopened.summary[0].outcome != QueueOutcome::unavailable ||
        reopened.summary[1].outcome != QueueOutcome::complete)
        throw std::runtime_error("Queue did not persist the unavailable and completed outcomes");
    print_queue_summary(reopened.summary);
}

void probe_queue_crash(const SongLibrary& library, const LocalRecords& records,
                       std::string_view first, std::string_view second, std::string_view phase) {
    const auto find = [&](std::string_view name) {
        const auto song = std::ranges::find(library.entries, name, &SongLibraryEntry::short_name);
        if (song == library.entries.end() || !song->valid || !song->guitar_difficulties.back())
            throw std::runtime_error("Crash probe needs two valid Expert guitar charts");
        return QueueEntry{&*song, difficulties.back(), FiveFretInstrument::guitar};
    };
    if (first == second) throw std::invalid_argument("Crash probe needs distinct songs");
    const std::array entries{find(first), find(second)};
    const bool before = phase == "before" || phase == "resume-before";
    const bool resume = phase == "resume-before" || phase == "resume-after";
    if (!resume && phase != "before" && phase != "after") throw std::invalid_argument("Unknown crash probe phase");
    RuntimeWindow window("RB4PC Queue Crash Probe", 1280, 720);
    const auto play = [&](SavedQueue& queue, const std::function<void(bool)>& observer = {}) {
        const auto index = queue.next;
        bool record = false;
        const auto result = play_queue_entry(queue.entries.at(index), {}, window, records, record, 0);
        if (result.cancelled || result.failed || !result.hits || result.misses || !result.rating)
            throw std::runtime_error("Crash probe song did not finish");
        commit_queue_result(queue, index, {queue.entries[index], QueueOutcome::complete, result, 0, record}, observer);
    };
    if (!resume) {
        if (std::filesystem::exists(profile_file("quickplay-queue.txt")))
            throw std::runtime_error("Crash probe requires a fresh profile");
        SavedQueue queue;
        queue.entries.assign(entries.begin(), entries.end());
        save_queue_checkpoint(queue);
        play(queue, [&](bool published) {
            if (published == before) return;
            std::cout << "KILL_READY " << phase << std::endl;
            for (;;) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        });
        throw std::logic_error("Crash probe returned without a forced stop");
    }
    auto queue = load_queue_checkpoint(library);
    const auto expected = before ? 0U : 1U;
    if (queue.next != expected || queue.summary.size() != expected || queue.entries.size() != 2 ||
        queue.entries[0].song->short_name != first || queue.entries[1].song->short_name != second)
        throw std::runtime_error("Unexpected pending entry after forced closure");
    std::cout << "Resuming at " << queue.entries[queue.next].song->short_name << " with " << queue.summary.size()
              << " committed results\n";
    while (queue.next < queue.entries.size()) play(queue);
    const auto restored = load_queue_checkpoint(library);
    if (restored.next != 2 || restored.summary.size() != 2)
        throw std::runtime_error("Queue completion skipped or duplicated an entry");
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& item = restored.summary[i];
        const auto record = records.best(entries[i].song->short_name, entries[i].difficulty.value);
        if (item.entry.song->short_name != entries[i].song->short_name || item.outcome != QueueOutcome::complete ||
            !item.result || !record || record->score < item.result->score)
            throw std::runtime_error("Queue result order or record diverged after recovery");
    }
    std::cout << "Exactly two completed results in queue order\n";
}

void validate_queue_checkpoint(const SongLibrary& library, const LocalRecords& records,
                               std::string_view name, bool resume, std::string_view solo_name) {
    const auto song = std::ranges::find(library.entries, name, &SongLibraryEntry::short_name);
    const auto solo = std::ranges::find(library.entries, solo_name, &SongLibraryEntry::short_name);
    if (solo == library.entries.end() || !solo->guitar_difficulties.back() ||
        song == library.entries.end() || !song->guitar_difficulties.back() || !song->has_bass)
        throw std::runtime_error("Queue checkpoint probe needs Expert guitar and a band song with bass");
    const auto highest = [](const std::array<bool, 4>& available) -> std::optional<ChartDifficulty> {
        for (std::size_t i = available.size(); i > 0; --i)
            if (available[i - 1]) return difficulties[i - 1].value;
        return std::nullopt;
    };
    const QueueEntry guitar{&*solo, difficulties.back(), FiveFretInstrument::guitar};
    const QueueEntry skipped{&*song, difficulties.back(), FiveFretInstrument::drums};
    LocalDuoOptions lineup;
    lineup.simulate_keyboard = true;
    lineup.simulate_bass_gip = true;
    lineup.bass_difficulty = highest(song->bass_difficulties);
    lineup.drum_difficulty = highest(song->drum_difficulties);
    if (song->has_vocals) lineup.vocal_difficulty = ChartDifficulty::easy;
    lineup.simulate_band = true;
    const QueueEntry duet{&*song, difficulties.back(), FiveFretInstrument::guitar, lineup};
    RuntimeWindow window("RB4PC Quickplay Checkpoint Probe", 1280, 720);
    SavedQueue saved;
    if (!resume) {
        if (std::filesystem::exists(profile_file("quickplay-queue.txt")))
            throw std::runtime_error("Queue checkpoint probe requires a clean profile");
        saved.entries = {guitar, skipped, duet};
        bool record = false;
        std::vector<ReplayAttempt> trace(1);
        const auto result = play_queue_entry(guitar, {}, window, records, record, 0, nullptr, false, &trace.front());
        if (result.cancelled || !result.rating || !record) throw std::runtime_error("Queue checkpoint could not finish its first song");
        save_result_replay(solo->files, solo->short_name, guitar.difficulty.value, guitar.instrument, trace);
        saved.summary.push_back({guitar, QueueOutcome::complete, result, 0, record});
        saved.summary.push_back({skipped, QueueOutcome::skipped, std::nullopt});
        saved.next = 2;
        save_queue_checkpoint(saved);
        std::cout << "Queue saved next=3 partial_results=2\n";
    } else {
        saved = load_queue_checkpoint(library);
        if (saved.next != 2 || saved.entries.size() != 3 || saved.summary.size() != 2 ||
            saved.summary[0].outcome != QueueOutcome::complete || !saved.summary[0].result ||
            !saved.summary[0].record || saved.summary[1].outcome != QueueOutcome::skipped ||
            saved.entries[0].song->short_name != solo_name || saved.entries[2].song->short_name != name ||
            !saved.entries[2].lineup || saved.entries[2].lineup->bass_difficulty != lineup.bass_difficulty ||
            saved.entries[2].lineup->drum_difficulty != lineup.drum_difficulty ||
            saved.entries[2].lineup->vocal_difficulty != lineup.vocal_difficulty)
            throw std::runtime_error("Queue checkpoint lost order, lineup, or previous outcomes");
        const auto saved_record = records.best(solo->short_name, ChartDifficulty::expert);
        if (!saved_record || saved_record->score != saved.summary[0].result->score)
            throw std::runtime_error("Queue checkpoint disagrees with the previous song score");
        auto& next = saved.entries[saved.next];
        next.lineup->simulate_keyboard = true;
        next.lineup->simulate_bass_gip = true;
        next.lineup->simulate_band = true;
        bool record = false;
        const auto batch_replays = [](std::string_view short_name) {
            std::vector<std::filesystem::path> found;
            for (const auto& file : std::filesystem::directory_iterator(profile_file("replays") / short_name))
                if (file.is_regular_file() && file.path().extension() == ".replay") found.push_back(file.path());
            return found;
        };
        const auto previous_replays = batch_replays(solo_name);
        if (previous_replays.size() != 1) throw std::runtime_error("Queue lost its previous solo replay");
        verify_replay(previous_replays.front(), solo->files);
        std::vector<ReplayAttempt> trace(1);
        const auto result = play_queue_entry(next, {}, window, records, record, std::nullopt, nullptr, false, &trace.front());
        if (result.cancelled || !result.rating || !result.duo_bass || result.hits == 0 || result.duo_bass->hits == 0)
            throw std::runtime_error("Resumed lineup did not finish both parts");
        const auto band_replay = save_result_replay(song->files, song->short_name, next.difficulty.value, next.instrument, trace);
        const auto expected_band_count = name == solo_name ? 2U : 1U;
        if (batch_replays(name).size() != expected_band_count ||
            (name != solo_name && batch_replays(solo_name).size() != 1))
            throw std::runtime_error("Queue did not retain both recordings");
        verify_replay(band_replay, song->files);
        saved.summary.push_back({next, QueueOutcome::complete, result});
        ++saved.next;
        save_queue_checkpoint(saved);
        const auto reopened = load_queue_checkpoint(library);
        if (reopened.next != 3 || reopened.summary.size() != 3 || !reopened.summary.back().result ||
            !reopened.summary.back().result->duo_bass ||
            reopened.summary.back().result->duo_bass->score != result.duo_bass->score ||
            (result.band_drums && (!reopened.summary.back().result->band_drums ||
                                   reopened.summary.back().result->band_drums->score != result.band_drums->score)) ||
            (result.band_vocals && (!reopened.summary.back().result->band_vocals ||
                                    reopened.summary.back().result->band_vocals->score != result.band_vocals->score)))
            throw std::runtime_error("Resumed scores did not survive serialization");
        std::cout << "Queue resumed at song 3 and preserved the first two outcomes\n";
    }
    print_queue_summary(saved.summary);
}

void validate_queue_summary(const SongLibrary& library, const LocalRecords& records, std::string_view name) {
    const auto match = std::ranges::find(library.entries, name, &SongLibraryEntry::short_name);
    if (match == library.entries.end() || !match->guitar_difficulties.back())
        throw std::runtime_error("Queue summary probe requires an Expert guitar chart");
    const QueueEntry guitar{&*match, difficulties.back(), FiveFretInstrument::guitar};
    const QueueEntry skipped{&*match, difficulties.front(), FiveFretInstrument::drums};
    RuntimeWindow window("RB4PC Queue Summary Probe", 1280, 720);
    std::vector<QueueSummaryEntry> summary;
    for (const bool restart : {false, true}) {
        bool record = false;
        unsigned restarts = 0;
        const auto result = play_queue_entry(guitar, {}, window, records, record, 0, &restarts, restart);
        if (result.cancelled || result.failed || !result.rating || !result.hits || restarts != unsigned(restart))
            throw std::runtime_error("Queue probe did not complete a song or count its restart");
        summary.push_back({guitar, QueueOutcome::complete, result, restarts, record});
        if (!restart) summary.push_back({skipped, QueueOutcome::skipped, std::nullopt});
    }
    if (records.best(match->short_name, ChartDifficulty::easy, FiveFretInstrument::drums) ||
        !records.best(match->short_name, ChartDifficulty::expert))
        throw std::runtime_error("Queue probe wrote a skipped record or missed a completed record");
    print_queue_summary(summary);
}

void validate_flexible_queue(const SongLibrary& library, const LocalRecords& records, std::string_view first,
                             std::string_view second) {
    const auto find = [&](std::string_view name) -> const SongLibraryEntry& {
        const auto entry = std::ranges::find(library.entries, name, &SongLibraryEntry::short_name);
        if (entry == library.entries.end() || !entry->valid)
            throw std::runtime_error("Flexible queue needs two valid packages");
        return *entry;
    };
    const auto& a = find(first);
    const auto& b = find(second);
    const auto inspect = [](const SongLibraryEntry& entry) {
        return inspect_ogg_vorbis(entry.files.mogg, parse_mogg_header(entry.files.mogg).ogg_offset);
    };
    const auto first_audio = inspect(a);
    const auto second_audio = inspect(b);
    if (first_audio.sample_rate == second_audio.sample_rate || first_audio.channels == second_audio.channels)
        throw std::runtime_error("Flexible queue probe needs different audio rates and channel layouts");

    LocalDuoOptions duo;
    duo.simulate_keyboard = true;
    duo.simulate_bass_gip = true;
    duo.bass_difficulty = ChartDifficulty::hard;
    auto band = duo;
    band.drum_difficulty = ChartDifficulty::medium;
    band.vocal_difficulty = ChartDifficulty::easy;
    band.simulate_band = true;
    auto last = band;
    last.bass_enabled = false;
    last.drum_difficulty.reset();
    last.vocal_difficulty = ChartDifficulty::expert;
    const std::array queue{
        QueueEntry{&a, difficulties.back(), FiveFretInstrument::guitar, duo, {}},
        QueueEntry{&b, difficulties.back(), FiveFretInstrument::guitar, band, RecoveryProbe::band_boundaries},
        QueueEntry{&a, difficulties[2], FiveFretInstrument::bass, last, {}},
    };
    RuntimeWindow window("RB4PC Flexible Queue", 1280, 720);
    for (std::size_t i = 0; i < queue.size(); ++i) {
        const auto& entry = queue[i];
        const auto audio = inspect(*entry.song);
        std::cout << "Queue segment " << i + 1 << " sample_rate=" << audio.sample_rate << " channels=" << static_cast<unsigned>(audio.channels)
                  << " guitar_or_bass=" << entry.difficulty.label << " bass=" << entry.lineup->bass_enabled
                  << " drums=" << entry.lineup->drum_difficulty.has_value()
                  << " vocals=" << entry.lineup->vocal_difficulty.has_value() << '\n' << std::flush;
        bool new_record = false;
        const auto result = play_queue_entry(entry, {}, window, records, new_record);
        const auto invalid = [](const auto& part, bool enabled) {
            return part.has_value() != enabled || (part && (!part->hits || part->misses));
        };
        if (!result.rating || result.cancelled || result.failed || !result.hits || result.misses || new_record ||
            invalid(result.duo_bass, entry.lineup->bass_enabled) ||
            invalid(result.band_drums, entry.lineup->drum_difficulty.has_value()) ||
            invalid(result.band_vocals, entry.lineup->vocal_difficulty.has_value()))
            throw std::runtime_error("Selected parts did not finish the queue entry");
        if (i == 1) {
            const std::array expected{5.1, 7.0, static_cast<double>(audio.final_granule) / audio.sample_rate - 0.125};
            if (result.audio_recovery_positions.size() != expected.size() || result.sustain_score == 0)
                throw std::runtime_error("Boundary recovery or sustained-note scoring was incomplete");
            for (std::size_t event = 0; event < expected.size(); ++event) {
                if (std::abs(result.audio_recovery_positions[event] - expected[event]) > 0.1)
                    throw std::runtime_error("Audio loss did not occur near the expected chart boundary");
                std::cout << "Queue recovered at source_seconds=" << result.audio_recovery_positions[event] << '\n';
            }
        }
        std::cout << "Queue recovery events=" << result.audio_recoveries
                  << " sustain_score=" << result.sustain_score << '\n' << std::flush;
    }
    std::cout << "Flexible queue passed across three lineups and two audio formats\n";
}

void validate_long_session(const SongLibrary& library, const LocalRecords& records, std::string_view first,
                           std::string_view second, std::optional<std::string_view> band_name = std::nullopt) {
    const auto resolve = [&](std::string_view name) -> const SongLibraryEntry& {
        const auto entry = std::ranges::find(library.entries, name, &SongLibraryEntry::short_name);
        if (entry == library.entries.end() || !entry->valid)
            throw std::runtime_error("long session could not load " + std::string(name));
        return *entry;
    };
    const auto& guitar = resolve(first);
    const auto& bass = resolve(second);
    if (!guitar.guitar_difficulties.back() || !bass.bass_difficulties.back())
        throw std::runtime_error("long session requires Expert guitar and Expert bass charts");

    constexpr auto delay = 85;
    AppConfig profile;
    profile.no_fail = true;
    profile.latency_ms = *simulate_latency_samples(delay).suggested_offset();
    profile.master_volume = 0.15F;
    save_app_config(profile_file("rb4pc.ini"), profile);
    {
        RuntimeWindow window("RB4PC Long Session Regression", 1280, 720);
        for (const auto expected : {SongExit::restart, SongExit::catalog}) {
            const auto result = run_interactive_song(guitar.files, profile, ChartDifficulty::expert,
                GameInputIdentity{0x0738, 0x4161}, std::nullopt, false, false, false, true,
                std::nullopt, false, false, false, false, 0, false, false,
                std::nullopt, 0, false, &window, delay, std::nullopt, nullptr,
                FiveFretInstrument::guitar, std::nullopt, expected);
            if (!result.pause_verified || result.exit != expected || !result.cancelled ||
                records.submit(guitar.short_name, ChartDifficulty::expert, result))
                throw std::runtime_error("pause, restart or catalog transition failed");
        }
        std::cout << "Pause, restart and return to catalog passed\n" << std::flush;
        SavedQueue queue;
        queue.entries = {{&guitar, difficulties.back(), FiveFretInstrument::guitar},
                         {&bass, difficulties.back(), FiveFretInstrument::bass}};
        if (band_name) {
            const auto& song = resolve(*band_name);
            LocalDuoOptions lineup;
            lineup.simulate_band = lineup.simulate_keyboard = lineup.simulate_bass_gip = true;
            lineup.bass_difficulty = ChartDifficulty::hard;
            lineup.drum_difficulty = ChartDifficulty::medium;
            lineup.vocal_difficulty = ChartDifficulty::easy;
            if (!song.guitar_difficulties.back() || !song.bass_difficulties[2] || !song.drum_difficulties[1] || !song.has_vocals)
                throw std::runtime_error("long session band fixture needs Expert guitar, Hard bass, Medium drums and vocals");
            queue.entries.push_back({&song, difficulties.back(), FiveFretInstrument::guitar, lineup});
            save_queue_checkpoint(queue);
            const auto chart = import_five_fret_midi(guitar.files.midi, "PART GUITAR", ChartDifficulty::expert).chart;
            const auto start = std::max(0.0, chart.chords.front().start_seconds - 0.15);
            if (!run_practice(guitar.files, profile, ChartDifficulty::expert, PracticeInterval{start, start + 4, 75},
                              &window, true, 2, FiveFretInstrument::guitar, true))
                throw std::runtime_error("long session practice did not complete");
        }
        for (std::size_t index = 0; index < queue.entries.size(); ++index) {
            const auto& entry = queue.entries[index];
            bool new_record = false;
            std::vector<ReplayAttempt> attempts(band_name ? 1 : 0);
            const auto result = play_queue_entry(entry, profile, window, records, new_record, delay,
                                                nullptr, false, band_name ? &attempts.front() : nullptr);
            if ((!entry.lineup && !new_record) || result.cancelled || result.failed || !result.rating ||
                result.hits == 0 || result.misses != 0)
                throw std::runtime_error("long session queue did not complete");
            if (std::abs(result.audio_source_seconds - result.audio_elapsed_seconds) > 1.0)
                throw std::runtime_error("long session audio playback took more than one second beyond its source duration");
            if (band_name) {
                if (entry.lineup && (!result.duo_bass || !result.band_drums || !result.band_vocals))
                    throw std::runtime_error("long session band lost a part");
                const auto replay = save_result_replay(entry.song->files, entry.song->short_name,
                                                      entry.difficulty.value, entry.instrument, attempts);
                verify_replay(replay, entry.song->files);
                commit_queue_result(queue, index, {entry, QueueOutcome::complete, result, 0, new_record});
            }
        }
    }
    RuntimeWindow reopened("RB4PC Long Session Reopened", 1280, 720);
    const auto restored = load_or_create_app_config(profile_file("rb4pc.ini"));
    const LocalRecords reread(profile_file("records"));
    if (!reopened.is_open() || restored.latency_ms != profile.latency_ms ||
        restored.no_fail != profile.no_fail || std::abs(restored.master_volume - profile.master_volume) > 0.00001F ||
        !reread.best(guitar.short_name, ChartDifficulty::expert, FiveFretInstrument::guitar) ||
        !reread.best(bass.short_name, ChartDifficulty::expert, FiveFretInstrument::bass))
        throw std::runtime_error("long session did not restore settings and both records");
    std::cout << "Long session passed: pause, restart, catalog, queue, reopen and persistence\n";
}



std::vector<std::filesystem::path> catalog_replay_files(const SongLibraryEntry& song);

void validate_runtime_soak(const SongLibrary& library, const LocalRecords& records, std::string_view solo_name,
                           std::string_view band_name) {
    const auto find = [&](std::string_view name) -> const SongLibraryEntry& {
        const auto song = std::ranges::find(library.entries, name, &SongLibraryEntry::short_name);
        if (song == library.entries.end() || !song->valid || !song->guitar_difficulties.back())
            throw std::runtime_error("Soak validation requires two valid Expert guitar packages");
        return *song;
    };
    if (std::filesystem::exists(profile_file("quickplay-queue.txt")))
        throw std::runtime_error("Soak validation requires a clean working directory");
    const auto& solo = find(solo_name);
    const auto& band = find(band_name);
    LocalDuoOptions options;
    options.simulate_band = options.simulate_keyboard = options.simulate_bass_gip = true;
    options.bass_difficulty = ChartDifficulty::hard;
    options.drum_difficulty = ChartDifficulty::medium;
    options.vocal_difficulty = ChartDifficulty::easy;
    if (!band.bass_difficulties[2] || !band.drum_difficulties[1] || !band.has_vocals)
        throw std::runtime_error("Soak validation needs four playable parts for the band song");
    const auto chart = import_five_fret_midi(solo.files.midi, "PART GUITAR", ChartDifficulty::expert).chart;
    const auto start = std::max(0.0, chart.chords.front().start_seconds - 0.15);
    constexpr unsigned cycles = 3;
    SavedQueue queue;
    for (unsigned i = 0; i < cycles; ++i) {
        queue.entries.push_back({&solo, difficulties.back(), FiveFretInstrument::guitar});
        queue.entries.push_back({&band, difficulties.back(), FiveFretInstrument::guitar, options});
    }
    RuntimeWindow window("RB4PC Runtime Soak", 1280, 720);
    double max_clock_step = 0, max_duration_delta = 0;
    for (unsigned cycle = 0; cycle < cycles; ++cycle) {
        for (unsigned part = 0; part < 2; ++part) {
            const auto index = queue.next;
            const auto& entry = queue.entries[index];
            bool record = false;
            std::vector<ReplayAttempt> attempts(1);
            const auto result = play_queue_entry(entry, {}, window, records, record, 0, nullptr, false, &attempts.front());
            if (result.cancelled || result.failed || !result.rating || !result.hits || result.misses ||
                (entry.lineup && (!result.duo_bass || !result.band_drums || !result.band_vocals)))
                throw std::runtime_error("Soak Quickplay result invalid");
            max_clock_step = std::max(max_clock_step, result.max_audio_step_ms);
            max_duration_delta = std::max(max_duration_delta, std::abs(result.audio_elapsed_seconds - result.audio_source_seconds));
            const auto path = save_result_replay(entry.song->files, entry.song->short_name, entry.difficulty.value,
                                                  entry.instrument, attempts);
            commit_queue_result(queue, index, {entry, QueueOutcome::complete, result, 0, record});
            verify_replay(path, entry.song->files, true, true, true);
        }
        if (!run_practice(solo.files, {}, ChartDifficulty::expert, PracticeInterval{start, start + 2.5, 75},
                          &window, true, 1, FiveFretInstrument::guitar, true))
            throw std::runtime_error("Soak Practice loop failed");
        std::cout << "SOAK_CYCLE_COMPLETE " << cycle + 1 << std::endl;
    }
    const auto restored = load_queue_checkpoint(library);
    if (restored.next != 2 * cycles || restored.summary.size() != restored.next ||
        catalog_replay_files(solo).size() != cycles || catalog_replay_files(band).size() != cycles ||
        max_duration_delta > 1 || max_clock_step > 250)
        throw std::runtime_error("Soak session lost state or exceeded audio clock budget");
    std::cout << "Soak cycles=" << cycles << " max_audio_step_ms=" << max_clock_step
              << " max_audio_duration_delta_s=" << max_duration_delta << '\n';
}

void check_mixed_session(const SongLibrary& library, const LocalRecords& records, const std::array<std::string_view, 3>& names) {
    const auto queue = load_queue_checkpoint(library);
    if (queue.next != names.size() || queue.summary.size() != names.size() || queue.entries.size() != names.size())
        throw std::runtime_error("Mixed session checkpoint is incomplete");
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto& row = queue.summary[i];
        if (row.entry.song->short_name != names[i] || row.outcome != QueueOutcome::complete || !row.result)
            throw std::runtime_error("Mixed session did not preserve queue order or result");
        if (i < 2) {
            const auto best = records.best(names[i], row.entry.difficulty.value, row.entry.instrument);
            if (!best || best->score != row.result->score)
                throw std::runtime_error("Mixed session lost a solo record");
        } else if (!row.entry.lineup || row.entry.lineup->bass_difficulty != ChartDifficulty::hard ||
                   row.entry.lineup->drum_difficulty != ChartDifficulty::medium ||
                   row.entry.lineup->vocal_difficulty != ChartDifficulty::easy ||
                   !row.result->duo_bass || !row.result->band_drums || !row.result->band_vocals) {
            throw std::runtime_error("Mixed session lost the band lineup");
        }
        const auto paths = catalog_replay_files(*row.entry.song);
        if (paths.size() != 1) throw std::runtime_error("Mixed session replay was lost or duplicated");
        verify_replay(paths.front(), row.entry.song->files);
    }
    const auto& solo = queue.entries.front();
    const auto practice = load_practice_history(practice_history_path(solo.song->files, "GUITAR", solo.difficulty.label));
    if (!practice || practice->speed_percent != 75 || practice->previous_notes.empty())
        throw std::runtime_error("Mixed session lost practice history");
    std::cout << "Mixed session reopened: three ordered queue results, two solo records, three replays and Practice at 75%\n";
}

std::optional<BandSelection> open_band_setup(RuntimeWindow& window,
    SoftwareFramebuffer& framebuffer, const SongLibraryEntry& song, std::size_t guitar_default, bool allow_single, const BandSelection* existing) {
    constexpr std::array names{"GUITAR", "BASS", "DRUMS", "VOCALS"};
    const std::array<bool, 4> all{song.has_vocals, song.has_vocals, song.has_vocals, song.has_vocals};
    const std::array available{song.guitar_difficulties, song.bass_difficulties, song.drum_difficulties, all};
    std::array<std::size_t, 4> levels{};
    std::array<bool, 4> enabled{};
    for (std::size_t player = 0; player < levels.size(); ++player) {
        const bool usable = std::ranges::any_of(available[player], [](bool ready) { return ready; });
        if (!usable) continue;
        enabled[player] = !existing || (*existing)[player].has_value();
        const auto preferred = existing && (*existing)[player] ? static_cast<std::size_t>(*(*existing)[player]) :
                               player == 0 ? guitar_default : difficulties.size() - 1;
        levels[player] = available[player][preferred] ? preferred :
            static_cast<std::size_t>(std::ranges::find(available[player], true) - available[player].begin());
    }
    std::size_t selected = 0;
    bool accept = false, close = false;
    window.run_frames("RB4PC Local Band Setup", framebuffer, [&] {
        if (accept || close) return false;
        framebuffer.clear(0xff0e1219);
        render_text(framebuffer, "LOCAL BAND", 80, 64, text_color, 4);
        for (std::size_t player = 0; player < levels.size(); ++player) {
            const auto y = static_cast<unsigned>(180 + player * 64);
            fill_rect(framebuffer, {80, y, 760, 50}, player == selected ? 0xffd08a28 : 0xff263d52);
            render_text(framebuffer, names[player], 98, y + 14, text_color, 3);
            const auto label = enabled[player] ? difficulties[levels[player]].label :
                std::ranges::any_of(available[player], [](bool ready) { return ready; }) ? "OFF" : "UNAVAILABLE";
            render_text(framebuffer, label, 470, y + 14, text_color, 3);
        }
        render_text(framebuffer, "UP/DOWN PLAYER    LEFT/RIGHT LEVEL    SPACE ON/OFF    ENTER PLAY    ESC BACK", 80, 635, text_color, 2);
        return true;
    }, [&](MenuKey key) {
        if (key == MenuKey::confirm)
            accept = std::count(enabled.begin(), enabled.end(), true) >= (allow_single ? 1 : 2) && (enabled[0] || enabled[1] || enabled[2]);
        if (key == MenuKey::tap && std::ranges::any_of(available[selected], [](bool ready) { return ready; }))
            enabled[selected] = !enabled[selected];
        if (key == MenuKey::back) close = true;
        if (key == MenuKey::up) selected = (selected + levels.size() - 1) % levels.size();
        if (key == MenuKey::down) selected = (selected + 1) % levels.size();
        if (!enabled[selected] || (key != MenuKey::left && key != MenuKey::right)) return;
        do {
            levels[selected] = (levels[selected] + (key == MenuKey::left ? 3 : 1)) % difficulties.size();
        } while (!available[selected][levels[selected]]);
    });
    if (!accept || !window.is_open()) return std::nullopt;
    BandSelection selection;
    for (std::size_t player = 0; player < levels.size(); ++player)
        if (enabled[player]) selection[player] = difficulties[levels[player]].value;
    return selection;
}

void open_player_inputs(RuntimeWindow& window, SoftwareFramebuffer& framebuffer, AppConfig& config) {
    constexpr std::array labels{"GUITAR OFFSET", "BASS OFFSET", "DRUMS OFFSET", "VOCALS OFFSET",
                                 "MICROPHONE", "KICK", "RED", "YELLOW TOM", "BLUE TOM", "GREEN TOM",
                                 "YELLOW CYMBAL", "BLUE CYMBAL", "GREEN CYMBAL", "VOCAL CAPTURE DELAY",
                                 "DUET LEFT CAPTURE", "DUET RIGHT CAPTURE", "KEYBOARD LATENCY", "GAMEINPUT LATENCY", "AUDIO OUTPUT"};
    constexpr std::size_t vocal_capture_row = 13, device_latency_row = 16, output_row = 18;
    auto outputs = mogg_output_device_names();
    std::erase(outputs, std::string{});
    outputs.insert(outputs.begin(), std::string{});
    const auto microphones = VocalMicrophone::devices();
    auto draft = config;
    bool leave = false, save = false, capture = false;
    std::optional<InputPlayer> measure;
    std::optional<LatencyDevice> measure_device;
    std::size_t selected = 0;
    const auto key_label = [](int key) {
        if (key >= 0x60 && key <= 0x69) return "NUMPAD " + std::to_string(key - 0x60);
        if ((key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z')) return std::string(1, static_cast<char>(key));
        return std::to_string(key);
    };
    const auto render = [&] {
        if (leave || save || measure || measure_device) return false;
        framebuffer.clear(0xff0e1219);
        render_text(framebuffer, "PLAYER INPUTS", 80, 44, text_color, 4);
        for (std::size_t i = 0; i < labels.size(); ++i) {
            const auto y = static_cast<unsigned>(102 + i * 27);
            fill_rect(framebuffer, {80, y, 1000, 25}, selected == i ? 0xffd08a28 : 0xff263d52);
            std::string value;
            if (i < 4) value = std::to_string(draft.latency(static_cast<InputPlayer>(i))) + " MS";
            else if (i == 4) value = !draft.microphone_index ? "DEFAULT" :
                *draft.microphone_index < microphones.size() ? microphones[*draft.microphone_index] : "UNAVAILABLE";
            else if (i == vocal_capture_row) value = std::to_string(draft.vocal_capture_ms) + " MS";
            else if (i == output_row) {
                value = draft.audio_output_name.empty() ? "WINDOWS DEFAULT" : draft.audio_output_name;
                if (!draft.audio_output_name.empty() && std::ranges::find(outputs, draft.audio_output_name) == outputs.end())
                    value += " (USING DEFAULT)";
            } else if (i >= device_latency_row) {
                const auto offset = draft.device_offsets[i - device_latency_row];
                value = offset ? std::to_string(*offset) + " MS" : "USE PLAYER OFFSET";
            } else if (i > vocal_capture_row) {
                const auto delay = draft.duet_capture_ms[i - vocal_capture_row - 1];
                value = delay ? std::to_string(*delay) + " MS" : "DEFAULT (" + std::to_string(draft.vocal_capture_ms) + " MS)";
            }
            else value = key_label(draft.drum_keys[i - 5]);
            render_text(framebuffer, labels[i], 94, y + 7, text_color, 2);
            render_text(framebuffer, value, 490, y + 7, text_color, 2);
        }
        if (draft.shared_drum_keys()) render_text(framebuffer, "GUITAR AND DRUMS SHARE A KEY", 80, 607, 0xffffd166, 2);
        render_text(framebuffer, capture ? "PRESS A PAD KEY    ESC CANCEL" :
                    "LEFT/RIGHT ADJUST    M CALIBRATE    SPACE BIND PAD    ENTER SAVE    ESC BACK", 80, 635, text_color, 2);
        return true;
    };
    while (window.is_open() && !leave && !save) {
        bool consumed = false;
        window.run_frames("RB4PC Player Inputs", framebuffer, render, [&](MenuKey key) {
            if (std::exchange(consumed, false)) return;
            if (capture) {
                if (key == MenuKey::back) capture = false;
                return;
            }
            if (key == MenuKey::back) leave = true;
            if (key == MenuKey::confirm) save = true;
            if (key == MenuKey::up) selected = (selected + labels.size() - 1) % labels.size();
            if (key == MenuKey::down) selected = (selected + 1) % labels.size();
            if (key == MenuKey::tap && selected >= 5 && selected < vocal_capture_row) capture = true;
            if (key == MenuKey::measure && selected < 4) measure = static_cast<InputPlayer>(selected);
            if (key == MenuKey::measure && selected >= device_latency_row && selected < output_row)
                measure_device = static_cast<LatencyDevice>(selected - device_latency_row);
            if (key != MenuKey::left && key != MenuKey::right) return;
            const auto delta = key == MenuKey::left ? -1 : 1;
            if (selected < 4) {
                const auto player = static_cast<InputPlayer>(selected);
                draft.set_latency(player, std::clamp(draft.latency(player) + delta, -250, 250));
            } else if (selected == vocal_capture_row) {
                draft.vocal_capture_ms = std::clamp(draft.vocal_capture_ms + delta, 0, 500);
            } else if (selected == output_row) {
                const auto current = std::ranges::find(outputs, draft.audio_output_name);
                const auto index = current == outputs.end() ? 0 : current - outputs.begin();
                const auto next = (index + delta + static_cast<std::ptrdiff_t>(outputs.size())) % outputs.size();
                draft.audio_output_name = outputs[next];
            } else if (selected >= device_latency_row) {
                auto& offset = draft.device_offsets[selected - device_latency_row];
                offset = std::clamp(offset.value_or(draft.latency_ms) + delta, -250, 250);
            } else if (selected > vocal_capture_row) {
                auto& delay = draft.duet_capture_ms[selected - vocal_capture_row - 1];
                delay = std::clamp(delay.value_or(draft.vocal_capture_ms) + delta, 0, 500);
            } else if (selected == 4) {
                const auto current = draft.microphone_index ? static_cast<int>(*draft.microphone_index) : -1;
                const auto next = std::clamp(current + delta, -1, static_cast<int>(microphones.size()) - 1);
                draft.microphone_index = next < 0 ? std::nullopt : std::optional{static_cast<unsigned>(next)};
            }
        }, [&](int key) {
            consumed = false;
            if (!capture || !supported_gameplay_key(key)) return;
            consumed = true;
            const auto bind = draft.drum_keys.begin() + selected - 5;
            const auto duplicate = std::ranges::find(draft.drum_keys, key);
            if (duplicate != draft.drum_keys.end()) std::iter_swap(bind, duplicate);
            else *bind = key;
            capture = false;
        });
        if ((measure || measure_device) && window.is_open()) {
            run_latency_calibration(window, framebuffer, draft, std::nullopt, measure.value_or(InputPlayer::guitar), measure_device);
            config = load_or_create_app_config(profile_file("rb4pc.ini"));
            measure.reset();
            measure_device.reset();
        }
    }
    if (save) {
        save_app_config(profile_file("rb4pc.ini"), draft);
        config = std::move(draft);
    }
}

void probe_vocal_capture(int delay_ms, bool apply) {
    if (delay_ms < 0 || delay_ms > 500) throw std::invalid_argument("Capture delay must be between 0 and 500 ms");
    constexpr unsigned rate = 16000;
    std::array<float, 320> pulse{};
    std::uint32_t random = 0xa1b2c3d4U;
    for (auto& sample : pulse) {
        random = random * 1664525U + 1013904223U;
        sample = (static_cast<int>((random >> 24) & 0xff) - 128) / 256.0F;
    }
    const auto expected = static_cast<std::size_t>(delay_ms * rate / 1000);
    std::vector<float> captured(rate / 2 + pulse.size(), 0.002F);
    for (std::size_t i = 0; i < pulse.size(); ++i) captured[expected + i] += pulse[i] * 0.5F;
    const auto observed = measure_vocal_capture_delay(pulse, captured, rate / 2);
    if (observed != expected) throw std::runtime_error("Capture delay measurement was inaccurate");
    auto config = load_or_create_app_config(profile_file("rb4pc.ini"));
    if (apply) {
        config.vocal_capture_ms = static_cast<int>(*observed * 1000 / rate);
        save_app_config(profile_file("rb4pc.ini"), config);
    }
    const std::array pitches{60U, 62U, 64U, 65U};
    VocalChart chart;
    for (std::size_t i = 0; i < pitches.size(); ++i)
        chart.notes.push_back({0.2 * i, 0.2 * (i + 1), pitches[i], {}});
    chart.phrases.push_back({0, 0.8});
    VocalSession before(chart), compensated(chart);
    for (const auto& note : chart.notes) {
        const auto source_delay = delay_ms / 1000.0;
        const auto correction = config.vocal_capture_ms / 1000.0;
        std::array<float, 800> tone{};
        const auto hz = 440.0 * std::exp2((static_cast<double>(note.pitch) - 69) / 12.0);
        for (std::size_t i = 0; i < tone.size(); ++i)
            tone[i] = static_cast<float>(0.4 * std::sin(2 * std::numbers::pi * hz * i / rate));
        const auto analysed = analyze_vocal_capture(tone, rate);
        before.sample(note.start + source_delay, note.end + source_delay, analysed.pitch, analysed.voiced);
        compensated.sample(note.start + source_delay - correction, note.end + source_delay - correction,
                           analysed.pitch, analysed.voiced);
    }
    if (config.vocal_capture_ms != delay_ms || compensated.hits() != pitches.size() || compensated.score() != 400)
        throw std::runtime_error("Calibration did not restore the reference phrase");
    std::cout << "capture_delay_ms=" << delay_ms << " saved_ms=" << config.vocal_capture_ms
              << " raw_score=" << before.score() << " compensated_score=" << compensated.score()
              << " hits=" << compensated.hits() << '\n';
}

std::optional<VocalPart> choose_vocal_part(RuntimeWindow& window, SoftwareFramebuffer& framebuffer,
                                          const MidiFileSummary& midi) {
    std::vector<VocalPart> parts;
    for (const auto part : {VocalPart::lead, VocalPart::harmony1, VocalPart::harmony2, VocalPart::harmony3})
        if (!build_vocal_chart(midi, part).notes.empty()) parts.push_back(part);
    if (parts.empty()) return std::nullopt;
    if (parts.size() == 1) return parts.front();
    bool accept = false, close = false;
    std::size_t selected = 0;
    window.run_frames("RB4PC Vocal Parts", framebuffer, [&] {
        if (accept || close) return false;
        framebuffer.clear(0xff0e1219);
        render_text(framebuffer, "SELECT VOCAL PART", 80, 64, text_color, 4);
        for (std::size_t i = 0; i < parts.size(); ++i) {
            const auto y = 160U + static_cast<unsigned>(i * 64);
            fill_rect(framebuffer, {80, y, 650, 50}, i == selected ? 0xffd08a28 : 0xff263d52);
            render_text(framebuffer, vocal_part_label(parts[i]), 98, y + 14, text_color, 3);
        }
        render_text(framebuffer, "UP/DOWN SELECT    ENTER SING    ESC BACK", 80, 635, text_color, 2);
        return true;
    }, [&](MenuKey key) {
        if (key == MenuKey::confirm) accept = true;
        if (key == MenuKey::back) close = true;
        if (key == MenuKey::up) selected = (selected + parts.size() - 1) % parts.size();
        if (key == MenuKey::down) selected = (selected + 1) % parts.size();
    });
    return accept ? std::optional{parts[selected]} : std::nullopt;
}

std::optional<std::string> choose_local_profile(RuntimeWindow& window, SoftwareFramebuffer& framebuffer) {
    const auto profiles = local_profiles();
    auto selected = static_cast<std::size_t>(std::ranges::find(profiles, local_profile_name()) - profiles.begin());
    if (selected >= profiles.size()) selected = 0;
    bool accept = false, close = false;
    window.run_frames("RB4PC Profiles", framebuffer, [&] {
        if (accept || close) return false;
        framebuffer.clear(0xff0e1219);
        render_text(framebuffer, "LOCAL PROFILES", 80, 64, text_color, 4);
        const auto first = selected >= 7 ? selected - 6 : 0U;
        for (auto i = first; i < std::min(profiles.size(), first + 7); ++i) {
            const auto y = 140U + static_cast<unsigned>((i - first) * 57);
            fill_rect(framebuffer, {80, y, 650, 45}, i == selected ? 0xffd08a28 : 0xff263d52);
            render_text(framebuffer, profiles[i], 98, y + 12, text_color, 3);
        }
        render_text(framebuffer, "UP/DOWN SELECT    ENTER SWITCH    ESC BACK", 80, 635, text_color, 2);
        return true;
    }, [&](MenuKey key) {
        if (key == MenuKey::confirm) accept = true;
        if (key == MenuKey::back) close = true;
        if (key == MenuKey::up) selected = (selected + profiles.size() - 1) % profiles.size();
        if (key == MenuKey::down) selected = (selected + 1) % profiles.size();
    });
    return accept ? std::optional{profiles[selected]} : std::nullopt;
}

constexpr int switch_profile_result = 7;

std::vector<std::filesystem::path> catalog_replay_files(const SongLibraryEntry& song) {
    const auto directory = profile_file("replays") / song.short_name;
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (std::filesystem::directory_iterator it(directory, error), end; !error && it != end; it.increment(error))
        if (it->is_regular_file(error) && it->path().extension() == ".replay") files.push_back(it->path());
    std::ranges::sort(files);
    return files;
}

void open_catalog_replays(RuntimeWindow& window, SoftwareFramebuffer& framebuffer, const SongLibraryEntry& song,
                          bool probe = false) {
    const auto files = catalog_replay_files(song);
    if (probe && files.empty()) throw std::runtime_error("Catalog replay picker could not find the saved attempt");
    std::size_t selected = 0;
    bool close = false, play = false;
    window.run_frames("RB4PC Replays", framebuffer, [&] {
        if (close || play) return false;
        framebuffer.clear(0xff0e1219);
        render_text(framebuffer, "REPLAYS", 80, 65, text_color, 4);
        if (files.empty()) {
            render_text(framebuffer, "NO REPLAYS FOR THIS SONG", 80, 175, text_color, 3);
        } else {
            const auto first = selected / 9 * 9;
            for (auto i = first; i < std::min(first + 9, files.size()); ++i) {
                const auto y = static_cast<unsigned>(160 + (i - first) * 45);
                fill_rect(framebuffer, {80, y, 1100, 38}, selected == i ? 0xffd08a28 : 0xff263d52);
                render_text(framebuffer, files[i].filename().string().substr(0, 75), 94, y + 10, text_color, 2);
            }
        }
        render_text(framebuffer, "ENTER OPEN    ESC BACK", 80, 635, text_color, 2);
        if (probe) window.post_key(13);
        return true;
    }, [&](MenuKey key) {
        if (key == MenuKey::back) close = true;
        if (files.empty()) return;
        if (key == MenuKey::up) selected = (selected + files.size() - 1) % files.size();
        if (key == MenuKey::down) selected = (selected + 1) % files.size();
        if (key == MenuKey::confirm) play = true;
    });
    if (!play) return;
    try { verify_replay(files[selected], song.files, true, probe); }
    catch (const std::exception& failure) {
        if (probe) throw;
        std::cerr << "rb4pc-launcher: replay: " << failure.what() << '\n';
        bool dismissed = false;
        window.run_frames("RB4PC Replay Error", framebuffer, [&] {
            if (dismissed) return false;
            framebuffer.clear(0xff0e1219);
            render_text(framebuffer, "COULD NOT OPEN REPLAY", 80, 120, text_color, 3);
            render_text(framebuffer, "ENTER OR ESC BACK", 80, 635, text_color, 2);
            return true;
        }, [&](MenuKey key) { dismissed = key == MenuKey::confirm || key == MenuKey::back; });
    }
}

int run_catalog(const SongLibrary& library, AppConfig config, const LocalRecords& records,
                std::optional<int> simulated_calibration, std::string_view probe_replay_song = {}, std::string_view probe_artwork_song = {}, bool probe_artwork_repeat = false,
                std::string_view probe_artwork_next = {}) {
    SongBrowserModel browser(library);
    const bool probe_artwork = !probe_artwork_song.empty();
    const auto probe_song = probe_artwork ? probe_artwork_song : probe_replay_song;
    const auto select_probe_song = [&](std::string_view name) {
        for (std::size_t i = 0; !browser.empty() && browser.selected().short_name != name &&
                                i < library.entries.size(); ++i) browser.move(1);
        if (browser.empty() || browser.selected().short_name != name)
            throw std::runtime_error("Catalog probe could not select requested song: " + std::string(name));
    };
    if (!probe_song.empty()) select_probe_song(probe_song);
    if (probe_artwork_next == probe_artwork_song && !probe_artwork_next.empty())
        throw std::invalid_argument("Artwork probe requires two distinct songs");
    SoftwareFramebuffer framebuffer(1280, 720);
    std::optional<CatalogArtwork> catalog_artwork;
    const auto catalog_header = profile_file("catalog_pc.hdr");
    std::optional<ArchiveFileSystem> catalog_archive;
    std::optional<std::size_t> archived_cover_selection;
    std::optional<DecodedArtwork> archived_cover;
    std::optional<SongHeaderFonts> song_header_fonts;
    std::optional<SongHeaderArtwork> song_header_artwork;
    std::optional<ResultArtwork> result_artwork;
    std::optional<CatalogArtwork> difficulty_artwork;
    if (std::filesystem::exists(catalog_header)) {
        catalog_archive = ArchiveFileSystem::mount(catalog_header);
        const auto& archive = *catalog_archive;
        catalog_artwork = load_catalog_artwork(archive, "pc/songs_download/catalog/catalog.panel");
        constexpr std::string_view difficulty_panel = "pc/songs_download/catalog/difficulty.panel";
        if (archive.contains(difficulty_panel)) difficulty_artwork = load_catalog_artwork(archive, difficulty_panel);
        constexpr std::string_view title_font = "pc/songs_download/catalog/fonts/nobel_regular_44";
        constexpr std::string_view artist_font = "pc/songs_download/catalog/fonts/nobel_regular_32";
        if (archive.contains(std::string(title_font) + "/glyphs.txt") ||
            archive.contains(std::string(artist_font) + "/glyphs.txt")) {
            song_header_fonts = SongHeaderFonts{
                load_artwork_font(archive, title_font), load_artwork_font(archive, artist_font)};
        }
        constexpr std::string_view header_background = "pc/songs_download/catalog/header_background_ui.png";
        constexpr std::string_view header_strip = "pc/songs_download/catalog/gold_bar_top_ui.png";
        if (archive.contains(header_background) || archive.contains(header_strip)) {
            song_header_artwork = SongHeaderArtwork{
                decode_artwork_texture(archive, header_background), decode_artwork_texture(archive, header_strip)};
        }
        constexpr std::string_view result_guitar = "pc/songs_download/catalog/results/result_guitar.png_pc";
        constexpr std::string_view result_divider = "pc/songs_download/catalog/results/divider_ui.png";
        if (archive.contains(result_guitar) || archive.contains(result_divider)) {
            result_artwork = ResultArtwork{
                decode_artwork_texture(archive, result_guitar), decode_artwork_texture(archive, result_divider)};
        }
    }
    if (probe_artwork && (!catalog_artwork || browser.empty() || browser.selected().files.artwork))
        throw std::runtime_error("Catalog probe requires an archive and a song without cover art");
    unsigned artwork_step = 0;
    unsigned artwork_attempts = 0;
    std::uint64_t initial_artwork_checksum = 0;
    std::optional<std::uint64_t> first_song_checksum;
    RuntimeWindow window("RB4PC v0.160.0 Song Library", framebuffer.width(), framebuffer.height());
    if (!probe_replay_song.empty()) window.post_key('Y');
    if (simulated_calibration)
        run_latency_calibration(window, framebuffer, config, simulated_calibration);
    std::optional<std::uint32_t> active_controller;
    std::optional<InteractiveSongResult> result;
    DifficultyRecords difficulty_records;
    std::vector<ReplayAttempt> result_replay;
    std::string replay_status;
    auto instrument = FiveFretInstrument::guitar;
    std::vector<FiveFretInstrument> available_instruments;
    bool editing_query = false;
    const auto available_difficulties = [&]() -> const std::array<bool, 4>& {
        if (instrument == FiveFretInstrument::drums) return browser.selected().drum_difficulties;
        return instrument == FiveFretInstrument::bass ? browser.selected().bass_difficulties : browser.selected().guitar_difficulties;
    };
    const auto read_records = [&] {
        difficulty_records = {};
        try {
            for (std::size_t i = 0; i < difficulties.size(); ++i)
                difficulty_records[i] = records.best(browser.selected().short_name, difficulties[i].value, instrument);
        } catch (const std::exception& error) {
            std::cerr << "rb4pc-launcher: could not read personal bests: " << error.what() << '\n';
        }
    };
    SavedQueue saved_queue;
    try { saved_queue = load_queue_checkpoint(library); }
    catch (const std::exception& error) { std::cerr << "rb4pc-launcher: " << error.what() << '\n'; }
    auto& queue = saved_queue.entries;
    bool new_record = false;
    auto page = MenuPage::catalog;
    std::size_t difficulty_index = difficulties.size() - 1;
    bool duo_play = false;
    bool vocals_requested = false;
    bool profiles_requested = false;
    bool player_inputs_requested = false;
    bool vocal_practice_requested = false;
    bool band_requested = false;
    std::optional<BandSelection> band_difficulties;
    auto band_primary = FiveFretInstrument::guitar;
    while (window.is_open()) {
        bool play = false;
        bool calibrate = false;
        bool practice_requested = false;
        bool controls_requested = false;
        bool replay_requested = false;
        bool save_replay = false;
        bool mixer_requested = false;
        bool queue_requested = false;
        bool add_to_queue = false;
        // Ignore controls held across the transition from gameplay to the menu.
        std::uint16_t previous_buttons = 0xffff;
        std::uint16_t keyboard_pressed = 0;
        window.run_frames("RB4PC v0.160.0 Song Library", framebuffer, [&] {
            const auto controller = select_connected_controller(poll_controllers(), active_controller);
            active_controller = controller ? std::optional{controller->index} : std::nullopt;
            const auto buttons = controller ? controller->buttons : std::uint16_t{0};
            const auto pressed = (buttons & ~previous_buttons) | keyboard_pressed;
            keyboard_pressed = 0;
            previous_buttons = buttons;

            switch (page) {
            case MenuPage::catalog:
                if (calibrate || controls_requested || replay_requested || queue_requested || vocals_requested || vocal_practice_requested || player_inputs_requested || profiles_requested) return false;
                if (pressed & back) return false;
                if (pressed & up) browser.move(-1);
                if (pressed & down) browser.move(1);
                if ((pressed & confirm) && !browser.empty()) {
                    const auto& entry = browser.selected();
                    available_instruments.clear();
                    if (entry.has_guitar) available_instruments.push_back(FiveFretInstrument::guitar);
                    if (entry.has_bass) available_instruments.push_back(FiveFretInstrument::bass);
                    if (entry.has_drums) available_instruments.push_back(FiveFretInstrument::drums);
                    instrument = available_instruments.empty() ? FiveFretInstrument::guitar : available_instruments.front();
                    read_records();
                    page = MenuPage::difficulty;
                }
                break;
            case MenuPage::difficulty:
                if (practice_requested || mixer_requested || band_requested) return false;
                if (std::exchange(add_to_queue, false) && available_difficulties()[difficulty_index])
                    {
                        if (saved_queue.next == queue.size()) saved_queue = {};
                        queue.push_back({&browser.selected(), difficulties[difficulty_index], instrument});
                        save_queue_checkpoint(saved_queue);
                    }
                if (pressed & back) page = MenuPage::catalog;
                else if ((pressed & confirm) && available_difficulties()[difficulty_index]) {
                    duo_play = false;
                    band_difficulties.reset();
                    play = true;
                }
                else if (pressed & up)
                    difficulty_index = (difficulty_index + difficulties.size() - 1) % difficulties.size();
                else if (pressed & down)
                    difficulty_index = (difficulty_index + 1) % difficulties.size();
                break;
            case MenuPage::result:
                if (save_replay && result && !result_replay.empty() && !result->cancelled && replay_status != "REPLAY SAVED") {
                    try {
                        const auto& song = browser.selected();
                        save_result_replay(song.files, song.short_name, difficulties[difficulty_index].value,
                                           result->instrument, result_replay);
                        replay_status = "REPLAY SAVED";
                    } catch (const std::exception& error) {
                        replay_status = "COULD NOT SAVE REPLAY";
                        std::cerr << "rb4pc-launcher: " << error.what() << '\n';
                    }
                    save_replay = false;
                }
                if (pressed & back) page = MenuPage::catalog;
                else if (pressed & confirm) play = true;
                break;
            }
            if (play) return false;

            if (page == MenuPage::catalog) {
                const auto selected = browser.empty() ? std::nullopt
                    : std::optional{browser.selected_library_index()};
                if (catalog_archive && selected != archived_cover_selection) {
                    archived_cover_selection = selected;
                    archived_cover.reset();
                    if (selected) {
                        const auto& name = browser.selected().short_name;
                        if (!name.empty() && name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.") == std::string::npos) {
                            const auto path = "pc/songs_download/catalog/covers/" + name + ".png_pc";
                            if (catalog_archive->contains(path)) {
                                try {
                                    archived_cover = decode_artwork_texture(*catalog_archive, path);
                                } catch (const std::exception& error) {
                                    std::cerr << "rb4pc-launcher: " << path << ": " << error.what() << '\n';
                                }
                            }
                        }
                    }
                }
                render_song_browser(framebuffer, library, browser, controller.has_value() || window_backend_available(),
                                    catalog_artwork ? &*catalog_artwork : nullptr,
                                    archived_cover ? &*archived_cover : nullptr);
            } else if (page == MenuPage::difficulty)
                render_difficulty(framebuffer, browser.selected().short_name, difficulty_index, difficulty_records, queue.size(), instrument, available_instruments.size() > 1, available_difficulties(),
                                  song_header_artwork ? &*song_header_artwork : nullptr,
                                  song_header_fonts ? &*song_header_fonts : nullptr, &browser.selected(), probe_artwork);
            else
                render_result(framebuffer, browser.selected().short_name, difficulties[difficulty_index], result, new_record,
                              "ENTER/A REPLAY    ESC/B SONG LIBRARY",
                              song_header_artwork ? &*song_header_artwork : nullptr,
                              song_header_fonts ? &*song_header_fonts : nullptr, &browser.selected(),
                              result_artwork ? &*result_artwork : nullptr);
            if (page == MenuPage::difficulty && difficulty_artwork) {
                const auto size = difficulty_artwork->size;
                const auto box = difficulty_artwork->difficulty_bounds.value_or(DifficultyArtworkBounds{1080, 80, size, size});
                const auto before = probe_artwork ? framebuffer.pixels() : std::vector<std::uint32_t>{};
                render_artwork(framebuffer, difficulty_artwork->texture, box.x, box.y, box.width, box.height);
                stroke_rect(framebuffer, {box.x, box.y, box.width, box.height}, 0xff88a3bd, 2);
                if (probe_artwork) {
                    auto left = framebuffer.width(), top = framebuffer.height(), right = 0U, bottom = 0U;
                    for (std::uint32_t y = 0; y < framebuffer.height(); ++y) {
                        for (std::uint32_t x = 0; x < framebuffer.width(); ++x) {
                            const auto index = y * framebuffer.width() + x;
                            if (before[index] == framebuffer.pixels()[index]) continue;
                            left = std::min(left, x);
                            top = std::min(top, y);
                            right = std::max(right, x + 1);
                            bottom = std::max(bottom, y + 1);
                        }
                    }
                    if (left != box.x || top != box.y || right != box.x + box.width || bottom != box.y + box.height)
                        throw std::runtime_error("Rendered difficulty panel bounds do not match the descriptor");
                    std::cout << "Difficulty pixels: " << left << ' ' << top << ' ' << right - left << ' ' << bottom - top << '\n';
                }
            }
            if (probe_artwork) {
                if (page == MenuPage::catalog && (artwork_step == 0 || artwork_step == 3)) {
                    const auto size = catalog_artwork->size;
                    std::uint64_t checksum = 0;
                    bool visible = false;
                    for (std::uint32_t y = 82; y < 78 + size; ++y) {
                        for (std::uint32_t x = 26; x < 22 + size; ++x) {
                            const auto pixel = framebuffer.pixels()[y * framebuffer.width() + x];
                            checksum = checksum * 31 + pixel;
                            visible |= pixel != 0xff0e1219;
                        }
                    }
                    if (!visible || (artwork_step == 3 && checksum != initial_artwork_checksum))
                        throw std::runtime_error("Catalog artwork is missing or changed after returning");
                    if (artwork_step == 3) {
                        std::cout << "Catalog mounted and rendered artwork before and after Quickplay\n";
                        if (probe_artwork_next.empty()) return false;
                        first_song_checksum = checksum;
                        select_probe_song(probe_artwork_next);
                        probe_artwork_next = {};
                        artwork_step = 0;
                        artwork_attempts = 0;
                        return true;
                    }
                    if (first_song_checksum && checksum == *first_song_checksum)
                        throw std::runtime_error("Artwork probe expected a different cover on the second song");
                    std::cout << "Catalog artwork song: " << browser.selected().short_name << " checksum=" << checksum << '\n';
                    initial_artwork_checksum = checksum;
                    artwork_step = 1;
                    window.post_key(13);
                } else if (page == MenuPage::difficulty && artwork_step == 1) {
                    if (song_header_artwork) {
                        const auto pixel = framebuffer.pixels().at(60 * framebuffer.width() + 640);
                        if (pixel == 0xff0e1219) throw std::runtime_error("Mounted difficulty header did not render");
                        std::cout << "Difficulty mounted and rendered header artwork, sample pixel " << pixel << '\n';
                    }
                    if (difficulty_artwork) std::cout << "Difficulty mounted and rendered artwork\n";
                    artwork_step = 2;
                    if (!available_difficulties()[difficulty_index])
                        throw std::runtime_error("Catalog artwork probe requires Expert");
                    window.post_key(13);
                } else if (page == MenuPage::result && artwork_step == 2) {
                    if (!result || result->cancelled || result->failed || result->hits == 0 || result->misses != 0)
                        throw std::runtime_error("Quickplay did not complete in the catalog artwork probe");
                    if (song_header_artwork) {
                        const auto pixel = framebuffer.pixels().at(60 * framebuffer.width() + 640);
                        if (pixel == 0xff0e1219 || !result->rating)
                            throw std::runtime_error("Mounted result header or rating did not render");
                        std::cout << "Result header: " << browser.selected().short_name << " score=" << result->score
                                  << " stars=" << result->rating->stars << " pixel=" << pixel << '\n';
                    }
                    ++artwork_attempts;
                    if (probe_artwork_repeat && artwork_attempts == 1) {
                        window.post_key(13);
                    } else {
                        artwork_step = 3;
                        window.post_key(27);
                    }
                }
            }
            if (page == MenuPage::result && result && !result_replay.empty() && !result->cancelled)
                render_text(framebuffer, replay_status.empty() ? "Y SAVE REPLAY" : replay_status, 80, 585, text_color, 2);
            if (page == MenuPage::difficulty &&
                browser.selected().guitar_difficulties[difficulty_index] && browser.selected().bass_difficulties[difficulty_index])
                render_text(framebuffer, "D PLAY LOCAL GUITAR + BASS", 80, 550, text_color, 2);
            if (page == MenuPage::difficulty && available_instruments.size() + browser.selected().has_vocals >= 2)
                render_text(framebuffer, "B LOCAL BAND", 80, 584, text_color, 2);
            if (page == MenuPage::catalog && !browser.empty() && browser.selected().has_vocals && !editing_query)
                render_text(framebuffer, "V VOCALS    T VOCAL PRACTICE", 24, 635, text_color, 2);
            if (page == MenuPage::catalog && !editing_query)
                render_text(framebuffer, "P PLAYER INPUTS    N PROFILE " + std::string(local_profile_name()), 24, 602, text_color, 2);
            if (page == MenuPage::catalog && !editing_query && !browser.empty())
                render_text(framebuffer, "Y REPLAYS", 880, 602, text_color, 2);
            if (page == MenuPage::catalog && editing_query)
                render_text(framebuffer, "TYPE TO FILTER    ENTER DONE    ESC CLEAR", 24, 642, text_color, 2);
            return true;
        }, [&](MenuKey key) {
            if (page == MenuPage::catalog && editing_query) {
                if (key == MenuKey::confirm) editing_query = false;
                if (key == MenuKey::back) {
                    editing_query = false;
                    browser.set_query({});
                }
                return;
            }
            switch (key) {
            case MenuKey::up: keyboard_pressed |= up; break;
            case MenuKey::down: keyboard_pressed |= down; break;
            case MenuKey::confirm: keyboard_pressed |= confirm; break;
            case MenuKey::back: keyboard_pressed |= back; break;
            case MenuKey::calibration: calibrate = page == MenuPage::catalog; break;
            case MenuKey::test: practice_requested = page == MenuPage::difficulty && available_difficulties()[difficulty_index]; break;
            case MenuKey::bindings: controls_requested = page == MenuPage::catalog; break;
            case MenuKey::measure: mixer_requested = page == MenuPage::difficulty; break;
            case MenuKey::instrument:
                if (page == MenuPage::difficulty && available_instruments.size() > 1) {
                    const auto current = std::find(available_instruments.begin(), available_instruments.end(), instrument);
                    const auto index = static_cast<std::size_t>(current - available_instruments.begin());
                    instrument = available_instruments[(index + 1) % available_instruments.size()];
                    read_records();
                }
                break;
            case MenuKey::queue:
                queue_requested = page == MenuPage::catalog;
                add_to_queue = page == MenuPage::difficulty;
                break;
            default: break;
            }
        }, [&](int key) {
            if (page == MenuPage::result && key == 'Y') save_replay = true;
            if (page == MenuPage::difficulty && key == 'B' &&
                available_instruments.size() + browser.selected().has_vocals >= 2) {
                band_requested = true;
                return;
            }
            if (page == MenuPage::difficulty && key == 'D' &&
                browser.selected().guitar_difficulties[difficulty_index] && browser.selected().bass_difficulties[difficulty_index]) {
                duo_play = true;
                band_difficulties.reset();
                play = true;
                return;
            }
            if (page != MenuPage::catalog) return;
            if (!editing_query) {
                if (key == 'P') player_inputs_requested = true;
                if (key == 'Y' && !browser.empty()) replay_requested = true;
                if (key == 'N') profiles_requested = true;
                if (key == 'T' && !browser.empty() && browser.selected().has_vocals) vocal_practice_requested = true;
                if (key == 'V' && !browser.empty() && browser.selected().has_vocals) vocals_requested = true;
                if (key == 'F') editing_query = true;
                if (key == 'O') browser.cycle_sort();
                return;
            }
            auto query = browser.query();
            if (key == 8) {
                if (!query.empty()) query.pop_back();
            } else if (query.size() < 45 &&
                       ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9') || key == ' ')) {
                query.push_back(static_cast<char>(key));
            } else {
                return;
            }
            browser.set_query(std::move(query));
        });
        if (std::exchange(profiles_requested, false) && window.is_open()) {
            if (const auto selected = choose_local_profile(window, framebuffer); selected && *selected != local_profile_name()) {
                select_local_profile(*selected, true);
                return switch_profile_result;
            }
            continue;
        }
        if (replay_requested && window.is_open()) {
            const auto& song = browser.selected();
            open_catalog_replays(window, framebuffer, song, !probe_replay_song.empty());
            if (!probe_replay_song.empty()) {
                std::cout << "Catalog Y opened the saved attempt\n";
                return 0;
            }
            continue;
        }
        if (std::exchange(player_inputs_requested, false) && window.is_open()) {
            open_player_inputs(window, framebuffer, config);
            continue;
        }
        if ((vocals_requested || vocal_practice_requested) && window.is_open()) {
            const bool practice = std::exchange(vocal_practice_requested, false);
            vocals_requested = false;
            try {
                const auto& files = browser.selected().files;
                const auto midi = parse_standard_midi(files.midi);
                const auto selected = choose_vocal_part(window, framebuffer, midi);
                if (!selected) continue;
                const auto chart = build_vocal_chart(midi, *selected);
                if (practice) {
                    if (const auto interval = choose_practice(window, framebuffer, files, "VOCALS", chart.phrases,
                            load_practice_history(practice_history_path(files, "VOCALS", "STANDARD"))))
                        run_vocal_practice(files, config, window, chart, *interval, 0);
                } else (void)play_vocals(files, config, window, chart);
            } catch (const std::exception& error) {
                std::cerr << "rb4pc-launcher: vocals: " << error.what() << '\n';
            }
            continue;
        }
        if (calibrate && window.is_open()) {
            run_latency_calibration(window, framebuffer, config);
            continue;
        }
        if (queue_requested && window.is_open()) {
            open_queue(window, framebuffer, saved_queue, config, records);
            continue;
        }
        if (controls_requested && window.is_open()) {
            open_keyboard_settings(window, framebuffer, config);
            continue;
        }
        if (mixer_requested && window.is_open()) {
            try {
                open_mix_settings(window, framebuffer, resolve_song_directory(browser.selected().directory), config);
            } catch (const std::exception& error) {
                std::cerr << "rb4pc-launcher: mixer: " << error.what() << '\n';
            }
            continue;
        }
        if (practice_requested && window.is_open()) {
            try {
                open_practice(window, framebuffer, resolve_song_directory(browser.selected().directory),
                              config, difficulties[difficulty_index], instrument);
            } catch (const std::exception& error) {
                std::cerr << "rb4pc-launcher: practice: " << error.what() << '\n';
                result.reset();
                new_record = false;
                page = MenuPage::result;
                continue;
            }
            page = MenuPage::catalog;
            continue;
        }
        if (std::exchange(band_requested, false)) {
            band_difficulties = open_band_setup(window, framebuffer, browser.selected(), difficulty_index);
            if (!band_difficulties) continue;
            const auto primary_slot = (*band_difficulties)[0] ? 0U : (*band_difficulties)[1] ? 1U : 2U;
            band_primary = static_cast<FiveFretInstrument>(primary_slot);
            difficulty_index = static_cast<std::size_t>(*(*band_difficulties)[primary_slot]);
            duo_play = true;
            play = true;
        }
        if (!play) return 0;

        const auto& song = browser.selected();
        const auto& choice = difficulties[difficulty_index];
        result.reset();
        replay_status.clear();
        result_replay.clear();
        new_record = false;
        try {
            const auto files = resolve_song_directory(song.directory);
            do {
                LocalDuoOptions options;
                if (band_difficulties) {
                    options.bass_difficulty = (*band_difficulties)[1];
                    options.bass_enabled = options.bass_difficulty.has_value() && band_primary != FiveFretInstrument::bass;
                    if (band_primary != FiveFretInstrument::drums) options.drum_difficulty = (*band_difficulties)[2];
                    options.vocal_difficulty = (*band_difficulties)[3];
                }
                result_replay.clear();
                auto* trace = &result_replay.emplace_back();
                if (probe_artwork) {
                    result = run_interactive_song(files, config, choice.value, GameInputIdentity{0x0738, 0x4161},
                        std::nullopt, false, false, false, true, std::nullopt, false, false, false, false, 0,
                        false, false, std::nullopt, 0, false, &window, std::nullopt, std::nullopt, nullptr, instrument,
                        std::nullopt, std::nullopt, std::nullopt, trace);
                } else result = duo_play ? play_duo(files, config, choice.value, window, options,
                                             band_difficulties ? band_primary : FiveFretInstrument::guitar, std::nullopt, trace)
                                  : run_launcher_song(files, config, choice.value, window, instrument, trace);
                if (result->exit == SongExit::restart) std::cout << "Song restarted\n" << std::flush;
            } while (result->exit == SongExit::restart && window.is_open());
            if (result->exit == SongExit::catalog) {
                std::cout << "Song abandoned for catalog\n" << std::flush;
                page = MenuPage::catalog;
                continue;
            }
            print_result(song.short_name, config, choice, *result);
            if (!duo_play) new_record = save_record(records, song.short_name, choice.value, *result, instrument);
        } catch (const std::exception& error) {
            std::cerr << "rb4pc-launcher: " << error.what() << '\n';
        }
        page = MenuPage::result;
    }
    return 0;
}
} // namespace

int main(int argc, char* argv[]) {
    std::vector<char*> profile_arguments;
    try {
        restore_local_profile();
        if (argc >= 3 && std::string_view(argv[1]) == "--profile") {
            select_local_profile(argv[2]);
            profile_arguments.push_back(argv[0]);
            profile_arguments.insert(profile_arguments.end(), argv + 3, argv + argc);
            argc = static_cast<int>(profile_arguments.size());
            argv = profile_arguments.data();
        }
        if (argc == 3 && std::string_view(argv[1]) == "--select-profile") {
            select_local_profile(argv[2], true);
            static_cast<void>(load_or_create_app_config(profile_file("rb4pc.ini")));
            std::cout << "Selected profile " << local_profile_name() << '\n';
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--show-profile") {
            const auto config = load_or_create_app_config(profile_file("rb4pc.ini"));
            std::cout << "profile=" << local_profile_name() << " guitar_latency_ms=" << config.latency_ms
                      << " first_fret=" << config.keyboard.keys.front() << " microphone="
                      << (config.microphone_index ? std::to_string(*config.microphone_index) : "default")
                      << " records=" << profile_file("records").string() << '\n';
            return 0;
        }
    } catch (const std::exception& error) {
        std::cerr << "rb4pc-launcher: " << error.what() << '\n';
        return 1;
    }
    if (argc == 4 && (std::string_view(argv[1]) == "--calibrate-duet" ||
                      std::string_view(argv[1]) == "--check-duet-calibration" ||
                      std::string_view(argv[1]) == "--set-duet-delays")) {
        try {
            const std::array delays{parse_integer(argv[2], 0, 500), parse_integer(argv[3], 0, 500)};
            if (std::string_view(argv[1]) == "--set-duet-delays") {
                auto config = load_or_create_app_config(profile_file("rb4pc.ini"));
                config.duet_capture_ms = {delays[0], delays[1]};
                save_app_config(profile_file("rb4pc.ini"), config);
            } else probe_duet_calibration(delays, std::string_view(argv[1]) == "--calibrate-duet");
            return 0;
        } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    }
    if (argc == 3 && std::string_view(argv[1]) == "--probe-output-profile") {
        try {
            const auto path = profile_file("rb4pc.ini");
            auto config = load_or_create_app_config(path);
            const std::string_view mode = argv[2];
            if (mode == "save") {
                const auto names = mogg_output_device_names();
                const auto first = std::ranges::find_if(names, [](const auto& name) { return !name.empty(); });
                if (first == names.end()) throw std::runtime_error("No named waveOut endpoint");
                config.audio_output_name = *first;
                save_app_config(path, config);
            } else if (mode == "make-unavailable") {
                config.audio_output_name = "RB4PC test output unavailable";
                save_app_config(path, config);
            } else if (mode == "check" || mode == "check-fallback") {
                const auto selected = find_mogg_output_device(config.audio_output_name);
                if (config.audio_output_name.empty() || selected.has_value() != (mode == "check"))
                    throw std::runtime_error("Saved audio output did not resolve as expected");
                std::cout << "Saved audio output=" << config.audio_output_name << " resolved="
                          << (selected ? std::to_string(*selected) : "Windows default") << '\n';
            } else throw std::invalid_argument("Unknown output profile probe");
            return 0;
        } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && std::string_view(argv[1]) == "--set-device-delays") {
        try {
            const auto path = profile_file("rb4pc.ini");
            auto config = load_or_create_app_config(path);
            config.device_offsets = {parse_delay(argv[2]), parse_delay(argv[3])};
            save_app_config(path, config);
            std::cout << "Saved keyboard and GameInput latency offsets\n";
            return 0;
        } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    }
    if (argc == 2 && std::string_view(argv[1]) == "--probe-duet-stream") {
        try { probe_duet_stream(); return 0; }
        catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    }
    if (argc == 2 && std::string_view(argv[1]) == "--probe-vocal-duet") {
        try { probe_vocal_duet(); return 0; }
        catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    }
    if (argc == 3 && (std::string_view(argv[1]) == "--calibrate-vocal-capture" ||
                      std::string_view(argv[1]) == "--check-vocal-capture")) {
        try {
            probe_vocal_capture(parse_integer(argv[2], 0, 500), std::string_view(argv[1]) == "--calibrate-vocal-capture");
            return 0;
        } catch (const std::exception& error) {
            std::cerr << "rb4pc-launcher: " << error.what() << '\n';
            return 1;
        }
    }
    const bool direct_launch = argc >= 4 && std::string_view(argv[2]) == "--play";
    const bool calibration_probe = argc == 4 && std::string_view(argv[2]) == "--calibrate-gip";
    const bool journey_probe = argc == 5 && std::string_view(argv[2]) == "--validate-journey";
    const bool queue_move_save = argc == 5 && std::string_view(argv[2]) == "--probe-queue-before-move";
    const bool queue_move_resume = argc == 5 && std::string_view(argv[2]) == "--probe-queue-after-move";
    const bool queue_crash_probe = argc == 6 && std::string_view(argv[2]) == "--probe-queue-crash";
    const bool queue_save_probe = (argc == 4 || argc == 5) && std::string_view(argv[2]) == "--probe-queue-save";
    const bool queue_load_probe = (argc == 4 || argc == 5) && std::string_view(argv[2]) == "--probe-queue-resume";
    const bool queue_summary_probe = argc == 4 && std::string_view(argv[2]) == "--validate-queue-summary";
    const bool flex_queue_probe = argc == 5 && std::string_view(argv[2]) == "--validate-flex-queue";
    const bool soak_probe = argc == 5 && std::string_view(argv[2]) == "--validate-runtime-soak";
    const bool mixed_session_check = argc == 6 && std::string_view(argv[2]) == "--check-mixed-long-session";
    const bool mixed_session_probe = argc == 6 && std::string_view(argv[2]) == "--validate-mixed-long-session";
    const bool long_session_probe = mixed_session_probe || argc == 5 && std::string_view(argv[2]) == "--validate-long-session";
    const bool note_probe = argc == 4 && std::string_view(argv[2]) == "--audit-vocal-notes";
    const bool compare_vocals = argc == 4 && std::string_view(argv[2]) == "--compare-vocal-detectors";
    const bool vocal_regressions = argc == 4 && std::string_view(argv[2]) == "--audit-vocal-regressions";
    const bool octave_probe = argc == 4 && std::string_view(argv[2]) == "--audit-vocal-octaves";
    const bool activity_probe = argc == 4 && std::string_view(argv[2]) == "--audit-vocal-activity";
    const bool musical_duet_probe = argc == 4 && std::string_view(argv[2]) == "--probe-musical-duet";
    const bool vocal_probe = musical_duet_probe || activity_probe || octave_probe || vocal_regressions || compare_vocals || note_probe || (argc == 4 && std::string_view(argv[2]) == "--audit-vocals");
    const bool library_launch_probe = argc == 3 && std::string_view(argv[2]) == "--validate-library-launch";
    const bool library_probe = library_launch_probe || (argc == 3 && std::string_view(argv[2]) == "--validate-library");
    const bool catalog_probe = argc == 3 && std::string_view(argv[2]) == "--inspect-catalog";
    if (argc > 2 && !direct_launch && !calibration_probe && !journey_probe && !catalog_probe && !long_session_probe && !vocal_probe && !flex_queue_probe && !queue_summary_probe && !library_probe && !queue_save_probe && !queue_load_probe && !queue_move_save && !queue_move_resume && !queue_crash_probe && !mixed_session_check && !soak_probe) {
        std::cerr << "Usage: " << argv[0] << " [songs-directory]\n"
                  << "   or: " << argv[0] << " <songs-directory> --play <short-name> [--instrument GUITAR|BASS|DRUMS] [--difficulty EASY|MEDIUM|HARD|EXPERT] [--simulate-gip [--gip-delay-ms <ms>] | --simulate-duo] [--practice <start> <end> [--speed <percent>] [--loops <n>]]\n"
                  << "   or: " << argv[0] << " <songs-directory> --calibrate-gip <delay-ms>\n"
                  << "   or: " << argv[0] << " <songs-directory> --validate-journey <guitar-song> <bass-song>\n"
                  << "   or: " << argv[0] << " <songs-directory> --validate-long-session <guitar-song> <bass-song>\n"
                  << "   or: " << argv[0] << " <songs-directory> --inspect-catalog\n"
                  << "   or: " << argv[0] << " <songs-directory> --audit-vocals <short-name>\n"
                  << "   or: " << argv[0] << " <songs-directory> --audit-vocal-notes <short-name>\n";
        return 2;
    }
    try {
        const std::filesystem::path songs_directory = argc >= 2 ? argv[1] : "songs";
        if (library_probe) return validate_builder_library(songs_directory, library_launch_probe) ? 0 : 1;
        const auto config = (journey_probe || catalog_probe || long_session_probe || vocal_probe || flex_queue_probe || queue_summary_probe || queue_save_probe || queue_load_probe || queue_move_save || queue_move_resume) ? AppConfig{} : load_or_create_app_config(profile_file("rb4pc.ini"));
        const auto library = scan_song_library(songs_directory);
        const LocalRecords records(profile_file("records"));
        if (queue_move_save || queue_move_resume) {
            probe_missing_queue_song(library, argv[3], argv[4], queue_move_resume);
            return 0;
        }
        if (soak_probe) {
            validate_runtime_soak(library, records, argv[3], argv[4]);
            return 0;
        }
        if (mixed_session_check) {
            check_mixed_session(library, records, {argv[3], argv[4], argv[5]});
            return 0;
        }
        if (queue_crash_probe) {
            probe_queue_crash(library, records, argv[3], argv[4], argv[5]);
            return 0;
        }
        if (queue_save_probe || queue_load_probe) {
            validate_queue_checkpoint(library, records, argv[3], queue_load_probe, argc == 5 ? argv[4] : argv[3]);
            return 0;
        }
        if (queue_summary_probe) {
            if (std::filesystem::exists(profile_file("records"))) throw std::runtime_error("Queue summary probe needs a fresh records directory");
            validate_queue_summary(library, records, argv[3]);
            return 0;
        }
        if (flex_queue_probe) {
            if (std::filesystem::exists(profile_file("records")) || std::filesystem::exists(profile_file("rb4pc.ini")))
                throw std::runtime_error("Run the flexible queue probe from an empty working directory");
            validate_flexible_queue(library, records, argv[3], argv[4]);
            return 0;
        }
        if (vocal_probe) {
            const auto song = std::ranges::find(library.entries, std::string_view(argv[3]), &SongLibraryEntry::short_name);
            if (song == library.entries.end() || !song->valid) throw std::runtime_error("Vocal audit requires a valid song package");
            if (musical_duet_probe) probe_musical_duet(song->files);
            else audit_vocal_track(song->files, note_probe, compare_vocals, vocal_regressions, octave_probe, activity_probe);
            return 0;
        }
        if (catalog_probe) {
            print_catalog_diagnostics(library);
            return 0;
        }
        if (journey_probe || long_session_probe) {
            if (std::filesystem::exists(profile_file("records")) || std::filesystem::exists(profile_file("rb4pc.ini")))
                throw std::runtime_error("run journey validation from an empty working directory");
            if (long_session_probe) validate_long_session(library, records, argv[3], argv[4],
                mixed_session_probe ? std::optional<std::string_view>{argv[5]} : std::nullopt);
            else validate_launcher_journey(library, config, records, argv[3], argv[4]);
            return 0;
        }
        if (!direct_launch) {
            auto calibration = calibration_probe ? std::optional{parse_delay(argv[3])} : std::nullopt;
            while (true) {
                const auto profile_config = load_or_create_app_config(profile_file("rb4pc.ini"));
                const LocalRecords profile_records(profile_file("records"));
                const auto result = run_catalog(library, profile_config, profile_records, calibration);
                if (result != switch_profile_result) return result;
                calibration.reset();
            }
        }

        const auto* choice = &difficulties.back();
        bool simulate_gip = false;
        std::optional<LocalDuoOptions> duo;
        auto instrument = FiveFretInstrument::guitar;
        std::optional<int> injected_delay;
        std::optional<PracticeInterval> practice;
        unsigned practice_speed = 100;
        int practice_loops = 3;
        bool probe_practice_pause = false;
        bool probe_recovery = false;
        std::optional<RecoveryProbe> song_recovery;
        std::optional<std::pair<std::string_view, std::filesystem::path>> checkpoint_probe;
        bool output_probe = false;
        bool record_restart = false;
        std::optional<std::filesystem::path> replay_record, replay_verify;
        bool visual_replay = false, probe_visual = false, probe_replay_audio = false;
        bool check_record = false, probe_catalog_replay = false, probe_device_calibration = false;
        bool probe_result_replay = false, probe_result_restart = false, probe_catalog_key = false, probe_catalog_artwork = false;
        bool probe_band_recovery = false;
        bool probe_band_baseline = false;
        bool probe_artwork_repeat = false;
        std::string_view probe_artwork_next;
        bool vocal_practice = false;
        std::optional<VocalPart> vocal_part, second_vocal_part;
        std::optional<unsigned> first_vocal_device, second_vocal_device;
        bool practice_note_report = false;
        bool adaptive_practice = false;
        bool resume_practice = false;
        std::optional<std::size_t> practice_hit_limit;
        for (int index = 4; index < argc; ++index) {
            const std::string_view argument = argv[index];
            if (argument == "--probe-device-calibration") {
                probe_device_calibration = true;
            } else if (argument == "--probe-result-replay" || argument == "--probe-result-restart") {
                probe_result_replay = true;
                probe_result_restart = argument == "--probe-result-restart";
            } else if (argument == "--probe-catalog-key") {
                probe_catalog_key = true;
            } else if (argument == "--probe-catalog-artwork" || argument == "--probe-catalog-artwork-repeat") {
                probe_catalog_artwork = true;
                probe_artwork_repeat = argument == "--probe-catalog-artwork-repeat";
            } else if (argument == "--probe-catalog-artwork-next" && index + 1 < argc) {
                probe_catalog_artwork = true;
                probe_artwork_next = argv[++index];
            } else if (argument == "--probe-catalog-replay") {
                probe_catalog_replay = true;
            } else if (argument == "--check-record") {
                check_record = true;
            } else if (argument == "--record-replay" && index + 1 < argc) {
                replay_record = argv[++index];
            } else if ((argument == "--verify-replay" || argument == "--show-replay" ||
                        argument == "--probe-replay-view" || argument == "--probe-replay-audio") &&
                       index + 1 < argc) {
                visual_replay = argument != "--verify-replay";
                probe_replay_audio = argument == "--probe-replay-audio";
                probe_visual = argument == "--probe-replay-view" || probe_replay_audio;
                replay_verify = argv[++index];
            } else if (argument == "--record-with-restart") {
                record_restart = true;
            } else if (argument == "--duet-mics" && index + 2 < argc) {
                first_vocal_device = parse_integer(argv[++index], 0, 255);
                second_vocal_device = parse_integer(argv[++index], 0, 255);
            } else if ((argument == "--vocal-part" || argument == "--duet-part") && index + 1 < argc) {
                auto& selected = argument == "--duet-part" ? second_vocal_part : vocal_part;
                const std::string_view value = argv[++index];
                for (const auto part : {VocalPart::lead, VocalPart::harmony1, VocalPart::harmony2, VocalPart::harmony3})
                    if (vocal_part_label(part) == value) selected = part;
                if (!selected) throw std::invalid_argument("Vocal part must be LEAD, HARM1, HARM2, or HARM3");
            } else if (argument == "--resume-practice") {
                resume_practice = true;
            } else if (argument == "--practice-adaptive") {
                adaptive_practice = true;
            } else if (argument == "--practice-note-report") {
                practice_note_report = true;
            } else if (argument == "--practice-first-hit-limit" && index + 1 < argc) {
                practice_hit_limit = parse_integer(argv[++index], 0, 10000);
            } else if (argument == "--vocal-stem-practice") {
                vocal_practice = true;
            } else if (argument == "--probe-band-recovery") {
                probe_band_recovery = true;
            } else if (argument == "--probe-band-baseline") {
                probe_band_baseline = true;
            } else if (argument == "--probe-song-checkpoint" && index + 2 < argc) {
                const std::string_view mode = argv[++index];
                checkpoint_probe.emplace(mode, argv[++index]);
            } else if (argument == "--probe-output-baseline" || argument == "--probe-output-switch") {
                song_recovery = argument == "--probe-output-switch" ? RecoveryProbe::output_switch : RecoveryProbe::song_baseline;
                output_probe = true;
            } else if (argument == "--probe-song-baseline" || argument == "--probe-song-recovery") {
                song_recovery = argument == "--probe-song-baseline" ? RecoveryProbe::song_baseline : RecoveryProbe::song_twice;
            } else if (argument == "--probe-recovery") {
                probe_recovery = true;
            } else if (argument == "--probe-practice-pause") {
                probe_practice_pause = true;
            } else if ((argument == "--band" || argument == "--simulate-band") && index + 3 < argc) {
                const auto parse_difficulty = [](std::string_view name) -> std::optional<ChartDifficulty> {
                    if (name == "OFF") return std::nullopt;
                    const auto match = std::ranges::find(difficulties, name, &DifficultyChoice::label);
                    if (match == difficulties.end()) throw std::invalid_argument("unknown band difficulty");
                    return match->value;
                };
                const bool simulated = argument == "--simulate-band";
                duo = LocalDuoOptions{simulated, simulated, parse_difficulty(argv[++index]),
                                      parse_difficulty(argv[++index]), parse_difficulty(argv[++index]), simulated};
                duo->bass_enabled = duo->bass_difficulty.has_value();
            } else if (argument == "--simulate-duo") {
                duo = LocalDuoOptions{true, true};
            } else if (argument == "--simulate-duo-bass-only") {
                duo = LocalDuoOptions{false, true};
            } else if (argument == "--instrument" && index + 1 < argc) {
                const std::string_view value = argv[++index];
                if (value == "BASS") instrument = FiveFretInstrument::bass;
                else if (value == "GUITAR") instrument = FiveFretInstrument::guitar;
                else if (value == "DRUMS") instrument = FiveFretInstrument::drums;
                else throw std::invalid_argument("instrument must be GUITAR, BASS, or DRUMS");
            } else if (argument == "--simulate-gip") {
                simulate_gip = true;
            } else if (argument == "--practice" && index + 2 < argc) {
                const auto start = parse_integer(argv[++index], 0, 3600);
                const auto end = parse_integer(argv[++index], start + 1, 3600);
                practice = PracticeInterval{static_cast<double>(start), static_cast<double>(end)};
            } else if (argument == "--speed" && index + 1 < argc) {
                practice_speed = static_cast<unsigned>(parse_integer(argv[++index], 50, 100));
                if (practice_speed != 50 && practice_speed != 75 && practice_speed != 100)
                    throw std::invalid_argument("practice speed must be 50, 75, or 100");
            } else if (argument == "--loops" && index + 1 < argc) {
                practice_loops = parse_integer(argv[++index], 1, 100);
            } else if (argument == "--gip-delay-ms" && index + 1 < argc) {
                injected_delay = parse_delay(argv[++index]);
                if (*injected_delay < 0) throw std::invalid_argument("GIP delay must be nonnegative");
            } else if (argument == "--difficulty" && index + 1 < argc) {
                const std::string_view difficulty = argv[++index];
                const auto match = std::find_if(difficulties.begin(), difficulties.end(),
                    [&](const auto& entry) { return difficulty == entry.label; });
                if (match == difficulties.end()) throw std::runtime_error("unknown difficulty");
                choice = &*match;
            } else {
                throw std::runtime_error("unknown play option");
            }
        }

        const auto song = std::find_if(library.entries.begin(), library.entries.end(),
            [&](const auto& entry) { return entry.short_name == argv[3]; });
        if (song == library.entries.end()) throw std::runtime_error("requested song is not in the library");
        if (!song->valid) throw std::runtime_error(song->error);
        if (!song->chart_error.empty()) throw std::runtime_error(song->chart_error);
        const auto files = resolve_song_directory(song->directory);
        if (probe_catalog_artwork) return run_catalog(library, config, records, std::nullopt, {}, song->short_name, probe_artwork_repeat, probe_artwork_next);
        if (probe_catalog_key) return run_catalog(library, config, records, std::nullopt, song->short_name);
        if (probe_catalog_replay) {
            const auto paths = catalog_replay_files(*song);
            if (paths.empty()) throw std::runtime_error("No replay found in catalog for this song");
            for (const auto& path : paths) {
                std::cout << path.filename().string() << '\n';
                verify_replay(path, files, true, true);
            }
            return 0;
        }
        if (check_record) {
            const auto record = records.best(song->short_name, choice->value, instrument);
            if (!record) throw std::runtime_error("No local record for this song and difficulty");
            std::cout << "Record score=" << record->score << " hits=" << record->hits
                      << " misses=" << record->misses << " stars=" << record->stars << " gold=" << record->gold << '\n';
            return 0;
        }
        if (probe_device_calibration) {
            if (!config.device_offsets[0] || !config.device_offsets[1] || config.device_offsets[0] == config.device_offsets[1])
                throw std::runtime_error("Calibrate two distinct device offsets before running this probe");
            RuntimeWindow window("RB4PC Device Calibration", 1280, 720);
            for (const auto device : {LatencyDevice::keyboard, LatencyDevice::gameinput}) {
                const bool gip = device == LatencyDevice::gameinput;
                const auto offset = config.latency_for_device(InputPlayer::guitar, device);
                const auto delay = -offset;
                if (simulate_latency_samples(delay).suggested_offset() != offset)
                    throw std::runtime_error("Saved device offset did not match injected latency");
                LocalDuoOptions keyboard;
                keyboard.bass_enabled = false;
                keyboard.simulate_keyboard = true;
                const auto result = run_interactive_song(files, config, choice->value,
                    gip ? std::optional{GameInputIdentity{0x0738, 0x4161}} : std::nullopt,
                    std::nullopt, false, false, false, true, std::nullopt, false, false, false, false, 0,
                    false, false, std::nullopt, 0, false, &window, delay, std::nullopt, nullptr, instrument,
                    gip ? std::nullopt : std::optional{keyboard});
                if (result.cancelled || result.failed || !result.hits || result.misses)
                    throw std::runtime_error("Stored device offset did not restore the complete chart");
                std::cout << (gip ? "GameInput" : "Keyboard") << " latency_ms=" << offset
                          << " injected_ms=" << delay << " hits=" << result.hits << '\n';
            }
            return 0;
        }
        if (probe_result_replay) {
            RuntimeWindow window("RB4PC Result Replay Probe", 1280, 720);
            std::vector<ReplayAttempt> attempts(1);
            LocalDuoOptions keyboard;
            keyboard.bass_enabled = false;
            keyboard.simulate_keyboard = true;
            const auto play_attempt = [&](std::optional<SongExit> action) {
                return run_interactive_song(files, config, choice->value,
                simulate_gip ? std::optional{GameInputIdentity{0x0738, 0x4161}} : std::nullopt,
                std::nullopt, false, false, false, simulate_gip, std::nullopt, false, false, false, false, 0,
                false, false, std::nullopt, 0, false, &window, std::nullopt, std::nullopt, nullptr, instrument,
                simulate_gip ? std::nullopt : std::optional{keyboard}, action, std::nullopt, &attempts.front());
            };
            if (probe_result_restart) {
                for (const auto action : {SongExit::catalog, SongExit::restart}) {
                    const auto partial = play_attempt(action);
                    if (!partial.cancelled || partial.exit != action || !catalog_replay_files(*song).empty())
                        throw std::runtime_error("Aborted attempt appeared in the catalog or returned the wrong action");
                    attempts.front() = {};
                }
            }
            const auto result = play_attempt(std::nullopt);
            if (result.cancelled || result.failed || result.hits == 0) throw std::runtime_error("Result replay probe did not finish");
            SoftwareFramebuffer framebuffer(1280, 720);
            std::filesystem::path saved;
            window.run_frames("RB4PC Results", framebuffer, [&] {
                if (!saved.empty()) return false;
                render_result(framebuffer, song->short_name, *choice, result, false);
                window.post_key('Y');
                return true;
            }, {}, [&](int key) {
                if (key == 'Y') saved = save_result_replay(files, song->short_name, choice->value, instrument, attempts);
            });
            if (saved.empty()) throw std::runtime_error("Result replay was not saved");
            std::cout << (simulate_gip ? "GIP" : "Keyboard") << " hits=" << result.hits << " saved=" << saved.filename().string() << '\n';
            return 0;
        }
        if (replay_verify) { verify_replay(*replay_verify, files, visual_replay, probe_visual, probe_replay_audio); return 0; }
        if (record_restart && !replay_record) throw std::invalid_argument("Restart recording requires --record-replay");
        if (replay_record && std::filesystem::exists(*replay_record))
            throw std::runtime_error("Replay destination already exists");
        if (replay_record && (vocal_practice || vocal_part || probe_recovery))
            throw std::invalid_argument("Replay requires a five-lane primary instrument");
        std::vector<ReplayAttempt> replays;
        if (resume_practice) {
            if (practice) throw std::invalid_argument("--resume-practice uses the saved interval");
            practice = load_practice_history(vocal_practice ? practice_history_path(files, "VOCALS", "STANDARD") :
                                             practice_history_path(files, instrument_label(instrument), choice->label));
            if (!practice) throw std::runtime_error("There is no usable saved Practice interval");
            practice_speed = practice->speed_percent;
            adaptive_practice = practice->adaptive;
            std::cout << "Restored practice start=" << practice->start_seconds << " end=" << practice->end_seconds
                      << " speed=" << practice_speed << " notes=" << practice->previous_notes.size() << '\n';
        }
        if (adaptive_practice && !practice) throw std::invalid_argument("Adaptive practice requires --practice");
        if (practice) practice->adaptive = adaptive_practice;
        if (vocal_practice) {
            if (!practice) throw std::invalid_argument("Vocal stem practice requires --practice START END");
            practice->speed_percent = practice_speed;
            RuntimeWindow window("RB4PC Vocal Stem Practice", 1280, 720);
            const auto chart = build_vocal_chart(parse_standard_midi(files.midi), vocal_part.value_or(VocalPart::lead));
            const auto reference = read_vocal_observations(files);
            run_vocal_practice(files, config, window, chart, *practice, practice_loops, &reference, practice_note_report);
            return 0;
        }
        if (checkpoint_probe) {
            if (!simulate_gip || practice || duo)
                throw std::invalid_argument("Song checkpoints require a full solo GIP simulation");
            const auto& [mode, path] = *checkpoint_probe;
            const auto midi_hash = rb4pc::inspector::sha256_file(files.midi);
            const auto audio_hash = rb4pc::inspector::sha256_file(files.mogg);
            const auto offset = config.latency_for_device(static_cast<InputPlayer>(instrument), LatencyDevice::gameinput);
            const auto chart = static_cast<unsigned>(choice->value);
            const auto part = static_cast<unsigned>(instrument);
            SimulatedSongCheckpoint checkpoint;
            if (mode == "resume") {
                if (!replay_record) throw std::invalid_argument("Checkpoint resume requires --record-replay");
                std::ifstream saved(path);
                std::string signature, saved_midi, saved_audio, trailing;
                unsigned saved_chart = 0, saved_part = 0;
                int saved_offset = 0;
                bool saved_no_fail = false;
                auto& point = checkpoint.restore.emplace();
                if (!(saved >> signature >> saved_midi >> saved_audio >> saved_chart >> saved_part >> saved_offset >> saved_no_fail >>
                      point.tick >> point.score >> point.sustain >> point.hits >> point.misses >> point.energy >>
                      point.overdrive >> point.held_frets) || (saved >> trailing) || signature != "RB4PC-SIM-CHECKPOINT-1" ||
                    saved_midi != midi_hash || saved_audio != audio_hash || saved_chart != chart || saved_part != part ||
                    saved_offset != offset || saved_no_fail != config.no_fail || point.tick > 1000000 || !std::isfinite(point.energy))
                    throw std::runtime_error("Invalid checkpoint or different song, chart or timing settings");
                std::cout << "Restoring media seconds=" << point.tick * .005 << " points=" << point.score
                          << " sustain=" << point.sustain << " overdrive=" << point.overdrive << '\n';
            } else if (mode == "sustain" || mode == "overdrive") {
                checkpoint.observe = [&](const SimulatedSongPosition& point, bool earning_sustain) {
                    if (point.tick < 400 || (mode == "sustain" ? !earning_sustain : !point.overdrive)) return;
                    auto pending = path;
                    pending += ".tmp";
                    std::ofstream output(pending);
                    output.exceptions(std::ios::failbit | std::ios::badbit);
                    output << std::setprecision(17) << "RB4PC-SIM-CHECKPOINT-1 " << midi_hash << ' ' << audio_hash << ' '
                           << chart << ' ' << part << ' ' << offset << ' ' << config.no_fail << ' ' << point.tick << ' '
                           << point.score << ' ' << point.sustain << ' ' << point.hits << ' ' << point.misses << ' '
                           << point.energy << ' ' << point.overdrive << ' ' << point.held_frets << '\n';
                    output.close();
                    std::filesystem::rename(pending, path);
                    std::cout << "KILL_READY " << mode << " seconds=" << point.tick * .005
                              << " held_frets=" << point.held_frets << " overdrive=" << point.overdrive << std::endl;
                    for (unsigned i = 0; i < 600; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    throw std::runtime_error("Checkpoint shutdown was not triggered");
                };
            } else {
                throw std::invalid_argument("Checkpoint mode must be sustain, overdrive, or resume");
            }
            RuntimeWindow window("RB4PC Song Checkpoint", 1280, 720);
            std::vector<ReplayAttempt> attempts(1);
            const auto result = run_interactive_song(files, config, choice->value, GameInputIdentity{0x0738, 0x4161},
                std::nullopt, false, false, false, true, std::nullopt, false, false, false, false, 0,
                false, false, std::nullopt, 0, false, &window, std::nullopt, std::nullopt, nullptr, instrument,
                std::nullopt, std::nullopt, std::nullopt, &attempts.front(), &checkpoint);
            if (!checkpoint.restore || result.cancelled || result.failed || !result.rating)
                throw std::runtime_error("Checkpoint scenario did not reach its required state");
            write_replay(*replay_record, files, choice->value, instrument, attempts);
            print_result(song->short_name, config, *choice, result);
            return 0;
        }
        if (song_recovery) {
            if (!simulate_gip || practice || duo || !replay_record)
                throw std::invalid_argument("Song recovery comparison requires --simulate-gip and --record-replay");
            RuntimeWindow window("RB4PC Full Song Recovery Comparison", 1280, 720);
            std::vector<ReplayAttempt> attempts(1);
            auto playback_config = config;
            if (output_probe) {
                playback_config.master_volume = 0.31F;
                playback_config.stem_levels["guitar"] = 0.42F;
                std::cout << "Mix master=0.31 guitar=0.42\n";
            }
            const auto result = run_interactive_song(files, playback_config, choice->value, GameInputIdentity{0x0738, 0x4161},
                std::nullopt, false, false, false, true, std::nullopt, false, false, false, false, 0,
                false, false, std::nullopt, 0, false, &window, std::nullopt, std::nullopt, nullptr, instrument,
                std::nullopt, std::nullopt, song_recovery, &attempts.front());
            const unsigned wanted = *song_recovery == RecoveryProbe::song_twice ? 2 :
                                    *song_recovery == RecoveryProbe::output_switch ? 1 : 0;
            if (result.cancelled || result.failed || !result.rating || !result.hits || result.misses ||
                result.audio_recoveries != wanted)
                throw std::runtime_error("Full song comparison did not complete all notes and recoveries");
            write_replay(*replay_record, files, choice->value, instrument, attempts);
            print_result(song->short_name, config, *choice, result);
            for (const auto time : attempts.front().recoveries)
                std::cout << "Recovered at media seconds: " << time << '\n';
            return 0;
        }
        if (probe_recovery) {
            if (practice || duo) throw std::invalid_argument("recovery probe requires solo Quickplay");
            RuntimeWindow window("RB4PC Recovery Regression", 1280, 720);
            for (const auto probe : {RecoveryProbe::audio, RecoveryProbe::controller, RecoveryProbe::audio_resume}) {
                const auto result = run_interactive_song(files, config, choice->value,
                    GameInputIdentity{0x0738, 0x4161}, std::nullopt, false, false, false, true,
                    std::nullopt, false, false, false, false, 0, false, false, std::nullopt, 0, false,
                    &window, std::nullopt, std::nullopt, nullptr, instrument, std::nullopt, std::nullopt, probe);
                if (!result.recovery_verified) throw std::runtime_error("recovery probe did not reach its transition");
                if (probe == RecoveryProbe::audio) {
                    if (result.exit != SongExit::restart || !result.cancelled ||
                        records.submit(song->short_name, choice->value, result, instrument))
                        throw std::runtime_error("audio failure saved a partial score or did not allow restart");
                    std::cout << "Audio failure offered restart and did not save a record\n";
                } else {
                    if (result.cancelled || result.failed || !result.rating || !result.hits || result.misses)
                        throw std::runtime_error("recovery did not complete the chart");
                    std::cout << (probe == RecoveryProbe::audio_resume ? "Audio resumed after countdown; " :
                                  "Controller reconnected; ") << result.hits << " hits, " << result.misses
                              << " misses, and " << result.score << " points\n";
                }
            }
            return 0;
        }
        if (probe_practice_pause && (!practice || !simulate_gip))
            throw std::invalid_argument("practice pause probe requires --practice and --simulate-gip");
        if ((probe_band_recovery || probe_band_baseline) && (!duo || !duo->simulate_band || !duo->bass_enabled ||
                                   !duo->drum_difficulty || !duo->vocal_difficulty))
            throw std::invalid_argument("Band recovery probe requires all four simulated parts");
        if (first_vocal_device || second_vocal_part) {
            if (!first_vocal_device || !second_vocal_device || !vocal_part || !second_vocal_part || practice || duo)
                throw std::invalid_argument("Duet requires --vocal-part PART --duet-part PART --duet-mics N N");
            play_vocal_duet(files, config, *vocal_part, *second_vocal_part, *first_vocal_device, *second_vocal_device);
            return 0;
        }
        if (duo && vocal_part) duo->vocal_part = *vocal_part;
        if (vocal_part && !duo && !practice) {
            RuntimeWindow window("RB4PC Quickplay Vocals", 1280, 720);
            const auto chart = build_vocal_chart(parse_standard_midi(files.midi), *vocal_part);
            (void)play_vocals(files, config, window, chart);
            return 0;
        }
        if (duo) {
            if (practice || simulate_gip || injected_delay)
                throw std::invalid_argument("local duo simulation uses guitar and bass in Quickplay");
            RuntimeWindow window("RB4PC Local Guitar and Bass", 1280, 720);
            std::vector<ReplayAttempt> attempts(replay_record ? 1 : 0);
            duo->simulate_bass_overdrive = probe_band_recovery || probe_band_baseline;
            const auto result = play_duo(files, config, choice->value, window, *duo, instrument,
                probe_band_recovery ? std::optional{RecoveryProbe::band_twice} : std::nullopt,
                replay_record ? &attempts.front() : nullptr);
            if (replay_record) write_replay(*replay_record, files, choice->value, instrument, attempts);
            if (probe_band_recovery) {
                if (result.audio_recoveries != 2 || result.active_overdrive_recoveries != 2)
                    throw std::runtime_error("Band recovery did not preserve active Overdrive at both failures");
                std::cout << "Band recovery events: " << result.audio_recoveries
                          << "; events with active Overdrive: " << result.active_overdrive_recoveries << '\n';
            }
            print_result(song->short_name, config, *choice, result);
            const auto bad_part = [](const auto& part) { return part && (part->hits == 0 || part->misses); };
            if (duo->vocal_difficulty) std::cout << "Vocal part: " << vocal_part_label(duo->vocal_part) << '\n';
            if (duo->simulate_band && (!result.hits || result.misses ||
                bad_part(result.duo_bass) || bad_part(result.band_drums) || bad_part(result.band_vocals)))
                throw std::runtime_error("simulated band did not complete all selected charts");
            if (!duo->simulate_bass_gip && !result.cancelled) {
                SoftwareFramebuffer framebuffer(1280, 720);
                bool close = false;
                window.run_frames("RB4PC Band Results", framebuffer, [&] {
                    render_result(framebuffer, song->short_name, *choice, result, false, "ENTER OR ESC EXIT");
                    return !close;
                }, [&](MenuKey key) { close = key == MenuKey::confirm || key == MenuKey::back; });
            }
            return result.cancelled ? 1 : 0;
        }
        if (practice) {
            practice->speed_percent = practice_speed;
            run_practice(files, config, choice->value, *practice, nullptr, simulate_gip,
                         static_cast<std::size_t>(practice_loops), instrument, probe_practice_pause, probe_practice_pause, practice_note_report, practice_hit_limit, replay_record ? &replays : nullptr);
            if (replay_record) write_replay(*replay_record, files, choice->value, instrument, replays);
            return 0;
        }
        if (injected_delay && !simulate_gip) throw std::invalid_argument("--gip-delay-ms requires --simulate-gip");
        std::optional<GameInputIdentity> simulated;
        if (simulate_gip) simulated = GameInputIdentity{0x0738, 0x4161};
        if (replay_record) {
            RuntimeWindow window("RB4PC Replay Recording", 1280, 720);
            if (record_restart)
                (void)run_interactive_song(files, config, choice->value, simulated, std::nullopt, false, false, false,
                    simulate_gip, std::nullopt, false, false, false, false, 0, false, false, std::nullopt, 0, false,
                    &window, injected_delay, std::nullopt, nullptr, instrument, std::nullopt, SongExit::restart,
                    std::nullopt, &replays.emplace_back());
            auto result = run_interactive_song(files, config, choice->value, simulated, std::nullopt, false, false, false,
                    simulate_gip, std::nullopt, false, false, false, false, 0, false, false, std::nullopt, 0, false,
                    &window, injected_delay, std::nullopt, nullptr, instrument, std::nullopt, std::nullopt, std::nullopt,
                    &replays.emplace_back());
            write_replay(*replay_record, files, choice->value, instrument, replays);
            print_result(song->short_name, config, *choice, result);
            (void)save_record(records, song->short_name, choice->value, result, instrument);
            return 0;
        }
        auto result = run_interactive_song(files, config, choice->value, simulated, std::nullopt,
                                                false, false, false, simulate_gip,
                                                std::nullopt, false, false, false, false, 0,
                                                false, false, std::nullopt, 0, true, nullptr, injected_delay, std::nullopt, nullptr, instrument);
        print_result(song->short_name, config, *choice, result);
        (void)save_record(records, song->short_name, choice->value, result, instrument);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "rb4pc-launcher: " << error.what() << '\n';
        return 1;
    }
}
