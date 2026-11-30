#include "rb4pc/runtime/song_directory.hpp"

#include "rb4pc/builder/native_dta.hpp"

#include "rb4pc/inspector/sha256.hpp"
#include "rb4pc/inspector/native_rbsong.hpp"
#include "rb4pc/inspector/native_csv.hpp"
#include "rb4pc/runtime/rbmid_parser.hpp"
#include "rb4pc/runtime/mogg_parser.hpp"
#include "rb4pc/runtime/mogg_mix.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <regex>
#include <stdexcept>
#include <set>
#include <vector>

namespace rb4pc::runtime {

SongDirectoryFiles resolve_song_directory(const std::filesystem::path& directory) {
    if (!std::filesystem::is_directory(directory)) throw std::runtime_error("song path is not a directory");
    const auto normalized = std::filesystem::weakly_canonical(directory);
    const auto short_name = normalized.filename().string();
    if (short_name.empty()) throw std::runtime_error("song directory has no short name");
    SongDirectoryFiles result;
    result.directory = normalized;
    result.midi = normalized / "notes.mid";
    result.mogg = normalized / (short_name + ".mogg");
    result.mix_metadata = normalized / (short_name + ".mogg.dta");
    result.manifest = normalized / "session.json";
    if (!std::filesystem::is_regular_file(result.midi) ||
        !std::filesystem::is_regular_file(result.mogg) ||
        !std::filesystem::is_regular_file(result.mix_metadata))
        throw std::runtime_error("song directory is missing notes.mid, <shortname>.mogg, or <shortname>.mogg.dta");
    if (!std::filesystem::is_regular_file(result.manifest))
        throw std::runtime_error("song directory is missing session.json");
    std::ifstream manifest_input(result.manifest, std::ios::binary);
    const std::string manifest{std::istreambuf_iterator<char>(manifest_input),
                               std::istreambuf_iterator<char>()};
    const std::regex hashes_pattern(
        R"regex("hashes"\s*:\s*\{\s*"midi"\s*:\s*"([0-9a-f]{64})"\s*,\s*"mogg"\s*:\s*"([0-9a-f]{64})"\s*,\s*"mixMetadata"\s*:\s*"([0-9a-f]{64})"\s*\})regex");
    std::smatch hashes;
    if (!std::regex_search(manifest, hashes, hashes_pattern))
        throw std::runtime_error("song session manifest has no valid hash set");
    if (inspector::sha256_file(result.midi) != hashes[1].str() ||
        inspector::sha256_file(result.mogg) != hashes[2].str() ||
        inspector::sha256_file(result.mix_metadata) != hashes[3].str())
        throw std::runtime_error("song directory content does not match session.json hashes");
    result.integrity_verified = true;
    const std::regex schema_key_pattern(R"regex("schemaVersion"\s*:)regex");
    const std::regex schema_pattern(R"regex("schemaVersion"\s*:\s*([0-9]+))regex");
    std::smatch schema;
    const auto has_schema_key = std::regex_search(manifest, schema_key_pattern);
    const auto has_valid_schema = std::regex_search(manifest, schema, schema_pattern);
    if (has_schema_key && !has_valid_schema)
        throw std::runtime_error("song session manifest has a malformed schema version");
    const auto schema_version = has_valid_schema ? std::stoi(schema[1].str()) : 0;
    const auto legacy_schema = schema_version >= 0 && schema_version <= 18;
    const auto native_mix_schema = schema_version >= 19 && schema_version <= 26;
    const auto native_mix_audio_schema = schema_version >= 33 && schema_version <= 34;
    const auto rbvr_native_mix_schema = schema_version >= 35 && schema_version <= 42;
    const auto rbvr_native_mix_audio_schema = schema_version >= 49 && schema_version <= 50;
    const auto generated_rbsong_schema = schema_version >= 51 && schema_version <= 54;
    const auto generated_rbsong_audio_schema = schema_version >= 59 && schema_version <= 62;
    const auto rbvr_schema = rbvr_native_mix_schema || rbvr_native_mix_audio_schema ||
                             generated_rbsong_schema || generated_rbsong_audio_schema;
    if (!legacy_schema && !native_mix_schema && !native_mix_audio_schema && !rbvr_schema)
        throw std::runtime_error("song session manifest uses an unsupported schema version");
    const auto feature_schema_version = generated_rbsong_audio_schema ? schema_version - 52 :
                                        generated_rbsong_schema ? schema_version - 44 :
                                        rbvr_native_mix_audio_schema ? schema_version - 40 :
                                        rbvr_native_mix_schema ? schema_version - 32 :
                                        native_mix_audio_schema ? schema_version - 24 :
                                        native_mix_schema ? schema_version - 16 :
                                        schema_version >= 11 ? schema_version - 8 : schema_version;
    const auto expects_audio = (schema_version >= 11 && schema_version <= 18) ||
                               native_mix_audio_schema || rbvr_native_mix_audio_schema ||
                               generated_rbsong_audio_schema;
    const auto expects_native_mix = native_mix_schema || native_mix_audio_schema || rbvr_schema;
    const auto expects_native = feature_schema_version >= 3 && feature_schema_version <= 10;
    const std::regex native_key_pattern(R"regex("native"\s*:)regex");
    const auto has_native_key = std::regex_search(manifest, native_key_pattern);
    const std::regex rbmid_format_pattern(R"regex("rbmidFormat"\s*:\s*47)regex");
    const std::regex rbmid_format_field_pattern(R"regex("rbmidFormat"\s*:\s*47\s*,\s*)regex");
    const auto has_rbmid_format_47 = std::regex_search(manifest, rbmid_format_pattern);
    const auto native_manifest = std::regex_replace(manifest, rbmid_format_field_pattern, "");
    const std::regex native_pattern(
        R"regex("native"\s*:\s*\{\s*"rbmid"\s*:\s*"([^"]+)"\s*,\s*"rbmidSha256"\s*:\s*"([0-9a-f]{64})"\s*,\s*"moggsongMetadata"\s*:\s*"([^"]+)"\s*,\s*"moggsongMetadataSha256"\s*:\s*"([0-9a-f]{64})"\s*,\s*"moggsongManifest"\s*:\s*"([^"]+)"\s*,\s*"moggsongManifestSha256"\s*:\s*"([0-9a-f]{64})"\s*\})regex");
    std::smatch native;
    const auto has_valid_native = std::regex_search(native_manifest, native, native_pattern);
    if (has_native_key && !has_valid_native)
        throw std::runtime_error("song native-conversion manifest is malformed");
    if (has_native_key && rbvr_schema != has_rbmid_format_47)
        throw std::runtime_error("song native RBMID format claim does not match the session manifest schema");
    if (expects_native != has_native_key)
        throw std::runtime_error("song native conversion does not match the session manifest schema");
    if (has_valid_native) {
        const auto expected_rbmid = short_name + ".rbmid_pc";
        const auto expected_moggsong = short_name + ".moggsong_dta_pc";
        const auto expected_moggsong_manifest = expected_moggsong + ".rb4pc-conversion.json";
        if (native[1].str() != expected_rbmid || native[3].str() != expected_moggsong ||
            native[5].str() != expected_moggsong_manifest)
            throw std::runtime_error("song native-conversion manifest uses unexpected filenames");
        result.native_rbmid = normalized / expected_rbmid;
        result.native_moggsong_metadata = normalized / expected_moggsong;
        result.native_moggsong_manifest = normalized / expected_moggsong_manifest;
        if (!std::filesystem::is_regular_file(*result.native_rbmid) ||
            !std::filesystem::is_regular_file(*result.native_moggsong_metadata) ||
            !std::filesystem::is_regular_file(*result.native_moggsong_manifest) ||
            inspector::sha256_file(*result.native_rbmid) != native[2].str() ||
            inspector::sha256_file(*result.native_moggsong_metadata) != native[4].str() ||
            inspector::sha256_file(*result.native_moggsong_manifest) != native[6].str())
            throw std::runtime_error("song native-conversion content does not match session.json hashes");
        const auto rbmid = parse_rbmid_structural_prefix(*result.native_rbmid);
        const auto expected_rbmid_format = rbvr_schema ? RBMidFormat::rbvr : RBMidFormat::rb4;
        if (rbmid.header.format != expected_rbmid_format || rbmid.remaining_bytes != 0 ||
            rbmid.file_end_offset != rbmid.header.file_size)
            throw std::runtime_error("song native RBMID fails strict exact-EOF validation");
        result.native_integrity_verified = true;
    }
    const std::regex native_mix_key_pattern(R"regex("nativeMix"\s*:)regex");
    const auto has_native_mix_key = std::regex_search(manifest, native_mix_key_pattern);
    const std::regex native_mix_pattern(
        R"regex("nativeMix"\s*:\s*\{\s*"file"\s*:\s*"([^"]+)"\s*,\s*"sha256"\s*:\s*"([0-9a-f]{64})"\s*,\s*"manifest"\s*:\s*"([^"]+)"\s*,\s*"manifestSha256"\s*:\s*"([0-9a-f]{64})"\s*,\s*"sourceSha256"\s*:\s*"([0-9a-f]{64})"\s*\})regex");
    std::smatch native_mix;
    const auto has_valid_native_mix = std::regex_search(manifest, native_mix, native_mix_pattern);
    if (has_native_mix_key && !has_valid_native_mix)
        throw std::runtime_error("song native mix manifest is malformed");
    if (expects_native_mix != has_native_mix_key)
        throw std::runtime_error("native mix metadata does not match the session manifest schema");
    if (has_valid_native_mix) {
        const auto expected_native_mix = short_name + ".mogg.dta_dta_pc";
        const auto expected_native_mix_manifest = expected_native_mix + ".rb4pc-conversion.json";
        if (native_mix[1].str() != expected_native_mix ||
            native_mix[3].str() != expected_native_mix_manifest ||
            native_mix[5].str() != hashes[3].str())
            throw std::runtime_error("native mix manifest uses unexpected filenames or source hash");
        result.native_mix_metadata = normalized / expected_native_mix;
        result.native_mix_manifest = normalized / expected_native_mix_manifest;
        if (!std::filesystem::is_regular_file(*result.native_mix_metadata) ||
            !std::filesystem::is_regular_file(*result.native_mix_manifest) ||
            inspector::sha256_file(*result.native_mix_metadata) != native_mix[2].str() ||
            inspector::sha256_file(*result.native_mix_manifest) != native_mix[4].str())
            throw std::runtime_error("native mix content does not match session.json hashes");
        const auto native_document = builder::parse_native_dta_v3(*result.native_mix_metadata);
        if (native_document != builder::parse_plaintext_dta(result.mix_metadata))
            throw std::runtime_error("native mix metadata is not semantically equal to its plaintext source");
        const auto serialized = builder::serialize_native_dta_v3(native_document);
        std::ifstream native_mix_input(*result.native_mix_metadata, std::ios::binary);
        const std::vector<char> stored{std::istreambuf_iterator<char>(native_mix_input),
                                       std::istreambuf_iterator<char>()};
        const auto bytes_match = serialized.size() == stored.size() &&
            std::equal(serialized.begin(), serialized.end(), stored.begin(),
                       [](const unsigned char left, const char right) {
                           return left == static_cast<unsigned char>(right);
                       });
        if (native_mix_input.bad() || !bytes_match)
            throw std::runtime_error("native mix metadata fails canonical byte-for-byte validation");
        result.native_mix_integrity_verified = true;
    }
    const auto expects_songdata = feature_schema_version >= 5 && feature_schema_version <= 10;
    const std::regex songdata_key_pattern(R"regex("songData"\s*:)regex");
    const auto has_songdata_key = std::regex_search(manifest, songdata_key_pattern);
    const std::regex songdata_pattern(
        R"regex("songData"\s*:\s*\{\s*"file"\s*:\s*"([^"]+)"\s*,\s*"sha256"\s*:\s*"([0-9a-f]{64})"\s*,\s*"manifest"\s*:\s*"([^"]+)"\s*,\s*"manifestSha256"\s*:\s*"([0-9a-f]{64})"\s*,\s*"sourceSha256"\s*:\s*"([0-9a-f]{64})"\s*\})regex");
    std::smatch songdata;
    const auto has_valid_songdata = std::regex_search(manifest, songdata, songdata_pattern);
    if (has_songdata_key && !has_valid_songdata)
        throw std::runtime_error("song native songdata manifest is malformed");
    if (expects_songdata != has_songdata_key)
        throw std::runtime_error("songdata does not match the session manifest schema");
    if (has_valid_songdata) {
        const auto expected_songdata = short_name + ".songdta_pc";
        const auto expected_songdata_manifest = expected_songdata + ".rb4pc-conversion.json";
        if (songdata[1].str() != expected_songdata || songdata[3].str() != expected_songdata_manifest)
            throw std::runtime_error("songdata manifest uses unexpected filenames");
        result.native_songdata = normalized / expected_songdata;
        result.native_songdata_manifest = normalized / expected_songdata_manifest;
        if (!std::filesystem::is_regular_file(*result.native_songdata) ||
            !std::filesystem::is_regular_file(*result.native_songdata_manifest) ||
            std::filesystem::file_size(*result.native_songdata) != 1202 ||
            inspector::sha256_file(*result.native_songdata) != songdata[2].str() ||
            inspector::sha256_file(*result.native_songdata_manifest) != songdata[4].str())
            throw std::runtime_error("songdata content does not match session.json hashes");
        result.songdata_integrity_verified = true;
    }
    const auto expects_rbsong = feature_schema_version >= 7 && feature_schema_version <= 10;
    const auto expects_generated_rbsong = generated_rbsong_schema || generated_rbsong_audio_schema;
    const std::regex rbsong_key_pattern(R"regex("rbsong"\s*:)regex");
    const auto has_rbsong_key = std::regex_search(manifest, rbsong_key_pattern);
    const std::regex preserved_rbsong_pattern(
        R"regex("rbsong"\s*:\s*\{\s*"file"\s*:\s*"([^"]+)"\s*,\s*"sha256"\s*:\s*"([0-9a-f]{64})"\s*,\s*"sourceSha256"\s*:\s*"([0-9a-f]{64})"\s*\})regex");
    const std::regex generated_rbsong_pattern(
        R"regex("rbsong"\s*:\s*\{\s*"file"\s*:\s*"([^"]+)"\s*,\s*"sha256"\s*:\s*"([0-9a-f]{64})"\s*,\s*"contract"\s*:\s*"forge-custom-v14-20"\s*,\s*"generatedFromMidi"\s*:\s*true\s*,\s*"midiSha256"\s*:\s*"([0-9a-f]{64})"\s*\})regex");
    std::smatch preserved_rbsong;
    std::smatch generated_rbsong;
    const auto has_preserved_rbsong = std::regex_search(manifest, preserved_rbsong, preserved_rbsong_pattern);
    const auto has_generated_rbsong = std::regex_search(manifest, generated_rbsong, generated_rbsong_pattern);
    if (has_rbsong_key && has_preserved_rbsong == has_generated_rbsong)
        throw std::runtime_error("song native rbsong manifest is malformed or has ambiguous provenance");
    if (expects_rbsong != has_rbsong_key || expects_generated_rbsong != has_generated_rbsong)
        throw std::runtime_error("rbsong provenance does not match the session manifest schema");
    if (has_rbsong_key) {
        const auto expected_rbsong = short_name + ".rbsong";
        const auto& match = has_generated_rbsong ? generated_rbsong : preserved_rbsong;
        if (match[1].str() != expected_rbsong)
            throw std::runtime_error("rbsong manifest uses an unexpected filename");
        if (has_generated_rbsong) {
            if (match[3].str() != hashes[1].str())
                throw std::runtime_error("generated rbsong is not bound to the assembled MIDI hash");
        } else if (match[2].str() != match[3].str()) {
            throw std::runtime_error("preserved rbsong output/source hashes differ");
        }
        result.native_rbsong = normalized / expected_rbsong;
        if (!std::filesystem::is_regular_file(*result.native_rbsong) ||
            inspector::sha256_file(*result.native_rbsong) != match[2].str())
            throw std::runtime_error("rbsong content does not match session.json hashes");
        const auto tree = inspector::read_native_rbsong_tree(*result.native_rbsong);
        if (has_generated_rbsong) {
            const auto venue = inspector::summarize_native_rbsong_venue(tree);
            const auto intensity_count = std::count_if(venue.begin(), venue.end(), [](const auto& track) {
                return track.property_name.ends_with("_intensity");
            });
            if (tree.header.resource_version != 14 || tree.header.entity_version != 20 ||
                venue.size() < 18 || intensity_count == 0)
                throw std::runtime_error("generated rbsong does not satisfy the Forge custom v14/20 contract");
        }
        const auto serialized = inspector::serialize_native_rbsong_tree(tree);
        std::ifstream rbsong_input(*result.native_rbsong, std::ios::binary);
        const std::vector<char> stored{std::istreambuf_iterator<char>(rbsong_input),
                                       std::istreambuf_iterator<char>()};
        const auto bytes_match = serialized.size() == stored.size() &&
            std::equal(serialized.begin(), serialized.end(), stored.begin(),
                       [](const std::uint8_t left, const char right) {
                           return left == static_cast<std::uint8_t>(static_cast<unsigned char>(right));
                       });
        if (rbsong_input.bad() || !bytes_match)
            throw std::runtime_error("rbsong fails lossless byte-for-byte structural validation");
        result.rbsong_integrity_verified = true;
    }
    const auto expects_csv = feature_schema_version == 9 || feature_schema_version == 10;
    const std::regex csv_key_pattern(R"regex("nativeCsv"\s*:)regex");
    const auto has_csv_key = std::regex_search(manifest, csv_key_pattern);
    const std::regex csv_section_pattern(
        R"regex("nativeCsv"\s*:\s*\{\s*"files"\s*:\s*\[([^\]]*)\]\s*\})regex");
    std::smatch csv_section;
    const auto has_valid_csv_section = std::regex_search(manifest, csv_section, csv_section_pattern);
    if (has_csv_key && !has_valid_csv_section)
        throw std::runtime_error("song native CSV manifest is malformed");
    if (expects_csv != has_csv_key)
        throw std::runtime_error("native CSV resources do not match the session manifest schema");
    if (has_valid_csv_section) {
        const std::string body = csv_section[1].str();
        const std::regex entry_pattern(
            R"regex(\{\s*"file"\s*:\s*"([^"]+)"\s*,\s*"sha256"\s*:\s*"([0-9a-f]{64})"\s*,\s*"sourceSha256"\s*:\s*"([0-9a-f]{64})"\s*\})regex");
        std::set<std::string> names;
        for (std::sregex_iterator it(body.begin(), body.end(), entry_pattern), end; it != end; ++it) {
            const auto name = (*it)[1].str();
            if ((name != "gtrrhythm.csv_pc" && name != "gtrrhythm_mutes.csv_pc") ||
                !names.insert(name).second || (*it)[2].str() != (*it)[3].str())
                throw std::runtime_error("native CSV manifest has an invalid name, duplicate, or divergent source hash");
            const auto path = normalized / name;
            if (!std::filesystem::is_regular_file(path) || inspector::sha256_file(path) != (*it)[2].str())
                throw std::runtime_error("native CSV content does not match session.json hashes");
            const auto csv = inspector::read_native_csv(path);
            const auto serialized = inspector::serialize_native_csv(csv);
            std::ifstream input(path, std::ios::binary);
            const std::vector<char> stored{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
            const auto bytes_match = serialized.size() == stored.size() &&
                std::equal(serialized.begin(), serialized.end(), stored.begin(),
                           [](const std::uint8_t left, const char right) {
                               return left == static_cast<std::uint8_t>(static_cast<unsigned char>(right));
                           });
            if (input.bad() || !bytes_match)
                throw std::runtime_error("native CSV fails lossless byte-for-byte structural validation");
            result.native_csv.push_back(path);
        }
        auto residue = std::regex_replace(body, entry_pattern, "");
        residue = std::regex_replace(residue, std::regex(R"regex([\s,]+)regex"), "");
        if (!residue.empty() || names.empty() || names.size() > 2)
            throw std::runtime_error("native CSV manifest file list is malformed or empty");
        result.csv_integrity_verified = true;
    }

    const std::regex audio_key_pattern(R"regex("nativeAudio"\s*:)regex");
    const auto has_audio_key = std::regex_search(manifest, audio_key_pattern);
    const std::regex audio_pattern(
        R"regex("nativeAudio"\s*:\s*\{\s*"report"\s*:\s*"([^"]+)"\s*,\s*"reportSha256"\s*:\s*"([0-9a-f]{64})"\s*,\s*"moggSha256"\s*:\s*"([0-9a-f]{64})"\s*,\s*"mixSha256"\s*:\s*"([0-9a-f]{64})"\s*,\s*"decodedFrames"\s*:\s*([0-9]+)\s*,\s*"nativeAudioReady"\s*:\s*true\s*\})regex");
    std::smatch audio;
    const auto has_valid_audio = std::regex_search(manifest, audio, audio_pattern);
    if (has_audio_key && !has_valid_audio)
        throw std::runtime_error("song native audio manifest is malformed");
    if (expects_audio != has_audio_key)
        throw std::runtime_error("native audio audit does not match the session manifest schema");
    if (has_valid_audio) {
        const auto expected_report = short_name + ".native-audio.json";
        if (audio[1].str() != expected_report || audio[3].str() != hashes[2].str() ||
            audio[4].str() != hashes[3].str())
            throw std::runtime_error("native audio manifest uses unexpected paths or source hashes");
        result.native_audio_report = normalized / expected_report;
        if (!std::filesystem::is_regular_file(*result.native_audio_report) ||
            inspector::sha256_file(*result.native_audio_report) != audio[2].str())
            throw std::runtime_error("native audio report does not match session.json hash");
        std::ifstream report_input(*result.native_audio_report, std::ios::binary);
        const std::string report{std::istreambuf_iterator<char>(report_input), std::istreambuf_iterator<char>()};
        const auto decoded_frames = std::stoull(audio[5].str());
        if (report.find("\"moggSha256\": \"" + audio[3].str() + "\"") == std::string::npos ||
            report.find("\"mixSha256\": \"" + audio[4].str() + "\"") == std::string::npos ||
            report.find("\"decodedFrames\": " + std::to_string(decoded_frames)) == std::string::npos ||
            report.find("\"exactDeclaredFrameCount\": true") == std::string::npos ||
            report.find("\"transportComplete\": true") == std::string::npos ||
            report.find("\"nativeAudioReady\": true") == std::string::npos)
            throw std::runtime_error("native audio report content disagrees with the song manifest");
        const auto header = parse_mogg_header(result.mogg);
        const auto vorbis = inspect_ogg_vorbis(result.mogg, header.ogg_offset);
        const auto mix = parse_mogg_mix_metadata(result.mix_metadata, vorbis.channels);
        if (header.version != 10 || !header.embedded_ogg || decoded_frames != vorbis.final_granule ||
            mix.pans.size() != vorbis.channels || mix.volumes_db.size() != vorbis.channels)
            throw std::runtime_error("native audio report fails independent structural validation");
        result.audio_integrity_verified = true;
    }

    const std::regex artwork_key_pattern(R"regex("artwork"\s*:)regex");
    const auto has_artwork_key = std::regex_search(manifest, artwork_key_pattern);
    const std::regex artwork_pattern(
        R"regex("artwork"\s*:\s*\{\s*"file"\s*:\s*"([^"]+)"\s*,\s*"sha256"\s*:\s*"([0-9a-f]{64})"\s*,\s*"conversionManifest"\s*:\s*"([^"]+)"\s*,\s*"conversionManifestSha256"\s*:\s*"([0-9a-f]{64})"\s*\})regex");
    std::smatch artwork;
    const auto has_valid_artwork = std::regex_search(manifest, artwork, artwork_pattern);
    if (has_artwork_key && !has_valid_artwork)
        throw std::runtime_error("song artwork manifest is malformed");
    if ((feature_schema_version == 2 || feature_schema_version == 4 || feature_schema_version == 6 || feature_schema_version == 8 || feature_schema_version == 10) != has_artwork_key)
        throw std::runtime_error("song artwork does not match the session manifest schema");
    if (has_valid_artwork) {
        const auto expected_artwork_name = short_name + ".png_pc";
        const auto expected_conversion_name = expected_artwork_name + ".rb4pc-conversion.json";
        if (artwork[1].str() != expected_artwork_name || artwork[3].str() != expected_conversion_name)
            throw std::runtime_error("song artwork manifest uses unexpected filenames");
        result.artwork = normalized / expected_artwork_name;
        result.artwork_conversion_manifest = normalized / expected_conversion_name;
        if (!std::filesystem::is_regular_file(*result.artwork) ||
            !std::filesystem::is_regular_file(*result.artwork_conversion_manifest) ||
            inspector::sha256_file(*result.artwork) != artwork[2].str() ||
            inspector::sha256_file(*result.artwork_conversion_manifest) != artwork[4].str())
            throw std::runtime_error("song artwork content does not match session.json hashes");
        result.artwork_integrity_verified = true;
    }
    return result;
}

} // namespace rb4pc::runtime
