#pragma once

#include "rb4pc/runtime/app_config.hpp"
#include "rb4pc/runtime/vocal_session.hpp"
#include "rb4pc/runtime/five_fret_chart.hpp"
#include "rb4pc/runtime/five_fret_session.hpp"
#include "rb4pc/runtime/mogg_audio_output.hpp"
#include "rb4pc/runtime/song_directory.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

namespace rb4pc::runtime {
class RuntimeWindow;

struct SustainReleaseResult {
    std::uint64_t note_tick = 0;
    double released_at = 0;
    double ends_at = 0;
    std::uint64_t points_at_release = 0;
    std::uint64_t points_at_end = 0;
};

struct MultiplierTestResult {
    unsigned peak = 1;
    unsigned after_miss = 0;
    unsigned combined_overdrive = 0;
    std::uint64_t multiplied_sustain_points = 0;
};

enum class FiveFretInstrument { guitar, bass, drums };

[[nodiscard]] constexpr std::string_view instrument_label(FiveFretInstrument instrument) {
    switch (instrument) {
        case FiveFretInstrument::guitar: return "GUITAR";
        case FiveFretInstrument::bass: return "BASS";
        case FiveFretInstrument::drums: return "DRUMS";
    }
    return {};
}

enum class SongExit { result, restart, catalog };
enum class RecoveryProbe { controller, audio, audio_resume, band_twice, band_boundaries, song_baseline, song_twice, output_switch };

struct PracticeNoteJudgement {
    std::uint64_t source_tick;
    double chart_seconds;
    std::uint8_t lanes;
    bool hit;
    std::uint8_t vocal_feedback = 0;
};

struct PracticeInterval {
    double start_seconds;
    double end_seconds;
    unsigned speed_percent = 100;
    std::size_t attempt = 1;
    std::optional<std::array<std::size_t, 2>> previous_hits_and_misses;
    std::vector<PracticeNoteJudgement> previous_notes;
    bool adaptive = false;
    unsigned qualifying_loops = 0;
};

struct ReplayFrame {
    double chart_seconds;
    ControllerState controller;
};

struct ReplayBandTrack {
    ChartDifficulty difficulty = ChartDifficulty::expert;
    std::vector<ReplayFrame> frames;
    std::vector<ChordState> states;
    std::uint64_t score = 0;
};

struct ReplayVocalSample {
    double from;
    double until;
    std::optional<double> pitch;
    bool voiced;
};

struct ReplayVocalTrack {
    VocalPart part = VocalPart::lead;
    double tolerance = 0.75;
    std::vector<ReplayVocalSample> samples;
    std::uint64_t score = 0;
    std::size_t hits = 0;
};

struct ReplayAttempt {
    std::optional<PracticeInterval> practice;
    std::vector<ReplayFrame> frames;
    std::vector<ChordState> states;
    std::uint64_t score = 0;
    unsigned pauses = 0;
    bool fail_on_empty = true;
    bool synthetic_solo = false;
    std::optional<ReplayBandTrack> bass, drums;
    std::optional<ReplayVocalTrack> vocals;
    std::vector<double> recoveries;
    SongExit exit = SongExit::result;
};

struct PreparedPractice {
    TimedFiveFretChart chart;
    PreparedPracticeAudio audio;
    std::unique_ptr<GameInputStratocaster> guitar;
};

[[nodiscard]] PreparedPractice prepare_practice(const SongDirectoryFiles& files, const AppConfig& config,
                                                ChartDifficulty difficulty, const PracticeInterval& interval,
                                                FiveFretInstrument instrument = FiveFretInstrument::guitar);

struct LocalDuoOptions {
    bool simulate_keyboard = false;
    bool simulate_bass_gip = false;
    std::optional<ChartDifficulty> bass_difficulty;
    std::optional<ChartDifficulty> drum_difficulty;
    std::optional<ChartDifficulty> vocal_difficulty;
    bool simulate_band = false;
    bool bass_enabled = true;
    VocalPart vocal_part = VocalPart::lead;
    bool simulate_bass_overdrive = false;
};

struct LocalDuoPlayerResult {
    std::size_t hits = 0;
    std::size_t misses = 0;
    std::uint64_t score = 0;
    unsigned performance = 50;
    StarRating rating;
};

struct InteractiveSongResult {
    double seconds = 0.0;
    std::size_t hits = 0;
    std::size_t misses = 0;
    std::uint64_t score = 0;
    std::size_t guitar_mute_events = 0;
    bool cancelled = false;
    std::array<std::size_t, 5> controller_fret_hits{};
    std::size_t detected_stratocasters = 0;
    std::array<std::uint8_t, 5> simulated_strum_directions{};
    std::uint64_t whammy_frames = 0;
    OverdriveState overdrive;
    std::size_t authored_overdrive_phrases = 0;
    std::size_t solo_tap_hits = 0;
    std::uint8_t solo_tap_lanes = 0;
    std::size_t authored_solo_sections = 0;
    bool synthetic_solo_section = false;
    std::vector<SoloResult> solo_results;
    std::size_t solo_progress_frames = 0;
    std::size_t hammer_on_hits = 0;
    std::size_t pull_off_hits = 0;
    std::optional<std::uint64_t> first_ascending_hammer_on_tick;
    std::uint64_t sustain_score = 0;
    std::optional<SustainReleaseResult> sustain_release;
    MultiplierTestResult multiplier_test;
    std::optional<StarRating> rating;
    unsigned performance = 50;
    bool failed = false;
    unsigned minimum_performance = 50;
    unsigned full_performance_recoveries = 0;
    unsigned peak_performance = 50;
    unsigned zero_performance_entries = 0;
    std::optional<double> first_overdrive_activation_seconds;
    SongExit exit = SongExit::result;
    double audio_elapsed_seconds = 0;
    std::size_t longest_streak = 0;
    FiveFretInstrument instrument = FiveFretInstrument::guitar;
    std::optional<std::uint64_t> previous_best;
    double audio_source_seconds = 0;
    double max_audio_step_ms = 0;
    std::optional<LocalDuoPlayerResult> duo_bass;
    bool pause_verified = false;
    std::optional<LocalDuoPlayerResult> band_drums;
    std::optional<LocalDuoPlayerResult> band_vocals;
    bool recovery_verified = false;
    std::vector<PracticeNoteJudgement> practice_notes;
    unsigned audio_recoveries = 0;
    unsigned active_overdrive_recoveries = 0;
    std::vector<double> audio_recovery_positions;
};

struct SimulatedSongPosition {
    std::uint64_t tick = 0, score = 0, sustain = 0;
    std::size_t hits = 0, misses = 0;
    double energy = 0;
    bool overdrive = false;
    unsigned held_frets = 0;
    bool operator==(const SimulatedSongPosition&) const = default;
};

struct SimulatedSongCheckpoint {
    std::optional<SimulatedSongPosition> restore;
    std::function<void(const SimulatedSongPosition&, bool)> observe;
};

[[nodiscard]] InteractiveSongResult run_interactive_song(
    const SongDirectoryFiles& files, const AppConfig& config = {},
    ChartDifficulty difficulty = ChartDifficulty::expert,
    std::optional<GameInputIdentity> simulated_stratocaster = std::nullopt,
    std::optional<std::size_t> simulated_solo_misses = std::nullopt,
    bool test_ascending_hammer_on = false, bool test_sustain_release = false, bool test_multiplier = false, bool simulate_full_song = false,
    std::optional<std::size_t> simulated_hit_limit = std::nullopt,
    bool test_performance_failure = false, bool test_performance_recovery = false, bool test_repeated_recovery = false, bool test_failure_after_recovery = false, unsigned additional_drops = 0, bool test_close_zeroes = false, bool test_full_recovery_gold = false, std::optional<unsigned> simulated_overdrive_limit = std::nullopt, std::size_t simulated_overdrive_first_note = 0, bool show_end_screen = true, RuntimeWindow* shared_window = nullptr, std::optional<int> simulated_input_delay_ms = std::nullopt, std::optional<PracticeInterval> practice = std::nullopt, const PreparedPractice* prepared_practice = nullptr, FiveFretInstrument instrument = FiveFretInstrument::guitar, std::optional<LocalDuoOptions> duo = std::nullopt, std::optional<SongExit> transport_probe = std::nullopt, std::optional<RecoveryProbe> recovery_probe = std::nullopt, ReplayAttempt* replay = nullptr,
    const SimulatedSongCheckpoint* checkpoint = nullptr);

[[nodiscard]] InteractiveSongResult run_launcher_song(
    const SongDirectoryFiles& files, const AppConfig& config, ChartDifficulty difficulty, RuntimeWindow& window,
    FiveFretInstrument instrument = FiveFretInstrument::guitar, ReplayAttempt* replay = nullptr);

} // namespace rb4pc::runtime
