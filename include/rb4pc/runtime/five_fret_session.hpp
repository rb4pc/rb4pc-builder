#pragma once

#include "rb4pc/runtime/five_fret_gameplay.hpp"
#include "rb4pc/runtime/five_fret_input.hpp"
#include "rb4pc/runtime/note_highway.hpp"

#include <optional>

namespace rb4pc::runtime {

enum class HopoHit { none, hammer_on, ascending_hammer_on, pull_off };

struct FiveFretFrameResult {
    FiveFretInputFrame input;
    std::optional<ChordHitResult> hit;
    double gameplay_seconds = 0;
    bool paused = false;
    bool solo_tap_hit = false;
    HopoHit hopo_hit = HopoHit::none;
};

struct OverdriveState {
    double energy = 0;
    bool active = false;
    std::size_t earned_phrases = 0;
    std::size_t activations = 0;
    std::size_t denied_activations = 0;
    std::uint64_t bonus_score = 0;
    double whammy_energy = 0;
};

struct SoloProgress {
    std::size_t hits = 0;
    std::size_t judged = 0;
    std::size_t total = 0;
};

struct SoloResult {
    std::size_t hits = 0;
    std::size_t total = 0;
    std::uint64_t bonus_score = 0;
};

struct StarRating {
    unsigned stars = 0;
    std::uint64_t reference_score = 0;
    bool gold = false;
};

[[nodiscard]] unsigned evaluate_star_rating(std::uint64_t score, std::uint64_t reference_score);
[[nodiscard]] bool qualifies_for_gold_stars(
    std::uint64_t score, std::uint64_t reference_score, ChartDifficulty difficulty);

class FiveFretSession {
public:
    explicit FiveFretSession(TimedFiveFretChart chart,
                             FiveFretInputProfile profile = default_xinput_five_fret_profile(),
                             bool fail_on_empty = true, bool drums = false);
    [[nodiscard]] FiveFretFrameResult step(double delta_seconds, const ControllerState& controller);
    [[nodiscard]] FiveFretFrameResult step_to(double transport_seconds, const ControllerState& controller);
    [[nodiscard]] HighwayRenderStats render(SoftwareFramebuffer& framebuffer, double past_window = 0.15, double future_window = 2.0, const HighwayArtwork* artwork = nullptr, const HighwayHitEffect* effect = nullptr) const;
    [[nodiscard]] const FiveFretGameplay& gameplay() const;
    [[nodiscard]] double seconds() const;
    [[nodiscard]] bool paused() const;
    [[nodiscard]] const OverdriveState& overdrive() const;
    [[nodiscard]] std::optional<SoloProgress> solo_progress() const;
    [[nodiscard]] const std::vector<SoloResult>& solo_results() const;
    [[nodiscard]] std::uint64_t score() const;
    [[nodiscard]] std::uint64_t sustain_score() const;
    [[nodiscard]] StarRating star_rating() const;
    [[nodiscard]] unsigned performance() const;
    [[nodiscard]] bool failed() const;
private:
    GameplayClock clock_;
    FiveFretGameplay gameplay_;
    FiveFretInputMapper input_;
    bool paused_ = false;
    bool fail_on_empty_ = true;
    bool drums_ = false;
    std::uint8_t previous_cymbals_ = 0;
    unsigned performance_ = 50;
    bool tilt_held_ = false;
    std::size_t next_phrase_ = 0;
    OverdriveState overdrive_;
    std::optional<std::size_t> held_phrase_sustain_;
    bool whammy_held_ = false;
    std::uint8_t previous_solo_frets_ = 0;
    std::uint8_t previous_fret_mask_ = 0;
    std::vector<SoloResult> solo_results_;
    std::uint64_t solo_bonus_score_ = 0;
    struct Sustain {
        double start_beat = 0;
        double end_seconds = 0;
        std::uint64_t points = 0;
    };
    std::array<Sustain, 5> sustains_{};
    std::uint64_t sustain_score_ = 0;
};

} // namespace rb4pc::runtime
