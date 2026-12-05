#include "rb4pc/runtime/vocal_session.hpp"
#include "rb4pc/inspector/file_inspector.hpp"
#include "rb4pc/inspector/murmur_hash3.hpp"
#include "rb4pc/inspector/native_csv.hpp"
#include "rb4pc/inspector/native_rbsong.hpp"
#include "rb4pc/inspector/archive_layout.hpp"
#include "rb4pc/builder/build_plan.hpp"
#include "rb4pc/builder/audio_conversion_plan.hpp"
#include "rb4pc/builder/native_audio_audit.hpp"
#include "rb4pc/builder/asset_conversion_pipeline.hpp"
#include "rb4pc/builder/song_layout.hpp"
#include "rb4pc/builder/custom_song_catalog.hpp"
#include "rb4pc/inspector/asset_converter.hpp"
#include "rb4pc/inspector/payload_catalog.hpp"
#include "rb4pc/inspector/record_extractor.hpp"
#include "rb4pc/inspector/protected_ark.hpp"
#include "rb4pc/inspector/riff_parser.hpp"
#include "rb4pc/inspector/sha256.hpp"
#include "rb4pc/inspector/texture_container.hpp"
#include "rb4pc/runtime/archive_file_system.hpp"
#include "rb4pc/runtime/wave_loader.hpp"
#include "rb4pc/runtime/pcm_stream.hpp"
#include "rb4pc/runtime/runtime_session.hpp"
#include "rb4pc/runtime/input.hpp"
#include "rb4pc/runtime/window.hpp"
#include "rb4pc/runtime/ui.hpp"
#include "rb4pc/runtime/controller_icons.hpp"
#include "rb4pc/runtime/gameplay_timing.hpp"
#include "rb4pc/runtime/shell.hpp"
#include "rb4pc/runtime/shell_render.hpp"
#include "rb4pc/runtime/midi_parser.hpp"
#include "rb4pc/runtime/rbmid_parser.hpp"
#include "rb4pc/runtime/rbmid_midi_correlation.hpp"
#include "rb4pc/runtime/rbmid_writer.hpp"
#include "rb4pc/runtime/venue_timeline.hpp"
#include "rb4pc/runtime/five_fret_import.hpp"
#include "rb4pc/runtime/mogg_parser.hpp"
#include "rb4pc/runtime/mogg_mix.hpp"
#include "rb4pc/runtime/mogg_audio_output.hpp"
#include "rb4pc/runtime/song_directory.hpp"
#include "rb4pc/runtime/song_library.hpp"
#include "rb4pc/runtime/song_browser.hpp"
#include "rb4pc/runtime/vorbis_decoder.hpp"
#include "rb4pc/runtime/five_fret_chart.hpp"
#include "rb4pc/runtime/timed_chart.hpp"
#include "rb4pc/runtime/five_fret_gameplay.hpp"
#include "rb4pc/runtime/note_highway.hpp"
#include "rb4pc/runtime/five_fret_input.hpp"
#include "rb4pc/runtime/five_fret_session.hpp"
#include "rb4pc/runtime/audio_transport.hpp"
#include "rb4pc/runtime/pcm_playback_queue.hpp"
#include "rb4pc/runtime/artwork_texture.hpp"
#include "rb4pc/runtime/app_config.hpp"
#include "rb4pc/runtime/local_records.hpp"
#include "rb4pc/runtime/latency_calibration.hpp"
#include "rb4pc/runtime/text.hpp"
#include "rb4pc/builder/midi_session_plan.hpp"
#include "rb4pc/builder/song_session_plan.hpp"
#include "rb4pc/builder/song_metadata_writer.hpp"
#include "rb4pc/builder/native_songdata.hpp"
#include "rb4pc/builder/native_dta.hpp"
#include "rb4pc/builder/rbsong_writer.hpp"
#include "rb4pc/builder/song_assembler.hpp"
#include "rb4pc/builder/pc_archive_builder.hpp"
#include "rb4pc/builder/install_plan.hpp"
#include "rb4pc/builder/pc_asset_catalog.hpp"
#include "rb4pc/builder/pc_audio_catalog.hpp"
#include "rb4pc/builder/pc_character_catalog.hpp"
#include "rb4pc/builder/pc_corpus_audit.hpp"
#include "rb4pc/builder/pc_metadata_catalog.hpp"
#include "rb4pc/builder/texture_conversion_plan.hpp"
#include "rb4pc/builder/texture_research.hpp"

#include <cmath>
#include <numbers>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

bool expect(bool condition, const std::string& message) {
    if (!condition) std::cerr << message << '\n';
    return condition;
}

void write_file(const std::filesystem::path& path, const std::string& contents) {
    std::ofstream output(path, std::ios::binary);
    output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
}

std::string read_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void append_u16(std::vector<unsigned char>& output, std::uint16_t value) {
    output.push_back(static_cast<unsigned char>(value));
    output.push_back(static_cast<unsigned char>(value >> 8));
}

void append_u32(std::vector<unsigned char>& output, std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) output.push_back(static_cast<unsigned char>(value >> shift));
}

void append_u64(std::vector<unsigned char>& output, std::uint64_t value) {
    for (int shift = 0; shift < 64; shift += 8) output.push_back(static_cast<unsigned char>(value >> shift));
}

void append_string(std::vector<unsigned char>& output, const std::string& value) {
    append_u32(output, static_cast<std::uint32_t>(value.size()));
    output.insert(output.end(), value.begin(), value.end());
}

void write_test_hdr(const std::filesystem::path& path) {
    std::vector<unsigned char> plain;
    append_u32(plain, 10);
    append_u32(plain, 1);
    for (unsigned char value = 0; value < 16; ++value) plain.push_back(value);
    append_u32(plain, 2);
    append_u32(plain, 2);
    append_u32(plain, 3);
    append_u32(plain, 3);
    append_u32(plain, 2);
    append_string(plain, "main_ps4_2.ark");
    append_string(plain, "patch_main_ps4_0.ark");
    append_u32(plain, 2);
    append_u32(plain, 1);
    append_string(plain, "launch");
    append_u32(plain, 0);
    append_u32(plain, 1);
    append_u32(plain, 3);
    append_u32(plain, 0);
    append_string(plain, "test/file.bin");
    append_u32(plain, 0xffffffff);
    append_u32(plain, 3);
    append_u32(plain, 1);
    append_u32(plain, 0);

    constexpr std::uint32_t seed = 12345;
    std::int64_t state = seed;
    std::vector<unsigned char> encoded;
    append_u32(encoded, seed);
    for (const auto value : plain) {
        const auto quotient = state / 127773;
        auto next = 16807 * (state % 127773) - 2836 * quotient;
        if (next <= 0) next += 2147483647;
        state = next;
        encoded.push_back(value ^ static_cast<unsigned char>(state & 0xff));
    }
    std::ofstream output(path, std::ios::binary);
    output.write(reinterpret_cast<const char*>(encoded.data()), static_cast<std::streamsize>(encoded.size()));
}

void write_test_texture(const std::filesystem::path& path, std::uint32_t version,
                        std::uint32_t marker, unsigned char payload_delta = 0,
                        std::uint32_t magic = 6) {
    std::vector<unsigned char> bytes;
    append_u32(bytes, magic);
    append_u32(bytes, version);
    const auto header_size = magic == 3 ? 140U :
        (magic == 4 && version == 8 ? 164U : (version == 12 ? 124U : 172U));
    bytes.resize(bytes.size() + header_size, 0);
    append_u32(bytes, 2);
    for (const auto size : {4U, 2U}) {
        append_u32(bytes, size);
        append_u32(bytes, size);
        append_u32(bytes, 1);
        if (version == 12) {
            append_u32(bytes, 0);
            append_u32(bytes, 0);
        }
    }
    append_u32(bytes, marker);
    if (magic == 3) {
        for (unsigned char value = 0; value < 10; ++value) bytes.push_back(value + payload_delta);
        bytes.resize(bytes.size() + 28, 0);
        write_file(path, std::string(bytes.begin(), bytes.end()));
        return;
    }
    append_u32(bytes, 8);
    for (unsigned char value = 0; value < 8; ++value) bytes.push_back(value + payload_delta);
    append_u32(bytes, 2);
    bytes.push_back(0xaa + payload_delta);
    bytes.push_back(0x55 + payload_delta);
    bytes.resize(bytes.size() + 28, 0);
    write_file(path, std::string(bytes.begin(), bytes.end()));
}

void write_convertible_ps4_texture(const std::filesystem::path& path, std::uint32_t bits_per_pixel, bool single_mip = false) {
    std::vector<unsigned char> bytes;
    append_u32(bytes, 6);
    append_u32(bytes, 12);
    bytes.resize(bytes.size() + 124, 0);
    append_u32(bytes, single_mip ? 1 : 7);
    for (std::uint32_t size = 256; size >= (single_mip ? 256U : 4U); size /= 2) {
        append_u32(bytes, size);
        append_u32(bytes, size);
        append_u32(bytes, 1);
        append_u32(bytes, 0);
        append_u32(bytes, 0);
    }
    append_u32(bytes, 7);
    for (std::uint32_t size = 256; size >= (single_mip ? 256U : 4U); size /= 2) {
        const auto payload_size = size * size * bits_per_pixel / 8;
        append_u32(bytes, payload_size);
        const std::array<unsigned char, 16> red_bc3 = {
            0xff, 0xff, 0, 0, 0, 0, 0, 0,
            0x00, 0xf8, 0, 0, 0, 0, 0, 0};
        const auto block_size = bits_per_pixel == 4 ? 8U : 16U;
        for (std::uint32_t offset = 0; offset < payload_size; offset += block_size)
            bytes.insert(bytes.end(), red_bc3.end() - block_size, red_bc3.end());
    }
    bytes.resize(bytes.size() + 28, 0);
    write_file(path, std::string(bytes.begin(), bytes.end()));
}

} // namespace

