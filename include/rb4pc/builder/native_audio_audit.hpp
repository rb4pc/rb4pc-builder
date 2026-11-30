#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace rb4pc::builder {

struct NativeAudioAudit {
    std::string mogg_sha256;
    std::string mix_sha256;
    std::uintmax_t file_bytes = 0;
    std::uint32_t version = 0;
    std::uint32_t ogg_offset = 0;
    std::uint32_t channels = 0;
    std::uint32_t sample_rate = 0;
    std::uint64_t declared_frames = 0;
    std::uint64_t decoded_frames = 0;
    std::uint64_t seek_frame = 0;
    std::uint64_t seek_block_frames = 0;
    std::uint64_t clipped_stereo_samples = 0;
    float decoded_peak = 0.0F;
    float stereo_peak = 0.0F;
    float pre_clamp_peak = 0.0F;
    std::vector<std::string> stems;
    bool embedded_ogg = false;
    bool finite_pcm = false;
    bool finite_mix = false;
    bool transport_complete = false;
    bool exact_declared_frame_count = false;
    bool seek_exact = false;
    bool native_audio_ready = false;
};

[[nodiscard]] NativeAudioAudit audit_native_audio(
    const std::filesystem::path& mogg_path, const std::filesystem::path& mix_metadata_path);
[[nodiscard]] std::string format_json(const NativeAudioAudit& audit);

} // namespace rb4pc::builder