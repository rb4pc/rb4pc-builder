#include "rb4pc/runtime/interactive_song.hpp"
#include "rb4pc/runtime/song_directory.hpp"
#include <charconv>
#include <iostream>
#include <stdexcept>
#include <string_view>

int main(int argc, char* argv[]) {
    rb4pc::runtime::AppConfig config;
    if (argc > 1 && std::string_view(argv[argc - 1]) == "--no-fail") {
        config.no_fail = true;
        --argc;
    }
    std::optional<std::size_t> simulated_solo_misses;
    std::optional<std::size_t> simulated_hit_limit;
    std::string_view simulation_option = argc > 1 ? argv[argc - 1] : "";
    constexpr std::string_view miss_option = "--simulate-solo-misses=";
    constexpr std::string_view hit_limit_option = "--simulate-hit-limit=";
    const bool has_solo_miss_option = simulation_option.starts_with(miss_option);
    const bool has_hit_limit_option = simulation_option.starts_with(hit_limit_option);
    if (has_solo_miss_option || has_hit_limit_option) {
        simulation_option.remove_prefix(has_solo_miss_option ? miss_option.size() : hit_limit_option.size());
        std::size_t count = 0;
        const auto [end, error] = std::from_chars(simulation_option.data(),
            simulation_option.data() + simulation_option.size(), count);
        if (error != std::errc{} || end != simulation_option.data() + simulation_option.size()) {
            std::cerr << "Expected a nonnegative simulation count\n";
            return 2;
        }
        if (has_solo_miss_option) simulated_solo_misses = count;
        else simulated_hit_limit = count;
        --argc;
    }
    const bool test_ascending_hammer_on = simulation_option == "--simulate-ascending-hopo";
    const bool test_sustain_release = simulation_option == "--simulate-sustain-release";
    const bool test_multiplier = simulation_option == "--simulate-multiplier";
    const bool simulate_neutral_song = simulation_option == "--simulate-neutral-song";
    const bool test_partial_second_recovery = simulation_option == "--simulate-partial-second-recovery";
    const bool test_extended_second_recovery = simulation_option == "--simulate-extended-second-recovery";
    const bool test_four_star_recovery = simulation_option == "--simulate-four-star-recovery";
    const bool test_five_star_recovery = simulation_option == "--simulate-five-star-recovery";
    const bool test_recovery_without_overdrive = simulation_option == "--simulate-full-recovery-no-overdrive";
    const bool test_recovery_with_one_overdrive = simulation_option == "--simulate-full-recovery-one-overdrive";
    const bool test_recovery_with_late_overdrive = simulation_option == "--simulate-full-recovery-late-overdrive";
    const std::size_t simulated_overdrive_first_note = test_recovery_with_late_overdrive ? 650 : 0;
    std::optional<unsigned> simulated_overdrive_limit;
    if (test_recovery_without_overdrive) simulated_overdrive_limit = 0;
    if (test_recovery_with_one_overdrive || test_recovery_with_late_overdrive) simulated_overdrive_limit = 1;
    const bool test_full_recovery_gold = simulated_overdrive_limit.has_value() ||
                                         simulation_option == "--simulate-full-recovery-gold";
    const unsigned additional_drops = simulation_option == "--simulate-three-zeroes" ? 2U :
                                      (simulation_option == "--simulate-third-drop" || test_full_recovery_gold) ? 1U : 0U;
    const bool test_failure_after_recovery = (additional_drops > 0 && !test_full_recovery_gold) ||
                                             simulation_option == "--simulate-failure-after-recovery";
    const bool test_repeated_recovery = test_full_recovery_gold || test_partial_second_recovery || test_extended_second_recovery ||
                                        test_failure_after_recovery ||
                                        test_five_star_recovery ||
                                        test_four_star_recovery ||
                                        simulation_option == "--simulate-repeated-recovery";
    // Allow 30 hits after the second set of misses, then let the rest of the chart pass.
    if (test_partial_second_recovery) simulated_hit_limit = 150;
    if (test_extended_second_recovery) simulated_hit_limit = 250;
    if (test_four_star_recovery) simulated_hit_limit = 380;
    if (test_five_star_recovery) simulated_hit_limit = 680;
    const bool test_recovery_then_misses = simulation_option == "--simulate-recovery-then-misses";
    // Leave everything from note 101 onward untouched, where the repeated test starts its second drop.
    if (test_recovery_then_misses) simulated_hit_limit = 100;
    const bool test_close_zeroes = simulation_option == "--simulate-close-zeroes";
    const bool simulate_recovery_full_song = test_repeated_recovery || test_recovery_then_misses || test_close_zeroes ||
                                            simulation_option == "--simulate-recovery-full-song";
    const bool simulate_full_song = simulate_neutral_song || simulate_recovery_full_song || has_hit_limit_option ||
                                    simulation_option == "--simulate-full-song";
    const bool test_performance_failure = simulate_neutral_song || simulation_option == "--simulate-failure";
    const bool test_performance_recovery = simulate_recovery_full_song || simulation_option == "--simulate-recovery";
    const bool simulate = test_performance_recovery || test_performance_failure || simulate_full_song || test_multiplier || test_sustain_release || test_ascending_hammer_on || simulated_solo_misses.has_value() ||
        (argc > 1 && std::string_view(argv[argc - 1]) == "--simulate-stratocaster");
    if (simulate && !has_solo_miss_option && !has_hit_limit_option) --argc;
    const std::string_view option = argc > 1 ? argv[argc - 1] : "";
    const bool easy = option == "--easy";
    const bool medium = option == "--medium";
    const bool hard = option == "--hard";
    const int argument_count = argc - static_cast<int>(easy || medium || hard);

    if (simulate_recovery_full_song && !config.no_fail && !test_failure_after_recovery &&
        simulation_option != "--simulate-repeated-recovery") {
        std::cerr << "Full-song recovery simulations require --no-fail\n";
        return 2;
    }
    if (argument_count != 2 && argument_count != 4) {
        std::cerr << "Usage: " << argv[0] << " <song-directory> [--easy|--medium|--hard] [--simulate-stratocaster|--simulate-solo-misses=N|--simulate-ascending-hopo|--simulate-sustain-release|--simulate-multiplier|--simulate-full-song|--simulate-neutral-song|--simulate-hit-limit=N|--simulate-failure|--simulate-recovery|--simulate-recovery-full-song|--simulate-repeated-recovery|--simulate-recovery-then-misses|--simulate-partial-second-recovery|--simulate-extended-second-recovery|--simulate-four-star-recovery|--simulate-five-star-recovery|--simulate-failure-after-recovery|--simulate-third-drop|--simulate-three-zeroes|--simulate-close-zeroes|--simulate-full-recovery-gold|--simulate-full-recovery-no-overdrive|--simulate-full-recovery-one-overdrive|--simulate-full-recovery-late-overdrive] [--no-fail]\n"
                  << "   or: " << argv[0] << " <notes.mid> <song.mogg> <song.mogg.dta> [--easy|--medium|--hard] [--simulate-stratocaster|--simulate-solo-misses=N|--simulate-ascending-hopo|--simulate-sustain-release|--simulate-multiplier|--simulate-full-song|--simulate-neutral-song|--simulate-hit-limit=N|--simulate-failure|--simulate-recovery|--simulate-recovery-full-song|--simulate-repeated-recovery|--simulate-recovery-then-misses|--simulate-partial-second-recovery|--simulate-extended-second-recovery|--simulate-four-star-recovery|--simulate-five-star-recovery|--simulate-failure-after-recovery|--simulate-third-drop|--simulate-three-zeroes|--simulate-close-zeroes|--simulate-full-recovery-gold|--simulate-full-recovery-no-overdrive|--simulate-full-recovery-one-overdrive|--simulate-full-recovery-late-overdrive] [--no-fail]\n";
        return 2;
    }
    try {
        const auto files = argument_count == 2 ? rb4pc::runtime::resolve_song_directory(argv[1])
                                     : rb4pc::runtime::SongDirectoryFiles{{}, argv[1], argv[2], argv[3]};
        const auto difficulty = easy ? rb4pc::runtime::ChartDifficulty::easy
                             : medium ? rb4pc::runtime::ChartDifficulty::medium
                             : hard ? rb4pc::runtime::ChartDifficulty::hard
                                    : rb4pc::runtime::ChartDifficulty::expert;
        std::optional<rb4pc::runtime::GameInputIdentity> simulated;
        if (simulate) simulated = rb4pc::runtime::GameInputIdentity{0x0738, 0x4161};
        const auto result = rb4pc::runtime::run_interactive_song(files, config, difficulty, simulated, simulated_solo_misses, test_ascending_hammer_on, test_sustain_release, test_multiplier, simulate_full_song, simulated_hit_limit, test_performance_failure, test_performance_recovery, test_repeated_recovery, test_failure_after_recovery, additional_drops, test_close_zeroes, test_full_recovery_gold, simulated_overdrive_limit, simulated_overdrive_first_note);
        std::cout << "Physical Stratocasters detected by GameInput: "
                  << result.detected_stratocasters << '\n';
        std::cout << "Song session ended at " << result.seconds << " seconds\n"
                  << "Hits: " << result.hits << "\nMisses: " << result.misses
                  << "\nScore: " << result.score
                  << "\nGuitar mute events: " << result.guitar_mute_events
                  << "\nCancelled: " << (result.cancelled ? "yes" : "no") << '\n';
        std::cout << "Solo taps without strumming: " << result.solo_tap_hits
                  << "\nSolo fret mask: 0x" << std::hex << static_cast<unsigned>(result.solo_tap_lanes)
                  << std::dec << "\nAuthored solo sections: " << result.authored_solo_sections
                  << "\nSynthetic solo section: " << (result.synthetic_solo_section ? "yes" : "no") << '\n';
        for (std::size_t index = 0; index < result.solo_results.size(); ++index) {
            const auto& solo = result.solo_results[index];
            std::cout << "Solo " << index + 1 << ": " << solo.hits << "/" << solo.total
                      << ", " << 100.0 * solo.hits / solo.total << "%, bonus " << solo.bonus_score << '\n';
        }
        std::cout << "Hammer-on hits: " << result.hammer_on_hits
                  << "\nPull-off hits: " << result.pull_off_hits << '\n';
        constexpr std::array fret_names{"A", "B", "Y", "X", "RB"};
        for (std::size_t lane = 0; lane < fret_names.size(); ++lane)
            std::cout << "Controller fret " << fret_names[lane] << ": "
                      << result.controller_fret_hits[lane] << " hits\n";
        if (result.first_ascending_hammer_on_tick)
            std::cout << "First ascending hammer-on tick: " << *result.first_ascending_hammer_on_tick << '\n';
        std::cout << "Sustain score: " << result.sustain_score << '\n';
        std::cout << "No Fail: " << (config.no_fail ? "yes" : "no") << '\n'
                  << "Performance: " << result.performance << "%\n"
                  << "Failed: " << (result.failed ? "yes" : "no") << '\n';
        if (test_performance_recovery) {
            std::cout << "Minimum performance: " << result.minimum_performance << "%\n"
                      << "Recoveries from 0% to 100%: " << result.full_performance_recoveries << '\n';
            if (!simulate_recovery_full_song) return !result.failed && !result.cancelled && result.hits == (config.no_fail ? 50 : 5) && result.misses == (config.no_fail ? 10 : 6) &&
                   result.minimum_performance == (config.no_fail ? 0 : 20) && result.performance == (config.no_fail ? 100 : 30) ? 0 : 1;
        }
        if (test_performance_failure && config.no_fail && !simulate_neutral_song)
            return !result.failed && !result.cancelled && result.performance == 0 &&
                   result.hits == 0 && result.misses >= 15 ? 0 : 1;
        if (test_performance_failure && !simulate_neutral_song)
            return result.failed && result.performance == 0 && !result.cancelled &&
                   !result.rating && result.hits == 0 && result.misses > 0 ? 0 : 1;
        if (result.rating)
            std::cout << "Stars: " << result.rating->stars << "/5\n"
                      << "Gold stars: " << (result.rating->gold ? "yes" : "no") << '\n'
                      << "Star reference score: " << result.rating->reference_score << '\n';
        if (test_full_recovery_gold) {
            std::cout << "Drops to 0%: " << result.zero_performance_entries
                      << "\nOverdrive activations: " << result.overdrive.activations << '\n';
            if (result.first_overdrive_activation_seconds)
                std::cout << "First Overdrive activation at: " << *result.first_overdrive_activation_seconds << " seconds\n";
            const bool expected_overdrive_result = simulated_overdrive_limit
                ? result.overdrive.activations == *simulated_overdrive_limit
                : result.rating && result.rating->gold;
            return !result.failed && !result.cancelled && result.rating && expected_overdrive_result &&
                   result.zero_performance_entries == 3 && result.full_performance_recoveries == 3 &&
                   result.performance == 100 && result.misses == 50 ? 0 : 1;
        }
        if (test_close_zeroes) {
            std::cout << "Drops to 0%: " << result.zero_performance_entries << '\n';
            return !result.failed && !result.cancelled && result.rating &&
                   result.zero_performance_entries == 3 && result.performance == 100 &&
                   result.misses == 12 ? 0 : 1;
        }
        if (test_failure_after_recovery) {
            std::cout << "Peak performance: " << result.peak_performance << "%\n";
            if (config.no_fail)
                return !result.failed && !result.cancelled && result.rating &&
                       result.minimum_performance == 0 && result.performance == 100 &&
                       result.full_performance_recoveries == (1 + additional_drops) && result.hits >= 144 &&
                       result.misses == (26 + 20 * additional_drops) ? 0 : 1;
            return result.failed && !result.cancelled && !result.rating &&
                   result.performance == 0 && result.peak_performance == 100 &&
                   result.hits == 94 && result.misses == (26 + 20 * additional_drops) ? 0 : 1;
        }
        if (simulate_recovery_full_song && !config.no_fail)
            return result.failed && !result.cancelled && !result.rating &&
                   result.minimum_performance == 0 && result.performance == 0 &&
                   result.full_performance_recoveries == 0 && result.hits == 0 &&
                   result.misses == 10 ? 0 : 1;
        if (test_five_star_recovery)
            return !result.failed && !result.cancelled && result.rating && result.rating->stars == 5 &&
                   !result.rating->gold && result.minimum_performance == 0 && result.performance == 0 &&
                   result.full_performance_recoveries == 2 && result.hits == 650 ? 0 : 1;
        if (test_four_star_recovery)
            return !result.failed && !result.cancelled && result.rating && result.rating->stars == 4 &&
                   result.minimum_performance == 0 && result.performance == 0 &&
                   result.full_performance_recoveries == 2 && result.hits == 350 ? 0 : 1;
        if (test_extended_second_recovery)
            return !result.failed && !result.cancelled && result.rating && result.rating->stars == 3 &&
                   result.minimum_performance == 0 && result.performance == 0 &&
                   result.full_performance_recoveries == 2 && result.hits == 220 ? 0 : 1;
        if (test_partial_second_recovery)
            return !result.failed && !result.cancelled && result.rating && result.rating->stars == 2 &&
                   result.minimum_performance == 0 && result.performance == 0 &&
                   result.full_performance_recoveries == 1 && result.hits == 120 ? 0 : 1;
        if (test_recovery_then_misses)
            return !result.failed && !result.cancelled && result.rating &&
                   result.minimum_performance == 0 && result.performance == 0 &&
                   result.full_performance_recoveries == 1 && result.hits == 90 &&
                   result.misses >= 30 ? 0 : 1;
        if (simulate_recovery_full_song)
            return !result.failed && !result.cancelled && result.rating &&
                   result.minimum_performance == 0 && result.performance == 100 &&
                   result.full_performance_recoveries == (test_repeated_recovery ? 2U : 1U) && result.misses == (test_repeated_recovery ? 30U : 10U) && result.hits >= 50 ? 0 : 1;
        if (simulate_neutral_song) {
            if (!config.no_fail)
                return result.failed && !result.cancelled && !result.rating &&
                       result.performance == 0 && result.hits == 0 ? 0 : 1;
            return !result.failed && !result.cancelled && result.rating && result.rating->stars == 0 &&
                   !result.rating->gold && result.performance == 0 && result.hits == 0 &&
                   result.score == 0 && result.misses > 0 ? 0 : 1;
        }
        if (simulated_hit_limit) {
            std::cout << "Planned hits before leaving notes untouched: " << *simulated_hit_limit << '\n';
            return !result.cancelled && result.rating && result.hits == *simulated_hit_limit &&
                   result.misses > 0 ? 0 : 1;
        }
        if (simulate_full_song)
            return !result.cancelled && result.rating && result.rating->stars == 5 && result.misses == 0 ? 0 : 1;
        if (test_multiplier) {
            const auto& test = result.multiplier_test;
            std::cout << "Peak multiplier: " << test.peak
                      << "\nCombined Overdrive multiplier: " << test.combined_overdrive
                      << "\nSustain points with streak multiplier: " << test.multiplied_sustain_points
                      << "\nMultiplier after missed note: " << test.after_miss << '\n';
            return !result.cancelled && test.peak == 4 && test.combined_overdrive == 8 &&
                   test.multiplied_sustain_points > 0 && test.after_miss == 1 ? 0 : 1;
        }
        if (test_sustain_release) {
            if (!result.sustain_release) return 1;
            const auto& sustain = *result.sustain_release;
            std::cout << "Sustain tick: " << sustain.note_tick
                      << "\nReleased at: " << sustain.released_at
                      << "\nScheduled end: " << sustain.ends_at
                      << "\nPoints at release: " << sustain.points_at_release
                      << "\nPoints at scheduled end: " << sustain.points_at_end << '\n';
            return !result.cancelled && sustain.released_at < sustain.ends_at &&
                   sustain.points_at_release > 0 && sustain.points_at_release == sustain.points_at_end ? 0 : 1;
        }
        if (test_ascending_hammer_on)
            return !result.cancelled && result.first_ascending_hammer_on_tick ? 0 : 1;
        if (simulated_solo_misses) {
            std::cout << "Requested solo misses: " << *simulated_solo_misses
                      << "\nLive solo HUD frames: " << result.solo_progress_frames << '\n';
            return !result.cancelled && result.solo_progress_frames > 0 && !result.solo_results.empty() &&
                   result.solo_results.front().total - result.solo_results.front().hits ==
                       *simulated_solo_misses ? 0 : 1;
        }
        if (simulate) {
            bool all_directions = true;
            for (std::size_t lane = 0; lane < fret_names.size(); ++lane) {
                const auto directions = result.simulated_strum_directions[lane];
                std::cout << "Simulated fret " << fret_names[lane]
                          << ": up=" << ((directions & 1) ? "hit" : "pending")
                          << ", down=" << ((directions & 2) ? "hit" : "pending") << '\n';
                all_directions = all_directions && directions == 3;
            }
            std::cout << "Whammy audio frames changed: " << result.whammy_frames
                      << "\nAuthored Overdrive phrases: " << result.authored_overdrive_phrases
                      << "\nEarned Overdrive phrases: " << result.overdrive.earned_phrases
                      << "\nTilt attempts denied: " << result.overdrive.denied_activations
                      << "\nOverdrive activations: " << result.overdrive.activations
                      << "\nOverdrive bonus points: " << result.overdrive.bonus_score
                      << "\nOverdrive remaining: " << result.overdrive.energy
                      << "\nOverdrive earned through whammy: " << result.overdrive.whammy_energy << '\n';
            return all_directions && !result.solo_results.empty() &&
                   result.solo_results.front().bonus_score > 0 && result.whammy_frames > 0 && result.overdrive.earned_phrases >= 2 &&
                   result.overdrive.denied_activations == 1 && result.overdrive.activations == 1 &&
                   result.overdrive.bonus_score > 0 && result.overdrive.whammy_energy > 0 &&
                                      !result.overdrive.active && result.solo_tap_hits > 0 &&
                   result.hammer_on_hits > 0 && result.pull_off_hits > 0 ? 0 : 1;
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "rb4pc-song-play: " << error.what() << '\n';
        return 1;
    }
}
