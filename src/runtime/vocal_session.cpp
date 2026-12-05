#include "rb4pc/runtime/vocal_session.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <cmath>
#include <numbers>
#include <numeric>
#include <utility>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#endif

namespace rb4pc::runtime {

struct VocalMicrophone::Backend {
#ifdef _WIN32
    static constexpr unsigned sample_rate = 16000;
    static constexpr std::size_t block_frames = static_cast<std::size_t>(sample_rate * vocal_capture_block_seconds);
    struct Block {
        WAVEHDR header{};
        std::array<std::int16_t, block_frames> pcm{};
        bool prepared = false;
    };
    HWAVEIN input = nullptr;
    std::array<Block, 4> blocks{};
    std::size_t next = 0;

    ~Backend() {
        if (!input) return;
        waveInReset(input);
        for (auto& block : blocks)
            if (block.prepared) waveInUnprepareHeader(input, &block.header, sizeof(WAVEHDR));
        waveInClose(input);
    }
#endif
};

VocalMicrophone::VocalMicrophone(std::optional<unsigned> device) : backend_(std::make_unique<Backend>()) {
#ifdef _WIN32
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 1;
    format.nSamplesPerSec = Backend::sample_rate;
    format.nBlockAlign = sizeof(std::int16_t);
    format.wBitsPerSample = 16;
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    if (waveInOpen(&backend_->input, device.value_or(WAVE_MAPPER), &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR)
        throw std::runtime_error("Could not open the selected microphone");
    for (auto& block : backend_->blocks) {
        block.header.lpData = reinterpret_cast<char*>(block.pcm.data());
        block.header.dwBufferLength = sizeof(block.pcm);
        if (waveInPrepareHeader(backend_->input, &block.header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR)
            throw std::runtime_error("Could not prepare a microphone buffer");
        block.prepared = true;
        if (waveInAddBuffer(backend_->input, &block.header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR)
            throw std::runtime_error("Could not queue a microphone buffer");
    }
    if (waveInStart(backend_->input) != MMSYSERR_NOERROR) throw std::runtime_error("Could not start microphone");
#else
    (void)device;
    throw std::runtime_error("Microphone capture is unavailable on this platform");
#endif
}

VocalMicrophone::~VocalMicrophone() = default;

std::vector<std::string> VocalMicrophone::devices() {
    std::vector<std::string> result;
#ifdef _WIN32
    for (UINT index = 0; index < waveInGetNumDevs(); ++index) {
        WAVEINCAPSA caps{};
        result.push_back(waveInGetDevCapsA(index, &caps, sizeof(caps)) == MMSYSERR_NOERROR ?
                         std::string(caps.szPname) : "MICROPHONE " + std::to_string(index + 1));
    }
#endif
    return result;
}

std::vector<VocalCapture> VocalMicrophone::poll() {
    std::vector<VocalCapture> result;
#ifdef _WIN32
    for (std::size_t count = 0; count < backend_->blocks.size(); ++count) {
        auto& block = backend_->blocks[backend_->next];
        if ((block.header.dwFlags & WHDR_DONE) == 0) break;
        std::array<float, Backend::block_frames> samples{};
        const auto recorded = std::min(samples.size(), block.header.dwBytesRecorded / sizeof(std::int16_t));
        for (std::size_t index = 0; index < recorded; ++index) samples[index] = block.pcm[index] / 32768.0F;
        result.push_back(analyze_vocal_capture(std::span(samples).first(recorded), Backend::sample_rate));
        if (waveInAddBuffer(backend_->input, &block.header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR)
            throw std::runtime_error("Microphone stopped accepting buffers");
        backend_->next = (backend_->next + 1) % backend_->blocks.size();
    }
#endif
    return result;
}

std::string_view vocal_part_label(VocalPart part) {
    constexpr std::array names{"LEAD", "HARM1", "HARM2", "HARM3"};
    return names.at(static_cast<std::size_t>(part));
}

VocalChart build_vocal_chart(const MidiFileSummary& midi, VocalPart part) {
    VocalChart chart;
    const auto track = std::ranges::find(midi.tracks, part == VocalPart::lead ? "PART VOCALS" : vocal_part_label(part), &MidiTrackSummary::name);
    if (track == midi.tracks.end()) return chart;
    for (const auto& note : track->notes) {
        if (note.end_tick <= note.start_tick) continue;
        if (note.key == 105 || note.key == 106) {
            chart.phrases.push_back({midi_tick_to_seconds(midi, note.start_tick),
                                     midi_tick_to_seconds(midi, note.end_tick)});
        } else if (note.key >= 36 && note.key <= 84) {
            const auto lyric = std::ranges::find_if(track->text_events, [&](const auto& event) {
                return event.tick == note.start_tick && (event.type == 5 || event.type == 1) &&
                       !event.text.empty() && event.text.front() != '[';
            });
            auto text = lyric == track->text_events.end() ? std::string{} : lyric->text;
            if (text.empty() && part != VocalPart::lead) {
                for (const auto fallback : {"HARM1", "PART VOCALS"}) {
                    if (fallback == std::string_view(track->name)) continue;
                    const auto guide = std::ranges::find(midi.tracks, fallback, &MidiTrackSummary::name);
                    if (guide == midi.tracks.end()) continue;
                    const auto word = std::ranges::find_if(guide->text_events, [&](const auto& event) {
                        return event.tick == note.start_tick && (event.type == 5 || event.type == 1) &&
                               !event.text.empty() && event.text.front() != '[';
                    });
                    if (word != guide->text_events.end()) {
                        text = word->text;
                        break;
                    }
                }
            }
            const bool spoken = text.find_first_of("#^") != std::string::npos;
            const bool hidden = text.find('$') != std::string::npos;
            std::erase_if(text, [](char token) { return token == '#' || token == '^' || token == '$'; });
            const bool continuation = text == "+";
            const bool joins_next = text.ends_with('-') || continuation;
            if (hidden || continuation) text.clear();

            chart.notes.push_back({midi_tick_to_seconds(midi, note.start_tick),
                                   midi_tick_to_seconds(midi, note.end_tick), note.key,
                                   std::move(text), note.start_tick, spoken, joins_next,
                                   continuation ? std::optional<double>{-1} : std::nullopt, std::nullopt});
        }
    }
    std::ranges::stable_sort(chart.notes, {}, &VocalNote::start);
    for (std::size_t i = 0; i < chart.notes.size(); ++i) {
        auto& note = chart.notes[i];
        if (!note.slide_from) continue;
        if (i && !chart.notes[i - 1].spoken && !note.spoken)
            note.slide_from = chart.notes[i - 1].pitch;
        else note.slide_from.reset();
    }
    std::ranges::stable_sort(chart.phrases, {}, &VocalPhrase::start);
    if (part != VocalPart::lead && chart.phrases.empty() && !chart.notes.empty()) {
        for (const auto guide : {"HARM1", "PART VOCALS"}) {
            if (guide == std::string_view(track->name)) continue;
            const auto source = std::ranges::find(midi.tracks, guide, &MidiTrackSummary::name);
            if (source == midi.tracks.end()) continue;
            for (const auto& note : source->notes)
                if ((note.key == 105 || note.key == 106) && note.end_tick > note.start_tick)
                    chart.phrases.push_back({midi_tick_to_seconds(midi, note.start_tick),
                                             midi_tick_to_seconds(midi, note.end_tick)});
            if (!chart.phrases.empty()) {
                std::ranges::stable_sort(chart.phrases, {}, &VocalPhrase::start);
                break;
            }
        }
    }
    if (chart.phrases.empty() && !chart.notes.empty())
        chart.phrases.push_back({chart.notes.front().start, chart.notes.back().end});
    return chart;
}

double VocalNote::target_at(double time) const {
    if (!slide_from || end <= start) return pitch;
    return std::lerp(*slide_from, slide_to.value_or(pitch), std::clamp((time - start) / (end - start), 0.0, 1.0));
}

std::string vocal_phrase_lyrics(const VocalChart& chart, const VocalPhrase& phrase) {
    std::string result;
    bool join = false;
    for (const auto& note : chart.notes) {
        if (note.start < phrase.start || note.start >= phrase.end || note.lyric.empty()) continue;
        if (!result.empty() && !join) result += ' ';
        result += note.lyric;
        join = note.joins_next;
        if (join && result.ends_with('-')) result.pop_back();
    }
    return result;
}

VocalChart slice_vocal_chart(const VocalChart& chart, double start, double end) {
    if (!(start >= 0 && end > start)) throw std::invalid_argument("Invalid vocal practice interval");
    VocalChart result;
    for (const auto& phrase : chart.phrases)
        if (phrase.end > start && phrase.start < end)
            result.phrases.push_back({std::max(phrase.start, start) - start, std::min(phrase.end, end) - start});
    for (const auto& note : chart.notes)
        if (note.end > start && note.start < end) {
            auto clipped = note;
            if (note.slide_from) {
                clipped.slide_from = note.target_at(std::max(note.start, start));
                clipped.slide_to = note.target_at(std::min(note.end, end));
            }
            clipped.start = std::max(note.start, start) - start;
            clipped.end = std::min(note.end, end) - start;
            result.notes.push_back(std::move(clipped));
        }
    return result;
}

std::optional<double> detect_vocal_pitch(std::span<const float> mono, unsigned sample_rate, VocalDetector detector) {
    const bool baseline = detector == VocalDetector::baseline;
    if (sample_rate < 4000 || mono.size() < sample_rate / 25) return std::nullopt;
    const auto mean = std::accumulate(mono.begin(), mono.end(), 0.0) / mono.size();
    const auto energy = std::transform_reduce(mono.begin(), mono.end(), 0.0, std::plus<>{}, [&](double sample) {
        return (sample - mean) * (sample - mean);
    });
    if (!std::isfinite(energy) || energy / mono.size() < (baseline ? 0.000025 : 0.0000025))
        return std::nullopt;
    const auto min_lag = sample_rate / 1250;
    const auto max_lag = std::min<std::size_t>(sample_rate / 60, mono.size() / 2);
    std::vector<double> correlation(max_lag + 1);
    for (auto lag = min_lag - 1; lag <= max_lag; ++lag) {
        double cross = 0, original = 0, shifted = 0;
        for (std::size_t i = 0; i + lag < mono.size(); ++i) {
            const auto a = mono[i] - mean;
            const auto b = mono[i + lag] - mean;
            cross += a * b;
            original += a * a;
            shifted += b * b;
        }
        if (original > 0 && shifted > 0) correlation[lag] = cross / std::sqrt(original * shifted);
    }
    std::optional<double> weaker;
    for (std::size_t lag = min_lag; lag < max_lag; ++lag) {
        const auto peak = correlation[lag];
        const auto left = correlation[lag - 1], right = correlation[lag + 1];
        if (peak < (baseline ? 0.85 : 0.76) || peak < left || peak <= right) continue;
        if (!baseline && peak < 0.85) {
            const auto second = 2 * lag;
            if (second >= max_lag ||
                std::max({correlation[second - 1], correlation[second], correlation[second + 1]}) < 0.65) continue;
        }
        const auto adjustment = 0.5 * (left - right) / (left - 2 * peak + right);
        const auto pitch = 69 + 12 * std::log2(sample_rate / (lag + adjustment) / 440.0);
        if (detector != VocalDetector::current || peak >= 0.85) return pitch;
        if (!weaker) weaker = pitch;
    }
    return weaker;
}

VocalCapture analyze_vocal_capture(std::span<const float> mono, unsigned sample_rate) {
    if (mono.empty()) return {};
    const auto mean = std::accumulate(mono.begin(), mono.end(), 0.0) / mono.size();
    const auto energy = std::transform_reduce(mono.begin(), mono.end(), 0.0, std::plus<>{}, [&](double sample) {
        return (sample - mean) * (sample - mean);
    });
    const bool voiced = std::isfinite(energy) && energy / mono.size() >= 0.000025;
    return {detect_vocal_pitch(mono, sample_rate), voiced};
}

std::optional<std::size_t> measure_vocal_capture_delay(std::span<const float> reference,
    std::span<const float> captured, std::size_t max_frames) {
    if (reference.empty() || captured.size() < reference.size()) return std::nullopt;
    const auto reference_energy = std::inner_product(reference.begin(), reference.end(), reference.begin(), 0.0);
    if (!(reference_energy > 0)) return std::nullopt;
    double best = 0.6;
    std::optional<std::size_t> match;
    for (std::size_t offset = 0; offset <= std::min(max_frames, captured.size() - reference.size()); ++offset) {
        double energy = 0, cross = 0;
        for (std::size_t i = 0; i < reference.size(); ++i) {
            const auto sample = captured[offset + i];
            energy += sample * sample;
            cross += sample * reference[i];
        }
        if (energy <= 0.01 * reference_energy) continue;
        const auto correlation = cross / std::sqrt(energy * reference_energy);
        if (correlation > best) {
            match = offset;
            best = correlation;
        }
    }
    return match;
}

std::optional<double> detect_simulated_vocal_pitch(unsigned midi_pitch) {
    constexpr unsigned rate = 16000;
    std::array<float, 800> samples{};
    const auto hz = 440.0 * std::exp2((static_cast<double>(midi_pitch) - 69) / 12.0);
    for (std::size_t i = 0; i < samples.size(); ++i)
        samples[i] = static_cast<float>(0.4 * std::sin(2 * std::numbers::pi * hz * i / rate));
    return detect_vocal_pitch(samples, rate);
}

VocalCapture simulated_vocal_capture(const VocalNote& note, double from, double until,
                                     std::optional<double> detected_pitch) {
    if (note.spoken) return {std::nullopt, true};
    if (note.slide_from) return {note.target_at((from + until) * 0.5), true};
    return {detected_pitch, detected_pitch.has_value()};
}

VocalSession::VocalSession(VocalChart chart, double tolerance_semitones)
    : chart_(std::move(chart)), timing_(chart_.notes.size()), tolerance_(tolerance_semitones) {}

void VocalSession::sample(double from, double until, std::optional<double> pitch, bool voiced) {
    from = std::max(from, sampled_until_);
    if (!(until > from)) return;
    sampled_until_ = until;
    while (next_note_ < chart_.notes.size() && chart_.notes[next_note_].end <= from) ++next_note_;
    for (auto i = next_note_; i < chart_.notes.size() && chart_.notes[i].start < until; ++i) {
        const auto& note = chart_.notes[i];
        const auto overlap_start = std::max(from, note.start);
        const auto overlap_end = std::min(until, note.end);
        if (overlap_end <= overlap_start) continue;
        const auto duration = overlap_end - overlap_start;
        if (note.spoken && voiced) {
            timing_[i].matched += duration;
        } else if (pitch) {
            const auto error = *pitch - note.target_at((overlap_start + overlap_end) * 0.5);
            if (error > tolerance_) timing_[i].high += duration;
            else if (error < -tolerance_) timing_[i].low += duration;
            else timing_[i].matched += duration;
        }
    }
}

double VocalSession::accuracy(std::size_t note) const {
    const auto& target = chart_.notes.at(note);
    return std::clamp(timing_.at(note).matched / (target.end - target.start), 0.0, 1.0);
}

VocalNoteFeedback VocalSession::feedback(std::size_t note) const {
    if (accuracy(note) >= 0.65) return VocalNoteFeedback::hit;
    const auto& target = chart_.notes.at(note);
    const auto& timing = timing_.at(note);
    const auto missing = target.end - target.start - timing.matched - timing.high - timing.low;
    if (missing >= std::max(timing.high, timing.low)) return VocalNoteFeedback::undetected;
    return timing.high >= timing.low ? VocalNoteFeedback::high : VocalNoteFeedback::low;
}

std::string_view vocal_feedback_label(VocalNoteFeedback feedback) {
    switch (feedback) {
        case VocalNoteFeedback::hit: return "HIT";
        case VocalNoteFeedback::high: return "HIGH";
        case VocalNoteFeedback::low: return "LOW";
        case VocalNoteFeedback::undetected: return "NO PITCH";
    }
    return {};
}

std::size_t VocalSession::hits() const {
    std::size_t result = 0;
    for (std::size_t i = 0; i < chart_.notes.size(); ++i)
        if (accuracy(i) >= 0.65) ++result;
    return result;
}

VocalPhraseResult VocalSession::phrase_result(std::size_t phrase) const {
    const auto& bounds = chart_.phrases.at(phrase);
    VocalPhraseResult result;
    double authored = 0, matched = 0;
    for (std::size_t i = 0; i < chart_.notes.size(); ++i) {
        const auto& note = chart_.notes[i];
        if (note.start < bounds.start || note.start >= bounds.end) continue;
        ++result.notes;
        result.hits += accuracy(i) >= 0.65;
        authored += note.end - note.start;
        matched += timing_[i].matched;
    }
    if (authored > 0) result.accuracy = std::clamp(matched / authored, 0.0, 1.0);
    return result;
}

std::uint64_t VocalSession::score() const {
    double total = 0;
    for (std::size_t i = 0; i < chart_.notes.size(); ++i) total += accuracy(i);
    return static_cast<std::uint64_t>(std::lround(total * 100));
}

} // namespace rb4pc::runtime