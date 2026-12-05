#include "rb4pc/runtime/latency_calibration.hpp"

#include "rb4pc/runtime/five_fret_input.hpp"
#include "rb4pc/runtime/input.hpp"
#include "rb4pc/runtime/text.hpp"
#include "rb4pc/runtime/window.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#endif

namespace rb4pc::runtime {

bool LatencySamples::tap(int position_ms) {
    constexpr int total_ms = beat_interval_ms * (beat_count + 1);
    if (position_ms < 0 || position_ms >= total_ms) return false;
    const int beat = (position_ms + beat_interval_ms / 2) / beat_interval_ms;
    if (beat < 1 || beat > static_cast<int>(beat_count)) return false;
    const auto elapsed = position_ms - beat * beat_interval_ms;
    auto& sample = differences_[beat - 1];
    if (std::abs(elapsed) > 250 || sample) return false;
    sample = elapsed;
    return true;
}

std::size_t LatencySamples::count() const {
    return std::count_if(differences_.begin(), differences_.end(), [](const auto& sample) { return sample.has_value(); });
}

std::optional<int> LatencySamples::suggested_offset() const {
    std::vector<int> samples;
    for (const auto& value : differences_)
        if (value) samples.push_back(*value);
    if (samples.size() < 4) return std::nullopt;
    std::sort(samples.begin(), samples.end());
    const auto middle = samples.size() / 2;
    if (samples.size() % 2 != 0) return -samples[middle];
    return -static_cast<int>(std::lround((samples[middle - 1] + samples[middle]) / 2.0));
}

LatencySamples simulate_latency_samples(int delay_ms) {
    if (delay_ms < -250 || delay_ms > 250) throw std::invalid_argument("simulated latency must be within 250 ms");
    constexpr GameInputIdentity guitar{0x0738, 0x4161};
    std::array<std::uint8_t, 10> packet{};
    packet[1] = 1;
    const auto strum = decode_stratocaster_gip(guitar, 0x20, packet).value();
    packet[1] = 0;
    const auto neutral = decode_stratocaster_gip(guitar, 0x20, packet).value();
    FiveFretInputMapper mapper;
    LatencySamples samples;
    for (int beat = 1; beat <= static_cast<int>(LatencySamples::beat_count); ++beat) {
        (void)mapper.sample(neutral);
        if (!mapper.sample(strum).strum_pressed)
            throw std::runtime_error("could not detect simulated calibration strum");
        (void)samples.tap(beat * LatencySamples::beat_interval_ms + delay_ms);
    }
    return samples;
}

namespace {
#ifdef _WIN32
constexpr unsigned sample_rate = 44100;
constexpr unsigned beat_frames = sample_rate * LatencySamples::beat_interval_ms / 1000;

class ClickPlayback {
public:
    explicit ClickPlayback(float volume)
        : samples_(beat_frames * (LatencySamples::beat_count + 1)) {
        constexpr unsigned click_frames = sample_rate / 30;
        constexpr double angular_frequency = 2.0 * 3.141592653589793 * 1100.0;
        for (unsigned beat = 1; beat <= LatencySamples::beat_count; ++beat) {
            for (unsigned frame = 0; frame < click_frames; ++frame) {
                const auto envelope = 1.0 - static_cast<double>(frame) / click_frames;
                samples_[beat * beat_frames + frame] = static_cast<std::int16_t>(
                    12000 * volume * envelope * std::sin(angular_frequency * frame / sample_rate));
            }
        }
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = 1;
        format.nSamplesPerSec = sample_rate;
        format.wBitsPerSample = 16;
        format.nBlockAlign = 2;
        format.nAvgBytesPerSec = sample_rate * format.nBlockAlign;
        if (waveOutOpen(&device_, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR)
            throw std::runtime_error("could not open calibration audio device");
    }
    ~ClickPlayback() {
        (void)waveOutReset(device_);
        if (prepared_) (void)waveOutUnprepareHeader(device_, &buffer_, sizeof(buffer_));
        (void)waveOutClose(device_);
    }
    ClickPlayback(const ClickPlayback&) = delete;
    ClickPlayback& operator=(const ClickPlayback&) = delete;

    void play() {
        if (waveOutReset(device_) != MMSYSERR_NOERROR)
            throw std::runtime_error("could not reset calibration audio");
        if (!prepared_) {
            buffer_.lpData = reinterpret_cast<char*>(samples_.data());
            buffer_.dwBufferLength = static_cast<DWORD>(samples_.size() * sizeof(samples_.front()));
            if (waveOutPrepareHeader(device_, &buffer_, sizeof(buffer_)) != MMSYSERR_NOERROR)
                throw std::runtime_error("could not prepare calibration clicks");
            prepared_ = true;
        }
        if (waveOutWrite(device_, &buffer_, sizeof(buffer_)) != MMSYSERR_NOERROR)
            throw std::runtime_error("could not play calibration clicks");
    }

    [[nodiscard]] bool finished() const { return (buffer_.dwFlags & WHDR_DONE) != 0; }

    [[nodiscard]] int position_ms() const {
        MMTIME position{};
        position.wType = TIME_SAMPLES;
        if (waveOutGetPosition(device_, &position, sizeof(position)) != MMSYSERR_NOERROR)
            throw std::runtime_error("could not read calibration audio position");
        if (position.wType == TIME_SAMPLES) return static_cast<int>(1000ULL * position.u.sample / sample_rate);
        if (position.wType == TIME_BYTES) return static_cast<int>(1000ULL * position.u.cb / (sample_rate * 2));
        if (position.wType == TIME_MS) return static_cast<int>(position.u.ms);
        throw std::runtime_error("unsupported calibration audio position");
    }

private:
    std::vector<std::int16_t> samples_;
    HWAVEOUT device_{};
    WAVEHDR buffer_{};
    bool prepared_ = false;
};
#endif
} // namespace

void run_latency_calibration(RuntimeWindow& window, SoftwareFramebuffer& framebuffer, AppConfig& config,
                             std::optional<int> simulated_delay, InputPlayer player, std::optional<LatencyDevice> device) {
#ifdef _WIN32
    enum class Mode { idle, measure, test };
    constexpr auto white = 0xfff4f6f8U;
    constexpr auto muted = 0xffa9b8c7U;
    auto mode = Mode::idle;
    int offset = config.latency_for_device(player, device);
    int test_offset = 0;
    std::optional<int> last_tap;
    LatencySamples samples;
    std::optional<ClickPlayback> audio;
    std::string status;
    bool close = false;
    if (simulated_delay) {
        samples = simulate_latency_samples(*simulated_delay);
        offset = samples.suggested_offset().value();
        status = "SIMULATED GIP MEASUREMENT";
    }
    const auto start = [&](Mode next_mode) {
        if (!audio) audio.emplace(config.master_volume);
        audio->play();
        mode = next_mode;
        samples = {};
        last_tap.reset();
        test_offset = offset;
        status.clear();
    };

    std::optional<GameInputStratocaster> guitar;
    if (device == LatencyDevice::gameinput) guitar.emplace();
    std::uint16_t previous_strum = 0;
    const auto tap = [&] {
        const int position = audio->position_ms();
        if (samples.tap(position) && mode == Mode::test) {
            const int beat = (position + LatencySamples::beat_interval_ms / 2) / LatencySamples::beat_interval_ms;
            last_tap = position - beat * LatencySamples::beat_interval_ms + test_offset;
        }
    };
    window.run_frames("RB4PC Latency Calibration", framebuffer, [&] {
        if (close) return false;
        if (mode != Mode::idle && audio->finished()) {
            if (const auto suggestion = samples.suggested_offset()) {
                if (mode == Mode::measure) {
                    offset = *suggestion;
                    status = "ESTIMATE APPLIED TO PREVIEW";
                } else {
                    status = "MEDIAN TIMING ERROR " + std::to_string(-*suggestion + test_offset) + " MS";
                }
            } else {
                status = "AT LEAST FOUR TAPS ARE NEEDED";
            }
            mode = Mode::idle;
        }
        if (guitar) {
            const auto state = guitar->poll();
            const auto strum = static_cast<std::uint16_t>(state ? state->buttons & 3 : 0);
            if (mode != Mode::idle && (strum & ~previous_strum)) tap();
            previous_strum = strum;
        }
        framebuffer.clear(0xff0e1219);
        render_text(framebuffer, device == LatencyDevice::gameinput ? "GAMEINPUT CALIBRATION" :
            device == LatencyDevice::keyboard ? "KEYBOARD CALIBRATION" : "LATENCY CALIBRATION", 80, 64, white, 4);
        render_text(framebuffer, "ADJUSTMENT " + std::to_string(offset) + " MS", 80, 140, white, 3);
        render_text(framebuffer, "SAVED " + std::to_string(config.latency_for_device(player, device)) + " MS", 80, 184, muted, 2);
        if (mode != Mode::idle) {
            render_text(framebuffer, guitar ? "STRUM ON EACH CLICK" : "TAP SPACE ON EACH CLICK", 80, 245, 0xff7adfff, 3);
            render_text(framebuffer, "TAPS " + std::to_string(samples.count()), 80, 300, white, 3);
            if (mode == Mode::test && last_tap)
                render_text(framebuffer, "LAST TIMING ERROR " + std::to_string(*last_tap) + " MS", 80, 346, white, 2);
        } else {
            if (status.empty() && config.master_volume == 0.0F)
                render_text(framebuffer, "MASTER VOLUME IS ZERO", 80, 245, 0xffffd166, 2);
            render_text(framebuffer, status, 80, 282, 0xffffd166, 2);
        }
        render_text(framebuffer, "M MEASURE    T TEST    UP/DOWN ADJUST 10 MS    R ZERO", 80, 602, white, 2);
        render_text(framebuffer, "ENTER SAVE    ESC CANCEL", 80, 638, white, 2);
        return true;
    }, [&](MenuKey key) {
        try {
            if (key == MenuKey::back) close = true;
            else if (key == MenuKey::measure) start(Mode::measure);
            else if (key == MenuKey::test) start(Mode::test);
            else if (key == MenuKey::tap && mode != Mode::idle && !guitar) tap();
            else if (mode == Mode::idle) {
                if (key == MenuKey::up) offset = std::min(offset + 10, 250);
                else if (key == MenuKey::down) offset = std::max(offset - 10, -250);
                else if (key == MenuKey::reset) offset = 0;
                else if (key == MenuKey::confirm) {
                    auto updated = config;
                    if (device) updated.device_offsets.at(static_cast<std::size_t>(*device)) = offset;
                    else updated.set_latency(player, offset);
                    save_app_config(profile_file("rb4pc.ini"), updated);
                    config = updated;
                    status = "CALIBRATION SAVED";
                }
            }
        } catch (const std::exception& error) {
            mode = Mode::idle;
            audio.reset();
            status = error.what();
        }
    });
#else
    (void)window; (void)framebuffer; (void)config; (void)simulated_delay; (void)player; (void)device;
    throw std::runtime_error("latency calibration audio is unavailable");
#endif
}

} // namespace rb4pc::runtime
