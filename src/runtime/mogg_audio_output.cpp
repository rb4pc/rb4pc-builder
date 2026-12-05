#include "rb4pc/runtime/mogg_audio_output.hpp"

#include "rb4pc/runtime/mogg_parser.hpp"
#include "rb4pc/runtime/vorbis_playback_queue.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#endif

namespace rb4pc::runtime {

#ifdef _WIN32
namespace {
std::optional<std::uint64_t> wave_position(HWAVEOUT output, const WAVEFORMATEX& format) {
    MMTIME position{};
    position.wType = TIME_SAMPLES;
    if (waveOutGetPosition(output, &position, sizeof(position)) != MMSYSERR_NOERROR)
        return std::nullopt;
    switch (position.wType) {
        case TIME_SAMPLES: return position.u.sample;
        case TIME_BYTES: return position.u.cb / format.nBlockAlign;
        case TIME_MS: return static_cast<std::uint64_t>(position.u.ms) * format.nSamplesPerSec / 1000;
        default: return std::nullopt;
    }
}
} // namespace
#endif

std::vector<std::int16_t> stereo_float_to_pcm16(const StereoPcmBlock& block) {
    if (block.samples.size() % 2 != 0) throw std::runtime_error("stereo PCM block has an odd sample count");
    std::vector<std::int16_t> result;
    result.reserve(block.samples.size());
    for (const auto sample : block.samples) {
        if (!std::isfinite(sample)) throw std::runtime_error("stereo PCM block contains a non-finite sample");
        const auto limited = std::clamp(sample, -1.0F, 1.0F);
        result.push_back(static_cast<std::int16_t>(std::lround(limited * 32767.0F)));
    }
    return result;
}

StereoPcmBlock stretch_practice_audio(const StereoPcmBlock& input, unsigned speed_percent) {
    if (input.samples.size() % 2 || input.frame_count() == 0 || input.sample_rate == 0 ||
        (speed_percent != 50 && speed_percent != 75 && speed_percent != 100))
        throw std::invalid_argument("invalid input for practice time stretching");
    if (speed_percent == 100) return input;

    const auto frames = input.frame_count();
    const auto total = (frames * 100 + speed_percent / 2) / speed_percent;
    const auto window = std::min(frames, static_cast<std::size_t>(input.sample_rate * 0.04) + 2);
    const auto overlap = std::max<std::size_t>(1, window / 2);
    const auto hop = std::max<std::size_t>(1, window - overlap);
    const auto radius = static_cast<std::size_t>(input.sample_rate * 0.012);
    StereoPcmBlock output;
    output.sample_rate = input.sample_rate;
    output.samples.resize(total * 2);
    std::copy_n(input.samples.begin(), window * 2, output.samples.begin());

    const auto last_start = frames - window;
    for (std::size_t dest = hop; dest < total; dest += hop) {
        const auto nominal = std::min(last_start, (dest * speed_percent + 50) / 100);
        const auto lo = nominal > radius ? nominal - radius : 0;
        const auto hi = std::min(last_start, nominal + radius);
        const auto blend = std::min({overlap, total - dest, window});
        const auto correlation = [&](std::size_t source) {
            double dot = 0, source_power = 0, destination_power = 0;
            for (std::size_t i = 0; i < blend; i += 4) {
                for (std::size_t channel = 0; channel < 2; ++channel) {
                    const auto a = input.samples[(source + i) * 2 + channel];
                    const auto b = output.samples[(dest + i) * 2 + channel];
                    dot += a * b;
                    source_power += a * a;
                    destination_power += b * b;
                }
            }
            const auto distance = std::abs(static_cast<double>(source) - nominal);
            return dot / std::sqrt(source_power * destination_power + 1e-16) -
                   0.002 * distance / std::max<std::size_t>(1, radius);
        };
        auto best = nominal;
        auto best_score = correlation(nominal);
        const auto consider = [&](std::size_t candidate) {
            const auto score = correlation(candidate);
            if (score > best_score) {
                best = candidate;
                best_score = score;
            }
        };
        for (auto candidate = lo; candidate <= hi; candidate += 4) consider(candidate);
        const auto coarse = best;
        for (auto candidate = std::max(lo, coarse > 3 ? coarse - 3 : 0); candidate <= std::min(hi, coarse + 3); ++candidate)
            consider(candidate);

        for (std::size_t i = 0; i < std::min(window, total - dest); ++i) {
            const auto weight = i < blend ? static_cast<float>(i + 1) / static_cast<float>(blend + 1) : 1.0F;
            for (std::size_t channel = 0; channel < 2; ++channel) {
                auto& target = output.samples[(dest + i) * 2 + channel];
                target = std::lerp(target, input.samples[(best + i) * 2 + channel], weight);
            }
        }
    }
    return output;
}

PreparedPracticeAudio prepare_practice_audio(const std::filesystem::path& mogg_path,
    const std::filesystem::path& mix_metadata_path, const MoggMixConfig& mix, MoggPlaybackRange range) {
    const auto header = parse_mogg_header(mogg_path);
    VorbisPcmStream decoder(mogg_path, header.ogg_offset);
    const auto metadata = parse_mogg_mix_metadata(mix_metadata_path, decoder.channels());
    if (range.first_frame >= range.end_frame || range.end_frame > decoder.total_frames())
        throw std::invalid_argument("practice audio range is outside the track");
    if (range.first_frame != 0) decoder.seek_frame(range.first_frame);
    StereoPcmBlock clip;
    clip.sample_rate = decoder.sample_rate();
    while (decoder.frame_position() < range.end_frame) {
        const auto count = std::min<std::uint64_t>(4096, range.end_frame - decoder.frame_position());
        const auto decoded = decoder.read_frames(static_cast<std::size_t>(count));
        if (decoded.frame_count() == 0) throw std::runtime_error("practice decoder ended before the selected boundary");
        const auto mixed = mix_mogg_to_stereo(decoded, metadata, mix);
        clip.samples.insert(clip.samples.end(), mixed.samples.begin(), mixed.samples.end());
    }
    const auto source_frames = clip.frame_count();
    if (range.speed_percent != 100) clip = stretch_practice_audio(clip, range.speed_percent);
    return {stereo_float_to_pcm16(clip), clip.sample_rate, source_frames};
}

void play_prepared_practice(const PreparedPracticeAudio& audio, const AudioProgressCallback& progress,
                            const AudioCancellationCallback& cancelled, const AudioPauseCallback& paused,
                            std::uint64_t first_source_frame, std::optional<unsigned> output_device) {
#ifdef _WIN32
    if (audio.samples.empty() || audio.samples.size() > std::numeric_limits<DWORD>::max() / sizeof(std::int16_t))
        throw std::runtime_error("practice PCM is outside the waveOut buffer limit");
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 2;
    format.nSamplesPerSec = audio.sample_rate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = 4;
    format.nAvgBytesPerSec = audio.sample_rate * format.nBlockAlign;
    HWAVEOUT output = nullptr;
    if (waveOutOpen(&output, output_device.value_or(WAVE_MAPPER), &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR &&
        (!output_device || waveOutOpen(&output, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR))
        throw std::runtime_error("could not open prepared practice audio");
    const auto output_total = static_cast<std::uint64_t>(audio.samples.size() / 2);
    const auto source_start = std::min(first_source_frame, audio.source_frames);
    const auto output_start = source_start * output_total / audio.source_frames;
    WAVEHDR header{};
    header.lpData = reinterpret_cast<LPSTR>(const_cast<std::int16_t*>(audio.samples.data() + output_start * 2));
    header.dwBufferLength = static_cast<DWORD>((output_total - output_start) * 2 * sizeof(std::int16_t));
    bool prepared = false;
    const auto cleanup = [&] {
        if (prepared) {
            (void)waveOutReset(output);
            (void)waveOutUnprepareHeader(output, &header, sizeof(header));
        }
        (void)waveOutClose(output);
    };
    try {
        if (waveOutPrepareHeader(output, &header, sizeof(header)) != MMSYSERR_NOERROR)
            throw std::runtime_error("could not prepare practice PCM");
        prepared = true;
        if (waveOutWrite(output, &header, sizeof(header)) != MMSYSERR_NOERROR)
            throw std::runtime_error("could not write practice PCM");
        std::uint64_t last_progress = 0;
        bool is_paused = false;
        while (!(header.dwFlags & WHDR_DONE) && !cancelled()) {
            const bool requested = paused();
            if (requested != is_paused) {
                const auto status = requested ? waveOutPause(output) : waveOutRestart(output);
                if (status != MMSYSERR_NOERROR) throw std::runtime_error("could not change practice audio pause");
                is_paused = requested;
            }
            const auto output_frames = wave_position(output, format);
            if (!output_frames) throw std::runtime_error("could not read practice playback position");
            const auto absolute_source = std::min(*output_frames + output_start, output_total) * audio.source_frames / output_total;
            const auto source = absolute_source > source_start ? absolute_source - source_start : 0;
            if (source > last_progress) {
                progress(source);
                last_progress = source;
            }
            Sleep(2);
        }
        if (!cancelled()) progress(audio.source_frames - source_start);
    } catch (...) {
        cleanup();
        throw;
    }
    cleanup();
#else
    (void)audio; (void)progress; (void)cancelled; (void)paused; (void)first_source_frame; (void)output_device;
    throw std::runtime_error("practice audio is unavailable on this platform");
#endif
}

unsigned mogg_output_device_count() {
#ifdef _WIN32
    return waveOutGetNumDevs();
#else
    return 0;
#endif
}

std::vector<std::string> mogg_output_device_names() {
    std::vector<std::string> names(mogg_output_device_count());
#ifdef _WIN32
    for (unsigned index = 0; index < names.size(); ++index) {
        WAVEOUTCAPSW caps{};
        if (waveOutGetDevCapsW(index, &caps, sizeof(caps)) != MMSYSERR_NOERROR) continue;
        const auto size = WideCharToMultiByte(CP_UTF8, 0, caps.szPname, -1, nullptr, 0, nullptr, nullptr);
        if (size <= 1) continue;
        std::string name(static_cast<std::size_t>(size), '\0');
        WideCharToMultiByte(CP_UTF8, 0, caps.szPname, -1, name.data(), size, nullptr, nullptr);
        name.pop_back();
        names[index] = std::move(name);
    }
#endif
    return names;
}

std::optional<unsigned> find_mogg_output_device(std::string_view name) {
    if (name.empty()) return std::nullopt;
    const auto devices = mogg_output_device_names();
    const auto match = std::ranges::find(devices, name);
    if (match == devices.end()) return std::nullopt;
    return static_cast<unsigned>(match - devices.begin());
}

std::uint64_t play_mogg_blocking(const std::filesystem::path& mogg_path,
                        const std::filesystem::path& mix_metadata_path,
                        const MoggMixConfig& config,
                        const AudioProgressCallback& progress,
                        const AudioCancellationCallback& cancellation,
                        const AudioPauseCallback& pause_requested,
                        const MoggMixConfigProvider& mix_config_provider, std::optional<MoggPlaybackRange> range,
                        std::optional<unsigned> output_device) {
#ifdef _WIN32
    const auto header = parse_mogg_header(mogg_path);
    const auto vorbis = inspect_ogg_vorbis(mogg_path, header.ogg_offset);
    const auto metadata = parse_mogg_mix_metadata(mix_metadata_path, vorbis.channels);
    VorbisPlaybackQueue queue(mogg_path, header.ogg_offset);
    const auto first_frame = range ? range->first_frame : 0;
    const auto end_frame = range ? range->end_frame : queue.transport().total_frames();
    const auto speed_percent = range ? range->speed_percent : 100;
    if (first_frame >= end_frame || end_frame > queue.transport().total_frames() ||
        (speed_percent != 50 && speed_percent != 75 && speed_percent != 100))
        throw std::invalid_argument("invalid MOGG playback range or speed");
    if (first_frame != 0) queue.seek_frame(first_frame);

    std::vector<std::uint32_t> guitar_channels;
    for (const auto& stem : metadata.stems)
        if (stem.name == "guitar") guitar_channels = stem.channels;
    const auto sample_rate = queue.transport().sample_rate();
    const double max_delay = sample_rate * 0.003;
    const auto history_frames = static_cast<std::size_t>(std::ceil(max_delay)) + 2;
    std::vector<float> guitar_history(history_frames * guitar_channels.size());
    std::size_t history_position = 0;
    double smoothed_whammy = 0;
    double phase = 0;
    const double phase_step = 2 * std::numbers::pi * 5.0 / sample_rate;
    const double smoothing = 1.0 / std::max(1.0, sample_rate * 0.005);
    std::uint64_t whammy_frames = 0;

    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 2;
    format.nSamplesPerSec = sample_rate * speed_percent / 100;
    format.wBitsPerSample = 16;
    format.nBlockAlign = 4;
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    HWAVEOUT output = nullptr;
    if (waveOutOpen(&output, output_device.value_or(WAVE_MAPPER), &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR &&
        (!output_device || waveOutOpen(&output, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR))
        throw std::runtime_error("could not open selected or default MOGG output");

    struct OutputBuffer {
        std::vector<std::int16_t> samples;
        WAVEHDR header{};
        std::uint64_t frames = 0;
        bool prepared = false;
        bool active = false;
    };
    // Four short buffers cover decode and scheduler stalls while keeping a small mix update interval.
    std::array<OutputBuffer, 4> buffers;
    const std::uint64_t block_frames = range ? 2048 : 1024;
    queue.play();
    auto submit = [&](OutputBuffer& buffer) {
        if (queue.submitted_frames() >= end_frame || queue.source_exhausted()) return false;
        const auto requested = std::min(block_frames, end_frame - queue.submitted_frames());
        auto decoded = queue.queue_next(static_cast<std::size_t>(requested));
        if (decoded.frame_count() == 0) throw std::runtime_error("MOGG audio decoder stalled");
        const auto live_config = mix_config_provider ? mix_config_provider() : config;
        if (!std::isfinite(live_config.guitar_whammy) ||
            live_config.guitar_whammy < 0 || live_config.guitar_whammy > 1)
            throw std::runtime_error("invalid guitar whammy depth");
        std::uint64_t changed_frames = 0;
        if (!guitar_channels.empty() && (mix_config_provider || live_config.guitar_whammy > 0)) {
            for (std::size_t frame = 0; frame < decoded.frame_count(); ++frame) {
                smoothed_whammy += (live_config.guitar_whammy - smoothed_whammy) * smoothing;
                const double delay = max_delay * smoothed_whammy * (0.5 + 0.5 * std::sin(phase));
                const auto whole_delay = static_cast<std::size_t>(delay);
                const auto newer = (history_position + history_frames - whole_delay) % history_frames;
                const auto older = (newer + history_frames - 1) % history_frames;
                const auto fraction = static_cast<float>(delay - whole_delay);
                bool changed = false;
                for (std::size_t index = 0; index < guitar_channels.size(); ++index) {
                    auto& sample = decoded.samples[frame * decoded.channels + guitar_channels[index]];
                    guitar_history[history_position * guitar_channels.size() + index] = sample;
                    const auto bent = std::lerp(guitar_history[newer * guitar_channels.size() + index],
                                                guitar_history[older * guitar_channels.size() + index],
                                                fraction);
                    changed = changed || bent != sample;
                    sample = bent;
                }
                changed_frames += changed;
                history_position = (history_position + 1) % history_frames;
                phase += phase_step;
                if (phase >= 2 * std::numbers::pi) phase -= 2 * std::numbers::pi;
            }
        }
        const auto mixed = mix_mogg_to_stereo(decoded, metadata, live_config);
        buffer.samples = stereo_float_to_pcm16(mixed);
        buffer.frames = mixed.frame_count();
        buffer.header = {};
        buffer.header.lpData = reinterpret_cast<LPSTR>(buffer.samples.data());
        buffer.header.dwBufferLength = static_cast<DWORD>(buffer.samples.size() * sizeof(std::int16_t));
        if (waveOutPrepareHeader(output, &buffer.header, sizeof(buffer.header)) != MMSYSERR_NOERROR)
            throw std::runtime_error("waveOutPrepareHeader failed for MOGG buffer");
        buffer.prepared = true;
        if (waveOutWrite(output, &buffer.header, sizeof(buffer.header)) != MMSYSERR_NOERROR)
            throw std::runtime_error("waveOutWrite failed for MOGG buffer");
        whammy_frames += changed_frames;
        buffer.active = true;
        return true;
    };

    bool cancelled = false;
    std::uint64_t last_progress = 0;
    try {
        for (auto& buffer : buffers) static_cast<void>(submit(buffer));
        bool any_active = true;
        while (any_active) {
            if (cancellation && cancellation()) { cancelled = true; waveOutReset(output); break; }
            if (pause_requested && pause_requested()) {
                if (waveOutPause(output) != MMSYSERR_NOERROR)
                    throw std::runtime_error("waveOutPause failed for MOGG playback");
                while (pause_requested() && !(cancellation && cancellation())) Sleep(2);
                if (cancellation && cancellation()) { cancelled = true; waveOutReset(output); break; }
                if (waveOutRestart(output) != MMSYSERR_NOERROR)
                    throw std::runtime_error("waveOutRestart failed for MOGG playback");
            }
            any_active = false;
            for (auto& buffer : buffers) {
                if (!buffer.active) continue;
                any_active = true;
                if ((buffer.header.dwFlags & WHDR_DONE) == 0) continue;
                queue.mark_completed(buffer.frames);

                waveOutUnprepareHeader(output, &buffer.header, sizeof(buffer.header));
                buffer.prepared = false;
                buffer.active = false;
                if (submit(buffer)) any_active = true;
            }
            if (progress) {
                const auto completed = queue.transport().completed_frames() - first_frame;
                const auto submitted = completed + queue.outstanding_frames();
                const auto frames = std::clamp(wave_position(output, format).value_or(completed), completed, submitted);
                if (frames > last_progress) {
                    progress(frames);
                    last_progress = frames;
                }
            }
            if (any_active) Sleep(2);
        }
    } catch (...) {
        waveOutReset(output);
        for (auto& buffer : buffers)
            if (buffer.prepared) waveOutUnprepareHeader(output, &buffer.header, sizeof(buffer.header));
        waveOutClose(output);
        throw;
    }
    for (auto& buffer : buffers)
        if (buffer.prepared) waveOutUnprepareHeader(output, &buffer.header, sizeof(buffer.header));
    waveOutClose(output);
    if (!cancelled && queue.transport().completed_frames() != end_frame)
        throw std::runtime_error("MOGG playback ended before transport completion");
    return whammy_frames;
#else
    (void)mogg_path; (void)mix_metadata_path; (void)config; (void)progress;
    (void)cancellation; (void)pause_requested; (void)mix_config_provider; (void)range; (void)output_device;
    throw std::runtime_error("MOGG audio playback backend is unavailable on this platform");
#endif
}

} // namespace rb4pc::runtime
