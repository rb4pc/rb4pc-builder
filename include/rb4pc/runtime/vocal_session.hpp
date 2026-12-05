#pragma once

#include "rb4pc/runtime/midi_parser.hpp"

#include <memory>
#include <optional>
#include <span>
#include <string_view>

namespace rb4pc::runtime {

struct VocalNote {
    double start;
    double end;
    unsigned pitch;
    std::string lyric;
    std::uint64_t source_tick = 0;
    bool spoken = false;
    bool joins_next = false;
    std::optional<double> slide_from;
    std::optional<double> slide_to;
    [[nodiscard]] double target_at(double time) const;
};

struct VocalPhrase {
    double start;
    double end;
};

struct VocalChart {
    std::vector<VocalNote> notes;
    std::vector<VocalPhrase> phrases;
};

enum class VocalPart { lead, harmony1, harmony2, harmony3 };
[[nodiscard]] std::string_view vocal_part_label(VocalPart part);
[[nodiscard]] VocalChart build_vocal_chart(const MidiFileSummary& midi, VocalPart part = VocalPart::lead);
[[nodiscard]] std::string vocal_phrase_lyrics(const VocalChart& chart, const VocalPhrase& phrase);
[[nodiscard]] VocalChart slice_vocal_chart(const VocalChart& chart, double start, double end);
enum class VocalDetector { current, baseline, previous };
[[nodiscard]] std::optional<double> detect_vocal_pitch(std::span<const float> mono, unsigned sample_rate,
                                                        VocalDetector detector = VocalDetector::current);

struct VocalCapture {
    std::optional<double> pitch;
    bool voiced = false;
};

std::optional<double> detect_simulated_vocal_pitch(unsigned midi_pitch);
VocalCapture simulated_vocal_capture(const VocalNote& note, double from, double until,
                                     std::optional<double> detected_pitch);
[[nodiscard]] VocalCapture analyze_vocal_capture(std::span<const float> mono, unsigned sample_rate);

[[nodiscard]] std::optional<std::size_t> measure_vocal_capture_delay(
    std::span<const float> reference, std::span<const float> captured, std::size_t max_frames);

enum class VocalNoteFeedback { hit, high, low, undetected };
[[nodiscard]] std::string_view vocal_feedback_label(VocalNoteFeedback feedback);

struct VocalPhraseResult {
    std::size_t hits = 0;
    std::size_t notes = 0;
    double accuracy = 0;
};

class VocalMicrophone {
public:
    explicit VocalMicrophone(std::optional<unsigned> device = std::nullopt);
    ~VocalMicrophone();
    [[nodiscard]] static std::vector<std::string> devices();
    [[nodiscard]] std::vector<VocalCapture> poll();

private:
    struct Backend;
    std::unique_ptr<Backend> backend_;
};

inline constexpr double vocal_capture_block_seconds = 0.05;

class VocalSession {
public:
    explicit VocalSession(VocalChart chart, double tolerance_semitones = 0.75);
    void sample(double from, double until, std::optional<double> pitch, bool voiced = false);
    [[nodiscard]] const VocalChart& chart() const { return chart_; }
    [[nodiscard]] double accuracy(std::size_t note) const;
    [[nodiscard]] VocalNoteFeedback feedback(std::size_t note) const;
    [[nodiscard]] std::size_t hits() const;
    [[nodiscard]] VocalPhraseResult phrase_result(std::size_t phrase) const;
    [[nodiscard]] std::uint64_t score() const;

private:
    VocalChart chart_;
    struct NoteTiming {
        double matched = 0;
        double high = 0;
        double low = 0;
    };
    std::vector<NoteTiming> timing_;
    double tolerance_;
    double sampled_until_ = 0;
    std::size_t next_note_ = 0;
};

} // namespace rb4pc::runtime