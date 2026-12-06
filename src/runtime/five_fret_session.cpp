#include "rb4pc/runtime/five_fret_session.hpp"

#include <algorithm>
#include <bit>
#include <stdexcept>
#include <utility>

namespace rb4pc::runtime {
namespace {
double quarter_position(const std::vector<double>& times, double seconds) {
    if (times.size() < 2) return 0;
    const auto right = std::upper_bound(times.begin(), times.end(), seconds);
    const auto index = std::clamp<std::size_t>(right - times.begin(), 1, times.size() - 1);
    const auto fraction = (seconds - times[index - 1]) / (times[index] - times[index - 1]);
    return static_cast<double>(index - 1) + fraction;
}
}

FiveFretSession::FiveFretSession(TimedFiveFretChart chart, FiveFretInputProfile profile, bool fail_on_empty, bool drums)
    : gameplay_(std::move(chart)), input_(profile), fail_on_empty_(fail_on_empty), drums_(drums) {}

FiveFretFrameResult FiveFretSession::step(double delta_seconds, const ControllerState& controller) {
    if (delta_seconds < 0) throw std::runtime_error("negative session frame delta");
    FiveFretFrameResult result;
    if (failed()) {
        result.gameplay_seconds = seconds();
        return result;
    }
    result.input = input_.sample(controller);
    const std::uint8_t solo_frets = controller.connected && controller.stratocaster
        ? static_cast<std::uint8_t>(controller.stratocaster->solo_frets & 0x1f) : 0;
    const auto pressed_solo_frets = solo_frets & ~previous_solo_frets_;
    previous_solo_frets_ = solo_frets;
    const auto highest_fret = std::bit_floor(result.input.lane_mask);
    const auto previous_frets = std::exchange(previous_fret_mask_, result.input.lane_mask);
    const auto previous_fret = std::bit_floor(previous_frets);
    const auto previous_cymbals = std::exchange(previous_cymbals_, controller.drum_cymbals);
    const auto previous_seconds = clock_.seconds();
    clock_.advance(delta_seconds);
    if (!paused_) {
        const auto& chart = gameplay_.chart();
        for (auto& sustain : sustains_) {
            if (sustain.end_seconds <= previous_seconds) continue;
            const auto until = std::min(clock_.seconds(), sustain.end_seconds);
            const auto beats = quarter_position(chart.quarter_note_times, until) - sustain.start_beat;
            const auto points = static_cast<std::uint64_t>(std::max(0.0, beats) * 25.0 + 1e-8);
            const auto gained = (points - sustain.points) * gameplay_.multiplier();
            sustain.points = points;
            sustain_score_ += gained;
            if (overdrive_.active) overdrive_.bonus_score += gained;
        }
        if (overdrive_.active) {
            const auto elapsed = quarter_position(chart.quarter_note_times, clock_.seconds()) -
                                 quarter_position(chart.quarter_note_times, previous_seconds);
            overdrive_.energy = std::max(0.0, overdrive_.energy - elapsed / 32.0);
            overdrive_.active = overdrive_.energy > 0;
        }
        if (held_phrase_sustain_) {
            const auto& chord = chart.chords[*held_phrase_sustain_];
            const auto until = std::min(clock_.seconds(), chord.end_seconds);
            if (whammy_held_ && until > previous_seconds) {
                const auto beats = quarter_position(chart.quarter_note_times, until) -
                                   quarter_position(chart.quarter_note_times, previous_seconds);
                const auto gained = std::min(1.0 - overdrive_.energy, beats / 32.0);
                overdrive_.energy += gained;
                overdrive_.whammy_energy += gained;
            }
        }
        const auto tilt = controller.stratocaster ? controller.stratocaster->tilt : 0;
        if (tilt < 176) tilt_held_ = false;
        if (tilt >= 208 && !tilt_held_) {
            tilt_held_ = true;
            if (!overdrive_.active && overdrive_.energy >= 0.5) {
                overdrive_.active = true;
                ++overdrive_.activations;
            } else if (!overdrive_.active) {
                ++overdrive_.denied_activations;
            }
        }
        const auto misses_before = gameplay_.miss_count();
        gameplay_.update(clock_.seconds());
        const auto missed = gameplay_.miss_count() - misses_before;
        const auto penalty = static_cast<unsigned>(std::min<std::size_t>(missed, 20)) * 5;
        performance_ -= std::min(performance_, penalty);
        if (failed()) {
            result.gameplay_seconds = seconds();
            return result;
        }
        if (drums_) {
            const auto cymbals = static_cast<std::uint8_t>(controller.drum_cymbals & ~previous_cymbals);
            const auto pads = static_cast<std::uint8_t>(result.input.lane_mask & ~previous_frets);
            result.hit = gameplay_.hit_drum_pads(static_cast<std::uint8_t>(pads | cymbals),
                                                 clock_.seconds(), cymbals & ~pads);
        } else if (result.input.strum_pressed && result.input.lane_mask != 0) {
            result.hit = gameplay_.strum(result.input.lane_mask, clock_.seconds());
        } else if (pressed_solo_frets != 0) {
            result.hit = gameplay_.tap_solo(solo_frets, clock_.seconds());
            result.solo_tap_hit = result.hit.has_value();
        }
        if (!drums_ && !result.input.strum_pressed && !result.hit && highest_fret != 0 && highest_fret != previous_fret) {
            result.hit = gameplay_.tap_hopo(highest_fret, clock_.seconds());
            if (result.hit) {
                const bool released_higher_fret = highest_fret < previous_fret &&
                    (previous_frets & highest_fret) != 0;
                const bool pressed_above_held_fret = previous_fret != 0 && highest_fret > previous_fret &&
                    (result.input.lane_mask & previous_fret) != 0;
                if (released_higher_fret) result.hopo_hit = HopoHit::pull_off;
                else if (pressed_above_held_fret) result.hopo_hit = HopoHit::ascending_hammer_on;
                else result.hopo_hit = HopoHit::hammer_on;
            }
        }
        if (result.hit) {
            performance_ = std::min(100U, performance_ + 2);
            if (overdrive_.active) overdrive_.bonus_score += result.hit->points;
            const auto index = result.hit->chord_index;
            const auto& chord = chart.chords[index];
            const auto sustain_start = std::max(clock_.seconds(), chord.start_seconds);
            for (std::size_t lane = 0; lane < sustains_.size(); ++lane) {
                if ((chord.lane_mask & (1U << lane)) != 0 && chord.lane_end_seconds[lane] > sustain_start)
                    sustains_[lane] = {quarter_position(chart.quarter_note_times, sustain_start),
                                       chord.lane_end_seconds[lane], 0};
            }
            if (chord.end_seconds > clock_.seconds() && std::any_of(
                    chart.overdrive_phrases.begin(), chart.overdrive_phrases.end(),
                    [index](const auto& phrase) { return index >= phrase.first && index < phrase.second; })) {
                held_phrase_sustain_ = index;
            }
        }

        const auto& states = gameplay_.states();
        while (solo_results_.size() < chart.solo_sections.size()) {
            const auto [first, end] = chart.solo_sections[solo_results_.size()];
            if (states[end - 1] == ChordState::pending) break;
            const auto total = end - first;
            const auto hits = static_cast<std::size_t>(
                std::count(states.begin() + first, states.begin() + end, ChordState::hit));
            // Linear RB4PC bonus: zero at 50%, rising to 100 points per chord at 100%.
            const auto misses = total - hits;
            const std::uint64_t bonus = hits > misses ? (hits - misses) * std::uint64_t{100} : 0;
            solo_results_.push_back({hits, total, bonus});
            solo_bonus_score_ += bonus;
        }
        while (next_phrase_ < chart.overdrive_phrases.size()) {
            const auto [first, end] = chart.overdrive_phrases[next_phrase_];
            if (states[end - 1] == ChordState::pending) break;
            if (std::all_of(states.begin() + first, states.begin() + end,
                            [](auto state) { return state == ChordState::hit; })) {
                overdrive_.energy = std::min(1.0, overdrive_.energy + 0.25);
                ++overdrive_.earned_phrases;
            }
            ++next_phrase_;
        }
    }
    if (held_phrase_sustain_) {
        const auto& chord = gameplay_.chart().chords[*held_phrase_sustain_];
        if (result.input.lane_mask != chord.lane_mask || clock_.seconds() >= chord.end_seconds)
            held_phrase_sustain_.reset();
    }
    for (std::size_t lane = 0; lane < sustains_.size(); ++lane)
        if ((result.input.lane_mask & (1U << lane)) == 0) sustains_[lane] = {};
    whammy_held_ = controller.stratocaster && controller.stratocaster->whammy != 0;
    if (result.input.pause_pressed) {
        paused_ = !paused_; clock_.set_paused(paused_);
    }
    result.gameplay_seconds = clock_.seconds(); result.paused = paused_;
    return result;
}

FiveFretFrameResult FiveFretSession::step_to(double transport_seconds, const ControllerState& controller) {
    if (transport_seconds < clock_.seconds()) throw std::runtime_error("five-fret session transport moved backwards");
    return step(transport_seconds - clock_.seconds(), controller);
}

HighwayRenderStats FiveFretSession::render(SoftwareFramebuffer& framebuffer, double past_window, double future_window, const HighwayArtwork* artwork, const HighwayHitEffect* effect) const {
    return render_note_highway(framebuffer, gameplay_.chart(), {clock_.seconds(), past_window, future_window, drums_, artwork, effect});
}

const FiveFretGameplay& FiveFretSession::gameplay() const { return gameplay_; }
double FiveFretSession::seconds() const { return clock_.seconds(); }
bool FiveFretSession::paused() const { return paused_; }
unsigned FiveFretSession::performance() const { return performance_; }
bool FiveFretSession::failed() const { return fail_on_empty_ && performance_ == 0; }
const OverdriveState& FiveFretSession::overdrive() const { return overdrive_; }
std::optional<SoloProgress> FiveFretSession::solo_progress() const {
    const auto& chart = gameplay_.chart();
    if (solo_results_.size() >= chart.solo_sections.size()) return std::nullopt;
    const auto [first, end] = chart.solo_sections[solo_results_.size()];
    if (seconds() < chart.chords[first].start_seconds) return std::nullopt;

    SoloProgress progress{0, 0, end - first};
    const auto& states = gameplay_.states();
    for (auto index = first; index < end && states[index] != ChordState::pending; ++index) {
        ++progress.judged;
        if (states[index] == ChordState::hit) ++progress.hits;
    }
    return progress;
}

const std::vector<SoloResult>& FiveFretSession::solo_results() const { return solo_results_; }
unsigned evaluate_star_rating(std::uint64_t score, std::uint64_t reference_score) {
    if (reference_score == 0) return 0;
    const auto ratio = static_cast<long double>(score) / reference_score;
    constexpr std::array thresholds{0.20L, 0.40L, 0.80L, 1.60L, 2.80L};
    return static_cast<unsigned>(std::upper_bound(thresholds.begin(), thresholds.end(), ratio) -
                                 thresholds.begin());
}

bool qualifies_for_gold_stars(
    std::uint64_t score, std::uint64_t reference_score, ChartDifficulty difficulty) {
    return difficulty == ChartDifficulty::expert && reference_score != 0 &&
           static_cast<long double>(score) / reference_score >= 3.8L;
}

StarRating FiveFretSession::star_rating() const {
    const auto& chart = gameplay_.chart();
    std::uint64_t reference = chart.chords.size() * std::uint64_t{100};
    for (const auto& chord : chart.chords) {
        const auto start_beat = quarter_position(chart.quarter_note_times, chord.start_seconds);
        for (const auto end : chord.lane_end_seconds) {
            if (end <= chord.start_seconds) continue;
            const auto beats = quarter_position(chart.quarter_note_times, end) - start_beat;
            reference += static_cast<std::uint64_t>(beats * 25.0 + 1e-8);
        }
    }
    const auto final_score = score();
    return {evaluate_star_rating(final_score, reference), reference,
            qualifies_for_gold_stars(final_score, reference, chart.difficulty)};
}

std::uint64_t FiveFretSession::sustain_score() const { return sustain_score_; }
std::uint64_t FiveFretSession::score() const {
    return gameplay_.score() + overdrive_.bonus_score + solo_bonus_score_ + sustain_score_;
}

} // namespace rb4pc::runtime
