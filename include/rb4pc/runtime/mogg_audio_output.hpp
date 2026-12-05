#pragma once

#include "rb4pc/runtime/audio_output.hpp"
#include "rb4pc/runtime/mogg_mix.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace rb4pc::runtime {

struct MoggPlaybackRange {
    std::uint64_t first_frame;
    std::uint64_t end_frame;
    unsigned speed_percent = 100;
};

struct PreparedPracticeAudio {
    std::vector<std::int16_t> samples;
    std::uint32_t sample_rate;
    std::uint64_t source_frames;
};

[[nodiscard]] StereoPcmBlock stretch_practice_audio(const StereoPcmBlock& input, unsigned speed_percent);
[[nodiscard]] PreparedPracticeAudio prepare_practice_audio(const std::filesystem::path& mogg_path,
    const std::filesystem::path& mix_metadata_path, const MoggMixConfig& mix, MoggPlaybackRange range);

[[nodiscard]] unsigned mogg_output_device_count();
[[nodiscard]] std::vector<std::string> mogg_output_device_names();
[[nodiscard]] std::optional<unsigned> find_mogg_output_device(std::string_view name);

using AudioCancellationCallback = std::function<bool()>;
using AudioPauseCallback = std::function<bool()>;
using MoggMixConfigProvider = std::function<MoggMixConfig()>;

void play_prepared_practice(const PreparedPracticeAudio& audio, const AudioProgressCallback& progress,
                            const AudioCancellationCallback& cancelled, const AudioPauseCallback& paused,
                            std::uint64_t first_source_frame = 0, std::optional<unsigned> output_device = std::nullopt);

[[nodiscard]] std::vector<std::int16_t> stereo_float_to_pcm16(const StereoPcmBlock& block);
std::uint64_t play_mogg_blocking(const std::filesystem::path& mogg_path,
                        const std::filesystem::path& mix_metadata_path,
                        const MoggMixConfig& config = {},
                        const AudioProgressCallback& progress = {},
                        const AudioCancellationCallback& cancellation = {},
                        const AudioPauseCallback& pause_requested = {},
                        const MoggMixConfigProvider& mix_config_provider = {}, std::optional<MoggPlaybackRange> range = std::nullopt,
                        std::optional<unsigned> output_device = std::nullopt);

} // namespace rb4pc::runtime
