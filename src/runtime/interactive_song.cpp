#include <tuple>
#include "rb4pc/runtime/vocal_session.hpp"
#include "rb4pc/runtime/interactive_song.hpp"

#include "rb4pc/runtime/controller_icons.hpp"
#include "rb4pc/runtime/five_fret_import.hpp"
#include "rb4pc/runtime/five_fret_session.hpp"
#include "rb4pc/runtime/input.hpp"
#include "rb4pc/runtime/mogg_audio_output.hpp"
#include "rb4pc/runtime/mogg_parser.hpp"
#include "rb4pc/runtime/ui.hpp"
#include "rb4pc/runtime/text.hpp"
#include "rb4pc/runtime/window.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <numbers>
#include <mutex>
#include <iostream>
#include <locale>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

namespace rb4pc::runtime {
namespace {
struct GameplayHudArtwork {
    DecodedArtwork performance;
    DecodedArtwork multiplier;
    DecodedArtwork overdrive;
};

struct GameplayEffects {
    using Curve = std::vector<std::pair<double, double>>;
    DecodedArtwork flash;
    Curve hit;
    Curve activation;
};

GameplayEffects load_gameplay_effects(const ArchiveFileSystem& archive, std::string_view path,
                                      std::string_view flash) {
    const auto size = archive.file_size(path);
    if (!size || !*size || *size > 2048)
        throw std::runtime_error("Missing or invalid gameplay curves");
    const auto data = archive.read(path, 0, static_cast<std::size_t>(*size));
    std::istringstream input(std::string(reinterpret_cast<const char*>(data.data()), data.size()));
    input.imbue(std::locale::classic());
    std::string token;
    if (!(input >> token) || token != "RB4PC-GAMEPLAY-CURVES-1")
        throw std::runtime_error("Invalid gameplay curve signature");
    const auto read_curve = [&](std::string_view label) {
        unsigned count = 0;
        if (!(input >> token >> count) || token != label || count < 2 || count > 32)
            throw std::runtime_error("Invalid gameplay curve: " + std::string(label));
        GameplayEffects::Curve curve;
        for (unsigned i = 0; i < count; ++i) {
            double time = 0, gain = 0;
            if (!(input >> time >> gain) || !std::isfinite(time) || !std::isfinite(gain) ||
                time < 0 || time > 3 || gain < 0 || gain > 1 ||
                (i == 0 ? time != 0 : time <= curve.back().first))
                throw std::runtime_error("Invalid gameplay key: " + std::string(label));
            curve.emplace_back(time, gain);
        }
        if (curve.back().second != 0) throw std::runtime_error("Gameplay pulse must end at zero");
        return curve;
    };
    auto hit = read_curve("hit");
    auto activation = read_curve("overdrive");
    if (input >> token) throw std::runtime_error("Unexpected gameplay curve data");
    auto texture = decode_artwork_texture(archive, flash);
    for (auto& pixel : texture.pixels) {
        const auto alpha = ((pixel >> 24) * ((pixel >> 16) & 255U)) / 255U;
        pixel = (alpha << 24) | 0xffffffU;
    }
    return {std::move(texture), std::move(hit), std::move(activation)};
}

std::uint8_t effect_intensity(const GameplayEffects::Curve& curve,
                              const std::optional<double>& started, double now) {
    if (!started) return 0;
    const auto elapsed = now - *started;
    if (elapsed < 0 || elapsed >= curve.back().first) return 0;
    const auto next = std::upper_bound(curve.begin(), curve.end(), elapsed,
        [](double time, const auto& key) { return time < key.first; });
    const auto& [begin, first] = *(next - 1);
    const auto& [end, last] = *next;
    return static_cast<std::uint8_t>(std::lround(255 * std::lerp(first, last, (elapsed - begin) / (end - begin))));
}

const char* instrument_track(FiveFretInstrument instrument) {
    switch (instrument) {
        case FiveFretInstrument::guitar: return "PART GUITAR";
        case FiveFretInstrument::bass: return "PART BASS";
        case FiveFretInstrument::drums: return "PART DRUMS";
    }
    throw std::invalid_argument("unsupported instrument");
}
}

InteractiveSongResult run_interactive_song(
    const SongDirectoryFiles& files, const AppConfig& config, ChartDifficulty difficulty,
    std::optional<GameInputIdentity> simulated_stratocaster,
    std::optional<std::size_t> simulated_solo_misses, bool test_ascending_hammer_on,
    bool test_sustain_release, bool test_multiplier, bool simulate_full_song,
    std::optional<std::size_t> simulated_hit_limit, bool test_performance_failure, bool test_performance_recovery, bool test_repeated_recovery, bool test_failure_after_recovery, unsigned additional_drops, bool test_close_zeroes, bool test_full_recovery_gold, std::optional<unsigned> simulated_overdrive_limit, std::size_t simulated_overdrive_first_note, bool show_end_screen, RuntimeWindow* shared_window, std::optional<int> simulated_input_delay_ms, std::optional<PracticeInterval> practice, const PreparedPractice* prepared_practice, FiveFretInstrument instrument, std::optional<LocalDuoOptions> duo, std::optional<SongExit> transport_probe, std::optional<RecoveryProbe> recovery_probe, ReplayAttempt* replay, const SimulatedSongCheckpoint* checkpoint) {
    if (test_multiplier && !simulated_stratocaster)
        throw std::invalid_argument("multiplier test requires a simulated Stratocaster");
    if (test_ascending_hammer_on && !simulated_stratocaster)
        throw std::invalid_argument("ascending hammer-on test requires a simulated Stratocaster");
    if (simulated_stratocaster && !is_xbox_one_stratocaster(*simulated_stratocaster))
        throw std::invalid_argument("simulated device is not a supported Stratocaster");

    if (duo && (practice || simulated_stratocaster || (instrument == FiveFretInstrument::bass && duo->bass_enabled) ||
                (instrument == FiveFretInstrument::drums && duo->drum_difficulty)))
        throw std::invalid_argument("local band requires distinct instruments in Quickplay");

    const auto devices = simulated_stratocaster || practice ? std::nullopt : enumerate_gameinput_devices();
    std::optional<GameInputStratocaster> gameinput_guitar;
    if (!simulated_stratocaster && !prepared_practice) gameinput_guitar.emplace();
    const auto* guitar_input = prepared_practice ? prepared_practice->guitar.get()
                                                 : gameinput_guitar ? &*gameinput_guitar : nullptr;
    const auto detected_stratocasters = devices
        ? static_cast<std::size_t>(std::count_if(devices->begin(), devices->end(), is_xbox_one_stratocaster))
        : 0;
    if (practice.has_value() != (prepared_practice != nullptr))
        throw std::invalid_argument("practice requires prepared audio and chart");
    auto chart = prepared_practice ? prepared_practice->chart :
        import_five_fret_midi(files.midi, instrument_track(instrument), difficulty).chart;
    const auto ogg_header = prepared_practice ? std::nullopt :
        std::optional{inspect_ogg_vorbis(files.mogg, parse_mogg_header(files.mogg).ogg_offset)};
    const auto sample_rate = prepared_practice ? prepared_practice->audio.sample_rate : ogg_header->sample_rate;
    constexpr double simulation_tick_seconds = 0.005;
    const auto restored = checkpoint ? checkpoint->restore : std::nullopt;
    const auto resume_frame = restored ? static_cast<std::uint64_t>(std::ceil(restored->tick * simulation_tick_seconds * sample_rate)) : 0;
    if (checkpoint && (!simulated_stratocaster || !simulate_full_song || practice || duo || !shared_window ||
                       (restored && resume_frame >= ogg_header->final_granule)))
        throw std::invalid_argument("Checkpoint needs a full solo GIP simulation and a valid media position");
    std::atomic<bool> rebuilding = restored.has_value();
    const bool deterministic_song = checkpoint || recovery_probe == RecoveryProbe::song_baseline || recovery_probe == RecoveryProbe::song_twice ||
                                    recovery_probe == RecoveryProbe::output_switch;
    std::array<std::uint64_t, 2> song_losses{};
    if (recovery_probe == RecoveryProbe::song_twice) {
        const auto duration = static_cast<double>(ogg_header->final_granule) / sample_rate;
        double span = 0;
        for (const auto& chord : chart.chords) {
            const auto length = chord.end_seconds - chord.start_seconds;
            if (length > span && chord.start_seconds > 2 && chord.end_seconds < duration - 2) {
                span = length;
                song_losses[0] = static_cast<std::uint64_t>((chord.start_seconds + length / 2) * sample_rate);
            }
        }
        if (span < 0.25) throw std::invalid_argument("Song recovery comparison needs a sustained note");
        song_losses[1] = ogg_header->final_granule - sample_rate / 2;
    }
    if (simulated_hit_limit && (!simulated_stratocaster || !simulate_full_song ||
                                *simulated_hit_limit >= chart.chords.size()))
        throw std::invalid_argument("hit limit requires a full simulated song and must leave at least one miss");
    const auto authored_solo_sections = chart.solo_sections.size();
    if (simulated_solo_misses) {
        if (!simulated_stratocaster || authored_solo_sections == 0)
            throw std::invalid_argument("solo miss simulation requires an authored solo");
        const auto [first, end] = chart.solo_sections.front();
        if (*simulated_solo_misses > end - first)
            throw std::invalid_argument("simulated misses exceed first solo chord count");
    }
    const bool synthetic_solo_section = simulated_stratocaster && authored_solo_sections == 0;
    if (synthetic_solo_section)
        chart.solo_sections.emplace_back(0, std::min<std::size_t>(32, chart.chords.size()));
    if (test_ascending_hammer_on) {

        bool has_ascending_note = false;
        for (std::size_t index = 1; index < chart.chords.size(); ++index) {
            if (chart.chords[index].hopo && !chart.is_solo_note(index) &&
                chart.chords[index].lane_mask > std::bit_floor(chart.chords[index - 1].lane_mask)) {
                has_ascending_note = true;
                break;
            }
        }
        if (!has_ascending_note) throw std::invalid_argument("chart has no ascending HOPO outside a solo");
    }
    std::optional<std::size_t> release_chord;
    std::uint8_t release_fret = 0;
    if (test_sustain_release) {
        if (!simulated_stratocaster) throw std::invalid_argument("sustain release test requires a simulated Stratocaster");
        const auto& chords = chart.chords;
        for (std::size_t index = 0; index + 1 < chords.size(); ++index) {
            const auto& chord = chords[index];
            if (chord.end_seconds - chord.start_seconds < 0.25)
                continue;
            if (!release_chord) release_chord = index;
            if ((index == 0 || chords[index - 1].end_seconds <= chord.start_seconds) &&
                chords[index + 1].start_seconds >= chord.end_seconds) {
                release_chord = index;
                break;
            }
        }
        if (!release_chord) throw std::invalid_argument("chart has no long sustain for the release test");
        const auto& chord = chords[*release_chord];
        for (std::size_t lane = 0; lane < chord.lane_end_seconds.size(); ++lane)
            if ((chord.lane_mask & (1U << lane)) != 0 && chord.lane_end_seconds[lane] == chord.end_seconds)
                release_fret = static_cast<std::uint8_t>(1U << lane);
    }
    const bool fail_on_empty = !practice && !config.no_fail && (!simulated_stratocaster || test_performance_failure || test_performance_recovery ||
                               (simulate_full_song && !simulated_hit_limit));
    if (replay) {

        replay->practice = practice;
        replay->fail_on_empty = fail_on_empty;
        replay->synthetic_solo = synthetic_solo_section;
    }
    FiveFretSession session(std::move(chart), default_xinput_five_fret_profile(), !duo && fail_on_empty,
                            instrument == FiveFretInstrument::drums);
    std::optional<HighwayArtwork> highway_artwork;
    std::optional<DecodedArtwork> static_scene;
    std::optional<GameplayHudArtwork> hud_artwork;
    std::optional<GameplayEffects> effects;
    std::array<std::optional<double>, 5> hit_effect_started;
    std::optional<double> activation_effect_started;
    if (instrument == FiveFretInstrument::guitar) {
        const auto header = profile_file("catalog_pc.hdr");
        if (std::filesystem::exists(header)) {
            const auto archive = ArchiveFileSystem::mount(header);
            highway_artwork = load_highway_artwork(archive);
            static_scene = load_static_gameplay_scene(archive);
            constexpr std::string_view curves = "pc/songs_download/catalog/gameplay/curves.txt";
            constexpr std::string_view flash = "pc/songs_download/catalog/gameplay/hit_flash.png_pc";
            if (archive.contains(curves))
                effects = load_gameplay_effects(archive, curves, flash);
            constexpr std::string_view performance = "pc/songs_download/catalog/gameplay/performance_meter.png";
            constexpr std::string_view multiplier = "pc/songs_download/catalog/gameplay/multiplier.png_pc";
            constexpr std::string_view overdrive = "pc/songs_download/catalog/gameplay/overdrive_meter.png_pc";
            if (archive.contains(performance) || archive.contains(multiplier) || archive.contains(overdrive)) {
                hud_artwork = GameplayHudArtwork{decode_artwork_texture(archive, performance),
                    decode_artwork_texture(archive, multiplier), decode_artwork_texture(archive, overdrive)};
            }
        }
    }
    std::optional<FiveFretSession> bass_session, drums_session;
    std::optional<VocalSession> vocal_session;
    std::optional<VocalMicrophone> vocal_microphone;
    std::vector<std::optional<double>> simulated_vocal_pitches;
    std::optional<SoftwareFramebuffer> drums_panel, vocal_panel;
    std::optional<SoftwareFramebuffer> guitar_panel, bass_panel;
    if (duo) {
        const auto players = 1U + static_cast<unsigned>(duo->bass_enabled) +
                             static_cast<unsigned>(duo->drum_difficulty.has_value()) +
                             static_cast<unsigned>(duo->vocal_difficulty.has_value());
        const auto width = 1280U / players;
        guitar_panel.emplace(width, 720);
        if (duo->bass_enabled) {
            auto bass = import_five_fret_midi(files.midi, "PART BASS", duo->bass_difficulty.value_or(difficulty)).chart;
            bass_session.emplace(std::move(bass), default_xinput_five_fret_profile(), false);
            if (replay) replay->bass.emplace().difficulty = duo->bass_difficulty.value_or(difficulty);
            bass_panel.emplace(width, 720);
        }
        if (duo->drum_difficulty) {
            auto drums = import_five_fret_midi(files.midi, "PART DRUMS", *duo->drum_difficulty).chart;
            drums_session.emplace(std::move(drums), default_xinput_five_fret_profile(), false, true);
            if (replay) replay->drums.emplace().difficulty = *duo->drum_difficulty;
            drums_panel.emplace(width, 720);
        }
        if (duo->vocal_difficulty) {
            auto vocals = build_vocal_chart(parse_standard_midi(files.midi), duo->vocal_part);
            if (vocals.notes.empty()) throw std::runtime_error("The band song has no playable vocals");
            constexpr std::array tolerance{1.5, 1.0, 0.75, 0.5};
            const auto vocal_tolerance = tolerance.at(static_cast<std::size_t>(*duo->vocal_difficulty));
            vocal_session.emplace(std::move(vocals), vocal_tolerance);
            if (replay) {
                replay->vocals.emplace().part = duo->vocal_part;
                replay->vocals->tolerance = vocal_tolerance;
            }
            if (duo->simulate_band) {
                for (const auto& note : vocal_session->chart().notes)
                    simulated_vocal_pitches.push_back(detect_simulated_vocal_pitch(note.pitch));
            } else {
                vocal_microphone.emplace(config.microphone_index);
            }
            vocal_panel.emplace(width, 720);
        }
    }
    std::size_t next_duo_guitar = 0, next_duo_bass = 0;
    bool guitar_duo_up = false, bass_duo_up = false;
    std::size_t next_band_drum = 0;
    std::uint8_t band_held_drums = 0;
    double last_vocal_time = 0;
    std::size_t next_vocal_gain_note = 0;
    std::array<std::atomic<float>, 4> user_stem_gains{1.0F, 1.0F, 1.0F, 1.0F};
    std::atomic<float> vocal_level = 1.0F;
    std::size_t bass_misses = 0, drums_misses = 0;
    std::atomic<float> bass_level = 1, drums_level = 1;
    SoftwareFramebuffer framebuffer(1280, 720);
    std::atomic<std::uint64_t> completed_frames = resume_frame;
    std::atomic<bool> cancel = false, pause_audio = false;
    SongExit exit = SongExit::result;
    bool pause_menu = false;
    std::size_t pause_selection = 0;
    std::uint16_t previous_menu_buttons = 0xffff;
    std::optional<MenuKey> keyboard_menu_key;
    bool keyboard_pause = false;
    bool pause_verified = false;
    bool recovery_verified = false;
    bool controller_seen = false;
    bool wrong_controller_ignored = false, held_controller_blocked = false;
    bool waiting_for_controller = false;
    std::optional<std::chrono::steady_clock::time_point> simulated_disconnect;
    std::optional<std::uint64_t> disconnected_audio_frame;
    std::optional<std::chrono::steady_clock::time_point> probe_pause_start;
    std::optional<std::uint64_t> probe_paused_frame;
    constexpr std::array pause_labels{"RESUME", "RESTART SONG", "SONG LIBRARY"};
    constexpr std::array pause_actions{SongExit::result, SongExit::restart, SongExit::catalog};
    std::atomic<bool> playback_done = false, playback_failed = false, resume_audio = false;
    constexpr int no_output_change = -2;
    constexpr int default_output = -1;
    const auto output_count = shared_window && !prepared_practice ? mogg_output_device_count() : 0U;
    std::atomic<int> requested_output = no_output_change;
    const auto output_names = mogg_output_device_names();
    const auto preferred_output = find_mogg_output_device(config.audio_output_name);
    std::atomic<int> current_output = preferred_output ? static_cast<int>(*preferred_output) : default_output;
    std::atomic<bool> changing_output = false;
    bool switch_probe_sent = false;
    std::optional<std::chrono::steady_clock::time_point> recovery_deadline;
    std::uint64_t recovery_frame = 0;
    unsigned audio_recoveries = 0, active_overdrive_recoveries = 0;
    std::vector<double> audio_recovery_positions;
    const auto snapshot = [&] {
        const auto instrument_state = [](const FiveFretSession* player) {
            using State = std::tuple<std::uint64_t, std::size_t, std::size_t, std::size_t, double, bool, std::size_t, std::size_t, std::uint64_t>;
            if (!player) return State{};
            const auto& gameplay = player->gameplay();
            const auto& overdrive = player->overdrive();
            return State{player->score(), gameplay.streak(), gameplay.hit_count(), gameplay.miss_count(),
                         overdrive.energy, overdrive.active, overdrive.activations, overdrive.earned_phrases, overdrive.bonus_score};
        };
        return std::tuple{instrument_state(&session), instrument_state(bass_session ? &*bass_session : nullptr),
                          instrument_state(drums_session ? &*drums_session : nullptr),
                          vocal_session ? vocal_session->score() : 0, vocal_session ? vocal_session->hits() : 0};
    };
    auto recovery_snapshot = snapshot();
    std::atomic<float> guitar_level = 1.0F;
    std::atomic<float> guitar_whammy = 0.0F;
    std::uint64_t whammy_frames = 0;
    bool simulated_tilt_released = false;
    std::mutex error_mutex;
    std::string playback_error;
    std::optional<std::uint32_t> active_controller_index;
    std::size_t observed_misses = 0;
    std::size_t guitar_mute_events = 0;
    std::array<std::size_t, 5> controller_fret_hits{};
    std::array<std::uint8_t, 5> simulated_strum_directions{};
    std::size_t next_simulated_chord = 0;
    std::size_t simulated_fret_bank = 5;
    std::uint8_t simulated_held_lanes = 0;
    bool simulation_complete = false;
    unsigned minimum_performance = 50;
    unsigned peak_performance = 50;
    unsigned previous_performance = 50;
    unsigned zero_performance_entries = 0;
    std::optional<double> first_overdrive_activation_seconds;
    unsigned full_performance_recoveries = 0;
    bool recovering_from_zero = false;
    const std::size_t second_drop_start = test_full_recovery_gold ? 326 : 100;
    const std::size_t second_drop_end = second_drop_start + 20;
    constexpr std::size_t fourth_drop_start = 600;
    constexpr std::size_t fourth_drop_end = fourth_drop_start + 20;
    const std::size_t third_drop_start = test_full_recovery_gold ? 562 : 400;
    const std::size_t third_drop_end = third_drop_start + 20;
    const std::size_t recovery_misses = (!test_failure_after_recovery && (config.no_fail || simulate_full_song)) ? 10 : 6;
    const std::size_t recovery_hits = config.no_fail ? 50 : 5;
    std::optional<StarRating> final_rating;
    bool skipped_multiplier_note = false;
    MultiplierTestResult multiplier_test;
    std::size_t solo_tap_hits = 0;
    std::size_t solo_progress_frames = 0;
    std::size_t hammer_on_hits = 0;
    std::size_t pull_off_hits = 0;
    std::optional<std::uint64_t> first_ascending_hammer_on_tick;
    std::optional<std::uint64_t> sustain_points_at_hit;
    std::optional<SustainReleaseResult> sustain_release;
    std::optional<std::chrono::steady_clock::time_point> simulation_result_until;
    std::uint8_t solo_tap_lanes = 0;
    std::optional<std::chrono::steady_clock::time_point> first_audio_progress;
    std::chrono::steady_clock::time_point last_audio_progress;
    std::uint64_t max_audio_step = 0;
    std::thread audio([&] {
        while (rebuilding.load() && !cancel.load()) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        std::uint64_t start_frame = resume_frame;
        unsigned injected_failures = 0;
        while (!cancel.load()) {
            try {
                const auto progress = [&](std::uint64_t relative_frames) {
                    const auto frames = start_frame + relative_frames;
                    last_audio_progress = std::chrono::steady_clock::now();
                    if (!first_audio_progress) first_audio_progress = last_audio_progress;
                    max_audio_step = std::max(max_audio_step, frames - completed_frames.load());
                    completed_frames.store(frames);
                    const bool first_loss = injected_failures == 0 &&
                        ((recovery_probe == RecoveryProbe::audio && frames >= sample_rate) ||
                         (recovery_probe == RecoveryProbe::audio_resume && frames >= sample_rate * 6ULL) ||
                         (recovery_probe == RecoveryProbe::band_twice && frames >= sample_rate * 23ULL / 4));
                    const bool second_loss = injected_failures == 1 && recovery_probe == RecoveryProbe::band_twice &&
                        frames >= sample_rate * 25ULL / 4;
                    const std::array boundary_frames{
                        sample_rate * 51ULL / 10, sample_rate * 7ULL, ogg_header && ogg_header->final_granule > sample_rate / 8 ?
                        ogg_header->final_granule - sample_rate / 8 : 0ULL};
                    const bool boundary_loss = recovery_probe == RecoveryProbe::band_boundaries &&
                        injected_failures < boundary_frames.size() && frames >= boundary_frames[injected_failures];
                    const bool song_loss = recovery_probe == RecoveryProbe::song_twice &&
                        injected_failures < song_losses.size() && frames >= song_losses[injected_failures];
                    if (requested_output.load() != no_output_change) {
                        changing_output.store(true);
                        throw std::runtime_error("Changing audio output");
                    }
                    if (first_loss || second_loss || boundary_loss || song_loss) {
                        ++injected_failures;
                        throw std::runtime_error("Simulated audio device loss");
                    }
                };
                const auto cancelled = [&] { return cancel.load(); };
                const auto paused = [&] { return pause_audio.load(); };
                if (prepared_practice) {
                    play_prepared_practice(prepared_practice->audio, progress, cancelled, paused, 0, preferred_output);
                } else {
                    const auto route = current_output.load();
                    const auto endpoint = route < 0 ? std::nullopt : std::optional<unsigned>{static_cast<unsigned>(route)};
                    if (recovery_probe == RecoveryProbe::output_switch && endpoint)
                        std::cout << "Audio output switched to waveOut index " << *endpoint << " at frame " << start_frame << '\n';
                    whammy_frames = play_mogg_blocking(files.mogg, files.mix_metadata, {}, progress, cancelled, paused, [&] {
                        MoggMixConfig mix_config{config.stem_levels};
                        const auto [guitar, inserted] = mix_config.stem_levels.try_emplace(instrument == FiveFretInstrument::drums ? "drum" : instrument == FiveFretInstrument::bass ? "bass" : "guitar", 1.0F);
                        (void)inserted;
                        guitar->second *= guitar_level.load();
                        if (duo) {
                            if (bass_session) mix_config.stem_levels.try_emplace("bass", 1.0F).first->second *= bass_level.load();
                            if (drums_session) mix_config.stem_levels.try_emplace("drum", 1.0F).first->second *= drums_level.load();
                        }
                        std::array<float, 4> levels{};
                        for (std::size_t i = 0; i < levels.size(); ++i) levels[i] = user_stem_gains[i].load();
                        if (vocal_session) levels[3] *= vocal_level.load();
                        apply_live_stem_gains(mix_config, levels);
                        mix_config.master_level = config.master_volume;
                        if (instrument == FiveFretInstrument::guitar) mix_config.guitar_whammy = guitar_whammy.load();
                        return mix_config;
                    }, start_frame ? std::optional{MoggPlaybackRange{start_frame, ogg_header->final_granule, 100}}
                                   : std::nullopt, endpoint);
                }
                break;
            } catch (const std::exception& error) {
                {
                    std::lock_guard lock(error_mutex);
                    playback_error = error.what();
                }
                playback_failed.store(true);
                if (!shared_window || prepared_practice) break;
                while (!resume_audio.load() && !cancel.load()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
                if (cancel.load()) break;
                start_frame = completed_frames.load();
                if (changing_output.exchange(false)) current_output.store(requested_output.exchange(no_output_change));
                resume_audio.store(false);
                playback_failed.store(false);
                if (start_frame >= ogg_header->final_granule) break;
            }
        }
        playback_done.store(true);
    });
    try {
        const auto* title = difficulty == ChartDifficulty::easy
            ? "RB4PC Interactive Song - Easy"
            : difficulty == ChartDifficulty::medium ? "RB4PC Interactive Song - Medium"
            : difficulty == ChartDifficulty::hard ? "RB4PC Interactive Song - Hard"
                                                 : "RB4PC v0.160.0 Interactive Song";
        const auto scripted_lanes = [](const FiveFretSession& player, double seconds, std::size_t& next) {
            const auto& chords = player.gameplay().chart().chords;
            if (next >= chords.size() || chords[next].start_seconds > seconds) return std::uint8_t{0};
            return chords[next++].lane_mask;
        };
        const auto held_lanes = [](const FiveFretSession& player, double seconds, std::size_t next) {
            if (!next) return std::uint8_t{0};
            const auto& chord = player.gameplay().chart().chords[next - 1];
            std::uint8_t lanes = 0;
            for (std::size_t i = 0; i < chord.lane_end_seconds.size(); ++i)
                if (chord.lane_end_seconds[i] > seconds) lanes |= static_cast<std::uint8_t>(1U << i);
            return lanes;
        };
        const auto step = [&](double seconds, const ControllerState& input) {
            if (replay) replay->frames.push_back({seconds, input});
            return session.step_to(seconds, input);
        };
        std::uint64_t next_band_tick = 0;
        std::optional<LatencyDevice> latency_device;
        const auto frame_callback = [&] {
            if (simulation_result_until)
                return std::chrono::steady_clock::now() < *simulation_result_until;
            auto controllers = poll_controllers();
            const auto now = std::chrono::steady_clock::now();
            if (recovery_probe == RecoveryProbe::controller) {
                if (!simulated_disconnect && completed_frames.load() >= sample_rate) simulated_disconnect = now;
                const auto elapsed = simulated_disconnect ? now - *simulated_disconnect : std::chrono::steady_clock::duration::zero();
                controllers.clear();
                std::array<std::uint8_t, 10> payload{};
                if (!simulated_disconnect || elapsed >= std::chrono::milliseconds(400)) {
                    if (simulated_disconnect && elapsed < std::chrono::milliseconds(650)) {
                        payload[1] = 1;
                        payload[5] = 1;
                    }
                    auto expected = decode_stratocaster_gip(*simulated_stratocaster, 0x20, payload).value();
                    expected.index = 0;
                    controllers.push_back(expected);
                }
                if (simulated_disconnect) {
                    ControllerState other;
                    other.connected = true;
                    other.index = 1;
                    controllers.push_back(other);
                }
            }
            auto selected = select_connected_controller(controllers, active_controller_index);
            if (selected && active_controller_index && selected->index != *active_controller_index) {
                wrong_controller_ignored = true;
                selected.reset();
            }
            if (selected) active_controller_index = selected->index;
            const auto guitar = guitar_input ? guitar_input->poll() : std::nullopt;
            auto controller = guitar ? *guitar : selected.value_or(ControllerState{});
            auto keyboard = instrument == FiveFretInstrument::drums ? poll_drum_keyboard(config.drum_keys)
                                                                    : poll_keyboard(config.keyboard);
            if (recovery_probe == RecoveryProbe::output_switch && !switch_probe_sent && completed_frames.load() >= sample_rate * 2ULL) {
                switch_probe_sent = true;
                shared_window->post_key(0x75);
            }
            if (shared_window && playback_failed.load()) {
                framebuffer.clear(0xff0e1219);
                const auto now = std::chrono::steady_clock::now();
                render_text(framebuffer, changing_output.load() ? "SWITCHING AUDIO OUTPUT" : "AUDIO OUTPUT STOPPED", 80, 80, 0xffe15b64, 4);
                const auto key = std::exchange(keyboard_menu_key, std::nullopt);
                if (recovery_probe == RecoveryProbe::audio || key == MenuKey::back ||
                    key == MenuKey::reset || (prepared_practice && key == MenuKey::confirm)) {
                    exit = key == MenuKey::back ? SongExit::catalog : SongExit::restart;
                    recovery_verified = recovery_probe == RecoveryProbe::audio;
                    return false;
                }
                if (!prepared_practice && !recovery_deadline && !resume_audio.load() &&
                    (key == MenuKey::confirm || changing_output.load() || (recovery_probe == RecoveryProbe::audio_resume && audio_recoveries == 0) ||
                     ((recovery_probe == RecoveryProbe::band_twice || recovery_probe == RecoveryProbe::song_twice) && audio_recoveries < 2) ||
                     (recovery_probe == RecoveryProbe::band_boundaries && audio_recoveries < 3))) {
                    recovery_frame = completed_frames.load();
                    recovery_snapshot = snapshot();
                    recovery_deadline = now + std::chrono::seconds(3);
                }
                if (recovery_deadline) {
                    if (now >= *recovery_deadline) {
                        if (completed_frames.load() != recovery_frame)
                            throw std::runtime_error("Audio clock advanced during recovery countdown");
                        if (snapshot() != recovery_snapshot)
                            throw std::runtime_error("Player state changed during audio recovery");
                        ++audio_recoveries;
                        audio_recovery_positions.push_back(static_cast<double>(recovery_frame) / sample_rate);
                        active_overdrive_recoveries += session.overdrive().active ||
                            (bass_session && bass_session->overdrive().active) ||
                            (drums_session && drums_session->overdrive().active);
                        recovery_verified = recovery_probe == RecoveryProbe::audio_resume || recovery_probe == RecoveryProbe::band_twice ||
                                            recovery_probe == RecoveryProbe::band_boundaries || recovery_probe == RecoveryProbe::song_twice ||
                                            recovery_probe == RecoveryProbe::output_switch;
                        recovery_deadline.reset();
                        resume_audio.store(true);
                    } else {
                        const auto remaining = std::chrono::ceil<std::chrono::seconds>(*recovery_deadline - now).count();
                        render_text(framebuffer, "RESUMING IN " + std::to_string(remaining), 80, 170, 0xfff0f2f5, 3);
                    }
                } else if (!resume_audio.load()) {
                    render_text(framebuffer, prepared_practice ? "ENTER RESTART    ESC SONG LIBRARY" :
                                "ENTER RESUME    R RESTART    ESC SONG LIBRARY", 80, 635, 0xfff0f2f5, 2);
                }
                return true;
            }
            if (shared_window && !playback_done.load() && (!simulated_stratocaster || recovery_probe == RecoveryProbe::controller)) {
                const auto& reconnect_device = guitar ? guitar : selected;
                const bool connected = reconnect_device.has_value();
                const bool neutral = connected && !reconnect_device->buttons && !reconnect_device->drum_cymbals &&
                    (!reconnect_device->stratocaster || (!reconnect_device->stratocaster->upper_frets &&
                                                        !reconnect_device->stratocaster->solo_frets));
                controller_seen |= connected;
                waiting_for_controller |= controller_seen && !connected;
                if (waiting_for_controller && simulated_disconnect && !disconnected_audio_frame &&
                    now - *simulated_disconnect >= std::chrono::milliseconds(120))
                    disconnected_audio_frame = completed_frames.load();
                if (waiting_for_controller) {
                    held_controller_blocked |= connected && !neutral;
                    pause_audio.store(true);
                    framebuffer.clear(0xff0e1219);
                    render_text(framebuffer, "CONTROLLER DISCONNECTED", 80, 80, 0xffe15b64, 4);
                    render_text(framebuffer, neutral ? "ENTER RESUME    ESC SONG LIBRARY" : connected ? "RELEASE FRETS AND STRUM    ESC SONG LIBRARY" :
                                "RECONNECT CONTROLLER    ESC SONG LIBRARY", 80, 635, 0xfff0f2f5, 2);
                    const auto key = std::exchange(keyboard_menu_key, std::nullopt);
                    if (key == MenuKey::back) {
                        exit = SongExit::catalog;
                        return false;
                    }
                    if (neutral && (key == MenuKey::confirm || recovery_probe == RecoveryProbe::controller)) {
                        if (recovery_probe == RecoveryProbe::controller &&
                            (!disconnected_audio_frame || completed_frames.load() != *disconnected_audio_frame ||
                             !wrong_controller_ignored || !held_controller_blocked))
                            throw std::runtime_error("Controller recovery did not preserve the clock, player slot and neutral input gate");
                        static_cast<void>(step(session.seconds(), *reconnect_device));
                        recovery_verified = recovery_probe == RecoveryProbe::controller;
                        if (recovery_verified) std::cout << "Controller recovery kept slot 0 and blocked held fret and strum until neutral\n";
                        waiting_for_controller = false;
                        pause_audio.store(false);
                    }
                    return true;
                }
            }
            if (shared_window) {
                const auto menu_buttons = static_cast<std::uint16_t>(
                    (selected ? selected->buttons : 0) | (guitar ? guitar->buttons : 0));
                const auto pressed = menu_buttons & ~previous_menu_buttons;
                previous_menu_buttons = menu_buttons;
                if (transport_probe && !pause_verified) {
                    const auto now = std::chrono::steady_clock::now();
                    if (!probe_pause_start && completed_frames.load() >= sample_rate) {
                        probe_pause_start = now;
                        keyboard_menu_key = MenuKey::back;
                    } else if (probe_pause_start && now - *probe_pause_start >= std::chrono::milliseconds(120) &&
                               !probe_paused_frame) {
                        probe_paused_frame = completed_frames.load();
                    } else if (probe_paused_frame && now - *probe_pause_start >= std::chrono::milliseconds(350)) {
                        if (!pause_menu || completed_frames.load() != *probe_paused_frame)
                            throw std::runtime_error("the audio clock advanced while paused");
                        pause_verified = true;
                        keyboard_menu_key = MenuKey::confirm;
                        if (*transport_probe == SongExit::restart) pause_selection = 1;
                        if (*transport_probe == SongExit::catalog) pause_selection = 2;
                    }
                }
                const auto key = std::exchange(keyboard_menu_key, std::nullopt);
                const bool toggle = std::exchange(keyboard_pause, false) || key == MenuKey::back || (pressed & 0x0010);
                if (pause_menu) {
                    if (playback_failed.load()) return false;
                    if (toggle || (pressed & 0x2000)) {
                        pause_menu = false;
                    } else if (key == MenuKey::confirm || (pressed & 0x1000)) {
                        exit = pause_actions[pause_selection];
                        if (exit != SongExit::result) return false;
                        pause_menu = false;
                    } else if (key == MenuKey::up || (pressed & 0x0001)) {
                        pause_selection = (pause_selection + pause_labels.size() - 1) % pause_labels.size();
                    } else if (key == MenuKey::down || (pressed & 0x0002)) {
                        pause_selection = (pause_selection + 1) % pause_labels.size();
                    }
                } else if (toggle && !playback_done.load()) {
                    pause_menu = true;
                    if (replay) ++replay->pauses;
                    pause_selection = 0;
                }
                pause_audio.store(pause_menu);
                if (pause_menu) {
                    framebuffer.clear(0xff0e1219);
                    render_text(framebuffer, "PAUSED", 80, 64, 0xfff4f6f8, 4);
                    render_text(framebuffer, "POSITION " + std::to_string(static_cast<unsigned>(session.seconds())) + " S",
                                80, 124, 0xffa9b8c7, 2);
                    for (std::size_t index = 0; index < pause_labels.size(); ++index) {
                        const auto y = static_cast<std::uint32_t>(186 + index * 58);
                        fill_rect(framebuffer, {80, y, 400, 44},
                                  index == pause_selection ? 0xffd08a28 : 0xff263d52);
                        render_text(framebuffer, pause_labels[index], 94, y + 12, 0xfff4f6f8, 3);
                    }
                    render_text(framebuffer, "UP/DOWN SELECT    ENTER/A CONFIRM    ESC/B RESUME",
                                80, 635, 0xfff4f6f8, 2);
                    return true;
                }
            }
            controller.connected = controller.connected || keyboard.available;
            controller.buttons = static_cast<std::uint16_t>(controller.buttons | keyboard.gameplay_buttons);
            controller.drum_cymbals = keyboard.drum_cymbals;
            if (shared_window) controller.buttons &= ~std::uint16_t{0x0010};
            const auto transport_seconds = static_cast<double>(completed_frames.load()) / sample_rate;
            const auto rate = practice ? practice->speed_percent / 100.0 : 1.0;
            if (simulated_stratocaster) latency_device = LatencyDevice::gameinput;
            else if (keyboard.gameplay_buttons || keyboard.drum_cymbals || (duo && duo->simulate_keyboard))
                latency_device = LatencyDevice::keyboard;
            else if (guitar && (guitar->buttons || !latency_device)) latency_device = LatencyDevice::gameinput;
            else if (selected && selected->buttons) latency_device.reset();
            const auto latency_ms = config.latency_for_device(static_cast<InputPlayer>(instrument), latency_device);
            const auto latency_seconds = latency_ms / 1000.0 * rate;
            const auto seconds = std::max(session.seconds(), transport_seconds + latency_seconds);
            const auto advance_gameplay = [&](double transport_seconds, double seconds) {
                // An injected delay follows the raw audio clock so calibration can change the judgement.
                const auto simulated_note_seconds = simulated_input_delay_ms
                    ? transport_seconds - *simulated_input_delay_ms / 1000.0 : seconds;
                std::uint8_t simulated_direction = 0;
                if (simulated_stratocaster && instrument == FiveFretInstrument::drums) {
                    controller = {};
                    controller.connected = true;
                    const auto& chords = session.gameplay().chart().chords;
                    if (simulated_held_lanes != 0) {
                        simulated_held_lanes = 0;
                    } else if (next_simulated_chord < chords.size() &&
                               chords[next_simulated_chord].start_seconds <= simulated_note_seconds) {
                        const auto& chord = chords[next_simulated_chord++];
                        simulated_held_lanes = chord.lane_mask;
                        controller.drum_cymbals = chord.cymbal_mask;
                        const auto profile = default_xinput_five_fret_profile();
                        for (std::size_t lane = 0; lane < profile.fret_buttons.size(); ++lane)
                            if (((simulated_held_lanes & ~controller.drum_cymbals) & (1U << lane)) != 0) controller.buttons |= profile.fret_buttons[lane];
                    }
                } else if (simulated_stratocaster) {
                    std::array<std::uint8_t, 10> report{};
                    const auto& chords = session.gameplay().chart().chords;
                    const bool omit_remaining_notes = simulated_hit_limit &&
                        next_simulated_chord >= *simulated_hit_limit && next_simulated_chord < chords.size() &&
                        chords[next_simulated_chord].start_seconds <= simulated_note_seconds;
                    const bool waiting_for_omitted_note = test_performance_recovery &&
                        (next_simulated_chord == recovery_misses ||
                         (test_repeated_recovery && next_simulated_chord == second_drop_end) ||
                         (additional_drops >= 1 && next_simulated_chord == third_drop_end) ||
                         (additional_drops >= 2 && next_simulated_chord == fourth_drop_end)) &&
                        seconds <= chords[next_simulated_chord - 1].start_seconds + 0.100;
                    if (test_performance_failure || skipped_multiplier_note || omit_remaining_notes ||
                        waiting_for_omitted_note) {
                        // Keep sending neutral fret reports so the omitted notes expire naturally.
                    } else if (release_chord && next_simulated_chord > *release_chord) {
                        const auto& target = chords[*release_chord];
                        if (seconds < (target.start_seconds + target.end_seconds) / 2)
                            report[simulated_fret_bank] = release_fret;
                    } else if (next_simulated_chord < chords.size() &&
                               chords[next_simulated_chord].start_seconds <= simulated_note_seconds) {
                        const auto chord_index = next_simulated_chord++;
                        const auto& chord = chords[chord_index];
                        const auto lanes = chord.lane_mask;
                        const auto& chart = session.gameplay().chart();
                        const bool solo_note = chart.is_solo_note(chord_index);
                        const auto previous_fret = chord_index == 0 ? 0 :
                            std::bit_floor(chords[chord_index - 1].lane_mask);
                        const bool play_hopo = !simulated_solo_misses && !solo_note && chord.hopo &&
                            chord_index > 0 && previous_fret != lanes &&
                            session.gameplay().states()[chord_index - 1] == ChordState::hit &&
                            ((test_ascending_hammer_on && lanes > previous_fret) ||
                             simulated_strum_directions[std::countr_zero(lanes)] == 3);
                        if (play_hopo && (lanes > previous_fret || hammer_on_hits > 0)) {
                            // A pull-off first holds the lower target, then releases the higher fret.
                            report[5] = static_cast<std::uint8_t>(previous_fret | (lanes < previous_fret ? lanes : 0));
                        }
                        const auto prepared = decode_stratocaster_gip(*simulated_stratocaster, 0x20, report);
                        static_cast<void>(step(session.seconds(), prepared.value()));
                        report[5] = 0;
                        simulated_held_lanes = lanes;
                        if ((test_performance_recovery && chord_index < recovery_misses) ||
                            (test_close_zeroes && (chord_index == recovery_misses + 1 || chord_index == recovery_misses + 3)) ||
                            (test_repeated_recovery && chord_index >= second_drop_start && chord_index < second_drop_end) ||
                            (additional_drops >= 1 && chord_index >= third_drop_start && chord_index < third_drop_end) ||
                            (additional_drops >= 2 && chord_index >= fourth_drop_start && chord_index < fourth_drop_end)) {
                            simulated_held_lanes = 0;
                        } else if (test_multiplier && multiplier_test.peak == 4 &&
                            multiplier_test.combined_overdrive == 8 &&
                            multiplier_test.multiplied_sustain_points > 0) {
                            skipped_multiplier_note = true;
                            simulated_held_lanes = 0;
                        } else if (play_hopo) {
                            simulated_fret_bank = 5;
                            report[5] = static_cast<std::uint8_t>(lanes | (lanes > previous_fret ? previous_fret : 0));
                        } else if (solo_note) {
                            if (simulated_solo_misses) {
                                const auto first = chart.solo_sections.front().first;
                                if (chord_index >= first && chord_index - first < *simulated_solo_misses)
                                    simulated_held_lanes = 0;
                            }
                            simulated_fret_bank = 6;
                            report[simulated_fret_bank] = simulated_held_lanes;
                        } else {
                            simulated_direction = 1;
                            for (std::size_t lane = 0; lane < simulated_strum_directions.size(); ++lane) {
                                if ((lanes & (1U << lane)) != 0 && simulated_strum_directions[lane] != 3)
                                    simulated_direction = (simulated_strum_directions[lane] & 1) ? 2 : 1;
                            }
                            report[1] = simulated_direction;
                            simulated_fret_bank = simulated_direction == 1 ? 5 : 6;
                            report[simulated_fret_bank] = lanes;
                        }
                    } else if (next_simulated_chord > 0) {
                        const auto& last_chord = chords[next_simulated_chord - 1];
                        if (seconds <= last_chord.end_seconds)
                            report[simulated_fret_bank] = simulated_held_lanes;
                    }
                    const auto effects_start = chords.front().start_seconds;
                    const auto& overdrive = session.overdrive();
                    const bool can_send_tilt = !simulated_overdrive_limit ||
                                               overdrive.activations < *simulated_overdrive_limit;
                    if (!test_performance_failure && can_send_tilt && (overdrive.denied_activations == 0 ||
                        (simulated_tilt_released && (overdrive.activations == 0 || test_full_recovery_gold) &&
                                              next_simulated_chord >= simulated_overdrive_first_note &&
                         !overdrive.active && overdrive.earned_phrases >= 2 && overdrive.energy >= 0.5)))
                        report[2] = 240;
                    if (overdrive.denied_activations != 0 && report[2] == 0)
                        simulated_tilt_released = true;
                    if (!test_performance_failure && seconds >= effects_start && (overdrive.activations == 0 || test_full_recovery_gold)) report[3] = 192;
                    controller = decode_stratocaster_gip(*simulated_stratocaster, 0x20, report).value();
                }
                if (duo) {
                    const auto profile = default_xinput_five_fret_profile();
                    if (duo->simulate_keyboard) {
                        const auto strike = scripted_lanes(session, simulated_note_seconds, next_duo_guitar);
                        const auto lanes = strike ? strike : held_lanes(session, seconds, next_duo_guitar);
                        keyboard.available = true;
                        keyboard.gameplay_buttons = 0;
                        for (std::size_t lane = 0; lane < profile.fret_buttons.size(); ++lane)
                            if ((lanes & (1U << lane)) != 0) keyboard.gameplay_buttons |= profile.fret_buttons[lane];
                        if (strike) {
                            guitar_duo_up = !guitar_duo_up;
                            keyboard.gameplay_buttons |= guitar_duo_up ? 1 : 2;
                        }
                    }
                    if (bass_session) {
                    auto bass_input = guitar ? *guitar : selected.value_or(ControllerState{});
                    if (duo->simulate_bass_gip) {
                        std::array<std::uint8_t, 10> report{};
                        report[5] = scripted_lanes(*bass_session, std::max(0.0, transport_seconds + config.latency(InputPlayer::bass) / 1000.0), next_duo_bass);
                        if (report[5]) {
                            bass_duo_up = !bass_duo_up;
                            report[1] = bass_duo_up ? 0x01 : 0x02;
                        }
                        if (duo->simulate_bass_overdrive && bass_session->overdrive().energy >= 0.5 &&
                            bass_session->overdrive().activations == 0) report[2] = 240;
                        bass_input = decode_stratocaster_gip({0x0738, 0x4161}, 0x20, report).value();
                    }
                    bass_input.buttons &= ~profile.pause_button;
                    const auto bass_time = std::max(0.0, transport_seconds + config.latency(InputPlayer::bass) / 1000.0);
                    if (replay) replay->bass->frames.push_back({bass_time, bass_input});
                    const auto bass_frame = bass_session->step_to(bass_time, bass_input);
                    if (bass_session->gameplay().miss_count() > bass_misses) bass_level.store(0.25F);
                    if (bass_frame.hit) bass_level.store(1.0F);
                    bass_misses = bass_session->gameplay().miss_count();
                    }
                    if (drums_session) {
                        const auto drum_time = std::max(0.0, transport_seconds + config.latency(InputPlayer::drums) / 1000.0);
                        ControllerState drums_input;
                        drums_input.connected = true;
                        if (duo->simulate_band) {
                            const auto& chords = drums_session->gameplay().chart().chords;
                            if (band_held_drums) band_held_drums = 0;
                            else if (next_band_drum < chords.size() && chords[next_band_drum].start_seconds <= drum_time) {
                                const auto& chord = chords[next_band_drum++];
                                band_held_drums = chord.lane_mask;
                                drums_input.drum_cymbals = chord.cymbal_mask;
                                for (std::size_t lane = 0; lane < profile.fret_buttons.size(); ++lane)
                                    if ((band_held_drums & ~chord.cymbal_mask) & (1U << lane))
                                        drums_input.buttons |= profile.fret_buttons[lane];
                            }
                        } else {
                            const auto pads = poll_drum_keyboard(config.drum_keys);
                            drums_input.buttons = pads.gameplay_buttons;
                            drums_input.drum_cymbals = pads.drum_cymbals;
                        }
                        if (replay) replay->drums->frames.push_back({drum_time, drums_input});
                        const auto drum_frame = drums_session->step_to(drum_time, drums_input);
                        if (drums_session->gameplay().miss_count() > drums_misses) drums_level.store(0.25F);
                        if (drum_frame.hit) drums_level.store(1.0F);
                        drums_misses = drums_session->gameplay().miss_count();
                    }
                    if (vocal_session) {
                        const auto sample = [&](double from, double until, std::optional<double> pitch, bool voiced = false) {
                            if (replay) replay->vocals->samples.push_back({from, until, pitch, voiced});
                            vocal_session->sample(from, until, pitch, voiced);
                        };
                        if (vocal_microphone) {
                            const auto samples = vocal_microphone->poll();
                            for (std::size_t i = 0; i < samples.size(); ++i) {
                                const auto end = transport_seconds + (config.latency(InputPlayer::vocals) - config.vocal_capture_ms) / 1000.0 - (samples.size() - i - 1) * vocal_capture_block_seconds;
                                sample(end - vocal_capture_block_seconds, end, samples[i].pitch, samples[i].voiced);
                            }
                        } else {
                            const auto& notes = vocal_session->chart().notes;
                            for (std::size_t i = next_vocal_gain_note; i < notes.size() && notes[i].start < seconds; ++i) {
                                const auto& note = notes[i];
                                if (note.end > last_vocal_time) {
                                    const auto from = std::max(last_vocal_time, note.start);
                                    const auto until = std::min(seconds, note.end);
                                    const auto capture = simulated_vocal_capture(note, from, until, simulated_vocal_pitches[i]);
                                    sample(from, until, capture.pitch, capture.voiced);
                                }
                            }
                        }
                        while (next_vocal_gain_note < vocal_session->chart().notes.size() &&
                               vocal_session->chart().notes[next_vocal_gain_note].end <= seconds) {
                            vocal_level.store(vocal_session->accuracy(next_vocal_gain_note++) >= 0.65 ? 1.0F : 0.25F);
                        }
                        last_vocal_time = seconds;
                    }
                    controller = {};
                    controller.connected = keyboard.available;
                    controller.buttons = keyboard.gameplay_buttons & ~profile.pause_button;
                    controller.drum_cymbals = keyboard.drum_cymbals;
                }
                const auto multiplier_before = session.gameplay().multiplier();
                const auto sustain_before = session.sustain_score();
                const auto bonus_before = session.overdrive().bonus_score;
                const auto activations_before = session.overdrive().activations;
                const auto frame = step(seconds, controller);
                if (effects && session.overdrive().activations > activations_before)
                    activation_effect_started = frame.gameplay_seconds;
                if (effects && frame.hit) {
                    const auto mask = session.gameplay().chart().chords[frame.hit->chord_index].lane_mask;
                    for (std::size_t lane = 0; lane < hit_effect_started.size(); ++lane)
                        if (mask & (1U << lane)) hit_effect_started[lane] = frame.gameplay_seconds;
                }
                if (!first_overdrive_activation_seconds && session.overdrive().activations != 0)
                    first_overdrive_activation_seconds = frame.gameplay_seconds;
                const auto& overdrive = session.overdrive();
                if (test_multiplier) {
                    multiplier_test.peak = std::max(multiplier_test.peak, session.gameplay().multiplier());
                    if (multiplier_before > 1)
                        multiplier_test.multiplied_sustain_points += session.sustain_score() - sustain_before;
                    if (frame.hit && overdrive.active && frame.hit->points == frame.hit->timing.score * multiplier_before &&
                        overdrive.bonus_score - bonus_before >= frame.hit->points) {
                        multiplier_test.combined_overdrive =
                            std::max(multiplier_test.combined_overdrive, multiplier_before * 2);
                    }
                    if (skipped_multiplier_note && session.gameplay().miss_count() > observed_misses)
                        multiplier_test.after_miss = session.gameplay().multiplier();
                }
                guitar_whammy.store(controller.stratocaster
                    ? static_cast<float>(controller.stratocaster->whammy) / 255.0F : 0.0F);
                if (session.gameplay().miss_count() > observed_misses) {
                    observed_misses = session.gameplay().miss_count();
                    if (guitar_level.load() >= 1.0F) ++guitar_mute_events;
                    guitar_level.store(0.25F);
                }
                if (frame.hit) {
                    guitar_level.store(1.0F);
                    if (release_chord == frame.hit->chord_index) {
                        // Drop the other lanes at the hit time so the measurement covers just one fret.
                        std::array<std::uint8_t, 10> payload{};
                        payload[simulated_fret_bank] = release_fret;
                        const auto held = decode_stratocaster_gip(*simulated_stratocaster, 0x20, payload);
                        static_cast<void>(step(session.seconds(), held.value()));
                        sustain_points_at_hit = session.sustain_score();
                    }
                    if (frame.hopo_hit == HopoHit::hammer_on) ++hammer_on_hits;
                    if (frame.hopo_hit == HopoHit::ascending_hammer_on) {
                        ++hammer_on_hits;
                        if (!first_ascending_hammer_on_tick)
                            first_ascending_hammer_on_tick =
                                session.gameplay().chart().chords[frame.hit->chord_index].start_tick;
                    }
                    if (frame.hopo_hit == HopoHit::pull_off) ++pull_off_hits;
                    if (frame.solo_tap_hit) {
                        ++solo_tap_hits;
                        solo_tap_lanes |= controller.stratocaster->solo_frets;
                    }
                    if (simulated_stratocaster || ((selected || guitar) && keyboard.gameplay_buttons == 0)) {
                        for (std::size_t lane = 0; lane < controller_fret_hits.size(); ++lane)
                            if ((frame.input.lane_mask & (1U << lane)) != 0) {
                                ++controller_fret_hits[lane];
                                simulated_strum_directions[lane] |= simulated_direction;
                            }
                    }
                }
                if (release_chord && sustain_points_at_hit) {
                    const auto& target = session.gameplay().chart().chords[*release_chord];
                    const auto release_time = (target.start_seconds + target.end_seconds) / 2;
                    if (!sustain_release && frame.gameplay_seconds >= release_time &&
                        frame.gameplay_seconds < target.end_seconds &&
                        (frame.input.lane_mask & release_fret) == 0) {
                        const auto points = session.sustain_score() - *sustain_points_at_hit;
                        sustain_release = SustainReleaseResult{target.start_tick, frame.gameplay_seconds,
                                                              target.end_seconds, points, 0};
                    }
                    if (sustain_release && frame.gameplay_seconds >= target.end_seconds)
                        sustain_release->points_at_end = session.sustain_score() - *sustain_points_at_hit;
                }
            };
            if (deterministic_song || (duo && duo->simulate_bass_overdrive)) {
                // Keep simulated input timing independent of render cadence and device recovery.
                while (static_cast<double>(next_band_tick) * simulation_tick_seconds <= transport_seconds) {
                    const auto tick = next_band_tick++;
                    const auto tick_seconds = static_cast<double>(tick) * simulation_tick_seconds;
                    const auto sustain = session.sustain_score();
                    advance_gameplay(tick_seconds, std::max(0.0, tick_seconds + latency_seconds));
                    if (checkpoint) {
                        const auto& drive = session.overdrive();
                        const auto frets = controller.stratocaster ?
                            controller.stratocaster->upper_frets | controller.stratocaster->solo_frets : 0;
                        const SimulatedSongPosition point{tick, session.score(), session.sustain_score(),
                            session.gameplay().hit_count(), session.gameplay().miss_count(), drive.energy, drive.active,
                            static_cast<unsigned>(frets)};
                        if (rebuilding.load() && tick == restored->tick) {
                            if (point != *restored) throw std::runtime_error("Checkpoint gameplay state could not be reconstructed");
                            rebuilding.store(false);
                        } else if (!restored && checkpoint->observe) {
                            checkpoint->observe(point, frets && point.sustain > sustain);
                        }
                    }
                }
            } else {
                advance_gameplay(transport_seconds, seconds);
            }
            const auto& overdrive = session.overdrive();
            if (!shared_window) pause_audio.store(session.paused());

            std::optional<HighwayHitEffect> hit_effect;
            if (effects) {
                hit_effect.emplace(HighwayHitEffect{effects->flash, {}});
                for (std::size_t lane = 0; lane < hit_effect_started.size(); ++lane)
                    hit_effect->intensity[lane] = effect_intensity(effects->hit, hit_effect_started[lane], session.seconds());
            }
            static_cast<void>(session.render(framebuffer, 0.15, 2.0,
                highway_artwork ? &*highway_artwork : nullptr, hit_effect ? &*hit_effect : nullptr));
            if (static_scene && !duo) render_artwork(framebuffer, *static_scene, 940, 245, 180, 160);
            if (instrument == FiveFretInstrument::drums)
                render_text(framebuffer, "DRUMS  KICK R Y B G  /  CONFIGURED PAD KEYS", 24, 690, 0xfff4f6f8, 2);
            if (practice) {
                render_text(framebuffer, "PRACTICE " + std::to_string(practice->speed_percent) + "%  ATTEMPT " +
                            std::to_string(practice->attempt), 24, 535, 0xff7adfff, 2);
                render_text(framebuffer, "HITS " + std::to_string(session.gameplay().hit_count()) +
                            "  MISSES " + std::to_string(session.gameplay().miss_count()), 24, 564, 0xfff4f6f8, 2);
                if (!practice->previous_notes.empty()) {
                    std::string missed = "MISSED TICKS";
                    std::size_t shown = 0;
                    for (const auto& note : practice->previous_notes) {
                        if (note.hit) continue;
                        missed += " " + std::to_string(note.source_tick);
                        if (++shown == 5) break;
                    }
                    if (shown) render_text(framebuffer, missed, 24, 610, 0xffffd166, 2);
                }
                if (practice->previous_hits_and_misses) {
                    const auto& previous = *practice->previous_hits_and_misses;
                    render_text(framebuffer, "LAST HITS " + std::to_string(previous[0]) +
                                "  MISSES " + std::to_string(previous[1]), 24, 593, 0xffa9b8c7, 2);
                }
            }
            fill_rect(framebuffer, {0, 0, framebuffer.width(), 8},
                      controller.connected ? 0xff2a9d50 : 0xffb43b3b);
            fill_rect(framebuffer, {0, 8, framebuffer.width(), 5},
                      guitar_level.load() < 1.0F ? 0xffd08a28 : 0xff315b83);
            constexpr std::array prompts{ControllerPrompt::a, ControllerPrompt::b,
                                         ControllerPrompt::y, ControllerPrompt::x,
                                         ControllerPrompt::right_bumper};
            for (std::size_t index = 0; index < prompts.size(); ++index)
                render_controller_icon(framebuffer, prompts[index],
                                       {20 + static_cast<std::uint32_t>(index) * 44, 20, 32, 32});
            render_text(framebuffer, "VOL " + std::to_string(
                            static_cast<int>(config.master_volume * 100.0F)),
                        framebuffer.width() - 210, 24, 0xfff4f6f8, 2);
            render_text(framebuffer, "LAT " + std::to_string(latency_ms) + "MS",
                        framebuffer.width() - 210, 44, 0xffa9b8c7, 2);
            if (output_count) {
                const auto route = current_output.load();
                const auto name = route < 0 || static_cast<unsigned>(route) >= output_names.size() ? std::string{"DEFAULT"} : output_names[route];
                render_text(framebuffer, "F6 " + name.substr(0, 24),
                            framebuffer.width() - 235, 64, 0xffa9b8c7, 2);
            }
            const auto active_multiplier = session.gameplay().multiplier() * (overdrive.active ? 2 : 1);
            render_text(framebuffer, "STREAK " + std::to_string(session.gameplay().streak()) +
                        (hud_artwork ? std::string{} : "  X" + std::to_string(active_multiplier)), 20, 132, 0xfff0f2f5, 2);
            render_text(framebuffer, overdrive.active ? "OVERDRIVE X2" : "OVERDRIVE",
                        20, 64, 0xffffc857, 2);
            fill_rect(framebuffer, {20, 87, 160, 9}, 0xff424b5c);
            if (hud_artwork) {
                render_artwork(framebuffer, hud_artwork->overdrive, 20, 83, 160, 18);
                render_artwork(framebuffer, hud_artwork->multiplier, 190, 118, 44, 32);
                render_text(framebuffer, "X" + std::to_string(active_multiplier), 197, 128, 0xfff0f2f5, 2);
            }
            const auto energy_width = static_cast<std::uint32_t>(overdrive.energy * 160);
            if (energy_width != 0)
                fill_rect(framebuffer, {20, hud_artwork ? 90U : 87U, energy_width, hud_artwork ? 4U : 9U},
                          overdrive.active ? 0xffffe49f : 0xffffa940);
            if (effects) {
                const auto pulse = effect_intensity(effects->activation, activation_effect_started, session.seconds());
                if (pulse) render_artwork(framebuffer, effects->flash, 20, 83, 160, 18, pulse);
            }
            fill_rect(framebuffer, {99, 87, 2, 9}, 0xfff0f2f5);
            render_text(framebuffer, config.no_fail ? "PERFORMANCE (NO FAIL)" : "PERFORMANCE", 20, 154, 0xfff0f2f5, 2);
            fill_rect(framebuffer, {20, 175, 160, 9}, 0xff424b5c);
            if (hud_artwork)
                render_artwork(framebuffer, hud_artwork->performance, 20, 172, 160, 15);
            const auto performance = session.performance();
            minimum_performance = std::min(minimum_performance, performance);
            peak_performance = std::max(peak_performance, performance);
            if (performance == 0 && previous_performance != 0) {
                ++zero_performance_entries;
                recovering_from_zero = true;
            }
            previous_performance = performance;
            if (recovering_from_zero && performance == 100) {
                ++full_performance_recoveries;
                recovering_from_zero = false;
            }
            if (performance != 0)
                fill_rect(framebuffer, {20, hud_artwork ? 178U : 175U, performance * 160 / 100, hud_artwork ? 4U : 9U},
                          performance <= 25 ? 0xffe15b64 : 0xff46c58b);
            if (const auto solo = session.solo_progress()) {
                const auto accuracy = solo->judged == 0 ? std::string("--")
                    : std::to_string(solo->hits * 100 / solo->judged);
                render_text(framebuffer, "SOLO " + accuracy + "%  " +
                            std::to_string(solo->hits) + "/" + std::to_string(solo->judged),
                            20, 110, 0xff7adfff, 2);
                ++solo_progress_frames;
            } else if (!session.solo_results().empty()) {
                const auto& solo = session.solo_results().back();
                render_text(framebuffer, "SOLO " + std::to_string(solo.hits * 100 / solo.total) +
                            "% +" + std::to_string(solo.bonus_score), 20, 110, 0xff7adfff, 2);
            }
            simulation_complete = simulated_stratocaster && !session.solo_results().empty() &&
                (simulated_solo_misses || (overdrive.activations == 1 && !overdrive.active && overdrive.bonus_score > 0 &&
                                overdrive.whammy_energy > 0 && solo_tap_hits > 0 &&
                hammer_on_hits > 0 && pull_off_hits > 0 &&
                std::all_of(
                simulated_strum_directions.begin(), simulated_strum_directions.end(),
                [](auto directions) { return directions == 3; })));
            if (test_ascending_hammer_on)
                simulation_complete = first_ascending_hammer_on_tick.has_value();
            if (release_chord)
                simulation_complete = session.seconds() >=
                    session.gameplay().chart().chords[*release_chord].end_seconds;
            if (test_multiplier) simulation_complete = multiplier_test.after_miss != 0;
            if (test_performance_recovery)
                simulation_complete = session.gameplay().hit_count() >= recovery_hits;
            if (test_performance_failure && config.no_fail && !simulate_full_song)
                simulation_complete = session.gameplay().miss_count() >= 15;
            if (simulate_full_song) simulation_complete = false;
            if (duo) {
                const auto draw_player = [&](const FiveFretSession& player, SoftwareFramebuffer& panel,
                                             std::string_view title, unsigned x_offset) {
                    static_cast<void>(player.render(panel));
                    render_text(panel, title, 24, 24, 0xfff0f2f5, 3);
                    render_text(panel, "SCORE " + std::to_string(player.score()), 24, 62, 0xfff0f2f5, 2);
                    render_text(panel, "HITS " + std::to_string(player.gameplay().hit_count()) +
                                "  MISSES " + std::to_string(player.gameplay().miss_count()), 24, 88, 0xfff0f2f5, 2);
                    render_text(panel, "PERFORMANCE " + std::to_string(player.performance()) + "%", 24, 114, 0xfff0f2f5, 2);
                    framebuffer.copy_from(panel, x_offset, 0);
                };
                draw_player(session, *guitar_panel, instrument_label(instrument), 0);
                auto horizontal = guitar_panel->width();
                if (bass_session) {
                    draw_player(*bass_session, *bass_panel, "BASS / CONTROLLER", horizontal);
                    horizontal += bass_panel->width();
                }
                if (drums_session) {
                    draw_player(*drums_session, *drums_panel, "DRUMS / NUMPAD", horizontal);
                    horizontal += drums_panel->width();
                }
                if (vocal_session) {
                    vocal_panel->clear(0xff0d1016);
                    render_text(*vocal_panel, vocal_part_label(duo->vocal_part), 24, 24, 0xfff0f2f5, 3);
                    render_text(*vocal_panel, "SCORE " + std::to_string(vocal_session->score()), 24, 62, 0xfff0f2f5, 2);
                    const auto& notes = vocal_session->chart().notes;
                    const auto current = std::ranges::find_if(notes, [&](const auto& note) {
                        return note.start <= seconds && note.end > seconds;
                    });
                    if (current != notes.end()) render_text(*vocal_panel, current->lyric, 24, 125, 0xff7adfff, 3);
                    framebuffer.copy_from(*vocal_panel, horizontal, 0);
                }
                if (playback_done.load() && !playback_failed.load()) {
                    final_rating = session.star_rating();
                    return false;
                }
            }
            if (session.failed()) {
                if (!show_end_screen) return false;
                cancel.store(true);
                framebuffer.clear(0xff101820);
                render_text(framebuffer, "SONG FAILED", 80, 80, 0xffe15b64, 5);
                render_text(framebuffer, "PERFORMANCE 0%", 80, 160, 0xfff0f2f5, 3);
                render_text(framebuffer, "SCORE " + std::to_string(session.score()),
                            80, 210, 0xfff0f2f5, 3);
                simulation_result_until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
                return true;
            }
            if (playback_done.load() && !playback_failed.load() && !simulation_complete) {
                if (practice) return false;
                final_rating = session.star_rating();
                if (!show_end_screen) return false;
                framebuffer.clear(0xff101820);
                render_text(framebuffer, "RESULTS", 80, 80, 0xfff0f2f5, 5);
                const auto star_color = final_rating->gold ? 0xffffd166 : 0xffd6e3f3;
                for (unsigned index = 0; index < 5; ++index) {
                    render_text(framebuffer, "*", 80 + 75 * index, 160,
                                index < final_rating->stars ? star_color : 0xff65717a, 8);
                }
                const auto hits = session.gameplay().hit_count();
                const auto total = session.gameplay().chart().chords.size();
                const auto rating_label = final_rating->gold ? std::string("GOLD STARS")
                    : "STARS " + std::to_string(final_rating->stars) + "/5";
                render_text(framebuffer, rating_label, 80, 245, star_color, 3);
                render_text(framebuffer, "SCORE " + std::to_string(session.score()),
                            80, 295, 0xfff0f2f5, 3);
                render_text(framebuffer, "HITS " + std::to_string(hits) + "/" + std::to_string(total),
                            80, 340, 0xfff0f2f5, 3);
                simulation_result_until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
                return true;
            }
            if (simulation_complete && simulated_solo_misses) {
                pause_audio.store(true);
                simulation_result_until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
                return true;
            }
            return !simulation_complete && !playback_done.load() && !playback_failed.load();
        };
        const auto* window_title = practice ? "RB4PC Practice" : simulated_stratocaster ? "RB4PC - Simulated Stratocaster" : title;
        if (shared_window)
            shared_window->run_frames(window_title, framebuffer, frame_callback,
                [&](MenuKey key) { keyboard_menu_key = key; },
                [&](int key) {
                    if (key == 0x75 && output_count && !pause_menu && !playback_done.load() && !playback_failed.load() &&
                        requested_output.load() == no_output_change) {
                        const auto next = current_output.load() + 1;
                        requested_output.store(next < static_cast<int>(output_count) ? next : default_output);
                    } else if (key == config.keyboard.keys.back()) keyboard_pause = true;
                    if (key >= 0x74 && key <= 0x77) { // F5 to F8
                        auto& gain = user_stem_gains[static_cast<std::size_t>(key - 0x74)];
                        const auto prior = gain.load();
                        gain.store(prior > 0 ? prior - 0.25F : 1.0F);
                    }
                });
        else
            run_window_loop(window_title, framebuffer, frame_callback);
    } catch (...) {
        cancel.store(true);
        audio.join();
        throw;
    }
    const auto cancelled = exit != SongExit::result ||
                           (!session.failed() && !simulation_complete && !playback_done.load());
    cancel.store(true);
    audio.join();
    if (playback_failed.load() && exit == SongExit::result) {
        std::lock_guard lock(error_mutex);
        throw std::runtime_error(playback_error);
    }
    const auto hits = session.gameplay().hit_count();
    const auto misses = (final_rating || (practice && !cancelled)) ? session.gameplay().chart().chords.size() - hits : session.gameplay().miss_count();
    std::vector<PracticeNoteJudgement> practice_notes;
    if (practice) {
        const auto& gameplay = session.gameplay();
        for (std::size_t i = 0; i < gameplay.chart().chords.size(); ++i) {
            const auto& chord = gameplay.chart().chords[i];
            practice_notes.push_back({chord.start_tick, chord.start_seconds, chord.lane_mask,
                                      gameplay.states()[i] == ChordState::hit});
        }
    }
    if (replay) {
        replay->states = session.gameplay().states();
        replay->score = session.score();
        replay->exit = exit;
        replay->recoveries = audio_recovery_positions;
        if (replay->bass) {
            replay->bass->states = bass_session->gameplay().states();
            replay->bass->score = bass_session->score();
        }
        if (replay->drums) {
            replay->drums->states = drums_session->gameplay().states();
            replay->drums->score = drums_session->score();
        }
        if (replay->vocals) {
            replay->vocals->score = vocal_session->score();
            replay->vocals->hits = vocal_session->hits();
        }
    }
    return {session.seconds(), hits, misses,
            session.score(), guitar_mute_events, cancelled, controller_fret_hits,
            detected_stratocasters, simulated_strum_directions, whammy_frames, session.overdrive(),
            session.gameplay().chart().overdrive_phrases.size(), solo_tap_hits, solo_tap_lanes,
            authored_solo_sections, synthetic_solo_section, session.solo_results(), solo_progress_frames,
            hammer_on_hits, pull_off_hits, first_ascending_hammer_on_tick,
            session.sustain_score(), sustain_release, multiplier_test, final_rating, session.performance(), session.failed(), minimum_performance, full_performance_recoveries, peak_performance, zero_performance_entries, first_overdrive_activation_seconds, exit,
            first_audio_progress ? std::chrono::duration<double>(last_audio_progress - *first_audio_progress).count() : 0, session.gameplay().longest_streak(), instrument, std::nullopt,
            static_cast<double>(completed_frames.load()) / sample_rate, 1000.0 * max_audio_step / sample_rate,
            bass_session ? std::optional{LocalDuoPlayerResult{
                bass_session->gameplay().hit_count(),
                bass_session->gameplay().chart().chords.size() - bass_session->gameplay().hit_count(),
                bass_session->score(), bass_session->performance(), bass_session->star_rating()}} : std::nullopt, pause_verified,
            drums_session ? std::optional{LocalDuoPlayerResult{
                drums_session->gameplay().hit_count(),
                drums_session->gameplay().chart().chords.size() - drums_session->gameplay().hit_count(),
                drums_session->score(), drums_session->performance(), drums_session->star_rating()}} : std::nullopt,
            vocal_session ? std::optional{LocalDuoPlayerResult{
                vocal_session->hits(), vocal_session->chart().notes.size() - vocal_session->hits(),
                vocal_session->score(), 0, {evaluate_star_rating(vocal_session->score(), vocal_session->chart().notes.size() * 100),
                                            vocal_session->chart().notes.size() * 100, false}}} : std::nullopt, recovery_verified, std::move(practice_notes), audio_recoveries, active_overdrive_recoveries, std::move(audio_recovery_positions)};
}

PreparedPractice prepare_practice(const SongDirectoryFiles& files, const AppConfig& config,
                                  ChartDifficulty difficulty, const PracticeInterval& interval, FiveFretInstrument instrument) {
    const auto header = parse_mogg_header(files.mogg);
    const auto vorbis = inspect_ogg_vorbis(files.mogg, header.ogg_offset);
    const auto duration = static_cast<double>(vorbis.final_granule) / vorbis.sample_rate;
    if (!std::isfinite(interval.start_seconds) || !std::isfinite(interval.end_seconds) ||
        interval.start_seconds < 0 || interval.end_seconds <= interval.start_seconds || interval.end_seconds > duration)
        throw std::invalid_argument("practice interval is outside the audio");
    const auto first = static_cast<std::uint64_t>(std::llround(interval.start_seconds * vorbis.sample_rate));
    const auto end = static_cast<std::uint64_t>(std::llround(interval.end_seconds * vorbis.sample_rate));
    auto chart = import_five_fret_midi(files.midi, instrument_track(instrument), difficulty).chart;
    chart = slice_practice_chart(chart, static_cast<double>(first) / vorbis.sample_rate,
                                static_cast<double>(end) / vorbis.sample_rate);
    auto audio = prepare_practice_audio(files.mogg, files.mix_metadata,
        MoggMixConfig{config.stem_levels, config.master_volume},
        {first, end, interval.speed_percent});
    return {std::move(chart), std::move(audio), nullptr};
}

InteractiveSongResult run_launcher_song(
    const SongDirectoryFiles& files, const AppConfig& config, ChartDifficulty difficulty, RuntimeWindow& window, FiveFretInstrument instrument, ReplayAttempt* replay) {
    return run_interactive_song(files, config, difficulty, std::nullopt, std::nullopt,
        false, false, false, false, std::nullopt, false, false, false, false, 0, false, false,
        std::nullopt, 0, false, &window, std::nullopt, std::nullopt, nullptr, instrument, std::nullopt, std::nullopt, std::nullopt, replay);
}

} // namespace rb4pc::runtime
