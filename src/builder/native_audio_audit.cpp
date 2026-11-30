#include "rb4pc/builder/native_audio_audit.hpp"

#include "rb4pc/inspector/sha256.hpp"
#include "rb4pc/runtime/mogg_mix.hpp"
#include "rb4pc/runtime/mogg_parser.hpp"
#include "rb4pc/runtime/vorbis_playback_queue.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <stdexcept>

namespace rb4pc::builder {

NativeAudioAudit audit_native_audio(const std::filesystem::path& mogg_path,
                                    const std::filesystem::path& mix_metadata_path) {
    const auto header = runtime::parse_mogg_header(mogg_path);
    const auto vorbis = runtime::inspect_ogg_vorbis(mogg_path, header.ogg_offset);
    const auto mix = runtime::parse_mogg_mix_metadata(mix_metadata_path, vorbis.channels);
    NativeAudioAudit result;
    result.mogg_sha256 = inspector::sha256_file(mogg_path);
    result.mix_sha256 = inspector::sha256_file(mix_metadata_path);
    result.file_bytes = header.file_size;
    result.version = header.version;
    result.ogg_offset = header.ogg_offset;
    result.channels = vorbis.channels;
    result.sample_rate = vorbis.sample_rate;
    result.declared_frames = vorbis.final_granule;
    result.embedded_ogg = header.embedded_ogg;
    for (const auto& stem : mix.stems) result.stems.push_back(stem.name);

    runtime::VorbisPlaybackQueue queue(mogg_path, header.ogg_offset);
    queue.play();
    result.finite_pcm = true;
    result.finite_mix = true;
    while (!queue.source_exhausted()) {
        const auto block = queue.queue_next(4096);
        if (block.frame_count() == 0) throw std::runtime_error("native audio decoder stalled");
        for (const auto sample : block.samples) {
            result.finite_pcm = result.finite_pcm && std::isfinite(sample);
            result.decoded_peak = std::max(result.decoded_peak, std::abs(sample));
        }
        const auto stereo = runtime::mix_mogg_to_stereo(block, mix);
        for (const auto sample : stereo.samples) result.finite_mix = result.finite_mix && std::isfinite(sample);
        result.stereo_peak = std::max(result.stereo_peak, stereo.peak_amplitude);
        result.pre_clamp_peak = std::max(result.pre_clamp_peak, stereo.pre_clamp_peak_amplitude);
        result.clipped_stereo_samples += stereo.clipped_samples;
        queue.mark_completed(block.frame_count());
    }
    result.decoded_frames = queue.transport().completed_frames();
    result.transport_complete = queue.transport().finished();
    result.exact_declared_frame_count = result.decoded_frames == result.declared_frames;

    runtime::VorbisPlaybackQueue seek(mogg_path, header.ogg_offset);
    result.seek_frame = seek.transport().total_frames() / 2;
    seek.seek_frame(result.seek_frame);
    seek.play();
    const auto seek_block = seek.queue_next(4096);
    result.seek_block_frames = seek_block.frame_count();
    result.seek_exact = seek_block.first_frame == result.seek_frame && result.seek_block_frames != 0;
    result.native_audio_ready = result.version == 10 && result.embedded_ogg && result.channels != 0 &&
        result.sample_rate != 0 && result.finite_pcm && result.finite_mix && result.transport_complete &&
        result.exact_declared_frame_count && result.seek_exact && !result.stems.empty();
    return result;
}

std::string format_json(const NativeAudioAudit& a) {
    std::ostringstream out;
    out << "{\n  \"schemaVersion\": 1,\n  \"moggSha256\": \"" << a.mogg_sha256
        << "\",\n  \"mixSha256\": \"" << a.mix_sha256
        << "\",\n  \"fileBytes\": " << a.file_bytes << ",\n  \"moggVersion\": " << a.version
        << ",\n  \"oggOffset\": " << a.ogg_offset << ",\n  \"embeddedOgg\": " << (a.embedded_ogg ? "true" : "false")
        << ",\n  \"channels\": " << a.channels << ",\n  \"sampleRate\": " << a.sample_rate
        << ",\n  \"declaredFrames\": " << a.declared_frames
        << ",\n  \"decodedFrames\": " << a.decoded_frames
        << ",\n  \"decodedPeak\": " << a.decoded_peak
        << ",\n  \"stereoPeak\": " << a.stereo_peak
        << ",\n  \"preClampPeak\": " << a.pre_clamp_peak
        << ",\n  \"clippedStereoSamples\": " << a.clipped_stereo_samples
        << ",\n  \"seekFrame\": " << a.seek_frame
        << ",\n  \"seekBlockFrames\": " << a.seek_block_frames << ",\n  \"stems\": [";
    for (std::size_t i = 0; i < a.stems.size(); ++i) out << (i ? ", " : "") << '"' << a.stems[i] << '"';
    out << "],\n  \"checks\": {\"finitePcm\": " << (a.finite_pcm ? "true" : "false")
        << ", \"finiteMix\": " << (a.finite_mix ? "true" : "false")
        << ", \"transportComplete\": " << (a.transport_complete ? "true" : "false")
        << ", \"exactDeclaredFrameCount\": " << (a.exact_declared_frame_count ? "true" : "false")
        << ", \"seekExact\": " << (a.seek_exact ? "true" : "false")
        << "},\n  \"nativeAudioReady\": " << (a.native_audio_ready ? "true" : "false") << "\n}\n";
    return out.str();
}

} // namespace rb4pc::builder