int main() {
    const auto directory = std::filesystem::temp_directory_path() / "rb4pc-inspector-tests";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directory(directory);
    const auto native_rbsong_path = directory / "test.rbsong";
    std::vector<unsigned char> native_rbsong_bytes;
    append_u32(native_rbsong_bytes, 14); append_u32(native_rbsong_bytes, 1);
    append_u32(native_rbsong_bytes, 0); append_u32(native_rbsong_bytes, 20);
    append_u32(native_rbsong_bytes, 1); append_u32(native_rbsong_bytes, 23); append_u32(native_rbsong_bytes, 0x12345678U); append_u32(native_rbsong_bytes, 0);
    native_rbsong_bytes.push_back(1); native_rbsong_bytes.push_back(0);
    append_u32(native_rbsong_bytes, 1);
    append_u32(native_rbsong_bytes, 7); append_u32(native_rbsong_bytes, 3); append_u32(native_rbsong_bytes, 0);
    append_u32(native_rbsong_bytes, 0x11111111U); append_u32(native_rbsong_bytes, 0x22222222U);
    append_u32(native_rbsong_bytes, 0); append_u32(native_rbsong_bytes, 2); append_string(native_rbsong_bytes, "root"); append_u32(native_rbsong_bytes, 1);
    append_string(native_rbsong_bytes, "PropKeysSymCom"); append_string(native_rbsong_bytes, "PropKeys");
    append_u32(native_rbsong_bytes, 3); append_u64(native_rbsong_bytes, 1); append_u32(native_rbsong_bytes, 2);
    append_string(native_rbsong_bytes, "keys"); append_u32(native_rbsong_bytes, 256); append_u32(native_rbsong_bytes, 15);
    append_u64(native_rbsong_bytes, 0); append_u32(native_rbsong_bytes, 2);
    append_string(native_rbsong_bytes, "frame"); append_u32(native_rbsong_bytes, 0);
    append_string(native_rbsong_bytes, "value"); append_u32(native_rbsong_bytes, 11);
    append_string(native_rbsong_bytes, "driven_prop"); append_u32(native_rbsong_bytes, 16);
    append_u32(native_rbsong_bytes, 2); append_u32(native_rbsong_bytes, 0x3f800000U); append_string(native_rbsong_bytes, "verse");
    append_u32(native_rbsong_bytes, 0x40000000U); append_string(native_rbsong_bytes, "chorus");
    append_u32(native_rbsong_bytes, 0); append_u32(native_rbsong_bytes, 0); append_string(native_rbsong_bytes, "RBVenueAuthoring");
    append_u32(native_rbsong_bytes, 0); append_u64(native_rbsong_bytes, 1); append_string(native_rbsong_bytes, "world_event");
    append_u32(native_rbsong_bytes, 1);
    append_u32(native_rbsong_bytes, 10); append_u32(native_rbsong_bytes, 20);
    append_u32(native_rbsong_bytes, 30); append_u32(native_rbsong_bytes, 40);
    append_u32(native_rbsong_bytes, 0);
    write_file(native_rbsong_path, std::string(native_rbsong_bytes.begin(), native_rbsong_bytes.end()));
    const auto native_rbsong = rb4pc::inspector::read_native_rbsong_header(native_rbsong_path);
    const auto native_rbsong_tree = rb4pc::inspector::read_native_rbsong_tree(native_rbsong_path);
    const auto native_rbsong_serialized = rb4pc::inspector::serialize_native_rbsong_tree(native_rbsong_tree);
    const auto native_rbsong_diagnostic = rb4pc::inspector::diagnose_native_rbsong(native_rbsong_path);
    const auto native_rbsong_diagnostic_json = rb4pc::inspector::format_native_rbsong_diagnostic_json(native_rbsong_diagnostic);
    const auto native_rbsong_json = rb4pc::inspector::format_native_rbsong_tree_json(native_rbsong_tree);
    const auto native_rbsong_census_json = rb4pc::inspector::format_native_rbsong_census_json(native_rbsong_tree);
    const auto native_rbsong_writer_readiness_json = rb4pc::inspector::format_native_rbsong_writer_readiness_json(native_rbsong_tree);
    const auto native_rbsong_investigation_json = rb4pc::inspector::format_native_rbsong_investigation_audit_json(native_rbsong_tree);
    const auto native_rbsong_venue = rb4pc::inspector::summarize_native_rbsong_venue(native_rbsong_tree);
    const auto native_rbsong_venue_json = rb4pc::inspector::format_native_rbsong_venue_json(native_rbsong_tree);

    const auto native_csv_path = directory / "test.csv_pc";
    std::vector<unsigned char> native_csv_bytes;
    append_u32(native_csv_bytes, 1); append_u32(native_csv_bytes, 2); native_csv_bytes.push_back(',');
    const std::string native_csv_table("A\0B\0x\0y\0", 8);
    append_u32(native_csv_bytes, static_cast<std::uint32_t>(native_csv_table.size()));
    native_csv_bytes.insert(native_csv_bytes.end(), native_csv_table.begin(), native_csv_table.end());
    append_u32(native_csv_bytes, 2); append_u32(native_csv_bytes, 0); append_u32(native_csv_bytes, 2);
    append_u32(native_csv_bytes, 1); append_u32(native_csv_bytes, 2); append_u32(native_csv_bytes, 4); append_u32(native_csv_bytes, 6);
    write_file(native_csv_path, std::string(native_csv_bytes.begin(), native_csv_bytes.end()));
    const auto song_native_csv_path = directory / "gtrrhythm.csv_pc";
    write_file(song_native_csv_path, std::string(native_csv_bytes.begin(), native_csv_bytes.end()));
    const auto native_csv = rb4pc::inspector::read_native_csv(native_csv_path);
    const auto native_csv_json = rb4pc::inspector::format_native_csv_summary_json(native_csv);
    const auto native_csv_serialized = rb4pc::inspector::serialize_native_csv(native_csv);
    const auto native_csv_roundtrip_path = directory / "test-roundtrip.csv_pc";
    rb4pc::inspector::write_native_csv(native_csv, native_csv_roundtrip_path);
    auto invalid_native_csv = native_csv;
    invalid_native_csv.header_offsets[0] = static_cast<std::uint32_t>(invalid_native_csv.string_table.size());
    bool invalid_native_csv_rejected = false;
    try { static_cast<void>(rb4pc::inspector::serialize_native_csv(invalid_native_csv)); }
    catch (const std::runtime_error&) { invalid_native_csv_rejected = true; }

    const auto protected_ark_path = directory / "protected.ark";
    const std::string protected_plain = "logical protected ARK bytes";
    std::vector<unsigned char> protected_footer(60, 0);
    protected_footer[24] = 60; // Key-material size descriptor is 36 bytes from EOF.
    write_file(protected_ark_path, protected_plain + std::string(protected_footer.begin(), protected_footer.end()));
    const auto protected_info = rb4pc::inspector::inspect_protected_ark(protected_ark_path);
    if (!protected_info) throw std::runtime_error("synthetic protected ARK was not detected");
    std::string protected_stored = protected_plain;
    std::uint8_t protected_key = protected_info->initial_key;
    for (std::size_t index = 0; index < protected_stored.size(); ++index) {
        const auto stored = static_cast<std::uint8_t>(protected_plain[index]) ^ protected_key;
        protected_stored[index] = static_cast<char>(stored);
        protected_key = static_cast<std::uint8_t>((protected_info->initial_key ^ stored) - index);
    }
    write_file(protected_ark_path, protected_stored + std::string(protected_footer.begin(), protected_footer.end()));
    std::ostringstream protected_decoded;
    rb4pc::inspector::copy_ark_range(protected_ark_path, 0, protected_plain.size(), protected_decoded);
    if (protected_decoded.str() != protected_plain) {
        throw std::runtime_error("protected ARK range decode did not preserve logical bytes");
    }
    const auto unprotected_ark_path = directory / "unprotected-descriptor-collision.ark";
    std::vector<unsigned char> unprotected_bytes(128, 0);
    unprotected_bytes[92] = 40; // Plausible descriptor bytes inside ordinary payload data.
    write_file(unprotected_ark_path, std::string(unprotected_bytes.begin(), unprotected_bytes.end()));
    if (rb4pc::inspector::inspect_protected_ark(unprotected_ark_path, unprotected_bytes.size())) {
        throw std::runtime_error("declared-size unprotected ARK was misdetected as protected");
    }
    std::ostringstream unprotected_copy;
    rb4pc::inspector::copy_ark_range(
        unprotected_ark_path, 0, unprotected_bytes.size(), unprotected_copy, unprotected_bytes.size());
    if (unprotected_copy.str() != std::string(unprotected_bytes.begin(), unprotected_bytes.end())) {
        throw std::runtime_error("unprotected ARK copy changed descriptor-collision bytes");
    }

    const auto metadata_song_directory = directory / "Metadata Song";
    std::filesystem::create_directory(metadata_song_directory);
    const auto song_ini_path = metadata_song_directory / "song.ini";
    write_file(song_ini_path, "[song]\nname = Test Song\nartist = Test Artist\nalbum = Test Album\ngenre = Rock\nyear = 2026\npreview_start_time = 12345\n");
    const auto metadata_conversion = rb4pc::builder::convert_song_ini_metadata(song_ini_path, directory / "canonical-metadata.json");
    const auto canonical_metadata = rb4pc::builder::read_canonical_song_metadata(metadata_conversion.destination);
    bool metadata_overwrite_rejected = false;
    try { static_cast<void>(rb4pc::builder::convert_song_ini_metadata(song_ini_path, metadata_conversion.destination)); }
    catch (const std::runtime_error&) { metadata_overwrite_rejected = true; }
    const auto batch_song_directory = directory / "Batch Song";
    std::filesystem::create_directory(batch_song_directory);
    write_file(batch_song_directory / "song.ini", "[song]\nname = Batch Song\nartist = Batch Artist\nshortname = batch_song\n");
    const auto metadata_batch = rb4pc::builder::convert_song_metadata_batch(directory, directory / "metadata-batch");
    const auto duplicate_root = directory / "duplicate-metadata";
    std::filesystem::create_directories(duplicate_root / "a"); std::filesystem::create_directories(duplicate_root / "b");
    write_file(duplicate_root / "a" / "song.ini", "[song]\nname = A\nartist = Artist\nshortname = duplicate\n");
    write_file(duplicate_root / "b" / "song.ini", "[song]\nname = B\nartist = Artist\nshortname = DUPLICATE\n");
    bool duplicate_batch_rejected = false;
    try { static_cast<void>(rb4pc::builder::convert_song_metadata_batch(duplicate_root, directory / "duplicate-output")); }
    catch (const std::runtime_error&) { duplicate_batch_rejected = true; }    const rb4pc::builder::NativeMoggsongMetadata native_moggsong_expected{"o161437539_thememoryremain.mogg", "o161437539_thememoryremain.rbmid"};
    const auto native_moggsong = rb4pc::builder::write_native_moggsong_metadata(native_moggsong_expected, directory / "test.moggsong_dta_pc");
    const auto native_moggsong_read = rb4pc::builder::read_native_moggsong_metadata(native_moggsong.destination);
    rb4pc::builder::NativeSongData native_songdata_expected;
    native_songdata_expected.type = 11; native_songdata_expected.song_id = 95999865; native_songdata_expected.version = -1;
    native_songdata_expected.game_origin = "ugc_plus"; native_songdata_expected.preview_start = 50806.0F; native_songdata_expected.preview_end = 80806.0F;
    native_songdata_expected.name = "The Memory Remains"; native_songdata_expected.artist = "Metallica"; native_songdata_expected.album_name = "ReLoad";
    native_songdata_expected.album_track_number = 0; native_songdata_expected.album_year = 1997; native_songdata_expected.original_year = 1997;
    native_songdata_expected.genre = "metal"; native_songdata_expected.song_length = 293601.0F;
    native_songdata_expected.guitar_rank = 221.0F; native_songdata_expected.bass_rank = 181.0F; native_songdata_expected.vocals_rank = 218.0F;
    native_songdata_expected.drum_rank = 151.0F; native_songdata_expected.band_rank = 215.0F;
    native_songdata_expected.keys_rank = 0.0F; native_songdata_expected.real_keys_rank = 0.0F;
    native_songdata_expected.tutorial = false; native_songdata_expected.album_art = true; native_songdata_expected.cover = false;
    native_songdata_expected.vocal_gender = 1; native_songdata_expected.medium = ""; native_songdata_expected.has_freestyle_vocals = false;
    native_songdata_expected.vocal_parts = 3; native_songdata_expected.flags = 0; native_songdata_expected.fake = false;
    native_songdata_expected.short_name = "o161437539_thememoryremain";
    const auto native_songdata_written = rb4pc::builder::write_native_songdata(native_songdata_expected, directory / "test.songdta_pc");
    const auto native_songdata_read = rb4pc::builder::read_native_songdata(native_songdata_written.destination);
    const auto native_songdata_roundtrip = rb4pc::builder::roundtrip_native_songdata(native_songdata_written.destination, directory / "roundtrip.songdta_pc");    const auto native_ini_directory = directory / "Native Ini Song"; std::filesystem::create_directory(native_ini_directory);
    const auto native_ini = native_ini_directory / "song.ini";
    write_file(native_ini, "[song]\nname = Native Test\nartist = Test Artist\nalbum = Test Album\ngenre = rock\nyear = 2026\nshortname = native_test\nsong_id = 424242\nsong_length = 180000\npreview_start_time = 10000\npreview_end_time = 40000\ndiff_guitar = 150\nvocal_parts = 2\ncover = true\n");
    const auto native_ini_conversion = rb4pc::builder::convert_song_ini_to_native_songdata(native_ini, directory / "native-from-ini.songdta_pc");
    const auto native_ini_read = rb4pc::builder::read_native_songdata(native_ini_conversion.write.destination);
    bool missing_native_required_rejected = false;
    try { static_cast<void>(rb4pc::builder::convert_song_ini_to_native_songdata(song_ini_path, directory / "invalid-native.songdta_pc")); }
    catch (const std::runtime_error&) { missing_native_required_rejected = true; }    const auto audio_plan_directory = directory / "audio-plan";
    std::filesystem::create_directory(audio_plan_directory);
    write_file(audio_plan_directory / "native.ogg", "OggSdemo");
    write_file(audio_plan_directory / "native.wav", std::string("RIFF\x04\0\0\0WAVE", 12));
    std::vector<unsigned char> planned_mogg;
    append_u32(planned_mogg, 10); append_u32(planned_mogg, 12); append_u32(planned_mogg, 0);
    planned_mogg.insert(planned_mogg.end(), {'O','g','g','S'});
    write_file(audio_plan_directory / "embedded.mogg", std::string(planned_mogg.begin(), planned_mogg.end()));
    write_file(audio_plan_directory / "unknown.vgs", "VGS DATA");
    write_file(audio_plan_directory / "truncated.wav", "x");
    const auto audio_conversion_plan = rb4pc::builder::plan_audio_conversions(audio_plan_directory);
    const auto audio_conversion_plan_json = rb4pc::builder::format_json(audio_conversion_plan);
    const auto audio_extraction = rb4pc::builder::extract_embedded_ogg(
        audio_plan_directory / "embedded.mogg", directory / "extracted.ogg");
    const auto audio_batch = rb4pc::builder::extract_audio_batch(
        audio_plan_directory, directory / "audio-batch");
    const auto hash_path = directory / "hash-test.bin";
    const auto config_path = directory / "rb4pc.ini";
    rb4pc::runtime::save_app_config(config_path, {0.5F, -25, true});
    const auto app_config = rb4pc::runtime::load_app_config(config_path);
    const auto legacy_config_path = directory / "legacy-rb4pc.ini";
    write_file(legacy_config_path, "master_volume=1.0\nlatency_ms=0\n");
    const auto legacy_config = rb4pc::runtime::load_app_config(legacy_config_path);
    write_file(directory / "invalid-rb4pc.ini", "master_volume=2.0\nlatency_ms=0\n");
    bool invalid_config_rejected = false;
    try { static_cast<void>(rb4pc::runtime::load_app_config(directory / "invalid-rb4pc.ini")); }
    catch (const std::runtime_error&) { invalid_config_rejected = true; }
    const auto path = directory / "main_ps4.hdr";
    const std::string contents = "abc";

    const auto texture_directory = directory / "texture-corpus";
    std::filesystem::create_directory(texture_directory);
    const auto ps4_texture_path = texture_directory / "texture-ps4.texture";
    const auto pc_texture_path = texture_directory / "texture-pc.texture";
    const auto changed_texture_path = texture_directory / "texture-changed.texture";
    const auto legacy_texture_path = texture_directory / "texture-legacy.texture";
    const auto opaque_texture_path = texture_directory / "texture-opaque.texture";
    write_test_texture(ps4_texture_path, 12, 7);
    write_test_texture(pc_texture_path, 9, 6);
    write_test_texture(changed_texture_path, 9, 6, 1);
    write_test_texture(legacy_texture_path, 8, 6, 0, 4);
    write_test_texture(opaque_texture_path, 7, 5, 0, 3);
    const auto ps4_texture = rb4pc::inspector::inspect_texture_container(ps4_texture_path);
    const auto pc_texture = rb4pc::inspector::inspect_texture_container(pc_texture_path);
    const auto changed_texture = rb4pc::inspector::inspect_texture_container(changed_texture_path);
    const auto legacy_texture = rb4pc::inspector::inspect_texture_container(legacy_texture_path);
    const auto opaque_texture = rb4pc::inspector::inspect_texture_container(opaque_texture_path);
    const auto texture_pair_source_root = directory / "texture-pair-source";
    const auto texture_pair_reference_root = directory / "texture-pair-reference";
    std::filesystem::create_directory(texture_pair_source_root);
    std::filesystem::create_directory(texture_pair_reference_root);
    write_test_texture(texture_pair_source_root / "cover.png_ps4", 12, 7);
    write_test_texture(texture_pair_reference_root / "cover.png_pc", 9, 6);
    write_test_texture(texture_pair_source_root / "unmatched.png_ps4", 12, 7);
    const auto texture_directory_pairs = rb4pc::builder::compare_texture_directories(
        texture_pair_source_root, texture_pair_reference_root);
    const auto texture_directory_pairs_json = rb4pc::builder::format_json(texture_directory_pairs);
    const auto texture_match = rb4pc::inspector::compare_texture_payloads(ps4_texture, pc_texture);
    const auto texture_pair_report = rb4pc::builder::compare_texture_pair(ps4_texture_path, pc_texture_path);
    const auto texture_pair_json = rb4pc::builder::format_json(texture_pair_report);
    const auto texture_mismatch = rb4pc::inspector::compare_texture_payloads(ps4_texture, changed_texture);
    const auto texture_corpus = rb4pc::inspector::inspect_texture_corpus(texture_directory, ".texture");
    const auto magic4_evidence = rb4pc::builder::profile_magic4_version8(texture_directory);
    const auto magic4_evidence_json = rb4pc::builder::format_json(magic4_evidence);
    const auto convertible_texture_path = texture_directory / "convertible.texture";
    const auto converted_texture_path = texture_directory / "converted.texture";
    const auto convertible_texture_8bpp_path = texture_directory / "convertible-8bpp.texture";
    const auto converted_texture_8bpp_path = texture_directory / "converted-8bpp.texture";
    write_convertible_ps4_texture(convertible_texture_path, 4);
    write_convertible_ps4_texture(convertible_texture_8bpp_path, 8);
    const auto texture_conversion_plan = rb4pc::builder::plan_texture_conversions(texture_directory);
    const auto texture_conversion_plan_json = rb4pc::builder::format_json(texture_conversion_plan);
    const auto texture_coverage = rb4pc::builder::build_texture_coverage_matrix(texture_directory);
    const auto texture_coverage_json = rb4pc::builder::format_json(texture_coverage);
    const auto texture_batch_path = directory / "texture-batch";
    const auto texture_batch = rb4pc::builder::convert_texture_batch(texture_directory, texture_batch_path);
    bool existing_texture_batch_rejected = false;
    try { static_cast<void>(rb4pc::builder::convert_texture_batch(texture_directory, texture_batch_path)); }
    catch (const std::runtime_error&) { existing_texture_batch_rejected = true; }
    const auto texture_batch_verification =
        rb4pc::builder::verify_texture_batch(texture_directory, texture_batch_path);
    std::filesystem::remove(texture_batch_path / "convertible-8bpp.texture_pc");
    const auto incomplete_texture_batch_verification =
        rb4pc::builder::verify_texture_batch(texture_directory, texture_batch_path);
    const auto texture_conversion = rb4pc::inspector::convert_linear_ps4_texture_to_pc(
        convertible_texture_path, converted_texture_path);
    const auto converted_texture = rb4pc::inspector::inspect_texture_container(converted_texture_path);
    const auto texture_conversion_8bpp = rb4pc::inspector::convert_linear_ps4_texture_to_pc(
        convertible_texture_8bpp_path, converted_texture_8bpp_path);
    const auto converted_texture_8bpp = rb4pc::inspector::inspect_texture_container(converted_texture_8bpp_path);
    const auto decoded_texture = rb4pc::runtime::decode_artwork_texture(converted_texture_path);
    const auto decoded_texture_8bpp = rb4pc::runtime::decode_artwork_texture(converted_texture_8bpp_path);
    rb4pc::builder::AssetConversionPipelineResult asset_pipeline;
    try { asset_pipeline = rb4pc::builder::convert_asset_pipeline(directory, directory / "asset-pipeline"); }
    catch (const std::exception& error) { std::cerr << "asset pipeline fixture: " << error.what() << '\n'; }
    bool single_mip_verified = true;
    for (const auto bpp : {4U, 8U}) {
        const auto source = directory / ("single-mip-" + std::to_string(bpp) + ".png_ps4");
        const auto destination = directory / ("single-mip-" + std::to_string(bpp) + ".png_pc");
        write_convertible_ps4_texture(source, bpp, true);
        const auto conversion = rb4pc::inspector::convert_linear_ps4_texture_to_pc(source, destination);
        const auto texture = rb4pc::inspector::inspect_texture_container(destination);
        const auto artwork = rb4pc::runtime::decode_artwork_texture(destination);
        single_mip_verified &= expect(conversion.bits_per_pixel == bpp && texture.mipmaps.size() == 1 &&
            texture.mipmaps.front().sha256 == conversion.payload_sha256 && artwork.width == 256 &&
            artwork.height == 256 && artwork.pixels.front() == 0xffff0000,
            "Single-mip PS4 conversion must preserve the compressed image and render correctly");
    }
    std::ifstream converted_texture_8bpp_stream(converted_texture_8bpp_path, std::ios::binary);
    const auto converted_texture_8bpp_header_hash = rb4pc::inspector::sha256_range(
        converted_texture_8bpp_stream, 8, 172);
    converted_texture_8bpp_stream.close();

    write_file(hash_path, contents);
    write_file(directory / "main_ps4_2.ark", "two");
    write_file(directory / "patch_main_ps4_0.ark", "two");
    write_test_hdr(path);
    const auto midi_path = directory / "notes.mid";
    write_file(midi_path, std::string("MThd\0\0\0\6\0\1\0\2\x01\xe0", 14));
    const auto track_midi_path = directory / "track.mid";
    const auto rbmid_path = directory / "generated.rbmid_pc";
    const auto rbmid_prefix_path = directory / "prefix.rbmid_pc";
    const auto mogg_path = directory / "audio.mogg";
    const auto ogg_path = directory / "audio.ogg";
    const auto mogg_mix_path = directory / "audio.mogg.dta";
    const std::array<unsigned char, 50> track_midi = {
        'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 1, 0xe0,
        'M', 'T', 'r', 'k', 0, 0, 0, 28,
        0, 0xff, 3, 4, 'T', 'e', 's', 't',
        0, 0xff, 0x51, 3, 7, 0xa1, 0x20,
        0, 0x90, 0x3c, 0x64,
        0x83, 0x60, 0x80, 0x3c, 0,
        0, 0xff, 0x2f, 0};
    write_file(track_midi_path, std::string(track_midi.begin(), track_midi.end()));
    const auto assembly_midi_path = directory / "assembly.mid";
    const std::vector<unsigned char> assembly_midi = {
        'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 1, 0, 3, 1, 0xe0,
        'M', 'T', 'r', 'k', 0, 0, 0, 43,
        0, 0xff, 3, 11, 'P', 'A', 'R', 'T', ' ', 'G', 'U', 'I', 'T', 'A', 'R',
        0, 0xff, 0x58, 4, 4, 2, 24, 8,
        0, 0xff, 0x51, 3, 0, 0xf4, 0x24,
        0, 0x90, 96, 100,
        0x9e, 0x00, 0x80, 96, 0,
        0, 0xff, 0x2f, 0,
        'M', 'T', 'r', 'k', 0, 0, 0, 21,
        0, 0xff, 3, 4, 'B', 'E', 'A', 'T',
        0, 0x90, 12, 100,
        0x9e, 0x00, 0x80, 12, 0,
        0, 0xff, 0x2f, 0,
        'M', 'T', 'r', 'k', 0, 0, 0, 24,
        0, 0xff, 3, 6, 'E', 'V', 'E', 'N', 'T', 'S',
        0x9e, 0x00, 0xff, 1, 5, '[', 'e', 'n', 'd', ']',
        0, 0xff, 0x2f, 0};
    write_file(assembly_midi_path, std::string(assembly_midi.begin(), assembly_midi.end()));
    write_file(rbmid_path, std::string("\x10\0\0\0synthetic-rbmid", 19));
    std::vector<unsigned char> rbmid_prefix_bytes;
    append_u32(rbmid_prefix_bytes, 0x2f);
    append_u32(rbmid_prefix_bytes, 1);
    append_string(rbmid_prefix_bytes, "PART VOCALS");
    append_u32(rbmid_prefix_bytes, 2);
    append_u32(rbmid_prefix_bytes, 120);
    append_string(rbmid_prefix_bytes, "hello");
    append_u32(rbmid_prefix_bytes, 240);
    append_string(rbmid_prefix_bytes, "world");
    append_u32(rbmid_prefix_bytes, 0xffffffffU);
    append_u32(rbmid_prefix_bytes, 2);
    rbmid_prefix_bytes.push_back(3);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 100);
    append_u32(rbmid_prefix_bytes, 31);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 120);
    append_u32(rbmid_prefix_bytes, 240);
    rbmid_prefix_bytes.push_back(1);
    append_u32(rbmid_prefix_bytes, 1);
    append_string(rbmid_prefix_bytes, "PART GUITAR");
    append_u32(rbmid_prefix_bytes, 4);
    append_u32(rbmid_prefix_bytes, 5);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 0x3fc00000U);
    append_u32(rbmid_prefix_bytes, 300);
    append_u16(rbmid_prefix_bytes, 20);
    append_u16(rbmid_prefix_bytes, 30);
    append_u32(rbmid_prefix_bytes, 31);
    append_u32(rbmid_prefix_bytes, 6);
    append_u16(rbmid_prefix_bytes, 7);
    append_u32(rbmid_prefix_bytes, 8);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 2);
    append_u32(rbmid_prefix_bytes, 320);
    append_u32(rbmid_prefix_bytes, 4);
    append_u32(rbmid_prefix_bytes, 400);
    append_u32(rbmid_prefix_bytes, 12);
    append_u32(rbmid_prefix_bytes, 9);
    append_u32(rbmid_prefix_bytes, 10);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 2);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 420);
    append_u32(rbmid_prefix_bytes, 480);
    append_u32(rbmid_prefix_bytes, 3);
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 2);
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 500);
    append_u32(rbmid_prefix_bytes, 560);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 4);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 2);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 600);
    append_string(rbmid_prefix_bytes, "mix_3");
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 2);
    append_u32(rbmid_prefix_bytes, 11);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 0x40200000U);
    append_u32(rbmid_prefix_bytes, 700);
    append_u16(rbmid_prefix_bytes, 25);
    append_u16(rbmid_prefix_bytes, 40);
    append_u32(rbmid_prefix_bytes, 5);
    rbmid_prefix_bytes.push_back(1);
    rbmid_prefix_bytes.push_back(0);
    append_u32(rbmid_prefix_bytes, 8);
    append_u32(rbmid_prefix_bytes, 12);
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 90);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 2);
    append_u32(rbmid_prefix_bytes, 2);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 800);
    append_u32(rbmid_prefix_bytes, 100);
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 60);
    append_u32(rbmid_prefix_bytes, 60);
    append_u32(rbmid_prefix_bytes, 0x40400000U);
    append_u32(rbmid_prefix_bytes, 900);
    append_u32(rbmid_prefix_bytes, 0x3f000000U);
    append_u16(rbmid_prefix_bytes, 40);
    append_string(rbmid_prefix_bytes, "la");
    rbmid_prefix_bytes.insert(rbmid_prefix_bytes.end(), {1, 0, 0, 0, 0, 1, 0, 0, 1});
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 950);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 0x40800000U);
    append_u32(rbmid_prefix_bytes, 0x40a00000U);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 0xffffffffU);
    append_u32(rbmid_prefix_bytes, 0x42c80000U);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 1000);
    append_u32(rbmid_prefix_bytes, 0x3fa00000U);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 0x40800000U);
    append_u32(rbmid_prefix_bytes, 960);
    append_u32(rbmid_prefix_bytes, 0x425e0000U);
    append_u32(rbmid_prefix_bytes, 0x42908000U);
    append_u32(rbmid_prefix_bytes, 170);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 1200);
    append_u32(rbmid_prefix_bytes, 1250);
    rbmid_prefix_bytes.push_back(0);
    append_u32(rbmid_prefix_bytes, 0x461c4000U);
    append_u32(rbmid_prefix_bytes, 0x46ea6000U);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 0x40a00000U);
    append_u32(rbmid_prefix_bytes, 2);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 0x40c00000U);
    append_u32(rbmid_prefix_bytes, 0x3fc00000U);
    append_u32(rbmid_prefix_bytes, 3);
    rbmid_prefix_bytes.push_back(4);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 0x40e00000U);
    append_u32(rbmid_prefix_bytes, 5);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 100);
    append_u32(rbmid_prefix_bytes, 110);
    append_u32(rbmid_prefix_bytes, 0xfffffffeU);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 120);
    append_u32(rbmid_prefix_bytes, 130);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 140);
    append_u32(rbmid_prefix_bytes, 150);
    append_u32(rbmid_prefix_bytes, 2);
    append_u32(rbmid_prefix_bytes, 60);
    append_u32(rbmid_prefix_bytes, 64);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 160);
    append_u32(rbmid_prefix_bytes, 170);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 180);
    append_u32(rbmid_prefix_bytes, 190);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 0);
    append_string(rbmid_prefix_bytes, "beat");
    append_u32(rbmid_prefix_bytes, 200);
    append_u32(rbmid_prefix_bytes, 210);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 0xffffffffU);
    append_u32(rbmid_prefix_bytes, 0x3e800000U);
    append_u32(rbmid_prefix_bytes, 0x3f400000U);
    append_u32(rbmid_prefix_bytes, 220);
    append_u32(rbmid_prefix_bytes, 230);
    append_u32(rbmid_prefix_bytes, 2);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 3);
    append_string(rbmid_prefix_bytes, "name2");
    append_u32(rbmid_prefix_bytes, 240);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 4);
    append_string(rbmid_prefix_bytes, "ex");
    append_u32(rbmid_prefix_bytes, 250);
    append_u32(rbmid_prefix_bytes, 260);
    rbmid_prefix_bytes.insert(rbmid_prefix_bytes.end(), {1, 2, 3, 4, 5, 6, 7});
    append_u32(rbmid_prefix_bytes, 5);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 6);
    append_string(rbmid_prefix_bytes, "name4");
    append_u32(rbmid_prefix_bytes, 270);
    append_u32(rbmid_prefix_bytes, 280);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 7);
    append_string(rbmid_prefix_bytes, "name5");
    append_u32(rbmid_prefix_bytes, 2);
    append_string(rbmid_prefix_bytes, "x");
    append_string(rbmid_prefix_bytes, "o");
    append_u32(rbmid_prefix_bytes, 290);
    append_u32(rbmid_prefix_bytes, 300);
    rbmid_prefix_bytes.push_back(8);
    append_u32(rbmid_prefix_bytes, 2);
    append_u32(rbmid_prefix_bytes, 310);
    append_u32(rbmid_prefix_bytes, 320);
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 330);
    append_u32(rbmid_prefix_bytes, 9);
    append_u32(rbmid_prefix_bytes, 2);
    append_u32(rbmid_prefix_bytes, 400);
    append_u32(rbmid_prefix_bytes, 1);
    rbmid_prefix_bytes.push_back(1);
    append_u32(rbmid_prefix_bytes, 0xfffffffeU);
    append_u32(rbmid_prefix_bytes, 2);
    append_u32(rbmid_prefix_bytes, 10);
    rbmid_prefix_bytes.insert(rbmid_prefix_bytes.end(), {1, 0x90, 60, 100});
    append_u32(rbmid_prefix_bytes, 20);
    rbmid_prefix_bytes.insert(rbmid_prefix_bytes.end(), {8, 3, 0, 0});
    append_u32(rbmid_prefix_bytes, 1);
    append_string(rbmid_prefix_bytes, "PART TEST");
    append_u32(rbmid_prefix_bytes, 500);
    append_u32(rbmid_prefix_bytes, 2);
    for (std::uint32_t value = 1; value <= 6; ++value) append_u32(rbmid_prefix_bytes, value);
    append_u32(rbmid_prefix_bytes, 499);
    append_u32(rbmid_prefix_bytes, 0x3f800000U);
    append_u32(rbmid_prefix_bytes, 0x40000000U);
    append_u32(rbmid_prefix_bytes, 0x40400000U);
    append_u32(rbmid_prefix_bytes, 0x40800000U);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 500000);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 0);
    append_u16(rbmid_prefix_bytes, 4);
    append_u16(rbmid_prefix_bytes, 4);
    append_u32(rbmid_prefix_bytes, 2);
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 1);
    append_u32(rbmid_prefix_bytes, 480);
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 0);
    append_u32(rbmid_prefix_bytes, 1);
    append_string(rbmid_prefix_bytes, "PART TEST");
    write_file(rbmid_prefix_path, std::string(rbmid_prefix_bytes.begin(), rbmid_prefix_bytes.end()));
    std::vector<unsigned char> synthetic_mogg;
    append_u32(synthetic_mogg, 10);
    append_u32(synthetic_mogg, 12);
    append_u32(synthetic_mogg, 0);
    synthetic_mogg.insert(synthetic_mogg.end(), {'O', 'g', 'g', 'S', 0, 6});
    append_u64(synthetic_mogg, 48'000);
    append_u32(synthetic_mogg, 1);
    append_u32(synthetic_mogg, 0);
    append_u32(synthetic_mogg, 0);
    synthetic_mogg.push_back(1);
    synthetic_mogg.push_back(30);
    synthetic_mogg.insert(synthetic_mogg.end(), {1, 'v', 'o', 'r', 'b', 'i', 's'});
    append_u32(synthetic_mogg, 0);
    synthetic_mogg.push_back(2);
    append_u32(synthetic_mogg, 48'000);
    append_u32(synthetic_mogg, 0);
    append_u32(synthetic_mogg, 0);
    append_u32(synthetic_mogg, 0);
    synthetic_mogg.push_back(0xb8);
    synthetic_mogg.push_back(1);
    write_file(mogg_path, std::string(synthetic_mogg.begin(), synthetic_mogg.end()));
    write_file(mogg_mix_path,
               "; synthetic mix\n(tracks ((drum (0 1))))\n"
               "(pans (-1.0 1.0))\n(vols (0.0 0.0))\n");
    const auto assembly_mix_path = directory / "assembly.mogg.dta";
    write_file(assembly_mix_path,
               "(tracks ((guitar (0 1))))\n"
               "(pans (-1.0 1.0))\n(vols (0.0 0.0))\n");
    const auto conventional_song = directory / "songs" / "example";
    std::filesystem::create_directories(conventional_song);
    std::filesystem::copy_file(track_midi_path, conventional_song / "notes.mid");
    std::filesystem::copy_file(mogg_path, conventional_song / "example.mogg");
    std::filesystem::copy_file(mogg_mix_path, conventional_song / "example.mogg.dta");
    write_file(conventional_song / "session.json",
               "{\"hashes\":{\"midi\":\"" +
                   rb4pc::inspector::sha256_file(conventional_song / "notes.mid") +
                   "\",\"mogg\":\"" + rb4pc::inspector::sha256_file(conventional_song / "example.mogg") +
                   "\",\"mixMetadata\":\"" +
                   rb4pc::inspector::sha256_file(conventional_song / "example.mogg.dta") + "\"}}");
    const auto resolved_song = rb4pc::runtime::resolve_song_directory(conventional_song);
    const auto tampered_song = directory / "songs" / "tampered";
    std::filesystem::create_directories(tampered_song);
    std::filesystem::copy_file(conventional_song / "notes.mid", tampered_song / "notes.mid");
    std::filesystem::copy_file(conventional_song / "example.mogg", tampered_song / "tampered.mogg");
    std::filesystem::copy_file(conventional_song / "example.mogg.dta", tampered_song / "tampered.mogg.dta");
    std::filesystem::copy_file(conventional_song / "session.json", tampered_song / "session.json");
    write_file(tampered_song / "notes.mid", "tampered");
    bool tampered_song_rejected = false;
    try { static_cast<void>(rb4pc::runtime::resolve_song_directory(tampered_song)); }
    catch (const std::runtime_error&) { tampered_song_rejected = true; }
    const auto song_library = rb4pc::runtime::scan_song_library(directory / "songs");
    rb4pc::runtime::SongBrowserModel song_browser(song_library);
    song_browser.move(1);
    rb4pc::runtime::SoftwareFramebuffer song_browser_framebuffer(640, 360);
    rb4pc::runtime::render_song_browser(
        song_browser_framebuffer, song_library, song_browser, true);
    rb4pc::runtime::SongLibrary searchable_library;
    searchable_library.entries = {
        {"z_song", {}, true, {}, {}, "Alpha", "Loud Band", true, false},
        {"a_song", {}, true, {}, {}, "Zeta", "Quiet Band", true, true},
    };
    rb4pc::runtime::SongBrowserModel searchable(searchable_library);
    searchable.move(1);
    searchable.cycle_sort();
    searchable.set_query("loud");
    const bool artist_match = !searchable.empty() && searchable.selected().short_name == "z_song";
    searchable.set_query("no matches");
    const bool no_match = searchable.empty();
    searchable.set_query({});
    const bool selection_preserved = !searchable.empty() && searchable.selected().short_name == "a_song" && searchable.selected().has_bass;
    rb4pc::runtime::SongLibrary empty_song_library;
    rb4pc::runtime::SongBrowserModel empty_song_browser(empty_song_library);
    rb4pc::runtime::SoftwareFramebuffer empty_song_framebuffer(640, 360);
    rb4pc::runtime::render_song_browser(
        empty_song_framebuffer, empty_song_library, empty_song_browser, true);
    rb4pc::runtime::SoftwareFramebuffer text_framebuffer(160, 32);
    text_framebuffer.clear(0xff000000);
    rb4pc::runtime::render_text(text_framebuffer, "RB4PC", 2, 2, 0xffffffff, 2);
    const auto rendered_text_pixels = std::count(
        text_framebuffer.pixels().begin(), text_framebuffer.pixels().end(), 0xffffffffU);
    const auto native_mix_dta_path = directory / "assembly.mogg.dta_dta_pc";
    const auto native_mix_dta = rb4pc::builder::write_native_dta_v3(assembly_mix_path, native_mix_dta_path);
    const auto native_mix_source_tree = rb4pc::builder::parse_plaintext_dta(assembly_mix_path);
    const auto native_mix_binary_tree = rb4pc::builder::parse_native_dta_v3(native_mix_dta_path);
    const auto malformed_dta_path = directory / "malformed.mogg.dta";
    write_file(malformed_dta_path, "(tracks ((guitar (0 1))))]\n");
    bool malformed_native_dta_rejected = false;
    try { static_cast<void>(rb4pc::builder::write_native_dta_v3(
        malformed_dta_path, directory / "malformed.dta_dta_pc")); }
    catch (const std::runtime_error&) { malformed_native_dta_rejected = true; }
    const bool malformed_native_dta_clean =
        !std::filesystem::exists(directory / "malformed.dta_dta_pc") &&
        !std::filesystem::exists(directory / "malformed.dta_dta_pc.rb4pc-part") &&
        !std::filesystem::exists(directory / "malformed.dta_dta_pc.rb4pc-conversion.json");    const auto assembly_song_ini = directory / "assembly-song.ini";
    write_file(assembly_song_ini,
               "[song]\nname = Synthetic Native Song\nartist = RB4PC\nshortname = synthart\n"
               "song_id = 460000\nsong_length = 1000\npreview_start_time = 0\npreview_end_time = 1000\n");
    const auto failed_assembly_song_ini = directory / "failed-assembly-song.ini";
    write_file(failed_assembly_song_ini,
               "[song]\nname = Failed Native Song\nartist = RB4PC\nshortname = failedart\n"
               "song_id = 460001\nsong_length = 1000\npreview_start_time = 0\npreview_end_time = 1000\n");
    const auto assembled_with_art = rb4pc::builder::assemble_native_song_directory_with_resources_and_artwork(
        assembly_song_ini, assembly_midi_path, mogg_path, assembly_mix_path, native_rbsong_path,
        {song_native_csv_path}, convertible_texture_path, directory / "assembly-output");
    const auto assembled_with_generated_rbsong =
        rb4pc::builder::assemble_native_song_directory_with_generated_rbsong(
            assembly_song_ini, assembly_midi_path, mogg_path, assembly_mix_path,
            directory / "generated-rbsong-assembly-output");
    const auto resolved_generated_rbsong =
        rb4pc::runtime::resolve_song_directory(assembled_with_generated_rbsong.directory);
    const auto generated_rbsong_tree = rb4pc::inspector::read_native_rbsong_tree(
        *resolved_generated_rbsong.native_rbsong);
    const auto generated_rbsong_venue =
        rb4pc::inspector::summarize_native_rbsong_venue(generated_rbsong_tree);
    const auto generated_manifest_bytes = read_file(assembled_with_generated_rbsong.manifest);
    auto tampered_generated_manifest = generated_manifest_bytes;
    const auto generated_contract_offset = tampered_generated_manifest.find("forge-custom-v14-20");
    bool tampered_generated_rbsong_provenance_rejected = false;
    if (generated_contract_offset != std::string::npos) {
        tampered_generated_manifest.replace(generated_contract_offset, 20, "forge-custom-v14-21");
        write_file(assembled_with_generated_rbsong.manifest, tampered_generated_manifest);
        try {
            static_cast<void>(rb4pc::runtime::resolve_song_directory(
                assembled_with_generated_rbsong.directory));
        } catch (const std::runtime_error&) {
            tampered_generated_rbsong_provenance_rejected = true;
        }
        write_file(assembled_with_generated_rbsong.manifest, generated_manifest_bytes);
    }
    const auto restored_generated_rbsong =
        rb4pc::runtime::resolve_song_directory(assembled_with_generated_rbsong.directory);    const auto assembled_native_only = rb4pc::builder::assemble_song_directory(
        assembly_midi_path, mogg_path, assembly_mix_path,
        directory / "native-only-assembly-output", "synthnative");
    const auto resolved_native_only =
        rb4pc::runtime::resolve_song_directory(assembled_native_only.directory);
    const auto failed_assembly_root = directory / "failed-assembly-output";
    bool failed_assembly_rejected = false;
    try {
        static_cast<void>(rb4pc::builder::assemble_native_song_directory_with_resources_and_artwork(
            failed_assembly_song_ini, assembly_midi_path, mogg_path, assembly_mix_path,
            native_rbsong_path, {song_native_csv_path}, opaque_texture_path, failed_assembly_root));
    } catch (const std::runtime_error&) { failed_assembly_rejected = true; }
    const auto failed_assembly_destination = failed_assembly_root / "songs" / "failedart";
    auto failed_assembly_staging = failed_assembly_destination;
    failed_assembly_staging += ".rb4pc-part";
    const auto failed_assembly_clean = !std::filesystem::exists(failed_assembly_destination) &&
                                       !std::filesystem::exists(failed_assembly_staging);
    const auto pc_archive_output = directory / "pc-archive";
    std::filesystem::create_directory(pc_archive_output);
    const auto pc_archive = rb4pc::builder::build_pc_song_archive(
        assembled_with_art.directory, pc_archive_output, "synthart");
    const auto pc_archive_report = rb4pc::inspector::inspect_header_set(pc_archive.header);
    const auto pc_archive_repeat_output = directory / "pc-archive-repeat";
    std::filesystem::create_directory(pc_archive_repeat_output);
    const auto pc_archive_repeat = rb4pc::builder::build_pc_song_archive(
        assembled_with_art.directory, pc_archive_repeat_output, "synthart");
    const auto pc_archive_verification = rb4pc::builder::verify_pc_song_archive(
        assembled_with_art.directory, pc_archive.header, "synthart");
    const auto production_archive_output = directory / "pc-production-archive";
    std::filesystem::create_directory(production_archive_output);
    rb4pc::builder::PcArchiveBuildOptions production_options;
    production_options.production_assets_only = true;
    const auto production_archive = rb4pc::builder::build_pc_song_archive(
        assembled_with_art.directory, production_archive_output, "synthart", production_options);
    const auto production_report = rb4pc::inspector::inspect_header_set(production_archive.header);
    const auto production_verification = rb4pc::builder::verify_pc_song_archive(
        assembled_with_art.directory, production_archive.header, "synthart", production_options);
    rb4pc::inspector::SelectiveExtractionOptions production_extraction_options;
    production_extraction_options.prefix = "pc/songs_download/synthart/";
    const auto production_extraction_directory = directory / "pc-production-extracted";
    const auto production_extraction = rb4pc::inspector::extract_records(
        production_report, production_extraction_options, production_extraction_directory);
    bool production_extraction_hashes_match = true;
    for (const auto& record : production_report.metadata.file_records) {
        const auto extracted = production_extraction_directory / std::filesystem::path(record.path);
        const auto source = assembled_with_art.directory / std::filesystem::path(record.path).filename();
        production_extraction_hashes_match = production_extraction_hashes_match &&
            std::filesystem::is_regular_file(extracted) && std::filesystem::is_regular_file(source) &&
            rb4pc::inspector::sha256_file(extracted) == rb4pc::inspector::sha256_file(source);
    }
    const auto production_catalog = rb4pc::builder::catalog_pc_assets(production_archive_output);    const auto production_repeat_output = directory / "pc-production-archive-repeat";
    std::filesystem::create_directory(production_repeat_output);
    const auto production_archive_repeat = rb4pc::builder::build_pc_song_archive(
        assembled_with_art.directory, production_repeat_output, "synthart", production_options);
    const auto incomplete_production_output = directory / "pc-production-incomplete";
    std::filesystem::create_directory(incomplete_production_output);
    bool incomplete_production_rejected = false;
    try {
        static_cast<void>(rb4pc::builder::build_pc_song_archive(
            assembled_native_only.directory, incomplete_production_output, "synthnative", production_options));
    } catch (const std::runtime_error&) { incomplete_production_rejected = true; }
    const auto incomplete_production_clean =
        std::filesystem::is_empty(incomplete_production_output);
    const auto minimal_production_output = directory / "pc-production-minimal";
    std::filesystem::create_directory(minimal_production_output);
    const auto minimal_production_archive = rb4pc::builder::build_pc_song_archive(
        assembled_with_generated_rbsong.directory, minimal_production_output, "synthart", production_options);
    const auto minimal_production_report =
        rb4pc::inspector::inspect_header_set(minimal_production_archive.header);
    const auto minimal_install_source_catalog =
        rb4pc::builder::scan_custom_songs(minimal_production_output);
    const auto minimal_install_target = directory / "installed-minimal-packages";
    std::filesystem::create_directory(minimal_install_target);
    const auto minimal_install_result =
        rb4pc::builder::install_song_packages(minimal_install_source_catalog, minimal_install_target);
    const auto minimal_installed_catalog =
        rb4pc::builder::scan_custom_songs(minimal_install_target);
    bool minimal_install_collision_rejected = false;
    try {
        static_cast<void>(rb4pc::builder::install_song_packages(
            minimal_install_source_catalog, minimal_install_target));
    } catch (const std::runtime_error&) {
        minimal_install_collision_rejected = true;
    }    const auto install_source_catalog = rb4pc::builder::scan_custom_songs(production_archive_output);
    const auto install_target = directory / "installed-packages";
    std::filesystem::create_directory(install_target);
    const auto install_plan = rb4pc::builder::create_install_plan(install_source_catalog, install_target);
    const auto install_plan_json = rb4pc::builder::format_json(install_plan);
    const auto install_result = rb4pc::builder::install_song_packages(install_source_catalog, install_target);
    const auto installed_catalog = rb4pc::builder::scan_custom_songs(install_target);
    const auto installed_header_hash = rb4pc::inspector::sha256_file(install_target / "synthart_pc.hdr");
    const auto installed_archive_hash = rb4pc::inspector::sha256_file(install_target / "synthart_pc_0.ark");
    bool install_collision_rejected = false;
    try { static_cast<void>(rb4pc::builder::install_song_packages(install_source_catalog, install_target)); }
    catch (const std::runtime_error&) { install_collision_rejected = true; }
    const auto install_collision_preserved =
        installed_header_hash == rb4pc::inspector::sha256_file(install_target / "synthart_pc.hdr") &&
        installed_archive_hash == rb4pc::inspector::sha256_file(install_target / "synthart_pc_0.ark") &&
        !std::filesystem::exists(install_target / ".rb4pc-song-install-part");
    {
        std::fstream tamper(pc_archive_repeat.archives.front(), std::ios::binary | std::ios::in | std::ios::out);
        char first = 0;
        tamper.read(&first, 1);
        tamper.seekp(0);
        first ^= static_cast<char>(0xff);
        tamper.write(&first, 1);
    }
    bool tampered_pc_archive_rejected = false;
    try {
        static_cast<void>(rb4pc::builder::verify_pc_song_archive(
            assembled_with_art.directory, pc_archive_repeat.header, "synthart"));
    } catch (const std::runtime_error&) { tampered_pc_archive_rejected = true; }
    const auto pc_archive_split_output = directory / "pc-archive-split";
    std::filesystem::create_directory(pc_archive_split_output);
    const auto pc_archive_split = rb4pc::builder::build_pc_song_archive(
        assembled_with_art.directory, pc_archive_split_output, "synthart", {45'000});
    const auto pc_archive_split_report = rb4pc::inspector::inspect_header_set(pc_archive_split.header);
    const auto pc_asset_catalog = rb4pc::builder::catalog_pc_assets(pc_archive_output);
    const auto pc_asset_catalog_json = rb4pc::builder::format_json(pc_asset_catalog);
    const auto pc_audio_catalog = rb4pc::builder::catalog_pc_audio(pc_archive_output);
    const auto pc_audio_catalog_json = rb4pc::builder::format_json(pc_audio_catalog);
    const auto character_source = directory / "character-source";
    std::filesystem::create_directory(character_source);
    write_file(character_source / "synthetic.charanim_pc", std::string("CHARsynthetic", 13));
    write_file(character_source / "synthetic.skel_pc", std::string("SKELsynthetic", 13));
    write_file(character_source / "synthetic.songdta_pc", std::string("\x01\0\0\0metadata", 12));
    write_file(character_source / "synthetic.rbsong", std::string("RBSONG\0reference", 16));
    const auto character_archive_output = directory / "character-archive";
    std::filesystem::create_directory(character_archive_output);
    const auto character_archive = rb4pc::builder::build_pc_song_archive(
        character_source, character_archive_output, "character_test");
    const auto pc_character_catalog = rb4pc::builder::catalog_pc_characters(character_archive.header);
    const auto pc_character_catalog_json = rb4pc::builder::format_json(pc_character_catalog);
    const auto pc_metadata_catalog = rb4pc::builder::catalog_pc_metadata(character_archive.header);
    const auto pc_metadata_catalog_json = rb4pc::builder::format_json(pc_metadata_catalog);
    const auto pc_corpus_audit = rb4pc::builder::audit_pc_corpus(character_archive.header);
    const auto pc_corpus_audit_json = rb4pc::builder::format_summary_json(pc_corpus_audit);
    auto pc_corpus_incomplete_evidence = pc_corpus_audit;
    ++pc_corpus_incomplete_evidence.metadata.families.begin()->second.record_variable_fields;
    auto pc_corpus_incomplete_regions = pc_corpus_audit;
    auto& incomplete_region_field =
        pc_corpus_incomplete_regions.metadata.families.at("songdta_pc").prefix_u32_fields.at(0);
    --incomplete_region_field.values_within_profile_prefix;
    auto pc_corpus_incomplete_sampled_targets = pc_corpus_audit;
    auto& incomplete_sampled_field =
        pc_corpus_incomplete_sampled_targets.metadata.families.at("songdta_pc").prefix_u32_fields.at(0);
    ++incomplete_sampled_field.sampled_target_zero_bytes;
    auto pc_corpus_incomplete_second_hop = pc_corpus_audit;
    auto& incomplete_second_hop_field =
        pc_corpus_incomplete_second_hop.metadata.families.at("songdta_pc").prefix_u32_fields.at(0);
    incomplete_second_hop_field.sampled_target_words_within_record_bounds =
        incomplete_second_hop_field.observed;
    const auto pc_corpus_audit_output = directory / "pc-corpus-audit";
    const auto pc_corpus_publication = rb4pc::builder::write_pc_corpus_audit(
        character_archive.header, pc_corpus_audit_output);
    const auto resolved_with_art = rb4pc::runtime::resolve_song_directory(assembled_with_art.directory);
    const auto assembled_rbmid_structure = rb4pc::runtime::parse_rbmid_structural_prefix(
        *resolved_with_art.native_rbmid);
    const auto artwork_library = rb4pc::runtime::scan_song_library(directory / "assembly-output" / "songs");
    rb4pc::runtime::SongBrowserModel artwork_browser(artwork_library);
    rb4pc::runtime::SoftwareFramebuffer artwork_browser_framebuffer(640, 360);
    rb4pc::runtime::render_song_browser(
        artwork_browser_framebuffer, artwork_library, artwork_browser, true);
    const auto valid_rbsong_bytes = read_file(*resolved_with_art.native_rbsong);
    {
        std::fstream tamper(*resolved_with_art.native_rbsong,
                            std::ios::binary | std::ios::in | std::ios::out);
        tamper.seekp(0); tamper.put(static_cast<char>(0xff));
    }
    bool tampered_rbsong_rejected = false;
    try { static_cast<void>(rb4pc::runtime::resolve_song_directory(assembled_with_art.directory)); }
    catch (const std::runtime_error&) { tampered_rbsong_rejected = true; }
    write_file(*resolved_with_art.native_rbsong, valid_rbsong_bytes);
    const auto restored_rbsong = rb4pc::runtime::resolve_song_directory(assembled_with_art.directory);
    const auto valid_csv_bytes = read_file(resolved_with_art.native_csv.at(0));
    {
        std::fstream tamper(resolved_with_art.native_csv.at(0),
                            std::ios::binary | std::ios::in | std::ios::out);
        tamper.seekp(0); tamper.put(static_cast<char>(0xff));
    }
    bool tampered_csv_rejected = false;
    try { static_cast<void>(rb4pc::runtime::resolve_song_directory(assembled_with_art.directory)); }
    catch (const std::runtime_error&) { tampered_csv_rejected = true; }
    write_file(resolved_with_art.native_csv.at(0), valid_csv_bytes);
    const auto restored_csv = rb4pc::runtime::resolve_song_directory(assembled_with_art.directory);
    const auto valid_songdata_bytes = read_file(*resolved_with_art.native_songdata);
    {
        std::fstream tamper(*resolved_with_art.native_songdata,
                            std::ios::binary | std::ios::in | std::ios::out);
        tamper.seekp(0);
        tamper.put(static_cast<char>(0xff));
    }
    bool tampered_songdata_rejected = false;
    try { static_cast<void>(rb4pc::runtime::resolve_song_directory(assembled_with_art.directory)); }
    catch (const std::runtime_error&) { tampered_songdata_rejected = true; }
    write_file(*resolved_with_art.native_songdata, valid_songdata_bytes);
    const auto restored_songdata = rb4pc::runtime::resolve_song_directory(assembled_with_art.directory);
    const auto valid_native_mix_bytes = read_file(*resolved_with_art.native_mix_metadata);
    {
        std::fstream tamper(*resolved_with_art.native_mix_metadata,
                            std::ios::binary | std::ios::in | std::ios::out);
        tamper.seekp(0);
        tamper.put(static_cast<char>(0xff));
    }
    bool tampered_native_mix_rejected = false;
    try { static_cast<void>(rb4pc::runtime::resolve_song_directory(assembled_with_art.directory)); }
    catch (const std::runtime_error&) { tampered_native_mix_rejected = true; }
    write_file(*resolved_with_art.native_mix_metadata, valid_native_mix_bytes);
    const auto restored_native_mix = rb4pc::runtime::resolve_song_directory(assembled_with_art.directory);
    const auto valid_artwork_manifest = read_file(assembled_with_art.manifest);
    auto invalid_rbmid_format_manifest = valid_artwork_manifest;
    const auto rbmid_format_claim = invalid_rbmid_format_manifest.find("\"rbmidFormat\": 47");
    if (rbmid_format_claim == std::string::npos)
        throw std::runtime_error("assembled RBVR manifest is missing its format claim");
    invalid_rbmid_format_manifest.replace(rbmid_format_claim, 19, "\"rbmidFormat\": 16");
    write_file(assembled_with_art.manifest, invalid_rbmid_format_manifest);
    bool tampered_rbmid_format_claim_rejected = false;
    try { static_cast<void>(rb4pc::runtime::resolve_song_directory(assembled_with_art.directory)); }
    catch (const std::runtime_error&) { tampered_rbmid_format_claim_rejected = true; }
    write_file(assembled_with_art.manifest, valid_artwork_manifest);
    write_file(assembled_with_art.manifest,
               "{\"schemaVersion\":2,\"hashes\":{\"midi\":\"" +
                   rb4pc::inspector::sha256_file(assembled_with_art.directory / "notes.mid") +
                   "\",\"mogg\":\"" +
                   rb4pc::inspector::sha256_file(assembled_with_art.directory / "synthart.mogg") +
                   "\",\"mixMetadata\":\"" +
                   rb4pc::inspector::sha256_file(assembled_with_art.directory / "synthart.mogg.dta") +
                   "\"},\"artwork\":{}}");
    bool malformed_artwork_rejected = false;
    try { static_cast<void>(rb4pc::runtime::resolve_song_directory(assembled_with_art.directory)); }
    catch (const std::runtime_error&) { malformed_artwork_rejected = true; }
    write_file(assembled_with_art.manifest, valid_artwork_manifest);
    {
        std::fstream tamper(*resolved_with_art.artwork, std::ios::binary | std::ios::in | std::ios::out);
        tamper.seekp(0);
        tamper.put(static_cast<char>(0xff));
    }
    bool tampered_artwork_rejected = false;
    try { static_cast<void>(rb4pc::runtime::resolve_song_directory(assembled_with_art.directory)); }
    catch (const std::runtime_error&) { tampered_artwork_rejected = true; }
    std::filesystem::copy_file(path, directory / "example_pc.hdr");

    const auto file_report = rb4pc::inspector::inspect_file(hash_path);
    const auto set_report = rb4pc::inspector::inspect_header_set(path);
    const auto record_preview = rb4pc::inspector::inspect_record(set_report, "test/file.bin");
    const auto missing_preview = rb4pc::inspector::inspect_record(set_report, "missing/file.bin");
    const auto payload_catalog = rb4pc::inspector::catalog_payloads(set_report);
    const auto extraction_path = directory / "extracted.bin";
    const auto extraction = rb4pc::inspector::extract_record(
        set_report, "test/file.bin", extraction_path);
    const auto extracted_report = rb4pc::inspector::inspect_file(extraction_path);
    rb4pc::inspector::SelectiveExtractionOptions selective_options;
    selective_options.prefix = "test/";
    selective_options.extension = ".bin";
    const auto selective_path = directory / "selective";
    const auto selective = rb4pc::inspector::extract_records(
        set_report, selective_options, selective_path);
    const auto selective_report = rb4pc::inspector::inspect_file(selective_path / "test" / "file.bin");
    const auto manifest_contents = read_file(selective.manifest);
    const auto json = rb4pc::inspector::format_json(set_report);
    const auto build_plan = rb4pc::builder::create_build_plan(set_report, payload_catalog);
    const auto build_plan_json = rb4pc::builder::format_json(build_plan);
    const auto package_paths = rb4pc::builder::custom_song_package_paths("example");
    const auto custom_song_catalog = rb4pc::builder::scan_custom_songs(directory);
    const auto custom_song_catalog_json = rb4pc::builder::format_json(custom_song_catalog);
    const auto midi_header = rb4pc::runtime::parse_standard_midi_header(midi_path);
    const auto track_midi_summary = rb4pc::runtime::parse_standard_midi(track_midi_path);
    const auto native_rbsong_timing = rb4pc::inspector::correlate_native_rbsong_venue_timing(native_rbsong_tree, track_midi_summary);
    const auto native_rbsong_timing_json = rb4pc::inspector::format_native_rbsong_venue_timing_json(native_rbsong_tree, track_midi_summary);
    const auto venue_classification = rb4pc::runtime::classify_venue_properties(native_rbsong_tree);
    const auto venue_classification_json = rb4pc::runtime::format_venue_property_classification_json(native_rbsong_tree);
    const auto venue_timeline = rb4pc::runtime::build_venue_timeline(native_rbsong_tree, track_midi_summary);
    const auto venue_timeline_json = rb4pc::runtime::format_venue_timeline_json(venue_timeline);
    rb4pc::runtime::VenueEventScheduler venue_scheduler(venue_timeline);
    const auto venue_first_dispatch = venue_scheduler.advance_to(0.5);
    bool venue_backward_rejected = false;
    try { (void)venue_scheduler.advance_to(0.4); } catch (const std::runtime_error&) { venue_backward_rejected = true; }
    venue_scheduler.seek(0.5);
    const auto venue_second_dispatch = venue_scheduler.advance_to(1.0);
    venue_scheduler.reset();
    rb4pc::runtime::VenueTimeline seek_timeline;
    seek_timeline.events = {
        {0.0F, 0.0, "PropKeysSymCom", "spot_vocal", "off", 0, 0},
        {1.0F, 0.5, "PropKeysSymCom", "world_event", "verse", 1, 0},
        {2.0F, 1.0, "PropKeysSymCom", "spot_vocal", "on", 0, 1},
        {2.0F, 1.0, "PropKeysSymCom", "pattern_keys", "start", 2, 0},
        {2.0F, 1.0, "PropKeysSymCom", "manual_cams", "closeup", 3, 0}};
    const std::vector<rb4pc::runtime::VenuePropertyClassification> seek_classifications = {
        {"spot_vocal", "persistent-step-state"},
        {"world_event", "momentary-command"},
        {"pattern_keys", "authoring-marker"},
        {"manual_cams", "unclassified"}};
    const auto venue_seek_state = rb4pc::runtime::reconstruct_venue_seek_state(
        seek_timeline, seek_classifications, 1.0);
    const auto venue_seek_state_json = rb4pc::runtime::format_venue_seek_state_json(venue_seek_state);
    const auto imported_five_fret = rb4pc::runtime::import_five_fret_midi(
        track_midi_path, "Test", rb4pc::runtime::ChartDifficulty::easy);
    const auto rbmid_header = rb4pc::runtime::parse_rbmid_header(rbmid_path);
    const auto rbmid_prefix = rb4pc::runtime::parse_rbmid_structural_prefix(rbmid_prefix_path);
    const auto rbmid_prefix_json = rb4pc::runtime::format_rbmid_structural_prefix_json(rbmid_prefix);
    const auto rbmid_semantics = rb4pc::runtime::audit_rbmid_semantics(rbmid_prefix);
    const auto rbmid_semantics_json = rb4pc::runtime::format_rbmid_semantic_audit_json(rbmid_prefix, rbmid_semantics);
    rb4pc::runtime::RBMidStructuralPrefix rbmid_midi_fixture;
    rbmid_midi_fixture.lyric_tracks.push_back({"PART GUITAR"});
    rb4pc::runtime::RBMidGemTrackSummary rbmid_gem_fixture;
    rbmid_gem_fixture.gems_per_difficulty = {1, 1, 1, 1};
    rbmid_gem_fixture.geometry_per_difficulty = {
        {{0.0F, 10, 10, 1, false, true, 0}}, {{0.0F, 20, 10, 1, false, true, 0}},
        {{0.0F, 30, 10, 1, false, true, 0}}, {{0.0F, 40, 10, 1, false, true, 0}}};
    rbmid_gem_fixture.hopo_threshold = 170;
    rbmid_midi_fixture.gem_tracks.push_back(rbmid_gem_fixture);
    rbmid_midi_fixture.lyric_tracks.push_back({"PART DRUMS"});
    rb4pc::runtime::RBMidGemTrackSummary rbmid_drum_fixture;
    rbmid_drum_fixture.gems_per_difficulty = {1, 1, 1, 1};
    rbmid_drum_fixture.geometry_per_difficulty = {
        {{0.0F, 50, 10, 1, false, true, 0}}, {{0.0F, 60, 10, 1, false, true, 0}},
        {{0.0F, 70, 10, 1, false, true, 0}}, {{0.0F, 80, 10, 1, false, true, 0}}};
    rbmid_midi_fixture.gem_tracks.push_back(rbmid_drum_fixture);
    rb4pc::runtime::MidiFileSummary correlation_midi_fixture;
    correlation_midi_fixture.header.division = 480;
    rb4pc::runtime::MidiTrackSummary correlation_track_fixture;
    correlation_track_fixture.name = "PART GUITAR";
    correlation_track_fixture.notes = {
        {0, 60, 100, 10, 20}, {0, 72, 100, 20, 30},
        {0, 84, 100, 30, 40}, {0, 96, 100, 40, 50}};
    correlation_midi_fixture.tracks.push_back(correlation_track_fixture);
    rb4pc::runtime::MidiTrackSummary correlation_drum_fixture;
    correlation_drum_fixture.name = "PART DRUMS";
    correlation_drum_fixture.notes = {
        {0, 60, 100, 50, 60}, {0, 72, 100, 60, 70},
        {0, 84, 100, 70, 80}, {0, 96, 100, 80, 90}};
    correlation_midi_fixture.tracks.push_back(correlation_drum_fixture);
    rb4pc::runtime::RBMidVocalTrackSummary rbmid_vocal_fixture;
    rb4pc::runtime::RBMidVocalNote rbmid_vocal_first;
    rbmid_vocal_first.midi_note = 60;
    rbmid_vocal_first.midi_note_two = 60;
    rbmid_vocal_first.start_tick = 100;
    rbmid_vocal_first.length_ticks = 20;
    rbmid_vocal_first.lyric = "talk";
    rbmid_vocal_first.unpitched = true;
    rbmid_vocal_first.unknown_byte = 1;
    rbmid_vocal_first.show_lyric = false;
    rbmid_vocal_first.last_note = true;
    rb4pc::runtime::RBMidVocalNote rbmid_vocal_portamento;
    rbmid_vocal_portamento.midi_note = 60;
    rbmid_vocal_portamento.midi_note_two = 62;
    rbmid_vocal_portamento.start_tick = 120;
    rbmid_vocal_portamento.length_ticks = 20;
    rbmid_vocal_portamento.portamento = true;
    rbmid_vocal_portamento.show_lyric = true;
    rb4pc::runtime::RBMidVocalNote rbmid_vocal_second;
    rbmid_vocal_second.midi_note = 62;
    rbmid_vocal_second.midi_note_two = 62;
    rbmid_vocal_second.start_tick = 140;
    rbmid_vocal_second.length_ticks = 20;
    rbmid_vocal_second.portamento = true;
    rbmid_vocal_second.last_note = true;
    rbmid_vocal_second.unknown_byte = 1;
    rbmid_vocal_second.show_lyric = true;
    rbmid_vocal_fixture.notes = {
        rbmid_vocal_first, rbmid_vocal_portamento, rbmid_vocal_second};
    rbmid_vocal_fixture.percussion_ticks = {180};
    rbmid_midi_fixture.vocal_tracks.push_back(rbmid_vocal_fixture);
    rb4pc::runtime::MidiTrackSummary correlation_vocal_fixture;
    correlation_vocal_fixture.name = "PART VOCALS";
    correlation_vocal_fixture.notes = {
        {0, 60, 100, 100, 120, 0}, {0, 62, 100, 140, 160, 1},
        {0, 105, 100, 90, 130, 2}, {0, 105, 100, 130, 170, 3},
        {0, 96, 100, 180, 190, 4}};
    correlation_vocal_fixture.text_events = {{100, 5, "talk#$"}, {140, 5, "+"}};
    correlation_midi_fixture.tracks.push_back(correlation_vocal_fixture);
    const auto rbmid_midi_correlation = rb4pc::runtime::correlate_rbmid_instruments(
        rbmid_midi_fixture, correlation_midi_fixture);
    auto rbmid_midi_rbvr_fixture = rbmid_midi_fixture;
    rbmid_midi_rbvr_fixture.header.format = rb4pc::runtime::RBMidFormat::rbvr;
    for (auto& difficulty : rbmid_midi_rbvr_fixture.gem_tracks[1].geometry_per_difficulty)
        for (auto& gem : difficulty) gem.pro_cymbal = 256;
    rbmid_midi_rbvr_fixture.vocal_tracks[0].notes[0].last_note = false;
    const auto rbmid_midi_rbvr_correlation = rb4pc::runtime::correlate_rbmid_instruments(
        rbmid_midi_rbvr_fixture, correlation_midi_fixture);
    rb4pc::runtime::RBMidStructuralPrefix rb4_duration_fixture;
    rb4_duration_fixture.lyric_tracks.push_back({"PART GUITAR"});
    rb4pc::runtime::RBMidGemTrackSummary rb4_duration_gems;
    rb4_duration_gems.gems_per_difficulty = {2, 0, 0, 0};
    rb4_duration_gems.geometry_per_difficulty = {
        {{0.0F, 10, 5, 3, false, true, 0}, {0.0F, 30, 0, 1, false, true, 0}},
        {}, {}, {}};
    rb4_duration_fixture.gem_tracks.push_back(rb4_duration_gems);
    rb4pc::runtime::MidiFileSummary rb4_duration_midi;
    rb4pc::runtime::MidiTrackSummary rb4_duration_track;
    rb4_duration_track.name = "PART GUITAR";
    rb4_duration_track.notes = {
        {0, 60, 100, 10, 20, 0}, {0, 61, 100, 10, 15, 1},
        {0, 60, 100, 30, 40, 2}, {0, 60, 100, 30, 40, 3}};
    rb4_duration_midi.tracks.push_back(rb4_duration_track);
    const auto rb4_duration_correlation = rb4pc::runtime::correlate_rbmid_instruments(
        rb4_duration_fixture, rb4_duration_midi);
    auto rbvr_duration_fixture = rb4_duration_fixture;
    rbvr_duration_fixture.header.format = rb4pc::runtime::RBMidFormat::rbvr;
    rbvr_duration_fixture.gem_tracks[0].geometry_per_difficulty[0][1].length_ticks = 10;
    const auto rbvr_duration_correlation = rb4pc::runtime::correlate_rbmid_instruments(
        rbvr_duration_fixture, rb4_duration_midi);
    rb4pc::runtime::MidiFileSummary lyric_prefix_midi;
    rb4pc::runtime::MidiTrackSummary lyric_prefix_guitar;
    lyric_prefix_guitar.name = "PART GUITAR";
    rb4pc::runtime::MidiTrackSummary lyric_prefix_drums;
    lyric_prefix_drums.name = "PART DRUMS";
    rb4pc::runtime::MidiTrackSummary lyric_prefix_vocals;
    lyric_prefix_vocals.name = "PART VOCALS";
    lyric_prefix_vocals.notes = {{0, 60, 100, 100, 120, 0}};
    lyric_prefix_vocals.text_events = {{100, 1, "word"}, {100, 5, "[command]"}};
    lyric_prefix_midi.tracks = {lyric_prefix_guitar, lyric_prefix_drums, lyric_prefix_vocals};
    const auto lyric_prefix = rb4pc::runtime::build_rb4_lyric_prefix(lyric_prefix_midi);
    std::vector<std::uint8_t> expected_lyric_prefix;
    const auto prefix_u32 = [&expected_lyric_prefix](std::uint32_t value) {
        expected_lyric_prefix.push_back(static_cast<std::uint8_t>(value));
        expected_lyric_prefix.push_back(static_cast<std::uint8_t>(value >> 8));
        expected_lyric_prefix.push_back(static_cast<std::uint8_t>(value >> 16));
        expected_lyric_prefix.push_back(static_cast<std::uint8_t>(value >> 24));
    };
    const auto prefix_string = [&expected_lyric_prefix, &prefix_u32](std::string_view value) {
        prefix_u32(static_cast<std::uint32_t>(value.size()));
        expected_lyric_prefix.insert(expected_lyric_prefix.end(), value.begin(), value.end());
    };
    prefix_u32(16); prefix_u32(3);
    prefix_string("PART DRUMS"); prefix_u32(0); prefix_u32(0); prefix_u32(0); expected_lyric_prefix.push_back(1);
    prefix_string("PART GUITAR"); prefix_u32(0); prefix_u32(1); prefix_u32(1); expected_lyric_prefix.push_back(0);
    prefix_string("PART VOCALS"); prefix_u32(1); prefix_u32(100); prefix_string("word");
    prefix_u32(3); prefix_u32(3); expected_lyric_prefix.push_back(0);
    auto drum_fill_prefix_midi = lyric_prefix_midi;
    drum_fill_prefix_midi.tracks[1].notes = {
        {0, 120, 100, 200, 260, 0}, {0, 122, 100, 200, 250, 1},
        {0, 124, 100, 300, 360, 2}};
    drum_fill_prefix_midi.tracks[0].notes = {{0, 120, 100, 300, 360, 0}};
    rb4pc::runtime::MidiTrackSummary drum_fill_prefix_bass;
    drum_fill_prefix_bass.name = "PART BASS";
    drum_fill_prefix_bass.notes = {{0, 123, 100, 300, 360, 0}};
    drum_fill_prefix_midi.tracks.push_back(drum_fill_prefix_bass);
    const auto drum_fill_lyric_prefix = rb4pc::runtime::build_rb4_lyric_prefix(drum_fill_prefix_midi);
    const auto drum_fill_prefix = rb4pc::runtime::build_rb4_drum_fill_prefix(drum_fill_prefix_midi);
    auto expected_drum_fill_prefix = drum_fill_lyric_prefix.bytes;
    const auto drum_fill_u32 = [&expected_drum_fill_prefix](std::uint32_t value) {
        expected_drum_fill_prefix.push_back(static_cast<std::uint8_t>(value));
        expected_drum_fill_prefix.push_back(static_cast<std::uint8_t>(value >> 8));
        expected_drum_fill_prefix.push_back(static_cast<std::uint8_t>(value >> 16));
        expected_drum_fill_prefix.push_back(static_cast<std::uint8_t>(value >> 24));
    };
    drum_fill_u32(4);
    drum_fill_u32(2); drum_fill_u32(200); drum_fill_u32(5); drum_fill_u32(300); drum_fill_u32(16);
    drum_fill_u32(2); drum_fill_u32(200); drum_fill_u32(260); expected_drum_fill_prefix.push_back(0);
    drum_fill_u32(300); drum_fill_u32(360); expected_drum_fill_prefix.push_back(1);
    drum_fill_u32(1); drum_fill_u32(300); drum_fill_u32(8);
    drum_fill_u32(1); drum_fill_u32(300); drum_fill_u32(360); expected_drum_fill_prefix.push_back(1);
    drum_fill_u32(1); drum_fill_u32(300); drum_fill_u32(1);
    drum_fill_u32(1); drum_fill_u32(300); drum_fill_u32(360); expected_drum_fill_prefix.push_back(1);
    drum_fill_u32(0); drum_fill_u32(0);
    const auto animation_prefix = rb4pc::runtime::build_rb4_animation_prefix(drum_fill_prefix_midi);
    auto expected_animation_prefix = expected_drum_fill_prefix;
    expected_animation_prefix.insert(expected_animation_prefix.end(), 4, 0);
    auto pro_marker_prefix_midi = drum_fill_prefix_midi;
    pro_marker_prefix_midi.tracks[1].notes.push_back({0, 110, 100, 400, 500, 3});
    pro_marker_prefix_midi.tracks[1].notes.push_back({0, 111, 100, 450, 550, 4});
    pro_marker_prefix_midi.tracks[1].notes.push_back({0, 110, 100, 500, 600, 5});
    const auto pro_marker_animation_prefix =
        rb4pc::runtime::build_rb4_animation_prefix(pro_marker_prefix_midi);
    const auto pro_marker_prefix = rb4pc::runtime::build_rb4_pro_marker_prefix(pro_marker_prefix_midi);
    auto expected_pro_marker_prefix = pro_marker_animation_prefix.bytes;
    const auto pro_marker_u32 = [&expected_pro_marker_prefix](std::uint32_t value) {
        expected_pro_marker_prefix.push_back(static_cast<std::uint8_t>(value));
        expected_pro_marker_prefix.push_back(static_cast<std::uint8_t>(value >> 8));
        expected_pro_marker_prefix.push_back(static_cast<std::uint8_t>(value >> 16));
        expected_pro_marker_prefix.push_back(static_cast<std::uint8_t>(value >> 24));
    };
    pro_marker_u32(4);
    pro_marker_u32(6);
    pro_marker_u32(0); pro_marker_u32(0);
    pro_marker_u32(400); pro_marker_u32(4);
    pro_marker_u32(450); pro_marker_u32(12);
    pro_marker_u32(500); pro_marker_u32(12);
    pro_marker_u32(550); pro_marker_u32(4);
    pro_marker_u32(600); pro_marker_u32(0);
    pro_marker_u32(0); pro_marker_u32(0);
    for (int track = 0; track < 3; ++track) {
        pro_marker_u32(1); pro_marker_u32(0); pro_marker_u32(0);
        pro_marker_u32(0); pro_marker_u32(0);
    }    auto lane_marker_prefix_midi = pro_marker_prefix_midi;
    lane_marker_prefix_midi.tracks[1].notes.push_back({0, 127, 100, 700, 900, 6});
    lane_marker_prefix_midi.tracks[1].notes.push_back({0, 96, 100, 700, 720, 7});
    lane_marker_prefix_midi.tracks[1].notes.push_back({0, 97, 100, 750, 770, 8});
    lane_marker_prefix_midi.tracks[1].notes.push_back({0, 100, 100, 800, 820, 9});
    lane_marker_prefix_midi.tracks[0].notes.push_back({0, 126, 100, 1000, 1200, 1});
    lane_marker_prefix_midi.tracks[0].notes.push_back({0, 96, 100, 1000, 1020, 2});
    lane_marker_prefix_midi.tracks[0].notes.push_back({0, 99, 100, 1100, 1120, 3});
    lane_marker_prefix_midi.tracks[0].notes.push_back({0, 127, 100, 1300, 1400, 4});
    lane_marker_prefix_midi.tracks[3].notes.push_back({0, 127, 100, 1500, 1600, 1});
    lane_marker_prefix_midi.tracks[0].notes.push_back({0, 99, 100, 1320, 1340, 5});
    lane_marker_prefix_midi.tracks[0].notes.push_back({0, 100, 100, 1360, 1380, 6});
    lane_marker_prefix_midi.tracks[3].notes.push_back({0, 99, 100, 1520, 1540, 2});
    lane_marker_prefix_midi.tracks[3].notes.push_back({0, 100, 100, 1560, 1580, 3});
    const auto lane_marker_pro_prefix =
        rb4pc::runtime::build_rb4_pro_marker_prefix(lane_marker_prefix_midi);
    const auto lane_marker_prefix = rb4pc::runtime::build_rb4_lane_marker_prefix(lane_marker_prefix_midi);
    auto expected_lane_marker_prefix = lane_marker_pro_prefix.bytes;
    const auto lane_marker_u32 = [&expected_lane_marker_prefix](std::uint32_t value) {
        expected_lane_marker_prefix.push_back(static_cast<std::uint8_t>(value));
        expected_lane_marker_prefix.push_back(static_cast<std::uint8_t>(value >> 8));
        expected_lane_marker_prefix.push_back(static_cast<std::uint8_t>(value >> 16));
        expected_lane_marker_prefix.push_back(static_cast<std::uint8_t>(value >> 24));
    };
    lane_marker_u32(4);
    lane_marker_u32(4); lane_marker_u32(0); lane_marker_u32(0); lane_marker_u32(0);
    lane_marker_u32(1); lane_marker_u32(700); lane_marker_u32(900); lane_marker_u32(18);
    lane_marker_u32(0);
    lane_marker_u32(4); lane_marker_u32(0); lane_marker_u32(0); lane_marker_u32(0);
    lane_marker_u32(1); lane_marker_u32(1000); lane_marker_u32(1200); lane_marker_u32(9);
    lane_marker_u32(0);    const auto trill_marker_lane_prefix =
        rb4pc::runtime::build_rb4_lane_marker_prefix(lane_marker_prefix_midi);
    const auto trill_marker_prefix = rb4pc::runtime::build_rb4_trill_marker_prefix(lane_marker_prefix_midi);
    auto expected_trill_marker_prefix = trill_marker_lane_prefix.bytes;
    const auto trill_marker_u32 = [&expected_trill_marker_prefix](std::uint32_t value) {
        expected_trill_marker_prefix.push_back(static_cast<std::uint8_t>(value));
        expected_trill_marker_prefix.push_back(static_cast<std::uint8_t>(value >> 8));
        expected_trill_marker_prefix.push_back(static_cast<std::uint8_t>(value >> 16));
        expected_trill_marker_prefix.push_back(static_cast<std::uint8_t>(value >> 24));
    };
    trill_marker_u32(4);
    trill_marker_u32(0);
    trill_marker_u32(4); trill_marker_u32(0); trill_marker_u32(0); trill_marker_u32(0);
    trill_marker_u32(1); trill_marker_u32(1500); trill_marker_u32(1600);
    trill_marker_u32(3); trill_marker_u32(4);
    trill_marker_u32(4); trill_marker_u32(0); trill_marker_u32(0); trill_marker_u32(0);
    trill_marker_u32(1); trill_marker_u32(1300); trill_marker_u32(1400);
    trill_marker_u32(3); trill_marker_u32(4);
    trill_marker_u32(0);    auto drum_mix_prefix_midi = lane_marker_prefix_midi;
    drum_mix_prefix_midi.tracks[1].text_events = {
        {50, 1, "[mix 0 beta]"}, {10, 1, "[mix 0 alpha]"},
        {20, 1, "[mix 1 one]"}, {30, 1, "[mix 2 two]"},
        {40, 1, "[mix 3 three]"}, {60, 1, "[unrelated]"}};
    const auto drum_mix_trill_prefix =
        rb4pc::runtime::build_rb4_trill_marker_prefix(drum_mix_prefix_midi);
    const auto drum_mix_prefix = rb4pc::runtime::build_rb4_drum_mix_prefix(drum_mix_prefix_midi);
    auto expected_drum_mix_prefix = drum_mix_trill_prefix.bytes;
    const auto drum_mix_u32 = [&expected_drum_mix_prefix](std::uint32_t value) {
        expected_drum_mix_prefix.push_back(static_cast<std::uint8_t>(value));
        expected_drum_mix_prefix.push_back(static_cast<std::uint8_t>(value >> 8));
        expected_drum_mix_prefix.push_back(static_cast<std::uint8_t>(value >> 16));
        expected_drum_mix_prefix.push_back(static_cast<std::uint8_t>(value >> 24));
    };
    const auto drum_mix_string = [&expected_drum_mix_prefix, &drum_mix_u32](std::string_view value) {
        drum_mix_u32(static_cast<std::uint32_t>(value.size()));
        expected_drum_mix_prefix.insert(expected_drum_mix_prefix.end(), value.begin(), value.end());
    };
    drum_mix_u32(4);
    drum_mix_u32(4);
    drum_mix_u32(2); drum_mix_u32(10); drum_mix_string("alpha");
    drum_mix_u32(50); drum_mix_string("beta");
    drum_mix_u32(1); drum_mix_u32(20); drum_mix_string("one");
    drum_mix_u32(1); drum_mix_u32(30); drum_mix_string("two");
    drum_mix_u32(1); drum_mix_u32(40); drum_mix_string("three");
    for (int track = 0; track < 3; ++track) {
        drum_mix_u32(4);
        drum_mix_u32(0); drum_mix_u32(0); drum_mix_u32(0); drum_mix_u32(0);
    }
    drum_mix_prefix_midi.header.division = 480;
    drum_mix_prefix_midi.forge_timing_anchors = {{0, 0.0, 500000}};
    const auto gem_track_prefix = rb4pc::runtime::build_rb4_gem_track_prefix(drum_mix_prefix_midi);
    const auto gem_track_prefix_again = rb4pc::runtime::build_rb4_gem_track_prefix(drum_mix_prefix_midi);
    auto section_prefix_midi = drum_mix_prefix_midi;
    section_prefix_midi.tracks[0].notes.push_back({0, 116, 100, 2000, 2100, 20});
    section_prefix_midi.tracks[0].notes.push_back({0, 103, 100, 2200, 2250, 21});
    section_prefix_midi.tracks[1].notes.push_back({0, 116, 100, 1900, 1980, 20});
    section_prefix_midi.tracks[2].notes.push_back({0, 116, 100, 2300, 2420, 20});
    section_prefix_midi.tracks[2].notes.push_back({0, 103, 100, 2500, 2600, 21});
    const auto section_gem_prefix = rb4pc::runtime::build_rb4_gem_track_prefix(section_prefix_midi);
    const auto section_prefix = rb4pc::runtime::build_rb4_section_prefix(section_prefix_midi);
    const auto section_prefix_again = rb4pc::runtime::build_rb4_section_prefix(section_prefix_midi);
    auto expected_section_prefix = section_gem_prefix.bytes;
    const auto section_u32 = [&expected_section_prefix](std::uint32_t value) {
        expected_section_prefix.push_back(static_cast<std::uint8_t>(value));
        expected_section_prefix.push_back(static_cast<std::uint8_t>(value >> 8));
        expected_section_prefix.push_back(static_cast<std::uint8_t>(value >> 16));
        expected_section_prefix.push_back(static_cast<std::uint8_t>(value >> 24));
    };
    const auto append_section_track = [&section_u32](std::vector<std::pair<std::uint32_t, std::uint32_t>> overdrive,
                                                     std::vector<std::pair<std::uint32_t, std::uint32_t>> solo) {
        section_u32(4);
        for (int difficulty = 0; difficulty < 4; ++difficulty) {
            section_u32(6);
            section_u32(static_cast<std::uint32_t>(overdrive.size()));
            for (const auto& [start, length] : overdrive) { section_u32(start); section_u32(length); }
            section_u32(static_cast<std::uint32_t>(solo.size()));
            for (const auto& [start, length] : solo) { section_u32(start); section_u32(length); }
            section_u32(0); section_u32(0); section_u32(0); section_u32(0);
        }
    };
    section_u32(4);
    append_section_track({{1900, 80}}, {});
    append_section_track({}, {});
    append_section_track({{2000, 100}}, {{2200, 50}});
    append_section_track({{2300, 120}}, {});
    auto vocal_prefix_midi = section_prefix_midi;
    vocal_prefix_midi.time_signature_changes = {{0, 4, 4}};
    vocal_prefix_midi.tracks[2].notes = {
        {0, 105, 100, 960, 1440, 0}, {0, 60, 100, 1000, 1100, 1},
        {0, 96, 100, 1050, 1060, 2}};
    vocal_prefix_midi.tracks[2].text_events = {{1000, 5, "word"}};
    vocal_prefix_midi.tracks[2].end_tick = 4000;
    rb4pc::runtime::MidiTrackSummary vocal_events;
    vocal_events.name = "EVENTS";
    vocal_events.text_events = {{1920, 1, "[preview]"}};
    vocal_events.end_tick = 4000;
    vocal_prefix_midi.tracks.push_back(vocal_events);
    const auto vocal_section_prefix = rb4pc::runtime::build_rb4_section_prefix(vocal_prefix_midi);
    const auto vocal_prefix = rb4pc::runtime::build_rb4_vocal_prefix(vocal_prefix_midi);
    const auto vocal_prefix_again = rb4pc::runtime::build_rb4_vocal_prefix(vocal_prefix_midi);
    const auto global_prefix = rb4pc::runtime::build_rb4_global_prefix(vocal_prefix_midi);
    const auto global_prefix_again = rb4pc::runtime::build_rb4_global_prefix(vocal_prefix_midi);
    auto map_prefix_midi = vocal_prefix_midi;
    map_prefix_midi.tracks[0].notes.push_back({0, 46, 100, 480, 600, 30});
    map_prefix_midi.tracks[0].text_events.push_back({240, 1, "[map HandMap_Solo]"});
    map_prefix_midi.tracks[0].text_events.push_back({720, 1, "[map StrumMap_Pick]"});
    const auto map_global_prefix = rb4pc::runtime::build_rb4_global_prefix(map_prefix_midi);
    const auto map_prefix = rb4pc::runtime::build_rb4_map_prefix(map_prefix_midi);
    const auto map_prefix_again = rb4pc::runtime::build_rb4_map_prefix(map_prefix_midi);
    auto markup_prefix_midi = map_prefix_midi;
    rb4pc::runtime::MidiTrackSummary markup_track;
    markup_track.name = "MARKUP";
    markup_track.notes = {
        {0, 0, 100, 10, 20, 0}, {0, 12, 100, 30, 40, 1},
        {0, 127, 7, 50, 60, 2}, {0, 36, 100, 100, 110, 3},
        {0, 40, 100, 100, 110, 4}, {0, 41, 100, 200, 210, 5}};
    markup_track.end_tick = 300;
    markup_prefix_midi.tracks.push_back(markup_track);
    const auto markup_map_prefix = rb4pc::runtime::build_rb4_map_prefix(markup_prefix_midi);
    const auto markup_prefix = rb4pc::runtime::build_rb4_markup_prefix(markup_prefix_midi);
    const auto markup_prefix_again = rb4pc::runtime::build_rb4_markup_prefix(markup_prefix_midi);
    auto embedded_prefix_midi = markup_prefix_midi;
    embedded_prefix_midi.tracks[0].raw_events = {
        {0, 0, 1, 0x90, 60, 100, {}}, {10, 1, 8, 1, 0, 0, "x"}};
    const auto embedded_markup_prefix = rb4pc::runtime::build_rb4_markup_prefix(embedded_prefix_midi);
    const auto embedded_prefix = rb4pc::runtime::build_rb4_embedded_midi_prefix(embedded_prefix_midi);
    const auto embedded_prefix_again = rb4pc::runtime::build_rb4_embedded_midi_prefix(embedded_prefix_midi);
    auto native_midi = embedded_prefix_midi;
    native_midi.tempo_changes = {{0, 500000}};
    rb4pc::runtime::MidiTrackSummary beat_track;
    beat_track.name = "BEAT";
    beat_track.end_tick = 4000;
    beat_track.raw_events = {{0, 0, 1, 0x90, 12, 100, {}}};
    native_midi.tracks.push_back(beat_track);
    const auto native_embedded_prefix = rb4pc::runtime::build_rb4_embedded_midi_prefix(native_midi);
    const auto native_rbmid = rb4pc::runtime::build_rb4_native(native_midi);
    const auto native_rbmid_again = rb4pc::runtime::build_rb4_native(native_midi);
    const auto native_rbvr_rbmid = rb4pc::runtime::build_rbvr_native(native_midi);
    const auto native_rbvr_rbmid_again = rb4pc::runtime::build_rbvr_native(native_midi);
    auto forge_rbsong_midi = native_midi;
    forge_rbsong_midi.tracks[0].name = "PART GUITAR";
    forge_rbsong_midi.tracks[0].text_events.push_back({480, 1, "[play]"});
    const auto forge_rbsong_tree = rb4pc::builder::build_forge_rbsong(forge_rbsong_midi);
    const auto forge_rbsong_tree_again = rb4pc::builder::build_forge_rbsong(forge_rbsong_midi);
    const auto forge_rbsong_bytes = rb4pc::inspector::serialize_native_rbsong_tree(forge_rbsong_tree);
    const auto forge_rbsong_bytes_again = rb4pc::inspector::serialize_native_rbsong_tree(forge_rbsong_tree_again);
    const auto forge_rbsong_path = directory / "forge-generated.rbsong";
    const auto forge_rbsong_write = rb4pc::builder::write_forge_rbsong(
        forge_rbsong_midi, forge_rbsong_path);
    const auto forge_rbsong_parsed = rb4pc::inspector::read_native_rbsong_tree(forge_rbsong_path);
    bool forge_rbsong_overwrite_rejected = false;
    try { static_cast<void>(rb4pc::builder::write_forge_rbsong(
        forge_rbsong_midi, forge_rbsong_path)); }
    catch (const std::runtime_error&) { forge_rbsong_overwrite_rejected = true; }
    const auto native_rbvr_path = directory / "native-rbvr.rbmid_pc";
    rb4pc::runtime::write_rb4_lyric_prefix(native_rbvr_path, native_rbvr_rbmid);
    const auto native_rbvr_structure = rb4pc::runtime::parse_rbmid_structural_prefix(native_rbvr_path);
    rb4pc::runtime::MidiFileSummary final_signature_boundary;
    final_signature_boundary.time_signature_changes = {
        {0, 4, 4}, {201600, 2, 4}, {202560, 4, 4}};
    final_signature_boundary.tracks.resize(1);
    final_signature_boundary.tracks[0].end_tick = 202560;
    const auto boundary_measures = rb4pc::runtime::forge_midi_measure_ticks(final_signature_boundary);
    const auto rbmid_midi_correlation_json =
        rb4pc::runtime::format_rbmid_midi_correlation_json(rbmid_midi_correlation);
    const auto mogg_header = rb4pc::runtime::parse_mogg_header(mogg_path);
    const auto vorbis_info = rb4pc::runtime::inspect_ogg_vorbis(mogg_path, mogg_header.ogg_offset);
    const auto mogg_mix = rb4pc::runtime::parse_mogg_mix_metadata(mogg_mix_path, 2);
    rb4pc::runtime::VorbisPcmBlock synthetic_multichannel{100, 2, 48'000, {0.25F, -0.5F}};
    const auto stereo_mix = rb4pc::runtime::mix_mogg_to_stereo(synthetic_multichannel, mogg_mix);
    const auto pcm16_mix = rb4pc::runtime::stereo_float_to_pcm16(stereo_mix);
    rb4pc::runtime::MoggMixConfig muted_drums;
    muted_drums.stem_levels["drum"] = 0.0F;
    const auto muted_mix = rb4pc::runtime::mix_mogg_to_stereo(
        synthetic_multichannel, mogg_mix, muted_drums);
    bool incomplete_vorbis_rejected = false;
    try {
        static_cast<void>(rb4pc::runtime::decode_vorbis_preview(mogg_path, mogg_header.ogg_offset, 32));
    } catch (const std::runtime_error&) {
        incomplete_vorbis_rejected = true;
    }
    rb4pc::runtime::extract_mogg_ogg(mogg_path, mogg_header, ogg_path);
    auto session_midi = track_midi_summary;
    session_midi.tracks[0].name = "PART GUITAR";
    session_midi.tracks[0].notes[0].key = 96;
    const auto midi_session_plan = rb4pc::builder::create_midi_session_plan(session_midi, "synthetic-sha256");
    auto session_mix = mogg_mix;
    session_mix.stems[0].name = "guitar";
    rb4pc::runtime::MoggMixConfig reduced_guitar;
    reduced_guitar.stem_levels["guitar"] = 0.25F;
    const auto reduced_guitar_mix = rb4pc::runtime::mix_mogg_to_stereo(
        synthetic_multichannel, session_mix, reduced_guitar);
    rb4pc::builder::NativeAudioAudit synthetic_audio_audit;
    synthetic_audio_audit.mogg_sha256 = "mogg"; synthetic_audio_audit.mix_sha256 = "mix";
    synthetic_audio_audit.version = 10; synthetic_audio_audit.embedded_ogg = true;
    synthetic_audio_audit.channels = 2; synthetic_audio_audit.sample_rate = 48'000;
    synthetic_audio_audit.declared_frames = 48'000; synthetic_audio_audit.decoded_frames = 48'000;
    synthetic_audio_audit.finite_pcm = true; synthetic_audio_audit.finite_mix = true;
    synthetic_audio_audit.transport_complete = true; synthetic_audio_audit.exact_declared_frame_count = true;
    synthetic_audio_audit.seek_exact = true; synthetic_audio_audit.native_audio_ready = true;
    synthetic_audio_audit.stems = {"guitar"};
    const auto synthetic_audio_audit_json = rb4pc::builder::format_json(synthetic_audio_audit);
    const auto song_session_plan = rb4pc::builder::create_song_session_plan(
        midi_session_plan, mogg_header, vorbis_info, session_mix,
        "synthetic-mogg-sha256", "synthetic-mix-sha256");
    const auto easy_five_fret = rb4pc::runtime::build_five_fret_chart(
        track_midi_summary.tracks[0], rb4pc::runtime::ChartDifficulty::easy);
    rb4pc::runtime::MidiTrackSummary chord_track;
    chord_track.notes = {{0, 96, 100, 120, 240}, {0, 98, 100, 120, 360}, {0, 100, 100, 480, 600}};
    const auto expert_five_fret = rb4pc::runtime::build_five_fret_chart(
        chord_track, rb4pc::runtime::ChartDifficulty::expert);
    const rb4pc::runtime::ArchiveFileSystem vfs(set_report);
    const auto vfs_bytes = vfs.read("test/file.bin", 1, 2);
    const auto vfs_paths = vfs.list_paths("test/", 10);
    bool passed = single_mip_verified;
    passed &= expect(file_report.size == contents.size() && file_report.preview_size == contents.size(),
                     "unexpected report size");
    {
        using namespace rb4pc::runtime;
        const auto records_path = directory / "records";
        const LocalRecords records(records_path);
        InteractiveSongResult played;
        played.score = 1200;
        played.hits = 20;
        played.misses = 3;
        played.rating = StarRating{3, 1000, false};
        passed &= expect(records.submit("first", ChartDifficulty::easy, played),
                         "Completed song did not create a record");
        const LocalRecords reloaded(records_path);
        const auto best = reloaded.best("first", ChartDifficulty::easy);
        passed &= expect(best && best->score == 1200 && best->hits == 20 && best->misses == 3 &&
                             best->stars == 3 && !best->gold &&
                             !reloaded.best("first", ChartDifficulty::expert) &&
                             !reloaded.best("second", ChartDifficulty::easy),
                         "Record did not survive reload or crossed a song/difficulty boundary");
        const auto bass_record = reloaded.best("first", ChartDifficulty::easy, FiveFretInstrument::bass);
        passed &= expect(!bass_record && reloaded.submit("first", ChartDifficulty::easy, played, FiveFretInstrument::bass)
                             && reloaded.best("first", ChartDifficulty::easy, FiveFretInstrument::bass)->score == 1200,
                         "Guitar and bass records were not stored separately");
        passed &= expect(!reloaded.submit("first", ChartDifficulty::easy, played),
                         "A tied score replaced the record");
        played.score = 1000;
        passed &= expect(!reloaded.submit("first", ChartDifficulty::easy, played),
                         "A lower score replaced the record");
        played.score = 2000;
        played.cancelled = true;
        passed &= expect(!reloaded.submit("first", ChartDifficulty::easy, played),
                         "A cancelled run wrote a record");
        played.cancelled = false;
        played.failed = true;
        passed &= expect(!reloaded.submit("first", ChartDifficulty::easy, played),
                         "A failed run wrote a record");
        played.failed = false;
        played.rating.reset();
        passed &= expect(!reloaded.submit("first", ChartDifficulty::easy, played),
                         "An unrated run wrote a record");
        played.rating = StarRating{4, 1000, false};
        passed &= expect(reloaded.submit("first", ChartDifficulty::easy, played) &&
                             reloaded.best("first", ChartDifficulty::easy)->score == 2000,
                         "A higher completed score did not become the new record");
    }

    {
        using rb4pc::runtime::LatencySamples;
        LatencySamples samples;
        passed &= expect(samples.tap(1120) && !samples.tap(1130) &&
                             samples.tap(2130) && !samples.tap(3400) &&
                             samples.tap(3120) && !samples.suggested_offset() &&
                             samples.tap(4240) && samples.suggested_offset() == -125,
                         "Latency median, duplicate rejection, or sample threshold mismatch");
        const auto delayed = rb4pc::runtime::simulate_latency_samples(140);
        const auto early = rb4pc::runtime::simulate_latency_samples(-90);
        passed &= expect(delayed.count() == LatencySamples::beat_count &&
                             delayed.suggested_offset() == -140 && early.suggested_offset() == 90,
                         "GIP calibration did not invert the known timing error");
    }
    {
        using namespace rb4pc::runtime;
        TimedFiveFretChart chart;
        chart.chords = {{0, 0, 4.0, 4.5, 1}, {0, 0, 5.0, 6.0, 1, true},
                        {0, 0, 8.5, 10.0, 2}, {0, 0, 9.0, 9.0, 4}};
        chart.chords[2].lane_end_seconds[1] = 10.0;
        chart.solo_sections = {{0, 2}};
        chart.overdrive_phrases = {{2, 4}};
        chart.quarter_note_times = {4.0, 5.0, 6.0};
        const auto clipped = slice_practice_chart(chart, 5.0, 9.0);
        passed &= expect(clipped.chords.size() == 2 && clipped.chords.front().start_seconds == 0.0 &&
                             !clipped.chords.front().hopo && clipped.chords.back().start_seconds == 3.5 &&
                             clipped.chords.back().end_seconds == 4.0 &&
                             clipped.chords.back().lane_end_seconds[1] == 4.0 &&
                             clipped.solo_sections == decltype(clipped.solo_sections){{0, 1}} &&
                             clipped.overdrive_phrases == decltype(clipped.overdrive_phrases){{1, 2}} &&
                             clipped.quarter_note_times.front() == -1.0,
                         "Practice clipping did not align notes, sustains, phrases, and tempo");
        StereoPcmBlock tone;
        tone.sample_rate = 44100;
        for (unsigned frame = 0; frame < tone.sample_rate; ++frame) {
            const auto sample = static_cast<float>(std::sin(2 * std::numbers::pi * 440 * frame / tone.sample_rate));
            tone.samples.push_back(sample);
            tone.samples.push_back(-sample);
        }
        for (const auto speed : {50U, 75U, 100U}) {
            const auto stretched = stretch_practice_audio(tone, speed);
            const auto begin = stretched.frame_count() / 4;
            const auto end = stretched.frame_count() - begin;
            unsigned crossings = 0;
            bool stereo_preserved = true;
            for (auto frame = begin; frame < end; ++frame) {
                const auto sample = stretched.samples[2 * frame];
                if (sample > 0 && stretched.samples[2 * frame - 2] <= 0) ++crossings;
                stereo_preserved &= std::abs(sample + stretched.samples[2 * frame + 1]) < 0.0001F;
            }
            const auto pitch = static_cast<double>(crossings) * stretched.sample_rate / (end - begin);
            passed &= expect(stretched.sample_rate == tone.sample_rate &&
                             std::abs(static_cast<double>(stretched.frame_count()) - tone.frame_count() * 100.0 / speed) < 1.0 &&
                             std::abs(pitch - 440.0) < 8.8 && stereo_preserved &&
                             (speed != 100 || stretched.samples == tone.samples),
                             "Practice stretch changed pitch, stereo alignment, or expected duration");
        }

        const auto profile_path = directory / "practice-profile.ini";
        AppConfig draft;
        draft.keyboard.keys = {'A', 'S', 'D', 'F', 'G', 'J', 'K', 'H'};
        draft.set_latency(InputPlayer::bass, -35);
        draft.set_latency(InputPlayer::drums, 17);
        draft.set_latency(InputPlayer::vocals, -68);
        draft.drum_keys[0] = 'A';
        draft.microphone_index = 1;
        draft.vocal_capture_ms = 120;
        draft.stem_levels = {{"guitar", 0.5F}};
        draft.master_volume = 0.75F;
        save_app_config(profile_path, draft);
        const auto loaded = load_app_config(profile_path);
        passed &= expect(loaded.keyboard.keys == draft.keyboard.keys && loaded.stem_levels == draft.stem_levels &&
                             loaded.master_volume == draft.master_volume,
                         "Keyboard and stem configuration did not survive reload");
        passed &= expect(loaded.latency(InputPlayer::bass) == -35 && loaded.latency(InputPlayer::drums) == 17 &&
                         loaded.latency(InputPlayer::vocals) == -68 &&
                         loaded.latency(InputPlayer::guitar) == draft.latency_ms &&
                         loaded.drum_keys == draft.drum_keys && loaded.microphone_index == 1 &&
                         loaded.shared_drum_keys() && loaded.vocal_capture_ms == 120,
                         "Player input preferences did not survive a reload independently");
        draft.keyboard.keys.back() = 'A';
        bool duplicate_rejected = false;
        try {
            save_app_config(profile_path, draft);
        } catch (const std::runtime_error&) {
            duplicate_rejected = true;
        }
        passed &= expect(duplicate_rejected && load_app_config(profile_path).keyboard.keys == loaded.keyboard.keys,
                         "Duplicate key replaced the saved profile");
        const VorbisPcmBlock block{0, 2, 44100, {0.4F, 0.4F}};
        const MoggMixMetadata mix{{{"guitar", {0}}, {"vocals", {1}}}, {-1.0F, 1.0F}, {0.0F, 0.0F}};
        const auto output = mix_mogg_to_stereo(block, mix, {loaded.stem_levels, loaded.master_volume});
        passed &= expect(std::abs(output.samples[0] - 0.15F) < 0.001F &&
                             std::abs(output.samples[1] - 0.30F) < 0.001F,
                         "Configured stem level altered the wrong channel or ignored master volume");
    }
    passed &= expect(app_config.master_volume == 0.5F && app_config.latency_ms == -25 && app_config.no_fail && !legacy_config.no_fail &&
                         invalid_config_rejected,
                     "application configuration validation mismatch");
    passed &= expect(file_report.sha256 == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
                     "SHA-256 mismatch");
    const std::array<unsigned char, 256> uniform = [] {
        std::array<unsigned char, 256> values{};
        for (std::size_t index = 0; index < values.size(); ++index) values[index] = static_cast<unsigned char>(index);
        return values;
    }();
    const std::array<unsigned char, 4> zeros{};
    passed &= expect(rb4pc::inspector::shannon_entropy(uniform.data(), uniform.size()) == 8.0,
                     "uniform entropy mismatch");
    passed &= expect(rb4pc::inspector::shannon_entropy(zeros.data(), zeros.size()) == 0.0,
                     "zero entropy mismatch");

    for (std::size_t index = 0; index < contents.size(); ++index) {
        passed &= expect(std::to_integer<unsigned int>(file_report.preview[index]) ==
                             static_cast<unsigned char>(contents[index]),
                         "preview mismatch at byte " + std::to_string(index));
    }

    passed &= expect(set_report.platform_hint == "ps4", "platform hint mismatch");
    passed &= expect(build_plan.ready && build_plan.archive_count == 2 &&
                         build_plan.usable_size_archives == 2 && build_plan.resolved_records == 1 &&
                         build_plan_json.find("\"readyForConversionPlanning\": true") != std::string::npos,
                     "builder plan validation mismatch");
    passed &= expect(rb4pc::builder::is_internal_song_path("ps4/songs/example/song.mogg") &&
                         rb4pc::builder::is_internal_song_path("pc/songs_download/example/song.mogg") &&
                         package_paths.header.generic_string() == "example_pc.hdr" &&
                         package_paths.archive.generic_string() == "example_pc_0.ark",
                     "custom-song package layout mismatch");
    passed &= expect(custom_song_catalog.songs.size() == 1 &&
                         custom_song_catalog.songs[0].short_name == "example" &&
                         !custom_song_catalog.songs[0].ready &&
                         !custom_song_catalog.songs[0].core_content_complete &&
                         custom_song_catalog.songs[0].extension_records.at(".bin") == 1 &&
                         custom_song_catalog.audited_songs == 0 &&
                         custom_song_catalog.asset_families.empty() &&
                         custom_song_catalog_json.find("\"schemaVersion\": 2") != std::string::npos &&
                         custom_song_catalog_json.find("universal-observed is corpus evidence") != std::string::npos,
                     "custom-song installation scan mismatch");
    passed &= expect(assembled_with_art.artwork_conversion.has_value() &&
                         assembled_with_art.artwork_conversion->bits_per_pixel == 4 &&
                         assembled_with_art.native_rbmid_strictly_valid &&
                         assembled_with_art.native_moggsong.has_value() &&
                         assembled_with_art.native_moggsong->metadata.midi_path == "synthart.rbmid" &&
                         assembled_with_art.native_songdata_conversion.has_value() &&
                         assembled_with_art.native_mix_conversion.has_value() &&
                         assembled_with_art.native_mix_metadata.has_value() &&
                         assembled_with_art.native_mix_manifest.has_value() &&
                         assembled_with_art.native_songdata_conversion->write.metadata.song_id == 460000 &&
                         failed_assembly_rejected && failed_assembly_clean &&
                         resolved_native_only.native_integrity_verified &&
                         resolved_native_only.native_mix_integrity_verified &&
                         !resolved_native_only.artwork.has_value() &&
                         resolved_with_art.integrity_verified && resolved_with_art.native_integrity_verified &&
                         assembled_rbmid_structure.header.format == rb4pc::runtime::RBMidFormat::rbvr &&
                         assembled_rbmid_structure.remaining_bytes == 0 &&
                         tampered_rbmid_format_claim_rejected &&
                         resolved_with_art.native_mix_integrity_verified &&
                         tampered_native_mix_rejected && restored_native_mix.native_mix_integrity_verified &&
                         resolved_with_art.songdata_integrity_verified &&
                         resolved_with_art.rbsong_integrity_verified &&
                         resolved_with_art.native_rbsong.has_value() &&
                         tampered_rbsong_rejected && restored_rbsong.rbsong_integrity_verified &&
                         assembled_with_art.native_rbsong.has_value() &&
                         assembled_with_art.native_rbsong_sha256 == rb4pc::inspector::sha256_file(native_rbsong_path) &&
                         resolved_with_art.csv_integrity_verified && resolved_with_art.native_csv.size() == 1 &&
                         tampered_csv_rejected && restored_csv.csv_integrity_verified &&
                         assembled_with_art.native_csv.size() == 1 && assembled_with_art.native_csv_sha256.size() == 1 &&
                         assembled_with_art.native_csv_sha256[0] == rb4pc::inspector::sha256_file(song_native_csv_path) &&
                         resolved_with_art.native_songdata.has_value() &&
                         tampered_songdata_rejected && restored_songdata.songdata_integrity_verified &&
                         resolved_with_art.artwork_integrity_verified &&
                         resolved_with_art.artwork.has_value() &&
                         resolved_with_art.artwork_conversion_manifest.has_value() &&
                         artwork_library.valid_entries == 1 &&
                         artwork_browser_framebuffer.pixels()[90U * 640U + 34U] == 0xffff0000U &&
                         malformed_artwork_rejected &&
                         tampered_artwork_rejected,
                     "artwork song assembly or integrity validation mismatch");
    passed &= expect(assembled_with_generated_rbsong.native_rbsong.has_value() &&
                         assembled_with_generated_rbsong.native_rbsong_sha256 ==
                             rb4pc::inspector::sha256_file(*assembled_with_generated_rbsong.native_rbsong) &&
                         resolved_generated_rbsong.rbsong_integrity_verified &&
                         restored_generated_rbsong.rbsong_integrity_verified &&
                         generated_rbsong_tree.header.resource_version == 14 &&
                         generated_rbsong_tree.header.entity_version == 20 &&
                         generated_rbsong_venue.size() >= 18 &&
                         generated_manifest_bytes.find("\"schemaVersion\": 51") != std::string::npos &&
                         generated_manifest_bytes.find("\"generatedFromMidi\": true") != std::string::npos &&
                         generated_manifest_bytes.find(rb4pc::inspector::sha256_file(assembly_midi_path)) !=
                             std::string::npos &&
                         tampered_generated_rbsong_provenance_rejected,
                     "generated Forge RBSong transactional assembly mismatch");    passed &= expect(midi_header.format == 1 && midi_header.track_count == 2 && midi_header.division == 480,
                     "standard MIDI header parse mismatch");
    passed &= expect(track_midi_summary.tracks.size() == 1 && track_midi_summary.tracks[0].name == "Test" &&
                         track_midi_summary.tracks[0].note_on_count == 1 &&
                         track_midi_summary.tracks[0].note_off_count == 1 &&
                         track_midi_summary.tracks[0].notes.size() == 1 &&
                         track_midi_summary.tracks[0].event_ticks.size() == track_midi_summary.tracks[0].event_count &&
                         !track_midi_summary.tracks[0].text_events.empty() &&
                         track_midi_summary.tracks[0].notes[0].channel == 0 &&
                         track_midi_summary.tracks[0].notes[0].key == 60 &&
                         track_midi_summary.tracks[0].notes[0].velocity == 100 &&
                         track_midi_summary.tracks[0].notes[0].start_tick == 0 &&
                         track_midi_summary.tracks[0].notes[0].end_tick == 480 &&
                         track_midi_summary.tracks[0].unmatched_note_off_count == 0 &&
                         track_midi_summary.tracks[0].dangling_note_on_count == 0 &&
                         track_midi_summary.tempo_changes.size() == 1 &&
                         track_midi_summary.tempo_changes[0].microseconds_per_quarter == 500000 &&
                         rb4pc::runtime::midi_tick_to_seconds(track_midi_summary, 480) == 0.5 &&
                         rb4pc::runtime::midi_quarter_note_to_seconds(track_midi_summary, 1.5) == 0.75 &&
                         rb4pc::runtime::midi_quarter_note_to_seconds(track_midi_summary, -1.0) == -0.5 &&
                         track_midi_summary.tracks[0].end_tick == 480,
                     "standard MIDI track parse mismatch");
    passed &= expect(midi_session_plan.ready && midi_session_plan.guitar.easy_chords == 0 &&
                         midi_session_plan.guitar.expert_chords == 1 &&
                         midi_session_plan.duration_seconds == 0.5 &&
                         rb4pc::builder::format_json(midi_session_plan).find("\"readyForFiveFretSession\": true") != std::string::npos,
                     "MIDI session-plan mismatch");
    passed &= expect(song_session_plan.ready && song_session_plan.guitar_stem &&
                         song_session_plan.timeline_fits_audio && song_session_plan.channels == 2 &&
                         song_session_plan.audio_frames == 48'000 &&
                         rb4pc::builder::format_json(song_session_plan).find(
                             "\"readyForSongSession\": true") != std::string::npos,
                     "complete song-session plan mismatch");
    passed &= expect(rbmid_header.format == rb4pc::runtime::RBMidFormat::rb4 && rbmid_header.file_size == 19,
                     "RBMID envelope parse mismatch");
    passed &= expect(rbmid_prefix.header.format == rb4pc::runtime::RBMidFormat::rbvr &&
                         rbmid_prefix.lyric_tracks.size() == 1 && rbmid_prefix.total_lyric_count == 2 &&
                         rbmid_prefix.lyric_tracks[0].track_name == "PART VOCALS" &&
                         rbmid_prefix.lyric_tracks[0].first_tick == 120 &&
                         rbmid_prefix.lyric_tracks[0].last_tick == 240 &&
                         rbmid_prefix.lyric_tracks[0].unknown_one == -1 &&
                         rbmid_prefix.lyric_tracks[0].unknown_two == 2 &&
                         rbmid_prefix.lyric_tracks[0].unknown_three == 3 &&
                         rbmid_prefix.drum_fill_tracks.size() == 1 &&
                         rbmid_prefix.total_drum_lane_marker_count == 1 &&
                         rbmid_prefix.total_drum_fill_count == 1 &&
                         rbmid_prefix.total_big_rock_ending_count == 1 &&
                         rbmid_prefix.drum_fill_tracks[0].first_tick == 100 &&
                         rbmid_prefix.drum_fill_tracks[0].last_tick == 240 &&
                         rbmid_prefix.animation_tracks.size() == 1 &&
                         rbmid_prefix.total_animation_event_count == 1 &&
                         rbmid_prefix.animation_tracks[0].track_name == "PART GUITAR" &&
                         rbmid_prefix.animation_tracks[0].first_tick == 300 &&
                         rbmid_prefix.animation_tracks[0].first_millis == 1.5F &&
                         rbmid_prefix.animation_tracks[0].unknown_one == 4 &&
                         rbmid_prefix.animation_tracks[0].unknown_two == 5 &&
                         rbmid_prefix.animation_tracks[0].unknown_three == 8 &&
                         rbmid_prefix.pro_marker_tracks.size() == 1 &&
                         rbmid_prefix.total_pro_marker_count == 2 &&
                         rbmid_prefix.pro_marker_tracks[0].first_tick == 320 &&
                         rbmid_prefix.pro_marker_tracks[0].last_tick == 400 &&
                         rbmid_prefix.pro_marker_tracks[0].flags_union == 12 &&
                         rbmid_prefix.pro_marker_tracks[0].distinct_flags == std::vector<std::uint32_t>({4, 12}) &&
                         rbmid_prefix.pro_marker_tracks[0].unknown_one == 9 &&
                         rbmid_prefix.pro_marker_tracks[0].unknown_two == 10 &&
                         rbmid_prefix.lane_marker_tracks.size() == 1 &&
                         rbmid_prefix.total_lane_marker_count == 1 &&
                         rbmid_prefix.lane_marker_tracks[0].difficulty_count == 2 &&
                         rbmid_prefix.lane_marker_tracks[0].markers_per_difficulty == std::vector<std::uint32_t>({1, 0}) &&
                         rbmid_prefix.lane_marker_tracks[0].first_tick == 420 &&
                         rbmid_prefix.lane_marker_tracks[0].last_tick == 480 &&
                         rbmid_prefix.lane_marker_tracks[0].lanes_union == 3 &&
                         rbmid_prefix.lane_marker_tracks[0].distinct_lane_masks == std::vector<std::uint32_t>({3}) &&
                         rbmid_prefix.trill_marker_tracks.size() == 1 &&
                         rbmid_prefix.total_trill_marker_count == 1 &&
                         rbmid_prefix.trill_marker_tracks[0].difficulty_count == 2 &&
                         rbmid_prefix.trill_marker_tracks[0].markers_per_difficulty == std::vector<std::uint32_t>({0, 1}) &&
                         rbmid_prefix.trill_marker_tracks[0].first_tick == 500 &&
                         rbmid_prefix.trill_marker_tracks[0].last_tick == 560 &&
                         rbmid_prefix.trill_marker_tracks[0].distinct_first_frets == std::vector<std::int32_t>({1}) &&
                         rbmid_prefix.trill_marker_tracks[0].distinct_second_frets == std::vector<std::int32_t>({4}) &&
                         rbmid_prefix.drum_mix_tracks.size() == 1 &&
                         rbmid_prefix.total_drum_mix_event_count == 1 &&
                         rbmid_prefix.drum_mix_tracks[0].difficulty_count == 2 &&
                         rbmid_prefix.drum_mix_tracks[0].events_per_difficulty == std::vector<std::uint32_t>({1, 0}) &&
                         rbmid_prefix.drum_mix_tracks[0].first_tick == 600 &&
                         rbmid_prefix.drum_mix_tracks[0].last_tick == 600 &&
                         rbmid_prefix.drum_mix_tracks[0].distinct_text_count == 1 &&
                         rbmid_prefix.gem_tracks.size() == 1 &&
                         rbmid_prefix.total_gem_count == 1 &&
                         rbmid_prefix.gem_tracks[0].difficulty_count == 2 &&
                         rbmid_prefix.gem_tracks[0].difficulty_unknown_words == std::vector<std::uint32_t>({11, 12}) &&
                         rbmid_prefix.gem_tracks[0].gems_per_difficulty == std::vector<std::uint32_t>({1, 0}) &&
                         rbmid_prefix.gem_tracks[0].first_tick == 700 &&
                         rbmid_prefix.gem_tracks[0].last_end_tick == 740 &&
                         rbmid_prefix.gem_tracks[0].lanes_union == 5 &&
                         rbmid_prefix.gem_tracks[0].pro_cymbal_union == 8 &&
                         rbmid_prefix.gem_tracks[0].geometry_per_difficulty[0][0].length_millis == 25 &&
                         rbmid_prefix.gem_tracks[0].hopo_count == 1 &&
                         rbmid_prefix.gem_tracks[0].no_tail_count == 0 &&
                         rbmid_prefix.gem_tracks[0].hopo_threshold == 90 &&
                         rbmid_prefix.section_tracks.size() == 1 &&
                         rbmid_prefix.total_section_count == 1 &&
                         rbmid_prefix.section_tracks[0].difficulty_count == 2 &&
                         rbmid_prefix.section_tracks[0].type_counts_per_difficulty == std::vector<std::uint32_t>({2, 0}) &&
                         rbmid_prefix.section_tracks[0].sections_per_type == std::vector<std::uint32_t>({1, 0}) &&
                         rbmid_prefix.section_tracks[0].first_tick == 800 &&
                         rbmid_prefix.section_tracks[0].last_end_tick == 900 &&
                         rbmid_prefix.vocal_tracks.size() == 1 &&
                         rbmid_prefix.total_vocal_note_count == 1 &&
                         rbmid_prefix.vocal_tracks[0].fake_phrase_count == 0 &&
                         rbmid_prefix.vocal_tracks[0].authored_phrase_count == 0 &&
                         rbmid_prefix.vocal_tracks[0].note_count == 1 &&
                         rbmid_prefix.vocal_tracks[0].percussion_count == 1 &&
                         rbmid_prefix.vocal_tracks[0].freestyle_region_count == 1 &&
                         rbmid_prefix.vocal_tracks[0].distinct_lyric_count == 1 &&
                         rbmid_prefix.vocal_tracks[0].first_note_tick == 900 &&
                         rbmid_prefix.vocal_tracks[0].last_note_end_tick == 940 &&
                         rbmid_prefix.vocal_tracks[0].minimum_midi_note == 60 &&
                         rbmid_prefix.vocal_tracks[0].maximum_midi_note == 60 &&
                         rbmid_prefix.vocal_tracks[0].notes.size() == 1 &&
                         rbmid_prefix.vocal_tracks[0].notes[0].unknown_index == 0 &&
                         rbmid_prefix.vocal_tracks[0].notes[0].midi_note == 60 &&
                         rbmid_prefix.vocal_tracks[0].notes[0].start_tick == 900 &&
                         rbmid_prefix.vocal_tracks[0].notes[0].length_ticks == 40 &&
                         rbmid_prefix.vocal_tracks[0].notes[0].lyric == "la" &&
                         rbmid_prefix.vocal_tracks[0].notes[0].last_note &&
                         rbmid_prefix.vocal_tracks[0].notes[0].unknown_byte == 1 &&
                         rbmid_prefix.vocal_tracks[0].notes[0].show_lyric &&
                         rbmid_prefix.vocal_tracks[0].percussion_ticks == std::vector<std::uint32_t>({950}) &&
                         rbmid_prefix.vocal_tracks[0].freestyle_regions.size() == 1 &&
                         rbmid_prefix.vocal_tracks[0].freestyle_regions[0].start_millis == 4.0F &&
                         rbmid_prefix.vocal_tracks[0].freestyle_regions[0].end_millis == 5.0F &&
                         rbmid_prefix.global_fields.tick_float_record_count == 1 &&
                         rbmid_prefix.global_fields.first_tick_float_tick == 1000 &&
                         rbmid_prefix.global_fields.vocal_range_count == 1 &&
                         rbmid_prefix.global_fields.minimum_vocal_range_tick == 960 &&
                         rbmid_prefix.global_fields.minimum_vocal_low_note == 55.5F &&
                         rbmid_prefix.global_fields.maximum_vocal_high_note == 72.25F &&
                         rbmid_prefix.global_fields.hopo_threshold == 170 &&
                         rbmid_prefix.global_fields.playable_track_count == 1 &&
                         rbmid_prefix.global_fields.final_event_tick == 1200 &&
                         rbmid_prefix.global_fields.rbvr_tick == 1250 &&
                         rbmid_prefix.global_fields.preview_start_millis == 10000.0F &&
                         rbmid_prefix.global_fields.preview_end_millis == 30000.0F &&
                         rbmid_prefix.hand_map_tracks.size() == 1 &&
                         rbmid_prefix.total_hand_map_event_count == 1 &&
                         rbmid_prefix.hand_map_tracks[0].distinct_map_codes == std::vector<std::int32_t>({2}) &&
                         rbmid_prefix.left_hand_position_tracks.size() == 1 &&
                         rbmid_prefix.total_left_hand_position_count == 1 &&
                         rbmid_prefix.left_hand_position_tracks[0].minimum_position == 3 &&
                         rbmid_prefix.left_hand_position_tracks[0].distinct_unknown_bytes == std::vector<std::uint8_t>({4}) &&
                         rbmid_prefix.strum_map_tracks.size() == 1 &&
                         rbmid_prefix.total_strum_map_event_count == 1 &&
                         rbmid_prefix.strum_map_tracks[0].distinct_map_codes == std::vector<std::int32_t>({5}) &&
                         rbmid_prefix.markup_arrays.size() == 6 &&
                         rbmid_prefix.total_markup_record_count == 5 &&
                         rbmid_prefix.total_markup_pitch_count == 2 &&
                         rbmid_prefix.markup_arrays[0].distinct_values == std::vector<std::int32_t>({-2}) &&
                         rbmid_prefix.markup_arrays[2].nested_value_count == 2 &&
                         rbmid_prefix.markup_arrays[2].distinct_values == std::vector<std::int32_t>({60, 64}) &&
                         rbmid_prefix.markup_arrays[4].record_count == 0 &&
                         rbmid_prefix.vr_event_arrays.size() == 8 &&
                         rbmid_prefix.total_vr_event_record_count == 9 &&
                         rbmid_prefix.vr_event_arrays[0].distinct_string_count == 1 &&
                         rbmid_prefix.vr_event_arrays[1].distinct_unknown_values == std::vector<std::int32_t>({-1, 2}) &&
                         rbmid_prefix.vr_event_arrays[3].flags_union == 7 &&
                         rbmid_prefix.vr_event_arrays[5].nested_string_count == 2 &&
                         rbmid_prefix.vr_event_arrays[5].distinct_unknown_bytes == std::vector<std::uint8_t>({8}) &&
                         rbmid_prefix.vr_event_arrays[6].record_count == 2 &&
                         rbmid_prefix.vr_event_arrays[7].distinct_unknown_values == std::vector<std::int32_t>({9}) &&
                         rbmid_prefix.midi_tracks.size() == 1 &&
                         rbmid_prefix.last_track_final_tick == 400 &&
                         rbmid_prefix.total_midi_event_count == 2 &&
                         rbmid_prefix.total_midi_text_event_count == 1 &&
                         rbmid_prefix.midi_tracks[0].unknown_header_byte == 1 &&
                         rbmid_prefix.midi_tracks[0].unknown_header_value == -2 &&
                         rbmid_prefix.midi_tracks[0].first_tick == 10 &&
                         rbmid_prefix.midi_tracks[0].last_tick == 20 &&
                         rbmid_prefix.midi_tracks[0].distinct_event_kinds == std::vector<std::uint8_t>({1, 8}) &&
                         rbmid_prefix.midi_tracks[0].distinct_midi_message_types == std::vector<std::uint8_t>({9}) &&
                         rbmid_prefix.midi_tracks[0].distinct_text_types == std::vector<std::uint8_t>({3}) &&
                         rbmid_prefix.midi_tracks[0].string_pool_count == 1 &&
                         rbmid_prefix.midi_timing.final_tick == 500 &&
                         rbmid_prefix.midi_timing.measure_count == 2 &&
                         rbmid_prefix.midi_timing.unknown_words == std::vector<std::uint32_t>({1, 2, 3, 4, 5, 6}) &&
                         rbmid_prefix.midi_timing.tempo_count == 1 &&
                         rbmid_prefix.midi_timing.time_signature_count == 1 &&
                         rbmid_prefix.midi_timing.beat_count == 2 &&
                         rbmid_prefix.midi_timing.downbeat_count == 1 &&
                         rbmid_prefix.midi_timing.distinct_downbeat_values == std::vector<std::int32_t>({0, 1}) &&
                         rbmid_prefix.midi_timing.track_name_count == 1 &&
                         rbmid_prefix.midi_timing.distinct_track_name_count == 1 &&
                         rbmid_prefix.remaining_bytes == 0 &&
                         rbmid_prefix.file_end_offset == rbmid_prefix.header.file_size &&
                         rbmid_prefix_json.find("\"scope\":\"complete-rbmid-structure\"") != std::string::npos &&
                         rbmid_semantics.complete_file && rbmid_semantics.unique_track_names &&
                         rbmid_semantics.playable_track_count_matches_gem_tracks &&
                         !rbmid_semantics.final_tick_covers_global_event &&
                         rbmid_semantics.final_tick_covers_embedded_tracks &&
                         rbmid_semantics.preview_range_ordered && rbmid_semantics.vocal_range_ordered &&
                         rbmid_semantics.final_tick_minus_global_event == -700 &&
                         rbmid_semantics.final_tick_minus_embedded_track == 100 &&
                         rbmid_semantics.measure_minus_downbeat_count == 1 &&
                         rbmid_semantics_json.find("\"scope\":\"rbmid-semantic-baseline\"") != std::string::npos &&
                         rbmid_midi_correlation.eligible_rbmid_track_count == 2 &&
                         rbmid_midi_correlation.source_format == rb4pc::runtime::RBMidFormat::rb4 &&
                         rbmid_midi_correlation_json.find("\"sourceFormat\":\"RB4\"") != std::string::npos &&
                         rbmid_midi_correlation.paired_track_count == 2 &&
                         rbmid_midi_correlation.exact_track_count == 2 &&
                         rbmid_midi_correlation.exact_geometry_track_count == 2 &&
                         rbmid_midi_correlation.compared_geometry_count == 8 &&
                         rbmid_midi_correlation.instrument_tracks[0].exact_count_match &&
                         rbmid_midi_correlation.instrument_tracks[0].exact_geometry_match &&
                         rbmid_midi_correlation.instrument_tracks[0].exact_geometry_event_count == 4 &&
                         rbmid_midi_correlation.instrument_tracks[0].start_tick_mismatch_count == 0 &&
                         rbmid_midi_correlation.instrument_tracks[0].length_mismatch_count == 0 &&
                         rbmid_midi_correlation.instrument_tracks[0].length_mismatch_no_tail_count == 0 &&
                         rbmid_midi_correlation.instrument_tracks[0].length_mismatch_tailed_count == 0 &&
                         rbmid_midi_correlation.instrument_tracks[0].longest_lane_length_difference_count == 0 &&
                         rbmid_midi_correlation.instrument_tracks[0].no_tail_event_count == 4 &&
                         rbmid_midi_correlation.instrument_tracks[0].no_tail_zero_length_count == 0 &&
                         rbmid_midi_correlation.instrument_tracks[0].no_tail_midi_nonzero_length_count == 4 &&
                         rbmid_midi_correlation.instrument_tracks[0].no_tail_hopo_threshold_mismatch_count == 0 &&
                         rbmid_midi_correlation.instrument_tracks[0].no_tail_fixed_160_mismatch_count == 0 &&
                         rbmid_midi_correlation.instrument_tracks[0].hopo_event_count == 0 &&
                         rbmid_midi_correlation.instrument_tracks[0].hopo_rule_mismatch_count == 0 &&
                         rbmid_midi_correlation.instrument_tracks[0].distinct_longest_lane_length_deltas.empty() &&
                         rbmid_midi_correlation.instrument_tracks[0].lane_mismatch_count == 0 &&
                         rbmid_midi_correlation.instrument_tracks[0].rbmid_gem_counts ==
                             std::vector<std::size_t>({1, 1, 1, 1}) &&
                         rbmid_midi_correlation.instrument_tracks[0].midi_chord_counts ==
                             std::vector<std::size_t>({1, 1, 1, 1}) &&
                         rbmid_midi_correlation.instrument_tracks[1].track_name == "PART DRUMS" &&
                         rbmid_midi_correlation.instrument_tracks[1].exact_count_match &&
                         rbmid_midi_correlation.instrument_tracks[1].exact_geometry_match &&
                         rbmid_midi_correlation.instrument_tracks[1].drum_tick_group_count == 4 &&
                         rbmid_midi_correlation.instrument_tracks[1].drum_tick_group_content_mismatch_count == 0 &&
                         rbmid_midi_correlation.instrument_tracks[1].drum_cymbal_rule_mismatch_count == 0 &&
                         rbmid_midi_correlation.eligible_vocal_track_count == 1 &&
                         rbmid_midi_correlation.paired_vocal_track_count == 1 &&
                         rbmid_midi_correlation.unpaired_vocal_track_count == 0 &&
                         rbmid_midi_correlation.exact_vocal_track_count == 1 &&
                         rbmid_midi_correlation.vocal_tracks.size() == 1 &&
                         rbmid_midi_correlation.vocal_tracks[0].exact_count_match &&
                         rbmid_midi_correlation.vocal_tracks[0].exact_geometry_match &&
                         rbmid_midi_correlation.vocal_tracks[0].unordered_exact_tuple_match_count == 2 &&
                         rbmid_midi_correlation.vocal_tracks[0].unmatched_portamento_count == 1 &&
                         rbmid_midi_correlation.vocal_tracks[0].authored_vocal_note_count == 2 &&
                         rbmid_midi_correlation.vocal_tracks[0].authored_portamento_count == 1 &&
                         rbmid_midi_correlation.vocal_tracks[0].authored_unpitched_count == 1 &&
                         rbmid_midi_correlation.vocal_tracks[0].authored_hidden_lyric_count == 1 &&
                         rbmid_midi_correlation.vocal_tracks[0].predicted_dollar_marker_count == 1 &&
                         rbmid_midi_correlation.vocal_tracks[0].hidden_lyric_dollar_rule_mismatch_count == 0 &&
                         rbmid_midi_correlation.vocal_tracks[0].missing_source_lyric_count == 0 &&
                         rbmid_midi_correlation.vocal_tracks[0].authored_portamento_marker_mismatch_count == 0 &&
                         rbmid_midi_correlation.vocal_tracks[0].unpitched_marker_rule_mismatch_count == 0 &&
                         rbmid_midi_correlation.vocal_tracks[0].generous_unpitched_marker_rule_mismatch_count == 0 &&
                         rbmid_midi_correlation.vocal_tracks[0].authored_last_note_count == 2 &&
                         rbmid_midi_correlation.vocal_tracks[0].predicted_last_note_count == 2 &&
                         rbmid_midi_correlation.vocal_tracks[0].last_note_rule_mismatch_count == 0 &&
                         rbmid_midi_rbvr_correlation.source_format == rb4pc::runtime::RBMidFormat::rbvr &&
                         rbmid_midi_rbvr_correlation.vocal_tracks[0].predicted_last_note_count == 1 &&
                         rbmid_midi_rbvr_correlation.vocal_tracks[0].last_note_rule_mismatch_count == 0 &&
                         rb4_duration_correlation.instrument_tracks.size() == 1 &&
                         rb4_duration_correlation.instrument_tracks[0].exact_geometry_match &&
                         rb4_duration_correlation.instrument_tracks[0].rb4_highest_lane_length_mismatch_count == 0 &&
                         rb4_duration_correlation.instrument_tracks[0].rb4_duplicate_lane_event_count == 1 &&
                         rbvr_duration_correlation.instrument_tracks.size() == 1 &&
                         rbvr_duration_correlation.instrument_tracks[0].exact_geometry_match &&
                         lyric_prefix.track_count == 3 && lyric_prefix.lyric_count == 1 &&
                         lyric_prefix.bytes == expected_lyric_prefix &&
                         drum_fill_prefix.track_count == 4 &&
                         drum_fill_prefix.drum_lane_marker_count == 4 &&
                         drum_fill_prefix.drum_fill_count == 4 &&
                         drum_fill_prefix.big_rock_ending_count == 3 &&
                         drum_fill_prefix.bytes == expected_drum_fill_prefix &&
                         animation_prefix.bytes == expected_animation_prefix &&
                         pro_marker_prefix.pro_marker_count == 9 &&
                         pro_marker_prefix.bytes == expected_pro_marker_prefix &&
                         lane_marker_prefix.lane_marker_count == 2 &&
                         lane_marker_prefix.bytes == expected_lane_marker_prefix &&
                         trill_marker_prefix.trill_marker_count == 2 &&
                         trill_marker_prefix.bytes == expected_trill_marker_prefix &&
                         drum_mix_prefix.drum_mix_event_count == 5 &&
                         drum_mix_prefix.bytes == expected_drum_mix_prefix &&
                         gem_track_prefix.gem_count == 9 &&
                         gem_track_prefix.bytes.size() == drum_mix_prefix.bytes.size() + 362 &&
                         std::equal(drum_mix_prefix.bytes.begin(), drum_mix_prefix.bytes.end(),
                                    gem_track_prefix.bytes.begin()) &&
                         gem_track_prefix.bytes == gem_track_prefix_again.bytes &&
                         section_prefix.section_count == 16 &&
                         section_prefix.bytes == expected_section_prefix &&
                         section_prefix.bytes == section_prefix_again.bytes &&
                         vocal_prefix.vocal_track_count == 1 &&
                         vocal_prefix.vocal_phrase_count == 3 &&
                         vocal_prefix.vocal_note_count == 1 &&
                         vocal_prefix.vocal_percussion_count == 1 &&
                         vocal_prefix.vocal_freestyle_count == 2 &&
                         std::equal(vocal_section_prefix.bytes.begin(), vocal_section_prefix.bytes.end(),
                                    vocal_prefix.bytes.begin()) &&
                         vocal_prefix.bytes == vocal_prefix_again.bytes &&
                         global_prefix.bytes.size() == vocal_prefix.bytes.size() + 57 &&
                         std::equal(vocal_prefix.bytes.begin(), vocal_prefix.bytes.end(),
                                    global_prefix.bytes.begin()) &&
                         global_prefix.bytes == global_prefix_again.bytes &&
                         map_prefix.hand_map_event_count == 1 &&
                         map_prefix.left_hand_position_count == 1 &&
                         map_prefix.strum_map_event_count == 1 &&
                         map_prefix.bytes.size() == map_global_prefix.bytes.size() + 89 &&
                         std::equal(map_global_prefix.bytes.begin(), map_global_prefix.bytes.end(),
                                    map_prefix.bytes.begin()) &&
                         map_prefix.bytes == map_prefix_again.bytes &&
                         markup_prefix.markup_record_count == 5 &&
                         markup_prefix.markup_pitch_count == 3 &&
                         markup_prefix.bytes.size() == markup_map_prefix.bytes.size() + 96 &&
                         std::equal(markup_map_prefix.bytes.begin(), markup_map_prefix.bytes.end(),
                                    markup_prefix.bytes.begin()) &&
                         markup_prefix.bytes == markup_prefix_again.bytes &&
                         embedded_prefix.embedded_midi_track_count == 6 &&
                         embedded_prefix.embedded_midi_event_count == 2 &&
                         embedded_prefix.embedded_midi_string_count == 1 &&
                         embedded_prefix.bytes.size() == embedded_markup_prefix.bytes.size() + 111 &&
                         std::equal(embedded_markup_prefix.bytes.begin(), embedded_markup_prefix.bytes.end(),
                                    embedded_prefix.bytes.begin()) &&
                         embedded_prefix.bytes == embedded_prefix_again.bytes &&
                         native_rbmid.midi_tempo_count == 1 &&
                         native_rbmid.midi_time_signature_count == 1 &&
                         native_rbmid.midi_beat_count == 1 &&
                         native_rbmid.bytes.size() == native_embedded_prefix.bytes.size() + 189 &&
                         std::equal(native_embedded_prefix.bytes.begin(), native_embedded_prefix.bytes.end(),
                                    native_rbmid.bytes.begin()) &&
                         native_rbmid.bytes == native_rbmid_again.bytes &&
                         native_rbvr_rbmid.bytes.size() == native_rbmid.bytes.size() + 40 &&
                         native_rbvr_rbmid.bytes == native_rbvr_rbmid_again.bytes &&
                         forge_rbsong_bytes == forge_rbsong_bytes_again &&
                         forge_rbsong_write.bytes == forge_rbsong_bytes.size() &&
                         forge_rbsong_write.intensity_track_count == 4 &&
                         forge_rbsong_write.venue_track_count == 22 &&
                         forge_rbsong_write.key_count == 19 &&
                         forge_rbsong_parsed.header.resource_version == 14 &&
                         forge_rbsong_parsed.header.entity_version == 20 &&
                         rb4pc::inspector::serialize_native_rbsong_tree(forge_rbsong_parsed) == forge_rbsong_bytes &&
                         forge_rbsong_overwrite_rejected &&                         native_rbvr_structure.header.format == rb4pc::runtime::RBMidFormat::rbvr &&
                         native_rbvr_structure.global_fields.rbvr_tick == 0 &&
                         native_rbvr_structure.global_fields.vocal_range_count == 1 &&
                         native_rbvr_structure.vr_event_arrays.size() == 8 &&
                         native_rbvr_structure.total_vr_event_record_count == 0 &&
                         native_rbvr_structure.remaining_bytes == 0 &&
                         native_rbvr_structure.file_end_offset == native_rbvr_rbmid.bytes.size() &&
                         boundary_measures.size() == 106 && boundary_measures.back() == 202560 &&
                         rb4pc::runtime::forge_midi_tick_to_seconds(drum_mix_prefix_midi, 480) == 0.5 &&
                         rbmid_midi_correlation.vocal_tracks[0].distinct_authored_unknown_bytes ==
                             std::vector<std::uint8_t>({1}) &&
                         rbmid_midi_correlation.vocal_tracks[0].rbmid_percussion_tick_count == 1 &&
                         rbmid_midi_correlation.vocal_tracks[0].midi_note_96_count == 1 &&
                         rbmid_midi_correlation.vocal_tracks[0].midi_note_97_count == 0 &&
                         rbmid_midi_correlation.vocal_tracks[0].percussion_tick_note_96_match_count == 1 &&
                         rbmid_midi_correlation.vocal_tracks[0].percussion_tick_note_97_match_count == 0 &&
                         rbmid_midi_correlation.vocal_tracks[0].portamento_endpoint_pair_count == 1 &&
                         rbmid_midi_correlation.vocal_tracks[0].source_plus_predicted_pair_count == 1 &&
                         rbmid_midi_correlation.vocal_tracks[0].source_plus_false_positive_count == 0 &&
                         rbmid_midi_correlation.vocal_tracks[0].portamento_without_source_plus_lyric_count == 0 &&
                         rbmid_midi_correlation_json.find("\"scope\":\"rbmid-midi-correlation\"") != std::string::npos,
                     "RBMID structural-prefix parse mismatch");
    passed &= expect(imported_five_fret.track_name == "Test" && imported_five_fret.chart.chords.size() == 1 &&
                         imported_five_fret.chart.chords[0].start_seconds == 0.0 &&
                         imported_five_fret.chart.chords[0].end_seconds == 0.5,
                     "five-fret MIDI import mismatch");
    passed &= expect(synthetic_audio_audit_json.find("\"nativeAudioReady\": true") != std::string::npos &&
                         synthetic_audio_audit_json.find("\"exactDeclaredFrameCount\": true") != std::string::npos,
                     "native audio audit JSON mismatch");
    passed &= expect(mogg_header.version == 10 && mogg_header.ogg_offset == 12 && mogg_header.embedded_ogg &&
                         read_file(ogg_path).size() == synthetic_mogg.size() - 12 &&
                         vorbis_info.channels == 2 && vorbis_info.sample_rate == 48'000 &&
                         vorbis_info.page_count == 1 && vorbis_info.final_granule == 48'000 &&
                         vorbis_info.duration_seconds == 1.0 && incomplete_vorbis_rejected,
                     "MOGG embedded-Ogg extraction mismatch");
    passed &= expect(mogg_mix.stems.size() == 1 && mogg_mix.stems[0].name == "drum" &&
                         mogg_mix.stems[0].channels == std::vector<std::uint32_t>({0, 1}) &&
                         stereo_mix.first_frame == 100 && stereo_mix.sample_rate == 48'000 &&
                         stereo_mix.frame_count() == 1 && stereo_mix.samples[0] == 0.25F &&
                         stereo_mix.samples[1] == -0.5F && stereo_mix.clipped_samples == 0 &&
                         pcm16_mix == std::vector<std::int16_t>({8192, -16384}) &&
                         muted_mix.peak_amplitude == 0.0F &&
                         reduced_guitar_mix.samples[0] == 0.0625F &&
                         reduced_guitar_mix.samples[1] == -0.125F,
                     "MOGG metadata stereo-mix mismatch");
    passed &= expect(resolved_song.midi.filename() == "notes.mid" &&
                         resolved_song.mogg.filename() == "example.mogg" &&
                         resolved_song.mix_metadata.filename() == "example.mogg.dta" &&
                         resolved_song.integrity_verified && tampered_song_rejected,
                     "conventional song-directory resolution mismatch");
    {
        using namespace rb4pc::runtime;
        MidiFileSummary midi;
        midi.header.division = 480;
        auto& vocals = midi.tracks.emplace_back();
        vocals.name = "PART VOCALS";
        vocals.notes.push_back({0, 105, 100, 0, 1920});
        const std::array lyrics{"We", "can", "sing", "now"};
        for (unsigned i = 0; i < lyrics.size(); ++i) {
            vocals.notes.push_back({0, static_cast<std::uint8_t>(60 + 2 * i), 100, 480 * i, 480 * (i + 1)});
            vocals.text_events.push_back({480 * i, 5, lyrics[i]});
        }
        const auto chart = build_vocal_chart(midi);
        const auto slice = slice_vocal_chart(chart, 0.25, 1.25);
        passed &= expect(slice.phrases.size() == 1 && slice.phrases[0].end == 1 &&
                         slice.notes.size() == 3 && slice.notes.front().start == 0 &&
                         slice.notes.front().end == 0.25 && slice.notes.back().end == 1,
                         "Vocal practice did not clip and rebase overlapping lyric notes");
        passed &= expect(chart.phrases.size() == 1 && chart.notes.size() == 4 &&
                         chart.notes[3].lyric == "now" && chart.phrases[0].end == 2,
                         "Vocal phrase timing or lyrics from PART VOCALS did not match");
        for (const int variant : {0, 3, -1}) {
            VocalSession session(chart);
            for (const auto& note : chart.notes) {
                constexpr unsigned sample_rate = 16000;
                std::array<float, 800> samples{};
                if (variant >= 0) {
                    const auto hz = 440.0 * std::exp2((static_cast<int>(note.pitch) + variant - 69) / 12.0);
                    for (std::size_t frame = 0; frame < samples.size(); ++frame)
                        samples[frame] = static_cast<float>(0.4 * std::sin(2 * std::numbers::pi * hz * frame / sample_rate));
                }
                const auto measured = detect_vocal_pitch(samples, sample_rate);
                passed &= expect(variant < 0 ? !measured :
                                 measured && std::abs(*measured - note.pitch - variant) < 0.03,
                                 "Synthetic vocal pitch measurement did not match");
                for (int hop = 0; hop < 10; ++hop)
                    session.sample(note.start + hop * 0.05, note.start + (hop + 1) * 0.05, measured);
            }
            const auto expected_hits = variant == 0 ? 4U : 0U;
            passed &= expect(session.hits() == expected_hits && session.score() == expected_hits * 100,
                             "Vocal phrase score did not distinguish correct pitch, detuned audio, and silence");
        }
    }

    {
        using namespace rb4pc::runtime;
        const MoggMixMetadata separated{{{"guitar", {0}}, {"bass", {1}}, {"drum", {2}}, {"vocals", {3}}},
                                         {-1, -1, 1, 1}, {0, 0, 0, 0}};
        const VorbisPcmBlock signal{0, 4, 48000, {0.1F, 0.4F, 0.2F, 0.3F}};
        MoggMixConfig gain;
        apply_live_stem_gains(gain, {1, 0.25F, 1, 1});
        const auto mixed = mix_mogg_to_stereo(signal, separated, gain);
        passed &= expect(std::abs(mixed.samples[0] - 0.2F) < 0.0001F &&
                         std::abs(mixed.samples[1] - 0.5F) < 0.0001F &&
                         gain.stem_levels["guitar"] == 1 && gain.stem_levels["drum"] == 1 &&
                         gain.stem_levels["vocals"] == 1,
                         "Live bass attenuation changed an unrelated stem");
        MidiTrackSummary pro;
        pro.name = "PART DRUMS";
        pro.notes = {{0, 110, 100, 50, 150}, {0, 98, 100, 100, 110}, {0, 98, 100, 150, 160}};
        const auto chart = build_five_fret_chart(pro, ChartDifficulty::expert);
        passed &= expect(chart.chords.size() == 2 && chart.chords[0].cymbal_mask == 0 &&
                         chart.chords[1].cymbal_mask == 4,
                         "Drum marker did not distinguish tom and cymbal at its half-open boundary");
        TimedFiveFretChart timed;
        timed.chords = {{0, 0, 1, 1, 4, false, {}, 4}};
        FiveFretGameplay drums(std::move(timed));
        const auto wrong = drums.hit_drum_pads(4, 0.98, 0);
        const auto correct = drums.hit_drum_pads(4, 1, 4);
        passed &= expect(!wrong && correct && drums.hit_count() == 1,
                         "Drum cymbal accepted a tom strike");
    }

    {
        using namespace rb4pc::runtime;
        VocalChart chart;
        chart.notes = {{0, .2, 60, {}}, {.3, .5, 62, {}}, {.5, .7, 64, {}, 0, true}};
        chart.phrases = {{0, .7}};
        VocalSession phrase(chart);
        constexpr unsigned rate = 16000;
        std::array<float, 800> audio{};
        for (unsigned block = 0; block < 4; ++block) {
            const auto pitch = 60.0 + (block % 2 ? 0.3 : -0.3);
            const auto hz = 440.0 * std::exp2((pitch - 69) / 12.0);
            for (std::size_t i = 0; i < audio.size(); ++i)
                audio[i] = static_cast<float>(0.4 * std::sin(2 * std::numbers::pi * hz * i / rate));
            const auto capture = analyze_vocal_capture(audio, rate);
            phrase.sample(.05 * block, .05 * (block + 1), capture.pitch, capture.voiced);
        }
        phrase.sample(.3, .4, 62.0);
        audio.fill(0);
        const auto silence = analyze_vocal_capture(audio, rate);
        phrase.sample(.4, .5, silence.pitch, silence.voiced);
        std::uint32_t seed = 11;
        for (auto& sample : audio) {
            seed = seed * 1664525U + 1013904223U;
            sample = (static_cast<int>((seed >> 24) & 0xff) - 128) / 256.0F;
        }
        const auto spoken = analyze_vocal_capture(audio, rate);
        phrase.sample(.5, .7, spoken.pitch, spoken.voiced);
        const auto evaluation = phrase.phrase_result(0);
        passed &= expect(!silence.voiced && !silence.pitch && spoken.voiced && !spoken.pitch &&
                         evaluation.hits == 2 && evaluation.notes == 3 &&
                         std::abs(evaluation.accuracy - 5.0 / 6.0) < 1e-8,
                         "Phrase feedback did not distinguish partial pitch, vibrato, silence and speech-like activity");
    }

    {
        using namespace rb4pc::runtime;
        MidiFileSummary midi;
        midi.header.division = 480;
        auto& track = midi.tracks.emplace_back();
        track.name = "PART VOCALS";
        track.notes = {{0, 105, 100, 0, 960}, {0, 60, 100, 0, 240}, {0, 62, 100, 240, 480},
                       {0, 67, 100, 480, 720}, {0, 64, 100, 720, 960}};
        track.text_events = {{0, 5, "sing-"}, {240, 5, "ing"}, {480, 5, "+"}, {720, 5, "now#"}};
        const auto chart = build_vocal_chart(midi);
        VocalSession ascending(chart), fixed(chart);
        for (auto* session : {&ascending, &fixed}) {
            session->sample(0, .25, 60);
            session->sample(.25, .5, 62);
            for (unsigned i = 0; i < 10; ++i) {
                const auto start = .5 + i * .025;
                session->sample(start, start + .025,
                    session == &ascending ? chart.notes[2].target_at(start + .0125) : 67.0);
            }
            session->sample(.75, 1, std::nullopt, true);
        }
        VocalSession simulated(chart);
        for (const auto& note : chart.notes) {
            const auto pitch = detect_simulated_vocal_pitch(note.pitch);
            const auto capture = simulated_vocal_capture(note, note.start, note.end, pitch);
            simulated.sample(note.start, note.end, capture.pitch, capture.voiced);
        }
        passed &= expect(simulated.hits() == 4, "Simulated band must hit slides and spoken vocals");
        const auto slice = slice_vocal_chart(chart, .55, .70);
        passed &= expect(vocal_phrase_lyrics(chart, chart.phrases.front()) == "singing now" &&
                         ascending.hits() == 4 && fixed.hits() == 3 &&
                         std::abs(slice.notes.front().target_at(0) - 63.0) < 1e-8 &&
                         std::abs(slice.notes.front().target_at(.15) - 66.0) < 1e-8,
                         "Connected lyric, sliding pitch or spoken note did not follow the authored MIDI");
    }

    {
        using namespace rb4pc::runtime;
        VocalChart chart;
        chart.notes = {{0, .2, 60, {}}, {.2, .4, 60, {}}, {.4, .6, 60, {}}, {.6, .8, 60, {}}};
        chart.phrases = {{0, .8}};
        VocalSession vocal(chart);
        vocal.sample(0, .2, 60.0);
        vocal.sample(.2, .4, 60.8);
        vocal.sample(.4, .6, 59.2);
        vocal.sample(.6, .8, std::nullopt);
        const auto phrase = vocal.phrase_result(0);
        passed &= expect(phrase.notes == 4 && phrase.hits == 1 &&
                         vocal.feedback(0) == VocalNoteFeedback::hit &&
                         vocal.feedback(1) == VocalNoteFeedback::high &&
                         vocal.feedback(2) == VocalNoteFeedback::low &&
                         vocal.feedback(3) == VocalNoteFeedback::undetected,
                         "Vocal practice phrase feedback failed to distinguish the three miss types");
    }

    {
        using namespace rb4pc::runtime;
        MidiFileSummary midi;
        midi.header.division = 480;
        constexpr std::array names{"PART VOCALS", "HARM1", "HARM2", "HARM3"};
        constexpr std::array pitches{60U, 64U, 67U, 72U};
        for (std::size_t i = 0; i < names.size(); ++i) {
            auto& track = midi.tracks.emplace_back();
            track.name = names[i];
            if (i == 0) track.notes.push_back({0, 105, 100, 0, 480});
            track.notes.push_back({0, static_cast<std::uint8_t>(pitches[i]), 100, 0, 480});
            track.text_events.push_back({0, 5, names[i]});
        }
        for (std::size_t source = 0; source < pitches.size(); ++source) {
            std::array<float, 800> waveform{};
            const auto hz = 440.0 * std::exp2((static_cast<double>(pitches[source]) - 69.0) / 12.0);
            for (std::size_t i = 0; i < waveform.size(); ++i)
                waveform[i] = static_cast<float>(0.4 * std::sin(2 * std::numbers::pi * hz * i / 16000));
            const auto measured = detect_vocal_pitch(waveform, 16000);
            for (std::size_t target = 0; target < pitches.size(); ++target) {
                const auto chart = build_vocal_chart(midi, static_cast<VocalPart>(target));
                VocalSession session(chart);
                session.sample(0, .5, measured);
                passed &= expect(chart.phrases.size() == 1 && chart.phrases.front().end == .5 &&
                                 session.hits() == (source == target ? 1U : 0U),
                                 "Selected vocal harmony accepted an overlapping different pitch");
            }
        }
    }

    passed &= expect(artist_match && no_match && selection_preserved, "Catalog search or selection preservation failed");
    passed &= expect(tampered_song_rejected && song_library.entries.size() == 2 &&
                         song_library.valid_entries == 1 &&
                         song_library.entries[0].short_name == "example" &&
                         song_library.entries[0].valid &&
                         song_library.entries[1].short_name == "tampered" &&
                         !song_library.entries[1].valid && !song_library.entries[1].error.empty() &&
                         song_browser.valid_count() == 1 &&
                         song_browser.selected().short_name == "example" &&
                         song_browser_framebuffer.pixels().size() == 640U * 360U &&
                         rb4pc::runtime::measure_text("RB4PC", 2).width == 58 &&
                         rendered_text_pixels > 0 &&
                         std::count(empty_song_framebuffer.pixels().begin(),
                                    empty_song_framebuffer.pixels().end(), 0xffffc1c6U) > 0,
                     "song-library integrity scan mismatch");
    passed &= expect(easy_five_fret.chords.size() == 1 && easy_five_fret.chords[0].start_tick == 0 &&
                         easy_five_fret.chords[0].end_tick == 480 && easy_five_fret.chords[0].lane_mask == 1,
                     "five-fret chart mapping mismatch");
    passed &= expect(expert_five_fret.chords.size() == 2 && expert_five_fret.chords[0].start_tick == 120 &&
                         expert_five_fret.chords[0].end_tick == 360 && expert_five_fret.chords[0].lane_mask == 5 &&
                         expert_five_fret.chords[1].lane_mask == 16,
                     "five-fret chord grouping mismatch");
    rb4pc::runtime::MidiFileSummary changing_tempo;
    changing_tempo.header.division = 480;
    changing_tempo.tempo_changes = {{480, 1'000'000}};
    passed &= expect(rb4pc::runtime::midi_tick_to_seconds(changing_tempo, 960) == 1.5,
                     "MIDI changing-tempo timeline mismatch");
    const auto timed_five_fret = rb4pc::runtime::time_five_fret_chart(changing_tempo, expert_five_fret);
    const auto visible_chords = rb4pc::runtime::visible_five_fret_chords(timed_five_fret, 0.5, 0.13, 0.25);
    passed &= expect(timed_five_fret.chords.size() == 2 && timed_five_fret.chords[0].start_seconds == 0.125 &&
                         timed_five_fret.chords[0].end_seconds == 0.375 &&
                         timed_five_fret.chords[1].start_seconds == 0.5 &&
                         timed_five_fret.chords[1].end_seconds == 0.75 &&
                         visible_chords.size() == 2 && visible_chords[0] == 0 && visible_chords[1] == 1,
                     "timed five-fret chart window mismatch");
    rb4pc::runtime::FiveFretGameplay five_fret_gameplay(timed_five_fret);
    five_fret_gameplay.update(0.3);
    const auto chord_hit = five_fret_gameplay.strum(16, 0.52);
    passed &= expect(chord_hit && chord_hit->chord_index == 1 &&
                         chord_hit->timing.judgement == rb4pc::runtime::Judgement::perfect &&
                         five_fret_gameplay.hit_count() == 1 && five_fret_gameplay.miss_count() == 1 &&
                         five_fret_gameplay.score() == 100 && five_fret_gameplay.finished() &&
                         five_fret_gameplay.states()[0] == rb4pc::runtime::ChordState::missed &&
                         five_fret_gameplay.states()[1] == rb4pc::runtime::ChordState::hit,
                     "five-fret gameplay lifecycle mismatch");
    rb4pc::runtime::SoftwareFramebuffer highway_framebuffer(320, 200);
    const auto highway_stats = rb4pc::runtime::render_note_highway(
        highway_framebuffer, timed_five_fret, {0.5, 0.13, 0.25});
    passed &= expect(highway_stats.visible_chords == 2 && highway_stats.rendered_gems == 3 &&
                         highway_stats.rendered_sustains == 3 &&
                         highway_framebuffer.pixels().size() == 320U * 200U,
                     "note-highway rendering mismatch");
    rb4pc::runtime::SoftwareFramebuffer controller_icons(416, 64);
    controller_icons.clear(0);
    const std::array prompts{
        rb4pc::runtime::ControllerPrompt::a, rb4pc::runtime::ControllerPrompt::b,
        rb4pc::runtime::ControllerPrompt::x, rb4pc::runtime::ControllerPrompt::y,
        rb4pc::runtime::ControllerPrompt::dpad, rb4pc::runtime::ControllerPrompt::left_bumper,
        rb4pc::runtime::ControllerPrompt::right_bumper, rb4pc::runtime::ControllerPrompt::left_trigger,
        rb4pc::runtime::ControllerPrompt::right_trigger, rb4pc::runtime::ControllerPrompt::left_stick,
        rb4pc::runtime::ControllerPrompt::right_stick, rb4pc::runtime::ControllerPrompt::menu,
        rb4pc::runtime::ControllerPrompt::view};
    for (std::size_t index = 0; index < prompts.size(); ++index)
        rb4pc::runtime::render_controller_icon(
            controller_icons, prompts[index], {static_cast<std::uint32_t>(index * 32), 0, 30, 30});
    const auto green_pixels = std::count(controller_icons.pixels().begin(), controller_icons.pixels().end(), 0xff3aa655U);
    const auto red_pixels = std::count(controller_icons.pixels().begin(), controller_icons.pixels().end(), 0xffd64a45U);
    const auto blue_pixels = std::count(controller_icons.pixels().begin(), controller_icons.pixels().end(), 0xff318ac7U);
    const auto yellow_pixels = std::count(controller_icons.pixels().begin(), controller_icons.pixels().end(), 0xffe2b93bU);
    passed &= expect(rb4pc::runtime::default_controller_icon_theme() == rb4pc::runtime::ControllerIconTheme::xbox &&
                         rb4pc::runtime::controller_prompt_for_action(rb4pc::runtime::ControllerAction::confirm) ==
                             rb4pc::runtime::ControllerPrompt::a &&
                         rb4pc::runtime::controller_prompt_for_action(rb4pc::runtime::ControllerAction::cancel) ==
                             rb4pc::runtime::ControllerPrompt::b &&
                         green_pixels > 0 && red_pixels > 0 && blue_pixels > 0 && yellow_pixels > 0,
                     "default Xbox controller-icon rendering mismatch");
    rb4pc::runtime::FiveFretInputMapper input_mapper;
    rb4pc::runtime::ControllerState mapped_controller;
    mapped_controller.connected = true; mapped_controller.buttons = 0x1000 | 0x2000 | 0x0001;
    const auto first_input = input_mapper.sample(mapped_controller);
    const auto held_input = input_mapper.sample(mapped_controller);
    mapped_controller.buttons = 0;
    (void)input_mapper.sample(mapped_controller);
    mapped_controller.buttons = 0x0200 | 0x0002 | 0x0010;
    const auto next_input = input_mapper.sample(mapped_controller);
    auto no_pause_profile = rb4pc::runtime::default_xinput_five_fret_profile();
    no_pause_profile.pause_button = 0;
    rb4pc::runtime::FiveFretInputMapper no_pause_mapper(no_pause_profile);
    rb4pc::runtime::ControllerState menu_only_controller;
    menu_only_controller.connected = true;
    menu_only_controller.buttons = 0x0010;
    const auto no_pause_input = no_pause_mapper.sample(menu_only_controller);
    std::vector<rb4pc::runtime::ControllerState> selection_states(4);
    for (std::uint32_t index = 0; index < selection_states.size(); ++index)
        selection_states[index].index = index;
    selection_states[1].connected = true;
    selection_states[3].connected = true;
    const auto first_connected = rb4pc::runtime::select_connected_controller(selection_states);
    const auto preferred_connected = rb4pc::runtime::select_connected_controller(selection_states, 3);
    const auto disconnected_fallback = rb4pc::runtime::select_connected_controller(selection_states, 2);
    passed &= expect(first_input.connected && first_input.lane_mask == 3 && first_input.strum_pressed &&
                         !first_input.pause_pressed && held_input.lane_mask == 3 && !held_input.strum_pressed &&
                         next_input.lane_mask == 16 && next_input.strum_pressed && next_input.pause_pressed &&
                         !no_pause_input.pause_pressed && first_connected && first_connected->index == 1 &&
                         preferred_connected && preferred_connected->index == 3 &&
                         disconnected_fallback && disconnected_fallback->index == 1,
                     "five-fret input mapping mismatch");
    constexpr rb4pc::runtime::GameInputIdentity stratocaster{0x0738, 0x4161};
    constexpr std::array<std::uint8_t, 10> guitar_report{0, 2, 0, 0, 0, 1, 16, 0, 0, 0};
    const auto guitar_input = rb4pc::runtime::decode_stratocaster_gip(stratocaster, 0x20, guitar_report);
    passed &= expect(guitar_input && guitar_input->connected && guitar_input->buttons == 0x1202 &&
                         !rb4pc::runtime::decode_stratocaster_gip({0x0738, 0x4262}, 0x20, guitar_report) &&
                         !rb4pc::runtime::decode_stratocaster_gip(stratocaster, 0x21, guitar_report) &&
                         !rb4pc::runtime::decode_stratocaster_gip(stratocaster, 0x20,
                             std::span<const std::uint8_t>{guitar_report}.first(9)),
                     "Stratocaster GIP report decoding mismatch");
    constexpr std::array<std::uint16_t, 5> solo_buttons{0x1000, 0x2000, 0x8000, 0x4000, 0x0200};
    std::array<std::uint8_t, 10> controls_report{};
    for (const auto [whammy, tilt] : std::array{
             std::pair<std::uint8_t, std::uint8_t>{0, 255},
             std::pair<std::uint8_t, std::uint8_t>{128, 208},
             std::pair<std::uint8_t, std::uint8_t>{255, 0}}) {
        controls_report[2] = tilt;
        controls_report[3] = whammy;
        const auto controls = rb4pc::runtime::decode_stratocaster_gip(stratocaster, 0x20, controls_report);
        passed &= expect(controls && controls->stratocaster &&
                             controls->stratocaster->whammy == whammy &&
                             controls->stratocaster->tilt == tilt && controls->buttons == 0,
                         "Stratocaster whammy or tilt decoding mismatch");
    }
    for (std::size_t lane = 0; lane < solo_buttons.size(); ++lane) {
        controls_report[6] = static_cast<std::uint8_t>(1U << lane);
        const auto solo = rb4pc::runtime::decode_stratocaster_gip(stratocaster, 0x20, controls_report);
        passed &= expect(solo && solo->stratocaster && solo->stratocaster->upper_frets == 0 &&
                             solo->stratocaster->solo_frets == (1U << lane) &&
                             solo->buttons == solo_buttons[lane],
                         "Stratocaster solo fret decoding mismatch");
    }
    controls_report[5] = 0xe1;
    controls_report[6] = 0xf0;
    const auto mixed_frets = rb4pc::runtime::decode_stratocaster_gip(stratocaster, 0x20, controls_report);
    passed &= expect(mixed_frets && mixed_frets->stratocaster &&
                         mixed_frets->stratocaster->upper_frets == 1 &&
                         mixed_frets->stratocaster->solo_frets == 16 && mixed_frets->buttons == 0x1200,
                     "Stratocaster mixed upper and solo fret decoding mismatch");
    rb4pc::runtime::TimedFiveFretChart overdrive_chart;
    overdrive_chart.chords = {{0, 0, 1, 1, 1}, {0, 0, 2, 2, 1},
                              {0, 0, 3, 3, 1}, {0, 0, 4, 4, 1}};
    overdrive_chart.overdrive_phrases = {{0, 1}, {1, 2}, {2, 3}};
    for (int beat = 0; beat <= 20; ++beat) overdrive_chart.quarter_note_times.push_back(beat);
    rb4pc::runtime::FiveFretSession overdrive_session(std::move(overdrive_chart));
    rb4pc::runtime::ControllerState od_controller;
    od_controller.connected = true;
    od_controller.stratocaster.emplace();
    {
        using namespace rb4pc::runtime;
        TimedFiveFretChart chart;
        chart.chords = {{0, 0, 1, 1, 3}, {0, 0, 1.3, 1.3, 4}, {0, 0, 1.6, 1.6, 4}};
        FiveFretSession drums(std::move(chart), default_xinput_five_fret_profile(), false, true);
        ControllerState pads;
        pads.connected = true;
        pads.buttons = 0x1000; // Kick using the first keyboard lane.
        const auto partial = drums.step_to(0.99, pads);
        pads.buttons |= 0x2000;
        const auto chord = drums.step_to(1.01, pads);
        pads.buttons = 0x8000;
        const auto first_yellow = drums.step_to(1.3, pads);
        const auto still_held = drums.step_to(1.6, pads);
        pads.buttons = 0;
        (void)drums.step_to(1.61, pads);
        pads.buttons = 0x8000;
        const auto retrigger = drums.step_to(1.62, pads);
        passed &= expect(!partial.hit && chord.hit && first_yellow.hit && !still_held.hit && retrigger.hit &&
                         drums.gameplay().hit_count() == 3,
                         "Drum pad edges did not combine kicks or distinguish held pads from new strikes");
    }

    (void)overdrive_session.step_to(1.2, od_controller);
    passed &= expect(overdrive_session.overdrive().energy == 0, "missed Overdrive phrase earned energy");
    od_controller.buttons = 0x1001;
    (void)overdrive_session.step_to(2, od_controller);
    passed &= expect(overdrive_session.overdrive().energy == 0.25, "Overdrive phrase energy mismatch");
    od_controller.buttons = 0;
    od_controller.stratocaster->tilt = 240;
    (void)overdrive_session.step_to(2.1, od_controller);
    (void)overdrive_session.step_to(2.2, od_controller);
    passed &= expect(overdrive_session.overdrive().denied_activations == 1 &&
                         !overdrive_session.overdrive().active,
                     "Overdrive activated below half or repeated during held tilt");
    od_controller.stratocaster->tilt = 0;
    (void)overdrive_session.step_to(2.5, od_controller);
    od_controller.buttons = 0x1001;
    (void)overdrive_session.step_to(3, od_controller);
    od_controller.buttons = 0;
    od_controller.stratocaster->tilt = 240;
    (void)overdrive_session.step_to(3.25, od_controller);
    od_controller.buttons = 0x1001;
    (void)overdrive_session.step_to(4, od_controller);
    passed &= expect(overdrive_session.overdrive().activations == 1 &&
                         overdrive_session.overdrive().bonus_score == 100 &&
                         overdrive_session.overdrive().energy < 0.5,
                     "Overdrive activation, bonus, or beat drain mismatch");
    (void)overdrive_session.step_to(20, od_controller);
    passed &= expect(!overdrive_session.overdrive().active &&
                         overdrive_session.overdrive().energy == 0,
                     "Overdrive stayed active after energy was depleted");
    rb4pc::runtime::TimedFiveFretChart whammy_chart;
    whammy_chart.chords = {{0, 0, 1, 2, 1}, {0, 0, 3, 5, 1},
                           {0, 0, 7, 8, 1}, {0, 0, 9, 40, 1}};
    whammy_chart.overdrive_phrases = {{1, 2}, {2, 3}, {3, 4}};
    for (int beat = 0; beat <= 40; ++beat) whammy_chart.quarter_note_times.push_back(beat);
    rb4pc::runtime::FiveFretSession whammy_session(std::move(whammy_chart));
    rb4pc::runtime::ControllerState whammy_controller;
    whammy_controller.connected = true;
    whammy_controller.stratocaster.emplace();
    whammy_controller.stratocaster->whammy = 128;
    whammy_controller.buttons = 0x1001;
    (void)whammy_session.step_to(1, whammy_controller);
    whammy_controller.buttons = 0x1000;
    (void)whammy_session.step_to(2, whammy_controller);
    passed &= expect(whammy_session.overdrive().energy == 0, "Out-of-phrase sustain earned Overdrive");
    whammy_controller.buttons = 0x1001;
    (void)whammy_session.step_to(3, whammy_controller);
    whammy_controller.buttons = 0x1000;
    (void)whammy_session.step_to(3.5, whammy_controller);
    whammy_controller.stratocaster->whammy = 0;
    (void)whammy_session.step_to(4, whammy_controller);
    (void)whammy_session.step_to(4.25, whammy_controller);
    passed &= expect(whammy_session.overdrive().whammy_energy == 1.0 / 32.0,
                     "Whammy did not stop earning after release");
    whammy_controller.stratocaster->whammy = 128;
    (void)whammy_session.step_to(4.5, whammy_controller);
    whammy_controller.buttons = 0;
    (void)whammy_session.step_to(4.75, whammy_controller);
    whammy_controller.buttons = 0x1000;
    (void)whammy_session.step_to(5, whammy_controller);
    passed &= expect(whammy_session.overdrive().whammy_energy == 1.25 / 32.0,
                     "A released fret allowed the sustain to resume");
    whammy_controller.buttons = 0x1001;
    (void)whammy_session.step_to(7, whammy_controller);
    whammy_controller.buttons = 0x1000;
    (void)whammy_session.step_to(8.25, whammy_controller);
    passed &= expect(whammy_session.overdrive().whammy_energy == 2.25 / 32.0,
                     "Whammy earned energy beyond the sustain end");
    whammy_controller.buttons = 0x1001;
    (void)whammy_session.step_to(9, whammy_controller);
    whammy_controller.buttons = 0x1000;
    (void)whammy_session.step_to(39, whammy_controller);
    passed &= expect(whammy_session.overdrive().energy == 1 &&
                         whammy_session.overdrive().whammy_energy == 0.25,
                     "Whammy energy exceeded the meter cap");
    rb4pc::runtime::TimedFiveFretChart solo_chart;
    solo_chart.chords = {{0, 0, 1, 1, 1}, {0, 0, 2, 2, 1}, {0, 0, 3, 3, 1},
                         {0, 0, 4, 4, 17}, {0, 0, 5, 5, 16}};
    solo_chart.solo_sections = {{1, 4}};
    rb4pc::runtime::FiveFretSession solo_session(std::move(solo_chart));
    const auto solo_input = [&](double seconds, std::uint8_t upper, std::uint8_t lower, std::uint8_t strum) {
        std::array<std::uint8_t, 10> payload{};
        payload[1] = strum;
        payload[5] = upper;
        payload[6] = lower;
        return solo_session.step_to(seconds,
            rb4pc::runtime::decode_stratocaster_gip(stratocaster, 0x20, payload).value());
    };
    passed &= expect(!solo_input(1, 0, 1, 0).hit, "Solo tap was accepted before the solo");
    (void)solo_input(1.5, 0, 0, 0);
    passed &= expect(!solo_input(2, 1, 0, 0).hit, "Upper fret tapped a solo note");
    const auto solo_note = solo_input(2, 0, 1, 0);
    passed &= expect(solo_note.solo_tap_hit && solo_note.hit && !solo_note.input.strum_pressed,
                     "Lower fret failed to hit without strumming");
    passed &= expect(!solo_input(3, 0, 1, 0).hit, "Held solo fret hit a repeated note");
    (void)solo_input(3, 0, 0, 0);
    passed &= expect(solo_input(3, 0, 1, 0).solo_tap_hit, "Repressed solo fret failed to hit");
    passed &= expect(solo_input(4, 0, 17, 0).solo_tap_hit, "Solo chord failed to hit");
    (void)solo_input(4.5, 0, 0, 0);
    passed &= expect(!solo_input(5, 0, 16, 0).hit && solo_input(5, 0, 16, 1).hit,
                     "Normal strumming was not required after the solo");
    passed &= expect(solo_session.solo_results().size() == 1 &&
                         solo_session.solo_results()[0].hits == 3 &&
                         solo_session.solo_results()[0].total == 3 &&
                         solo_session.solo_results()[0].bonus_score == 300 &&
                         solo_session.score() == solo_session.gameplay().score() + 300,
                     "Perfect solo bonus was not included exactly once");

    rb4pc::runtime::TimedFiveFretChart bonus_chart;
    for (int second = 1; second <= 6; ++second) {
        const auto time = static_cast<double>(second);
        bonus_chart.chords.push_back({0, 0, time, time, 1});
    }
    bonus_chart.solo_sections = {{0, 4}, {4, 6}};
    rb4pc::runtime::FiveFretSession bonus_session(std::move(bonus_chart));
    rb4pc::runtime::ControllerState bonus_controller;
    bonus_controller.connected = true;
    for (int second = 1; second <= 6; ++second) {
        bonus_controller.buttons = 0;
        (void)bonus_session.step_to(second - 0.25, bonus_controller);
        if (second != 2 && second != 6) bonus_controller.buttons = 0x1001;
        (void)bonus_session.step_to(second, bonus_controller);
        const auto live_solo = bonus_session.solo_progress();
        if (second == 1)
            passed &= expect(live_solo && live_solo->hits == 1 && live_solo->judged == 1 && live_solo->total == 4,
                             "Live solo did not show 1/1 after the first note");
        if (second == 3)
            passed &= expect(live_solo && live_solo->hits == 2 && live_solo->judged == 3 && live_solo->total == 4,
                             "Live solo accuracy did not include a judged miss");
        if (second == 4)
            passed &= expect(!live_solo && bonus_session.solo_results().size() == 1,
                             "Finished solo did not replace live accuracy with its result");
    }
    (void)bonus_session.step_to(7, bonus_controller);
    (void)bonus_session.step_to(8, bonus_controller);
    const auto& solo_bonuses = bonus_session.solo_results();
    passed &= expect(solo_bonuses.size() == 2 &&
                         solo_bonuses[0].hits == 3 && solo_bonuses[0].total == 4 &&
                         solo_bonuses[0].bonus_score == 200 &&
                         solo_bonuses[1].hits == 1 && solo_bonuses[1].total == 2 &&
                         solo_bonuses[1].bonus_score == 0 &&
                         bonus_session.score() == bonus_session.gameplay().score() + 200,
                     "Partial solo percentage, zero-bonus threshold, or one-time scoring mismatch");
    rb4pc::runtime::MidiTrackSummary hopo_track;
    hopo_track.notes = {{0, 84, 100, 0, 10}, {0, 85, 100, 80, 90},
                        {0, 86, 100, 160, 170}, {0, 90, 100, 160, 170},
                        {0, 89, 100, 160, 170}, {0, 87, 100, 500, 510},
                        {0, 89, 100, 500, 510}, {0, 88, 100, 670, 680}};
    const auto hopo_chart = rb4pc::runtime::build_five_fret_chart(
        hopo_track, rb4pc::runtime::ChartDifficulty::hard, 480);
    passed &= expect(hopo_chart.chords.size() == 5 && !hopo_chart.chords[0].hopo &&
                         hopo_chart.chords[1].hopo && !hopo_chart.chords[2].hopo &&
                         hopo_chart.chords[3].hopo && !hopo_chart.chords[4].hopo,
                     "HOPO threshold or MIDI force-marker priority mismatch");

    rb4pc::runtime::TimedFiveFretChart hopo_gameplay_chart;
    hopo_gameplay_chart.chords = {{0, 0, 1, 1, 1}, {0, 0, 2, 2, 4, true},
                                  {0, 0, 3, 3, 1, true}, {0, 0, 4, 4, 2},
                                  {0, 0, 5, 5, 4, true}, {0, 0, 6, 6, 2, true},
                                  {0, 0, 7, 7, 1, true}};
    hopo_gameplay_chart.solo_sections = {{6, 7}};
    rb4pc::runtime::FiveFretSession hopo_session(std::move(hopo_gameplay_chart));
    const auto hopo_input = [&](double seconds, std::uint8_t upper, std::uint8_t strum) {
        std::array<std::uint8_t, 10> payload{};
        payload[1] = strum;
        payload[5] = upper;
        return hopo_session.step_to(seconds,
            rb4pc::runtime::decode_stratocaster_gip(stratocaster, 0x20, payload).value());
    };
    passed &= expect(!hopo_input(1, 1, 0).hit && hopo_input(1, 1, 1).hit,
                     "The first HOPO chain note did not require a strum");
    passed &= expect(hopo_input(2, 5, 0).hopo_hit == rb4pc::runtime::HopoHit::ascending_hammer_on,
                     "Hammer-on did not accept a held lower fret");
    passed &= expect(hopo_input(3, 1, 0).hopo_hit == rb4pc::runtime::HopoHit::pull_off,
                     "Pull-off did not accept the release of the higher fret");
    passed &= expect(!hopo_input(4, 2, 0).hit && !hopo_input(5, 4, 0).hit &&
                         hopo_input(5, 4, 1).hit,
                     "HOPO accepted a strum-only note or recovered from a miss without strumming");
    (void)hopo_input(5.5, 6, 0);
    passed &= expect(hopo_input(6, 2, 0).hopo_hit == rb4pc::runtime::HopoHit::pull_off &&
                         !hopo_input(7, 1, 0).hit,
                     "HOPO recovery or authored solo boundary mismatch");
    rb4pc::runtime::TimedFiveFretChart sustain_chart;
    sustain_chart.chords = {{0, 0, 1, 4, 3}, {0, 0, 5, 6, 1}};
    sustain_chart.chords[0].lane_end_seconds = {4, 3, 0, 0, 0};
    sustain_chart.chords[1].lane_end_seconds[0] = 6;
    for (int beat = 0; beat <= 7; ++beat) sustain_chart.quarter_note_times.push_back(beat);
    rb4pc::runtime::FiveFretSession sustain_session(std::move(sustain_chart));
    const auto sustain_input = [&](double seconds, std::uint8_t frets, std::uint8_t strum) {
        std::array<std::uint8_t, 10> bytes{};
        bytes[1] = strum;
        bytes[5] = frets;
        return sustain_session.step_to(seconds,
            rb4pc::runtime::decode_stratocaster_gip(stratocaster, 0x20, bytes).value());
    };
    passed &= expect(sustain_input(1, 3, 1).hit.has_value(), "Sustain head was not hit");
    (void)sustain_input(2, 2, 0);
    passed &= expect(sustain_session.sustain_score() == 50, "Sustain points before partial release mismatch");
    (void)sustain_input(2.5, 3, 0);
    (void)sustain_input(4, 3, 0);
    passed &= expect(sustain_session.sustain_score() == 75,
                     "A released fret resumed scoring or a held fret exceeded its own end");
    (void)sustain_input(5, 1, 1);
    (void)sustain_input(5.5, 0, 0);
    const auto points_after_drop = sustain_session.sustain_score();
    (void)sustain_input(7, 0, 0);
    passed &= expect(points_after_drop == 87 && sustain_session.sustain_score() == points_after_drop &&
                         sustain_session.score() == sustain_session.gameplay().score() + points_after_drop,
                     "Sustain score changed after early release or was omitted from the total");
    rb4pc::runtime::TimedFiveFretChart streak_chart;
    for (int beat = 0; beat <= 34; ++beat) {
        streak_chart.quarter_note_times.push_back(beat);
        if (beat != 0) streak_chart.chords.push_back({0, 0, static_cast<double>(beat), static_cast<double>(beat), 1});
    }
    streak_chart.chords[30].lane_end_seconds[0] = 31.5;
    streak_chart.chords[30].end_seconds = 31.5;
    streak_chart.overdrive_phrases = {{0, 1}, {1, 2}};
    rb4pc::runtime::FiveFretSession streak_session(std::move(streak_chart));
    rb4pc::runtime::ControllerState streak_input;
    streak_input.connected = true;
    streak_input.stratocaster.emplace();
    for (int beat = 1; beat <= 30; ++beat) {
        streak_input.buttons = 0;
        (void)streak_session.step_to(beat - 0.25, streak_input);
        streak_input.buttons = 0x1001;
        const auto hit = streak_session.step_to(beat, streak_input);
        passed &= expect(hit.hit && hit.hit->points == 100U * (1 + (beat - 1) / 10),
                         "Streak note did not use the previous multiplier");
    }
    passed &= expect(streak_session.gameplay().streak() == 30 &&
                         streak_session.gameplay().multiplier() == 4,
                     "Streak did not reach 4x");
    streak_input.buttons = 0;
    streak_input.stratocaster->tilt = 240;
    (void)streak_session.step_to(30.25, streak_input);
    const auto streak_score = streak_session.score();
    streak_input.buttons = 0x1001;
    (void)streak_session.step_to(31, streak_input);
    passed &= expect(streak_session.gameplay().multiplier() == 4 &&
                         streak_session.score() - streak_score == 800,
                     "4x and Overdrive did not combine to 8x for the note");
    streak_input.buttons = 0x1000;
    (void)streak_session.step_to(31.5, streak_input);
    passed &= expect(streak_session.sustain_score() == 48 &&
                         streak_session.score() - streak_score == 896,
                     "Sustain scoring did not combine streak and Overdrive");
    streak_input.buttons = 0;
    (void)streak_session.step_to(32.2, streak_input);
    passed &= expect(streak_session.gameplay().streak() == 0 &&
                         streak_session.gameplay().multiplier() == 1,
                     "Missed note did not reset multiplier to 1x");
    constexpr std::array<std::uint64_t, 5> star_thresholds{20, 40, 80, 160, 280};
    for (std::size_t index = 0; index < star_thresholds.size(); ++index) {
        const auto threshold = star_thresholds[index];
        passed &= expect(rb4pc::runtime::evaluate_star_rating(threshold - 1, 100) == index &&
                             rb4pc::runtime::evaluate_star_rating(threshold, 100) == index + 1,
                         "At or below a star threshold produced the wrong rating");
    }
    passed &= expect(rb4pc::runtime::evaluate_star_rating(1000, 0) == 0 &&
                         rb4pc::runtime::evaluate_star_rating(1000, 100) == 5 &&
                         sustain_session.star_rating().reference_score == 350,
                     "Star rating cap or per-fret sustain reference mismatch");
    using rb4pc::runtime::ChartDifficulty;
    using rb4pc::runtime::qualifies_for_gold_stars;
    passed &= expect(!qualifies_for_gold_stars(361930, 95245, ChartDifficulty::expert) &&
                         qualifies_for_gold_stars(361931, 95245, ChartDifficulty::expert) &&
                         !qualifies_for_gold_stars(386896, 95245, ChartDifficulty::hard) &&
                         !qualifies_for_gold_stars(386896, 95245, ChartDifficulty::medium) &&
                         !qualifies_for_gold_stars(386896, 95245, ChartDifficulty::easy) &&
                         !qualifies_for_gold_stars(386896, 0, ChartDifficulty::expert),
                     "Gold star threshold or Expert restriction mismatch");
    rb4pc::runtime::TimedFiveFretChart performance_chart;
    for (int second = 1; second <= 47; ++second) {
        const auto time = static_cast<double>(second);
        performance_chart.chords.push_back({0, 0, time, time, 1});
    }
    rb4pc::runtime::FiveFretSession performance_session(performance_chart);
    rb4pc::runtime::FiveFretSession no_fail_session(std::move(performance_chart),
        rb4pc::runtime::default_xinput_five_fret_profile(), false);
    rb4pc::runtime::ControllerState performance_input;
    performance_input.connected = true;
    passed &= expect(performance_session.performance() == 50, "Initial performance was not 50%");
    for (int second = 1; second <= 26; ++second) {
        performance_input.buttons = 0;
        (void)performance_session.step_to(second - 0.25, performance_input);
        performance_input.buttons = 0x1001;
        (void)performance_session.step_to(second, performance_input);
        if (second == 1)
            passed &= expect(performance_session.performance() == 52, "Hit did not restore performance");
    }
    passed &= expect(performance_session.performance() == 100, "Performance exceeded its cap");
    performance_input.buttons = 0;
    (void)performance_session.step_to(27.2, performance_input);
    passed &= expect(performance_session.performance() == 95, "Miss did not reduce performance");
    (void)performance_session.step_to(46.2, performance_input);
    performance_input.buttons = 0x1001;
    passed &= expect(performance_session.failed() && performance_session.performance() == 0 &&
                         !performance_session.step_to(47, performance_input).hit &&
                         performance_session.seconds() == 46.2,
                     "Failure did not end gameplay at zero performance");
    (void)no_fail_session.step_to(46.2, performance_input);
    passed &= expect(no_fail_session.performance() == 0 && !no_fail_session.failed(),
                     "No-fail diagnostics could not continue at zero");
    rb4pc::runtime::TimedFiveFretChart repeated_recovery_chart;
    repeated_recovery_chart.difficulty = ChartDifficulty::expert;
    constexpr std::array miss_counts{10, 20, 20};
    constexpr int recovery_hits = 50;
    int note_time = 0;
    for (const auto misses : miss_counts) {
        for (int index = 0; index < misses + recovery_hits; ++index) {
            const auto time = static_cast<double>(++note_time);
            repeated_recovery_chart.chords.push_back({0, 0, time, time, 1});
        }
    }
    rb4pc::runtime::FiveFretSession failure_control(repeated_recovery_chart);
    rb4pc::runtime::FiveFretSession repeated_recovery_session(std::move(repeated_recovery_chart),
        rb4pc::runtime::default_xinput_five_fret_profile(), false);
    std::array<std::uint8_t, 10> neutral_report{};
    auto strum_report = neutral_report;
    strum_report[1] = 1;
    strum_report[5] = 1;
    const auto gip_neutral = rb4pc::runtime::decode_stratocaster_gip(stratocaster, 0x20, neutral_report).value();
    const auto gip_strum = rb4pc::runtime::decode_stratocaster_gip(stratocaster, 0x20, strum_report).value();
    note_time = 0;
    for (const auto misses : miss_counts) {
        for (int index = 0; index < misses; ++index) {
            const auto time = ++note_time + 0.25;
            (void)failure_control.step_to(time, gip_neutral);
            (void)repeated_recovery_session.step_to(time, gip_neutral);
        }
        passed &= expect(!repeated_recovery_session.failed() && repeated_recovery_session.performance() == 0,
                         "Repeated GIP misses did not reach zero with No Fail enabled");
        for (int index = 0; index < recovery_hits; ++index) {
            const auto time = static_cast<double>(++note_time);
            (void)repeated_recovery_session.step_to(time - 0.25, gip_neutral);
            const auto hit = repeated_recovery_session.step_to(time, gip_strum).hit;
            (void)failure_control.step_to(time, gip_strum);
            passed &= expect(hit && repeated_recovery_session.performance() == static_cast<unsigned>(2 * (index + 1)),
                             "GIP hit did not restore two points of performance");
        }
    }
    const auto recovery_rating = repeated_recovery_session.star_rating();
    passed &= expect(failure_control.failed() && failure_control.seconds() == 10.25 &&
                         failure_control.gameplay().hit_count() == 0 && failure_control.gameplay().miss_count() == 10,
                     "GIP failure control continued after the first drop to zero");
    passed &= expect(repeated_recovery_session.gameplay().finished() &&
                         repeated_recovery_session.gameplay().hit_count() == 150 &&
                         repeated_recovery_session.gameplay().miss_count() == 50 &&
                         repeated_recovery_session.overdrive().activations == 0 &&
                         recovery_rating.stars == 4 && !recovery_rating.gold,
                     "Completed triple recovery produced an unexpected GIP session result");
    rb4pc::runtime::FiveFretSession five_fret_session(timed_five_fret);
    rb4pc::runtime::ControllerState session_controller;
    session_controller.connected = true;
    (void)five_fret_session.step(0.48, session_controller);
    session_controller.buttons = 0x0200 | 0x0001;
    const auto session_hit = five_fret_session.step(0.02, session_controller);
    session_controller.buttons = 0;
    (void)five_fret_session.step(0, session_controller);
    session_controller.buttons = 0x0010;
    const auto paused_frame = five_fret_session.step(0.0, session_controller);
    session_controller.buttons = 0;
    (void)five_fret_session.step(0.0, session_controller);
    session_controller.buttons = 0x0010;
    const auto resumed_frame = five_fret_session.step(0.0, session_controller);
    session_controller.buttons = 0;
    const auto after_resume_frame = five_fret_session.step(0.25, session_controller);
    rb4pc::runtime::SoftwareFramebuffer session_framebuffer(320, 200);
    const auto session_render = five_fret_session.render(session_framebuffer, 0.13, 0.25);
    passed &= expect(session_hit.hit && session_hit.hit->chord_index == 1 && session_hit.gameplay_seconds == 0.5 &&
                         five_fret_session.gameplay().hit_count() == 1 && five_fret_session.gameplay().miss_count() == 1 &&
                         paused_frame.paused && paused_frame.gameplay_seconds == 0.5 && !resumed_frame.paused &&
                         after_resume_frame.gameplay_seconds == 0.75 && !five_fret_session.paused() &&
                         session_render.visible_chords == 1,
                     "integrated five-fret session mismatch");
    rb4pc::runtime::AudioTransportClock audio_transport(48000, 96000);
    audio_transport.play(); audio_transport.complete_frames(24000);
    rb4pc::runtime::FiveFretSession synchronized_session(timed_five_fret);
    rb4pc::runtime::ControllerState synchronized_controller;
    synchronized_controller.connected = true; synchronized_controller.buttons = 0x0200 | 0x0001;
    const auto synchronized_hit = synchronized_session.step_to(audio_transport.seconds(), synchronized_controller);
    audio_transport.pause(); audio_transport.complete_frames(24000);
    passed &= expect(audio_transport.completed_frames() == 24000 && audio_transport.seconds() == 0.5 &&
                         !audio_transport.playing() && synchronized_hit.hit &&
                         synchronized_hit.hit->chord_index == 1 && synchronized_session.seconds() == 0.5,
                     "audio-transport gameplay synchronization mismatch");
    passed &= expect(vfs.contains("test/file.bin") && !vfs.contains("missing.bin") &&
                         vfs.file_size("test/file.bin") == 3 && vfs.file_count() == 1 &&
                         vfs_bytes.size() == 2 && std::to_integer<unsigned int>(vfs_bytes[0]) == 'w' &&
                         std::to_integer<unsigned int>(vfs_bytes[1]) == 'o' &&
                         vfs_paths.size() == 1 && vfs_paths[0] == "test/file.bin",
                     "runtime VFS read mismatch");
    passed &= expect(set_report.archives.size() == 2, "archive count mismatch");
    passed &= expect(set_report.metadata.version == 10 && set_report.metadata.unknown_04 == 1,
                     "decoded HDR fields mismatch");
    passed &= expect(set_report.archives.size() == 2 && set_report.archives[0].size_matches &&
                         set_report.archives[1].size_matches,
                     "declared archives were not verified");
    passed &= expect(set_report.archives.size() == 2 &&
                         set_report.archives[1].path.filename() == "patch_main_ps4_0.ark",
                     "patch archive declaration missing");
    passed &= expect(set_report.metadata.archives[0].tags.size() == 1 &&
                         set_report.metadata.archives[0].tags[0] == "launch",
                     "archive tags were not decoded");
    passed &= expect(set_report.metadata.file_records.size() == 1 &&
                         set_report.metadata.file_records[0].global_offset == 3 &&
                         set_report.metadata.file_records[0].path == "test/file.bin" &&
                         set_report.metadata.file_records[0].previous_hash_index == 0xffffffff &&
                         set_report.metadata.file_records[0].size == 3,
                     "file record was not decoded");
    passed &= expect(set_report.metadata.hash_index_validated,
                     "path hash index was not validated");
    passed &= expect(set_report.record_locations.size() == 1 && set_report.record_locations[0] &&
                         set_report.record_locations[0]->archive_index == 1 &&
                         set_report.record_locations[0]->local_offset == 0,
                     "file record archive location was not resolved");
    passed &= expect(record_preview && record_preview->size == 3 &&
                         std::to_integer<unsigned int>(record_preview->bytes[0]) == 't' &&
                         std::to_integer<unsigned int>(record_preview->bytes[1]) == 'w' &&
                         std::to_integer<unsigned int>(record_preview->bytes[2]) == 'o',
                     "file record preview mismatch");
    passed &= expect(!missing_preview, "missing internal path unexpectedly matched");
    passed &= expect(payload_catalog.total_records == 1 && payload_catalog.analyzed_records == 1 &&
                         payload_catalog.empty_records == 0 && payload_catalog.unreadable_records == 0 &&
                         payload_catalog.signatures.at("unknown") == 1 &&
                         payload_catalog.extensions.at(".bin") == 1,
                     "payload catalog mismatch");
    passed &= expect(native_rbsong.resource_version == 14 && native_rbsong.entity_version == 20 &&
                         native_rbsong.entity_offset == 12 && native_rbsong.inline_layer_names.size() == 1 &&
                         native_rbsong.inline_layer_names[0].empty() && !native_rbsong.version_15_field &&
                         !native_rbsong.version_16_field &&
                         native_rbsong_tree.layers.size() == 1 && native_rbsong_tree.layers[0].objects.size() == 1 &&
                         native_rbsong_tree.layers[0].objects[0].name == "root" &&
                         native_rbsong_tree.layers[0].objects[0].components.size() == 1 &&
                         native_rbsong_tree.layers[0].objects[0].components[0].properties.size() == 2 &&
                         native_rbsong_tree.layers[0].objects[0].components[0].properties[0].symbol_keys.size() == 2 &&
                         native_rbsong_venue.size() == 1 && native_rbsong_venue[0].property_name == "world_event" &&
                         native_rbsong_venue[0].key_count == 2 && native_rbsong_venue[0].frames_monotonic &&
                         native_rbsong_venue_json.find("\"totalKeys\":2") != std::string::npos &&
                         native_rbsong_timing.key_count == 2 && native_rbsong_timing.quantized_key_count == 2 &&
                         native_rbsong_timing.outside_midi_timeline_count == 1 &&
                         native_rbsong_timing.before_midi_start_count == 0 && native_rbsong_timing.after_midi_end_count == 1 &&
                         native_rbsong_timing.midi_event_tick_match_count == 1 &&
                         native_rbsong_timing.maximum_tick_residual == 0.0 &&
                         native_rbsong_timing_json.find("\"allKeysOnMidiTickGrid\":true" ) != std::string::npos &&
                         venue_classification.size() == 1 && venue_classification[0].property_name == "world_event" &&
                         venue_classification[0].behavior_candidate == "momentary-command" &&
                         venue_classification_json.find("\"classificationStatus\":\"candidate-not-renderer-contract\"" ) != std::string::npos &&
                         venue_timeline.events.size() == 2 && venue_timeline.events[0].value == "verse" &&
                         venue_timeline.events[0].seconds == 0.5 && venue_timeline.events[1].seconds == 1.0 &&
                         venue_timeline_json.find("\"timeUnit\":\"quarter-note\"" ) != std::string::npos &&
                         venue_first_dispatch.size() == 1 && venue_second_dispatch.size() == 1 &&
                         venue_backward_rejected &&
                         venue_scheduler.pending_event_count() == 2 &&
                         venue_seek_state.persistent_states.size() == 1 &&
                         venue_seek_state.persistent_states[0].property_name == "spot_vocal" &&
                         venue_seek_state.persistent_states[0].value == "on" &&
                         venue_seek_state.excluded_momentary_command_count == 1 &&
                         venue_seek_state.excluded_authoring_marker_count == 1 &&
                         venue_seek_state.excluded_unclassified_count == 1 &&
                         venue_seek_state_json.find("\"semanticsStatus\":\"candidate-not-renderer-contract\"") != std::string::npos &&
                         native_rbsong_diagnostic.strict_valid && native_rbsong_diagnostic.failure_category.empty() &&
                         native_rbsong_diagnostic_json.find("\"strictValid\":true" ) != std::string::npos &&
                         native_rbsong_tree.inline_resources.size() == 1 && native_rbsong_tree.inline_resources[0].empty() &&
                         native_rbsong_serialized == native_rbsong_bytes &&
                         native_rbsong_tree.layers[0].source_records[0].packed_id == 7 &&
                         native_rbsong_tree.layers[0].version_23_field == 0x12345678 &&
                         !native_rbsong_tree.layers[0].objects[0].components[0].properties[0].encoded_value.empty() &&
                         native_rbsong_tree.layers[0].objects[0].components[0].properties[0].typed_value.kind ==
                             "array" &&
                         native_rbsong_tree.layers[0].objects[0].components[0].properties[0]
                                 .typed_value.children.size() == 2 &&
                         native_rbsong_tree.layers[0].objects[0].components[0].properties[0].type_descriptor.code == 256 &&
                         native_rbsong_tree.layers[0].objects[0].components[0].properties[0]
                                 .type_descriptor.children[0].code == 15 &&
                         native_rbsong_tree.layers[0].objects[0].components[0].properties[0]
                                 .type_descriptor.children[0].struct_reference_count == 0 &&
                         native_rbsong_tree.layers[0].inline_marker == 1 &&
                         native_rbsong_tree.layers[0].inline_marker_fields ==
                             std::vector<std::int32_t>({10, 20, 30, 40}) &&
                         native_rbsong_tree.layers[0].source_records.size() == 2 &&
                         native_rbsong_tree.layers[0].source_records[0].source_ordinal == 0 &&
                         native_rbsong_tree.layers[0].source_records[0].tombstone_payload ==
                             std::vector<std::int32_t>({0x11111111, 0x22222222}) &&
                         native_rbsong_json.find("\"entityVersion\":20" ) != std::string::npos &&
                         native_rbsong_json.find("\"version23Field\":305419896") != std::string::npos &&
                         native_rbsong_json.find("\"sourceOrdinal\":0") != std::string::npos &&
                         native_rbsong_json.find("\"inlineMarkerFields\":[10,20,30,40]") != std::string::npos &&
                         native_rbsong_json.find("\"typeDescriptor\":{\"code\":256") != std::string::npos &&
                         native_rbsong_json.find("\"encodedValueHex\":") != std::string::npos &&
                         native_rbsong_json.find("\"typedValue\":{\"typeCode\":256,\"kind\":\"array\"") !=
                             std::string::npos &&
                         native_rbsong_census_json.find("version=23|v23=305419896") != std::string::npos &&
                         native_rbsong_census_json.find("PropKeysSymCom|revision=3|unknown=1|properties=2" ) != std::string::npos &&
                         native_rbsong_writer_readiness_json.find("\"writerReady\":true") != std::string::npos &&
                         native_rbsong_writer_readiness_json.find("\"losslessModel\":true") != std::string::npos &&
                         native_rbsong_writer_readiness_json.find("\"blockerCount\":0") != std::string::npos &&
                         native_rbsong_investigation_json.find("\"currentLocalEvidenceExhausted\":true") != std::string::npos &&
                         native_rbsong_investigation_json.find("\"fullySemanticallyResolved\":false") != std::string::npos &&
                         native_rbsong_investigation_json.find("\"resolvedAreaCount\":7") != std::string::npos &&
                         native_rbsong_investigation_json.find("\"externalEvidenceAreaCount\":3") != std::string::npos &&
                         native_rbsong_investigation_json.find("\"blockedAreaCount\":0") != std::string::npos,
                     "native rbsong structural header reader mismatch");
    passed &= expect(native_csv.version == 1 && native_csv.encoding == 2 && native_csv.separator == ',' &&
                         native_csv.headers == std::vector<std::string>({"A", "B"}) && native_csv.rows.size() == 1 &&
                         native_csv.rows[0] == std::vector<std::string>({"x", "y"}) &&
                         native_csv.header_offsets == std::vector<std::uint32_t>({0, 2}) &&
                         native_csv.row_offsets == std::vector<std::vector<std::uint32_t>>({{4, 6}}) &&
                         std::string(native_csv_serialized.begin(), native_csv_serialized.end()) == read_file(native_csv_path) &&
                         read_file(native_csv_roundtrip_path) == read_file(native_csv_path) && invalid_native_csv_rejected &&
                         native_csv_json.find("\"losslessModel\": true") != std::string::npos,
                     "native CSV reader and lossless writer mismatch");
    passed &= expect(protected_info->stored_size == protected_plain.size() + protected_footer.size() &&
                         protected_info->logical_size == protected_plain.size() &&
                         protected_info->key_material_size == protected_footer.size() &&
                         protected_decoded.str() == protected_plain,
                     "protected ARK detection and logical decoding mismatch");
    passed &= expect(extraction.size == 3 && extraction.destination == extraction_path &&
                         extraction.sha256 ==
                             "3fc4ccfe745870e2c0d99f71f30ff0656c8dedd41cc1d7d3d376b0dbe685e2f3" &&
                         extracted_report.size == 3 && extracted_report.sha256 == extraction.sha256,
                     "individual extraction mismatch");
    passed &= expect(selective.file_count == 1 && selective.total_size == 3 &&
                         selective_report.sha256 == extraction.sha256 &&
                         manifest_contents.find("\"internalPath\": \"test/file.bin\"") != std::string::npos &&
                         manifest_contents.find(extraction.sha256) != std::string::npos,
                     "selective extraction or manifest mismatch");
    const std::array<unsigned char, 8> png_signature = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    passed &= expect(rb4pc::inspector::classify_payload_signature(
                         png_signature.data(), png_signature.size()) == "png",
                     "PNG signature was not classified");
    std::vector<unsigned char> riff_bytes = {'R', 'I', 'F', 'F'};
    append_u32(riff_bytes, 40);
    riff_bytes.insert(riff_bytes.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    append_u32(riff_bytes, 16);
    riff_bytes.insert(riff_bytes.end(), {1, 0, 2, 0});
    append_u32(riff_bytes, 48000);
    append_u32(riff_bytes, 192000);
    riff_bytes.insert(riff_bytes.end(), {4, 0, 16, 0});
    riff_bytes.insert(riff_bytes.end(), {'d', 'a', 't', 'a'});
    append_u32(riff_bytes, 4);
    riff_bytes.insert(riff_bytes.end(), {0x11, 0x22, 0x33, 0x44});
    std::stringstream riff_stream(std::string(riff_bytes.begin(), riff_bytes.end()),
                                  std::ios::in | std::ios::binary);
    const auto riff_analysis = rb4pc::inspector::analyze_riff(riff_stream, 0, riff_bytes.size());
    passed &= expect(riff_analysis.structure_valid && riff_analysis.size_matches_record &&
                         riff_analysis.form_type == "WAVE" && riff_analysis.chunk_count == 2 &&
                         riff_analysis.chunk_ids.at("fmt ") == 1 && riff_analysis.wave_format &&
                         riff_analysis.wave_format->format_tag == 1 &&
                         riff_analysis.wave_format->channels == 2 &&
                         riff_analysis.wave_format->sample_rate == 48000 &&
                         riff_analysis.wave_format->bits_per_sample == 16,
                     "RIFF structure analysis mismatch");
    auto padded_riff_bytes = riff_bytes;
    padded_riff_bytes.insert(padded_riff_bytes.end(), 4, 0);
    std::stringstream padded_riff_stream(std::string(padded_riff_bytes.begin(), padded_riff_bytes.end()),
                                         std::ios::in | std::ios::binary);
    const auto padded_riff_analysis = rb4pc::inspector::analyze_riff(
        padded_riff_stream, 0, padded_riff_bytes.size());
    passed &= expect(padded_riff_analysis.structure_valid && !padded_riff_analysis.size_matches_record &&
                         padded_riff_analysis.trailing_bytes_size == 4 &&
                         padded_riff_analysis.trailing_bytes_zero,
                     "RIFF zero trailing-region analysis mismatch");
    std::vector<unsigned char> fev_bytes = {'R', 'I', 'F', 'F'};
    append_u32(fev_bytes, 20);
    fev_bytes.insert(fev_bytes.end(), {'F', 'E', 'V', ' ', 'F', 'M', 'T', ' '});
    append_u32(fev_bytes, 8);
    append_u32(fev_bytes, 80);
    append_u32(fev_bytes, 70);
    std::stringstream fev_stream(std::string(fev_bytes.begin(), fev_bytes.end()),
                                 std::ios::in | std::ios::binary);
    const auto fev_analysis = rb4pc::inspector::analyze_riff(fev_stream, 0, fev_bytes.size());
    passed &= expect(fev_analysis.structure_valid && fev_analysis.fev_format_prefix &&
                         fev_analysis.fev_format_prefix->value_0 == 80 &&
                         fev_analysis.fev_format_prefix->value_4 == 70,
                     "FEV FMT prefix analysis mismatch");
    auto conversion_source = riff_bytes;
    conversion_source.insert(conversion_source.end(), {1, 2, 3, 4});
    const auto conversion_ark = directory / "conversion.ark";
    write_file(conversion_ark, std::string(conversion_source.begin(), conversion_source.end()));
    rb4pc::inspector::HeaderSetReport conversion_report;
    conversion_report.metadata.archives.push_back(
        {"conversion.ark", static_cast<std::uint32_t>(conversion_source.size()), {}});
    conversion_report.metadata.file_records.push_back(
        {0, "audio/test.wav", 0xffffffff, static_cast<std::uint32_t>(conversion_source.size())});
    conversion_report.metadata.hash_bucket_heads.push_back(0);
    conversion_report.metadata.version = 10;
    conversion_report.metadata.hash_index_validated = true;
    conversion_report.archives.push_back(
        {conversion_ark, static_cast<std::uint32_t>(conversion_source.size()), conversion_source.size(), true, true});
    conversion_report.record_locations.push_back(rb4pc::inspector::ArchiveLocation{0, 0});
    const rb4pc::runtime::ArchiveFileSystem wave_vfs(conversion_report);
    const auto wave_asset = rb4pc::runtime::load_wave(wave_vfs, "audio/test.wav");
    const auto pcm_bytes = rb4pc::runtime::read_pcm(wave_vfs, wave_asset, 1, 2);
    rb4pc::runtime::PcmStream pcm_stream(wave_vfs, wave_asset);
    const auto pcm_frame = pcm_stream.read_frames(1);
    rb4pc::runtime::PcmPlaybackQueue pcm_queue(wave_vfs, wave_asset);
    pcm_queue.play();
    const auto queued_pcm = pcm_queue.queue_next(8);
    pcm_queue.mark_completed(queued_pcm.frame_count);
    bool excessive_completion_rejected = false;
    try { pcm_queue.mark_completed(1); } catch (const std::runtime_error&) { excessive_completion_rejected = true; }
    const auto runtime_session = rb4pc::runtime::RuntimeSession::from_report(conversion_report);
    const auto session_waves = runtime_session.discover_wave_assets("audio/", 5);
    const auto session_diagnostics = runtime_session.diagnostics_json();
    const auto controller_states = rb4pc::runtime::poll_controllers();
    rb4pc::runtime::SoftwareFramebuffer framebuffer(2, 2);
    framebuffer.clear(0xff102030);
    framebuffer.set_pixel(1, 1, 0xffabcdef);
    const rb4pc::runtime::DecodedArtwork transparent_artwork{3, 1, {0x0000ff00U, 0x80ff0000U, 0xff0000ffU}};
    for (const auto scale : {1U, 2U}) {
        rb4pc::runtime::SoftwareFramebuffer artwork_target(3U * scale + 2U, 3);
        artwork_target.clear(0xff0000ffU);
        rb4pc::runtime::render_artwork(artwork_target, transparent_artwork, 1, 1, 3U * scale, 1);
        const auto& pixels = artwork_target.pixels();
        const auto start = artwork_target.width() + 1U;
        passed &= expect(pixels[start] == 0xff0000ffU &&
                             pixels[start + scale] == 0xff80007fU &&
                             pixels[start + 2U * scale] == 0xff0000ffU,
                         "artwork alpha composition must preserve the background and scale the blend");
    }
    rb4pc::runtime::MenuModel menu({"Play", "Settings", "Quit"});
    menu.move(-1);
    rb4pc::runtime::GameplayClock gameplay_clock;
    gameplay_clock.advance(1.0); gameplay_clock.set_paused(true); gameplay_clock.advance(1.0);
    const auto judgement = rb4pc::runtime::judge_note(1.0, 1.025);
    rb4pc::runtime::RuntimeShell shell;
    shell.source_ready(true); shell.dispatch(rb4pc::runtime::ShellAction::select);
    rb4pc::runtime::SoftwareFramebuffer shell_framebuffer(320, 200);
    rb4pc::runtime::RuntimeShell render_shell_model; render_shell_model.source_ready(true);
    rb4pc::runtime::render_shell(shell_framebuffer, render_shell_model, {true, 100, 10});
    const auto converted_path = directory / "converted.wav";
    const auto conversion = rb4pc::inspector::convert_riff_record(
        conversion_report, "audio/test.wav", converted_path);
    const auto converted_report = rb4pc::inspector::inspect_file(converted_path);
    const auto sidecar_report = rb4pc::inspector::inspect_file(*conversion.trailing_sidecar);
    const auto conversion_manifest = read_file(conversion.manifest);
    passed &= expect(conversion.record_size == conversion_source.size() &&
                         conversion.logical_size == riff_bytes.size() &&
                         converted_report.size == riff_bytes.size() && sidecar_report.size == 4 &&
                         conversion.trailing_sha256 == sidecar_report.sha256 && conversion.form_type == "WAVE" &&
                         conversion_manifest.find("\"formType\": \"WAVE\"") != std::string::npos &&
                         conversion_manifest.find(conversion.sha256) != std::string::npos,
                     "format-aware RIFF conversion mismatch");
    passed &= expect(wave_asset.channels == 2 && wave_asset.sample_rate == 48000 &&
                         wave_asset.bits_per_sample == 16 && wave_asset.data_size == 4 &&
                         wave_asset.frame_count == 1 && pcm_bytes.size() == 2 &&
                         std::to_integer<unsigned int>(pcm_bytes[0]) == 0x22 &&
                         std::to_integer<unsigned int>(pcm_bytes[1]) == 0x33 &&
                         pcm_frame.size() == 4 && pcm_stream.frame_position() == 1 &&
                         pcm_stream.remaining_frames() == 0 && queued_pcm.first_frame == 0 &&
                         queued_pcm.frame_count == 1 && queued_pcm.bytes.size() == 4 &&
                         pcm_queue.submitted_frames() == 1 && pcm_queue.outstanding_frames() == 0 &&
                         pcm_queue.source_exhausted() && pcm_queue.transport().finished() && excessive_completion_rejected &&
                         runtime_session.plan().ready &&
                         runtime_session.plan().wave_records == 1 && session_waves.size() == 1 &&
                         session_diagnostics.find("\"gameplay\": false") != std::string::npos &&
                         (!rb4pc::runtime::input_backend_available() || controller_states.size() == 4) &&
                         framebuffer.pixels().size() == 4 && framebuffer.pixels()[0] == 0xff102030 &&
                         framebuffer.pixels()[3] == 0xffabcdef && menu.selected_item() == "Quit" &&
                         gameplay_clock.seconds() == 1.0 &&
                         judgement.judgement == rb4pc::runtime::Judgement::perfect && judgement.score == 100 &&
                         shell.screen() == rb4pc::runtime::ShellScreen::song_browser &&
                         shell_framebuffer.pixels()[0] == 0xff184f36,
                     "runtime WAVE loader mismatch");
    const std::vector<rb4pc::inspector::HdrArchiveEntry> layout = {
        {"first.ark", 3, {}}, {"second.ark", 5, {}}};
    const auto first_location = rb4pc::inspector::resolve_archive_location(layout, 2, 1);
    const auto boundary_location = rb4pc::inspector::resolve_archive_location(layout, 3, 4);
    const auto crossing_location = rb4pc::inspector::resolve_archive_location(layout, 2, 2);
    const auto final_marker_location = rb4pc::inspector::resolve_archive_location(layout, 8, 0);
    passed &= expect(first_location && first_location->archive_index == 0 && first_location->local_offset == 2,
                     "first archive location mismatch");
    passed &= expect(boundary_location && boundary_location->archive_index == 1 &&
                         boundary_location->local_offset == 0,
                     "archive boundary location mismatch");
    passed &= expect(!crossing_location, "cross-volume record unexpectedly resolved");
    passed &= expect(final_marker_location && final_marker_location->archive_index == 1 &&
                         final_marker_location->local_offset == 5,
                     "final marker location mismatch");
    passed &= expect(json.find("\"schemaVersion\": 5") != std::string::npos,
                     "JSON schema version missing");
    passed &= expect(json.find("\"sha256\": \"") != std::string::npos,
                     "JSON hash field missing");
    passed &= expect(json.find("\"method\": \"shannon-byte-frequency\"") != std::string::npos,
                     "JSON analysis method missing");
    passed &= expect(json.find("\"version\": 10") != std::string::npos,
                     "JSON decoded HDR version missing");
        passed &= expect(audio_conversion_plan.entries.size() == 5 && audio_conversion_plan.runtime_ready == 2 &&
                         audio_conversion_plan.extraction_ready == 1 && audio_conversion_plan.research_only == 1 &&
                         audio_conversion_plan.invalid == 1 &&
                         audio_conversion_plan_json.find("\"state\": \"extractionReady\"") != std::string::npos &&
                         audio_extraction.extracted_bytes == 4 &&
                         std::filesystem::is_regular_file(audio_extraction.destination) &&
                         std::filesystem::is_regular_file(audio_extraction.manifest) &&
                         audio_batch.items.size() == 1 && audio_batch.skipped_runtime_ready == 2 &&
                         audio_batch.skipped_research_only == 1 && audio_batch.skipped_invalid == 1 &&
                         std::filesystem::is_regular_file(audio_batch.summary) &&
                         std::filesystem::is_regular_file(audio_batch.directory / "embedded.ogg") &&
                         std::filesystem::is_regular_file(audio_batch.directory / "embedded.ogg.rb4pc-extraction.json"),
                     "audio conversion plan mismatch");
    passed &= expect(ps4_texture.platform_version == 12 && ps4_texture.marker == 7 &&
                         ps4_texture.header_data_size == 124 && ps4_texture.mipmap_entry_size == 20 &&
                         pc_texture.platform_version == 9 && pc_texture.marker == 6 &&
                         pc_texture.header_data_size == 172 && pc_texture.mipmap_entry_size == 12 &&
                         legacy_texture.magic == 4 && legacy_texture.header_data_size == 164 &&
                         opaque_texture.magic == 3 && opaque_texture.header_data_size == 140 &&
                         !opaque_texture.individual_mipmap_payloads && opaque_texture.payload_size == 10 &&
                         ps4_texture.mipmaps.size() == 2 && ps4_texture.mipmaps[0].data_size == 8 &&
                         texture_match.compatible && !texture_mismatch.compatible &&
                         texture_pair_report.payload_compatible && texture_pair_report.source_version == 12 &&
                         texture_pair_report.reference_version == 9 &&
                         texture_pair_json.find("\"payloadCompatible\": true") != std::string::npos &&
                         texture_directory_pairs.pairs.size() == 1 && texture_directory_pairs.compatible == 1 &&
                         texture_directory_pairs.unmatched_sources.size() == 1 &&
                         texture_directory_pairs.unmatched_references.empty() &&
                         texture_directory_pairs_json.find("\"pairCount\": 1") != std::string::npos &&
                         texture_corpus.candidate_count == 5 && texture_corpus.parsed_count == 5 &&
                         texture_corpus.families.size() == 4 && texture_corpus.rejected_signatures.empty() &&
                         magic4_evidence.magic4_version8 == 1 && magic4_evidence.families.size() == 1 &&
                         magic4_evidence.families.front().header_bytes == 164 &&
                         magic4_evidence_json.find("\"magic4Version8\": 1") != std::string::npos &&
                         texture_conversion_plan.entries.size() == 7 &&
                         texture_conversion_plan.convertible == 2 && texture_conversion_plan.read_only == 5 &&
                         texture_conversion_plan.invalid == 0 &&
                         texture_coverage.candidates == 7 && texture_coverage.convertible == 2 &&
                         texture_coverage.read_only == 5 && texture_coverage.invalid == 0 &&
                         texture_coverage_json.find("\"state\": \"convertible\"") != std::string::npos &&
                         texture_coverage_json.find("\"state\": \"readOnly\"") != std::string::npos &&
                         texture_conversion_plan_json.find("\"state\": \"convertible\"") != std::string::npos &&
                         texture_batch.items.size() == 2 && texture_batch.skipped_read_only == 5 &&
                         texture_batch.skipped_invalid == 0 && existing_texture_batch_rejected &&
                         std::filesystem::is_regular_file(texture_batch.summary) &&
                         std::filesystem::is_regular_file(texture_batch_path / "convertible.texture_pc") &&
                         std::filesystem::is_regular_file(texture_batch_path / "convertible.texture_pc.rb4pc-conversion.json") &&
                         texture_batch_verification.complete() && texture_batch_verification.verified == 2 &&
                         !incomplete_texture_batch_verification.complete() &&
                         incomplete_texture_batch_verification.missing == 1 &&
                         texture_conversion.bits_per_pixel == 4 && converted_texture.platform_version == 9 &&
                         texture_conversion_8bpp.bits_per_pixel == 8 && converted_texture_8bpp.platform_version == 9 &&
                         decoded_texture.width == 256 && decoded_texture.height == 256 &&
                         decoded_texture.pixels.front() == 0xffff0000U &&
                         decoded_texture_8bpp.pixels.front() == 0xffff0000U &&
                         asset_pipeline.converted_textures == 2 && asset_pipeline.extracted_audio == 1 &&
                         std::filesystem::is_regular_file(asset_pipeline.summary) &&
                         std::filesystem::is_directory(asset_pipeline.directory / "textures") &&
                         std::filesystem::is_directory(asset_pipeline.directory / "audio") &&
                         converted_texture_8bpp_header_hash ==
                             "315085bf74c6a6bc6a52a380eb8d3cffdd70d6fce5acc7688efe9cfca884f06c" &&
                         converted_texture.marker == 6 && converted_texture.mipmaps.size() == 7 &&
                         std::filesystem::is_regular_file(texture_conversion.manifest) &&
                         rb4pc::inspector::compare_texture_payloads(
                             rb4pc::inspector::inspect_texture_container(convertible_texture_path),
                             converted_texture).compatible,
                     "texture container compatibility mismatch");
    passed &= expect(json.find("\"hashIndexValidated\": true") != std::string::npos &&
                         json.find("\"hashIndexKind\": \"chained-x64-128\"") != std::string::npos,
                     "JSON path hash validation missing");
    passed &= expect(production_archive.record_count == 8 &&
                         production_archive.verification.content_verified &&
                         production_archive.verification.verified_records == 8 &&
                         production_verification.forge_custom_required_present.size() == 6 &&
                         production_verification.forge_custom_required_missing.empty() &&
                         production_verification.variable_observed_present ==
                             std::vector<std::string>({".csv_pc"}) &&
                         production_report.metadata.hash_index_kind ==
                             rb4pc::inspector::HdrHashIndexKind::forge_flat_x86_32 &&
                         std::all_of(production_report.metadata.file_records.begin(),
                                     production_report.metadata.file_records.end(),
                                     [](const auto& record) {
                                         return record.previous_hash_index == 0xffffffffU;
                                     }) &&
                         production_archive.header_sha256 == production_archive_repeat.header_sha256 &&
                         production_archive.archive_sha256 == production_archive_repeat.archive_sha256 &&
                         production_extraction.file_count == production_archive.record_count &&
                         production_extraction.total_size == production_archive.payload_bytes &&
                         production_extraction_hashes_match &&
                         rb4pc::inspector::murmur_hash3_x86_32(
                             "pc/songs_download/abcdefu/abcdefu.mogg", 0x9520e3c4U) == 0x4e7023f7U &&
                         production_report.metadata.file_records.size() == 8 &&
                         production_report.metadata.file_records[0].path.ends_with(".mogg.dta_dta_pc") &&
                         production_report.metadata.file_records[1].path.ends_with(".moggsong_dta_pc") &&
                         production_report.metadata.file_records[2].path.ends_with(".rbmid_pc") &&
                         production_report.metadata.file_records[3].path.ends_with(".rbsong") &&
                         production_report.metadata.file_records[4].path.ends_with(".songdta_pc") &&
                         production_report.metadata.file_records[5].path.ends_with(".png_pc") &&
                         production_report.metadata.file_records[6].path.ends_with(".mogg") &&
                         production_report.metadata.file_records[7].path.ends_with("gtrrhythm.csv_pc") &&
                         production_report.metadata.unknown_08 != pc_archive_report.metadata.unknown_08 &&
                         std::none_of(production_report.metadata.file_records.begin(),
                                      production_report.metadata.file_records.end(),
                                      [](const auto& record) {
                                          return record.path.ends_with(".json") ||
                                                 record.path.ends_with(".mogg.dta") ||
                                                 record.path.ends_with("notes.mid");
                                      }) &&
                         production_catalog.records == 8 &&
                         incomplete_production_rejected && incomplete_production_clean,
                     "production PC HDR/ARK allowlist validation mismatch");
    passed &= expect(minimal_production_archive.record_count == 6 &&
                         minimal_production_report.metadata.file_records.size() == 6 &&
                         minimal_production_archive.verification.content_verified &&
                         minimal_production_archive.verification.forge_custom_required_present.size() == 6 &&
                         minimal_production_archive.verification.forge_custom_required_missing.empty() &&
                         minimal_production_archive.verification.variable_observed_present.empty() &&
                         minimal_install_result.installed_files.size() == 2 &&
                         minimal_install_result.post_install_verified &&
                         minimal_install_result.verified_songs == 1 &&
                         minimal_installed_catalog.ready_songs == 1 &&
                         minimal_installed_catalog.songs[0].core_content_complete &&
                         !minimal_installed_catalog.songs[0].extension_records.contains(".csv_pc") &&
                         minimal_install_collision_rejected &&
                         rb4pc::inspector::sha256_file(minimal_install_target / "synthart_pc.hdr") ==
                             minimal_production_archive.header_sha256 &&
                         rb4pc::inspector::sha256_file(minimal_install_target / "synthart_pc_0.ark") ==
                             minimal_production_archive.archive_sha256.at(0),
                     "template-free six-family installation mismatch");    passed &= expect(install_plan.operations.size() == 2 && install_plan.collisions == 0 &&
                         install_plan.operations[0].sha256.size() == 64 &&
                         install_plan_json.find("\"schemaVersion\": 2") != std::string::npos &&
                         install_plan_json.find("\"sha256\": \"") != std::string::npos &&
                         install_result.installed_files.size() == 2 &&
                         install_result.installed_sha256.size() == 2 &&
                         install_result.installed_bytes == production_archive.payload_bytes +
                             std::filesystem::file_size(production_archive.header) &&
                         install_result.verified_songs == 1 && install_result.post_install_verified &&
                         installed_catalog.ready_songs == 1 && installed_catalog.songs[0].core_content_complete &&
                         installed_header_hash == production_archive.header_sha256 &&
                         installed_archive_hash == production_archive.archive_sha256.at(0) &&
                         install_collision_rejected && install_collision_preserved,
                     "transactional song-package installation mismatch");
    passed &= expect(pc_archive.record_count == 15 && pc_archive.payload_bytes != 0 &&
                         pc_archive_report.metadata.version == 10 &&
                         pc_archive_report.metadata.hash_index_validated &&
                         pc_archive_report.metadata.archives.size() == 1 &&
                         pc_archive_report.metadata.archives[0].name == "synthart_pc_0.ark" &&
                         pc_archive_report.metadata.archives[0].declared_size == pc_archive.payload_bytes &&
                         pc_archive_report.metadata.file_records.size() == pc_archive.record_count &&
                         pc_archive_report.record_locations.size() == pc_archive.record_count &&
                         pc_archive.header_sha256 == pc_archive_repeat.header_sha256 &&
                         pc_archive.archive_sha256 == pc_archive_repeat.archive_sha256 &&
                         pc_archive.verification.content_verified &&
                         pc_archive.verification.verified_records == pc_archive.record_count &&
                         pc_archive.verification.verified_payload_bytes == pc_archive.payload_bytes &&
                         pc_archive_verification.content_verified &&
                         pc_archive_verification.universal_observed_present ==
                             std::vector<std::string>({".dta_dta_pc", ".mogg", ".moggsong_dta_pc", ".png_pc", ".rbmid_pc", ".rbsong", ".songdta_pc"}) &&
                         pc_archive_verification.universal_observed_missing ==
                             std::vector<std::string>({".fusion_dta_pc", ".licks_pc", ".mid_pc", ".midisong_dta_pc", ".midisong_pc", ".multifusion_pc"}) &&
                         pc_archive_verification.variable_observed_present == std::vector<std::string>({".csv_pc"}) &&
                         pc_archive_verification.forge_custom_required_present ==
                             std::vector<std::string>({".dta_dta_pc", ".mogg", ".moggsong_dta_pc", ".rbmid_pc", ".rbsong", ".songdta_pc"}) &&
                         pc_archive_verification.forge_custom_required_missing.empty() &&
                         pc_archive_verification.forge_custom_conditional_present ==
                             std::vector<std::string>({".png_pc"}) &&
                         pc_archive_verification.forge_custom_conditional_missing.empty() &&
                         tampered_pc_archive_rejected &&
                         pc_archive_split.archives.size() > 1 &&
                         pc_archive_split_report.archives.size() == pc_archive_split.archives.size() &&
                         pc_asset_catalog.valid_headers == 1 && pc_asset_catalog.invalid_headers == 0 &&
                         pc_asset_catalog.records == 15 && pc_asset_catalog.intermediate_path_records >= 3 &&
                         pc_asset_catalog.categories.at("audio") == 1 &&
                         pc_asset_catalog.categories.at("texture") == 1 &&
                         pc_asset_catalog.unknown_extensions.at(".json") == 3 &&
                         pc_asset_catalog_json.find("\"schemaVersion\": 1") != std::string::npos &&
                         pc_audio_catalog.valid_headers == 1 && pc_audio_catalog.audio_records == 1 &&
                         pc_audio_catalog.mogg_records == 1 && pc_audio_catalog.mogg_version_10 == 1 &&
                         pc_audio_catalog.mogg_embedded_ogg == 1 && pc_audio_catalog.unreadable_records == 0 &&
                         pc_audio_catalog_json.find("\"embeddedOgg\": 1") != std::string::npos &&
                         pc_character_catalog.valid_headers == 1 && pc_character_catalog.records == 2 &&
                         pc_character_catalog.unreadable_records == 0 &&
                         pc_character_catalog.families.at("charanim").first_four_bytes.at("43484152") == 1 &&
                         pc_character_catalog.families.at("skel").first_four_bytes.at("534b454c") == 1 &&
                         pc_character_catalog.families.at("charanim").first_u32_le.size() == 1 &&
                         pc_character_catalog.families.at("charanim").prefix_u32_fields.at(0).observed == 1 &&
                         pc_character_catalog.families.at("charanim").prefix_u32_fields.at(0).distinct_values.size() == 1 &&
                         pc_character_catalog.families.at("charanim").prefix_u32_fields.at(8).values_within_record == 0 &&
                         pc_character_catalog.families.at("charanim").records_with_ascii_strings == 1 &&
                         pc_character_catalog.families.at("charanim").ascii_strings == 1 &&
                         pc_character_catalog.families.at("charanim").maximum_ascii_string_length == 13 &&
                         pc_character_catalog_json.find("\"schemaVersion\": 4") != std::string::npos &&
                         pc_character_catalog_json.find("\"prefixU32Fields\"") != std::string::npos &&
                         pc_character_catalog_json.find("\"candidateFields\"") != std::string::npos &&
                         pc_character_catalog_json.find("\"asciiSignals\"") != std::string::npos &&
                         pc_metadata_catalog.valid_headers == 1 && pc_metadata_catalog.records == 2 &&
                         pc_metadata_catalog.unreadable_records == 0 &&
                         pc_metadata_catalog.families.at("songdta_pc").records == 1 &&
                         pc_metadata_catalog.families.at("songdta_pc").headers_observed == 1 &&
                         pc_metadata_catalog.families.at("songdta_pc").minimum_records_per_header == 1 &&
                         pc_metadata_catalog.families.at("songdta_pc").maximum_records_per_header == 1 &&
                         pc_metadata_catalog.families.at("rbsong").records_with_ascii == 1 &&
                         pc_metadata_catalog.families.at("rbsong").prefix_u32_fields.at(0).observed == 1 &&
                         pc_metadata_catalog.families.at("rbsong").prefix_u32_fields.at(0).headers_constant == 1 &&
                         pc_metadata_catalog.families.at("songdta_pc").prefix_u32_fields.at(0).distinct_values.size() == 1 &&
                         pc_metadata_catalog.families.at("songdta_pc").prefix_u32_fields.at(0).nonzero_values == 1 &&
                         pc_metadata_catalog.families.at("songdta_pc").prefix_u32_fields.at(0).values_within_record_bounds == 1 &&
                         pc_metadata_catalog.families.at("songdta_pc").prefix_u32_fields.at(0).values_within_profile_prefix == 1 &&
                         pc_metadata_catalog.families.at("songdta_pc").prefix_u32_fields.at(0).values_within_payload_region == 0 &&
                         pc_metadata_catalog.families.at("songdta_pc").prefix_u32_fields.at(0).sampled_target_bytes == 1 &&
                         pc_metadata_catalog.families.at("songdta_pc").prefix_u32_fields.at(0).sampled_target_words == 1 &&
                         pc_metadata_catalog.families.at("songdta_pc").prefix_u32_fields.at(0).sampled_target_zero_words == 0 &&
                         pc_metadata_catalog.families.at("songdta_pc").prefix_u32_fields.at(0).sampled_target_zero_bytes == 1 &&
                         pc_metadata_catalog.families.at("songdta_pc").prefix_u32_fields.at(0).distinct_header_constants.size() == 1 &&
                         pc_metadata_catalog.families.at("songdta_pc").cross_header_constant_fields ==
                             pc_metadata_catalog.families.at("songdta_pc").prefix_u32_fields.size() &&
                         pc_metadata_catalog.profiled_fields() == pc_metadata_catalog.classified_fields() &&
                         pc_metadata_catalog.evidence_classification_complete() &&
                         pc_metadata_catalog.bounded_offset_fields() ==
                             pc_metadata_catalog.region_classified_bounded_offset_fields() &&
                         pc_metadata_catalog.bounded_offset_region_classification_complete() &&
                         pc_metadata_catalog.fully_sampled_target_fields() ==
                             pc_metadata_catalog.classified_sampled_target_fields() &&
                         pc_metadata_catalog.sampled_target_classification_complete() &&
                         pc_metadata_catalog.bounded_second_hop_fields() ==
                             pc_metadata_catalog.region_classified_second_hop_fields() &&
                         pc_metadata_catalog.second_hop_region_classification_complete() &&
                         pc_metadata_catalog_json.find("\"schemaVersion\": 20") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"headerCoverage\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"evidenceScope\": \"singleRecord\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"evidenceScopeFields\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"singleRecord\": [0") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"singleHeader\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"multiHeader\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"valueVariation\": \"constant\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"valueVariationFields\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"repeated\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"allDistinct\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"boundedOffset\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"boundedPrefixOffset\": [0]") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"boundedPayloadOffset\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"boundedMixedRegionOffset\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"alignedBoundedOffset\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"sampledByteTarget\": [0]") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"sampledWordTarget\": [0]") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"sampledTargetByteZero\": [0]") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"sampledTargetBytePrintable\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"sampledTargetByteOtherOrMixed\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"sampledTargetWordBoundedOffset\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"sampledTargetWordAlignedBoundedOffset\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"sampledTargetWordPrefixOffset\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"sampledTargetWordPayloadOffset\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"sampledTargetWordMixedRegionOffset\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"headerStability\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"crossHeaderConstant\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"fieldEvidence\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"headerVariantConstant\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"recordVariable\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"incompleteHeaderCoverage\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"candidateFields\"") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"evidenceClassificationComplete\": true") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"boundedOffsetRegionClassificationComplete\": true") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"sampledTargetClassificationComplete\": true") != std::string::npos &&
                         pc_metadata_catalog_json.find("\"secondHopRegionClassificationComplete\": true") != std::string::npos &&
                         pc_corpus_audit.complete() && pc_corpus_publication.audit.complete() &&
                         !pc_corpus_incomplete_evidence.metadata.evidence_classification_complete() &&
                         !pc_corpus_incomplete_evidence.complete() &&
                         !pc_corpus_incomplete_regions.metadata.bounded_offset_region_classification_complete() &&
                         !pc_corpus_incomplete_regions.complete() &&
                         !pc_corpus_incomplete_sampled_targets.metadata.sampled_target_classification_complete() &&
                         !pc_corpus_incomplete_sampled_targets.complete() &&
                         !pc_corpus_incomplete_second_hop.metadata.second_hop_region_classification_complete() &&
                         !pc_corpus_incomplete_second_hop.complete() &&
                         pc_corpus_audit.metadata.records == 2 &&
                         pc_corpus_audit.consistent_header_counts() &&
                         pc_corpus_audit_json.find("\"schemaVersion\": 10") != std::string::npos &&
                         pc_corpus_audit_json.find("\"consistentHeaderCounts\": true") != std::string::npos &&
                         pc_corpus_audit_json.find("\"metadataEvidenceComplete\": true") != std::string::npos &&
                         pc_corpus_audit_json.find("\"metadataBoundedOffsetRegionsComplete\": true") != std::string::npos &&
                         pc_corpus_audit_json.find("\"metadataSampledTargetsComplete\": true") != std::string::npos &&
                         pc_corpus_audit_json.find("\"metadataSecondHopRegionsComplete\": true") != std::string::npos &&
                         pc_corpus_audit_json.find("\"evidenceClassificationComplete\": true") != std::string::npos &&
                         pc_corpus_audit_json.find("\"metadata\"") != std::string::npos &&
                         std::filesystem::is_regular_file(pc_corpus_audit_output / "summary.json") &&
                         std::filesystem::is_regular_file(pc_corpus_audit_output / "assets.json") &&
                         std::filesystem::is_regular_file(pc_corpus_audit_output / "audio.json") &&
                         std::filesystem::is_regular_file(pc_corpus_audit_output / "characters.json") &&
                         std::filesystem::is_regular_file(pc_corpus_audit_output / "metadata.json") &&
                         std::all_of(pc_archive_split_report.record_locations.begin(),
                                     pc_archive_split_report.record_locations.end(),
                                     [](const auto& location) { return location.has_value(); }) &&
                         std::all_of(pc_archive_report.record_locations.begin(),
                                     pc_archive_report.record_locations.end(),
                                     [](const auto& location) { return location.has_value(); }),
                     "generated PC HDR/ARK validation mismatch");

    passed &= expect(canonical_metadata.short_name == "metadata_song" && canonical_metadata.title == "Test Song" &&
                         canonical_metadata.artist == "Test Artist" && canonical_metadata.album == "Test Album" &&
                         canonical_metadata.genre == "Rock" && canonical_metadata.year == 2026 &&
                         canonical_metadata.preview_start_ms == 12345 && std::filesystem::exists(metadata_conversion.manifest) &&
                         !metadata_conversion.source_sha256.empty() && !metadata_conversion.destination_sha256.empty() &&
                         metadata_overwrite_rejected,
                     "song metadata conversion writes, rereads, hashes, and refuses overwrite");
    passed &= expect(metadata_batch.items.size() == 2 && std::filesystem::is_regular_file(metadata_batch.summary) &&
                         std::all_of(metadata_batch.items.begin(), metadata_batch.items.end(), [&](const auto& item) {
                             return rb4pc::builder::read_canonical_song_metadata(metadata_batch.directory / item.metadata_relative_path) == item.metadata;
                         }),
                     "song metadata batch publishes only verified canonical metadata");
    passed &= expect(duplicate_batch_rejected && !std::filesystem::exists(directory / "duplicate-output"),
                     "song metadata batch rejects duplicate short names before publishing");
    passed &= expect(native_mix_source_tree == native_mix_binary_tree &&
                         native_mix_dta.node_count == 18 &&
                         native_mix_dta.destination_sha256 == "69931ef17b5ea2f96e820b54765e2f029e892e3d9742bafb1fe31d93f1fa62ec" &&
                         std::filesystem::is_regular_file(native_mix_dta.manifest) &&
                         malformed_native_dta_rejected && malformed_native_dta_clean,
                     "native MOGG DTA v3 writer mismatch");
    passed &= expect(native_moggsong_read == native_moggsong_expected &&
                         native_moggsong.destination_sha256 == "beacd4d195d286473d0cd3601834be9339d1ab8074b4d19aa1aabf0be0f5771f" &&
                         std::filesystem::is_regular_file(native_moggsong.manifest),
                     "native moggsong writer matches the independently generated ForgeTool fixture");
    passed &= expect(native_songdata_read == native_songdata_expected &&
                         native_songdata_written.destination_sha256 == "fdae74acf355f97f50c01b5342f0774cece050c4dd7529f9554167d554aea3f7" &&
                         native_songdata_roundtrip.destination_sha256 == native_songdata_written.destination_sha256 &&
                         rb4pc::builder::format_json(native_songdata_read).find("The Memory Remains") != std::string::npos,
                     "native songdata writer matches the independently reproduced 1202-byte fixture");    passed &= expect(native_ini_read.name == "Native Test" && native_ini_read.artist == "Test Artist" &&
                         native_ini_read.song_id == 424242 && native_ini_read.song_length == 180000.0F &&
                         native_ini_read.preview_start == 10000.0F && native_ini_read.preview_end == 40000.0F &&
                         native_ini_read.guitar_rank == 150.0F && native_ini_read.vocal_parts == 2 && native_ini_read.cover &&
                         native_ini_read.type == 11 && native_ini_read.version == -1 && native_ini_read.game_origin == "ugc_plus" &&
                         !native_ini_conversion.source_sha256.empty() && !native_ini_conversion.defaulted_fields.empty() &&
                         missing_native_required_rejected && !std::filesystem::exists(directory / "invalid-native.songdta_pc"),
                     "song.ini native conversion requires identity/timing and records deterministic defaults");    std::filesystem::remove_all(directory);
    return passed ? 0 : 1;
}

