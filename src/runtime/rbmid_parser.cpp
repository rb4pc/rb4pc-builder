#include "rb4pc/runtime/rbmid_parser.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace rb4pc::runtime {
namespace {

class BoundedReader {
public:
    explicit BoundedReader(const std::filesystem::path& path) {
        if (!std::filesystem::is_regular_file(path)) throw std::runtime_error("RBMID path is not a file");
        std::ifstream input(path, std::ios::binary);
        bytes_ = {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
        if (!input.eof() && input.fail()) throw std::runtime_error("could not read RBMID file");
    }

    [[nodiscard]] bool boolean(const char* field) {
        const auto value = byte();
        if (value > 1) {
            std::ostringstream message;
            message << "RBMID " << field << " is not boolean at offset " << (offset_ - 1);
            throw std::runtime_error(message.str());
        }
        return value != 0;
    }

    [[nodiscard]] std::uint8_t byte() {
        require(1, "byte");
        return static_cast<std::uint8_t>(bytes_[offset_++]);
    }

    [[nodiscard]] std::uint32_t u32() {
        require(4, "32-bit value");
        const auto value = static_cast<std::uint32_t>(static_cast<unsigned char>(bytes_[offset_])) |
            (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes_[offset_ + 1])) << 8) |
            (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes_[offset_ + 2])) << 16) |
            (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes_[offset_ + 3])) << 24);
        offset_ += 4;
        return value;
    }

    [[nodiscard]] std::int32_t i32() { return static_cast<std::int32_t>(u32()); }

    [[nodiscard]] std::uint16_t u16() {
        require(2, "16-bit value");
        const auto value = static_cast<std::uint16_t>(static_cast<unsigned char>(bytes_[offset_])) |
            static_cast<std::uint16_t>(static_cast<unsigned char>(bytes_[offset_ + 1]) << 8);
        offset_ += 2;
        return value;
    }

    [[nodiscard]] std::int16_t i16() { return static_cast<std::int16_t>(u16()); }

    [[nodiscard]] float f32() { return std::bit_cast<float>(u32()); }

    [[nodiscard]] std::string string() {
        const auto length = u32();
        require(length, "length-prefixed string");
        std::string value(bytes_.data() + offset_, bytes_.data() + offset_ + length);
        offset_ += length;
        return value;
    }

    [[nodiscard]] std::uint64_t offset() const { return offset_; }
    [[nodiscard]] std::uint64_t size() const { return bytes_.size(); }
    [[nodiscard]] std::uint64_t remaining() const { return bytes_.size() - offset_; }

private:
    void require(std::uint64_t count, const char* field) const {
        if (count > remaining()) {
            std::ostringstream message;
            message << "truncated RBMID " << field << " at offset " << offset_
                    << ": requested " << count << ", remaining " << remaining();
            throw std::runtime_error(message.str());
        }
    }

    std::vector<char> bytes_;
    std::size_t offset_ = 0;
};

RBMidFormat read_format(BoundedReader& reader) {
    const auto value = reader.u32();
    if (value != static_cast<std::uint32_t>(RBMidFormat::rb4) &&
        value != static_cast<std::uint32_t>(RBMidFormat::rbvr)) {
        std::ostringstream message;
        message << "unrecognized RBMID format value 0x" << std::hex << value;
        throw std::runtime_error(message.str());
    }
    return static_cast<RBMidFormat>(value);
}

std::string quote_json(const std::string& value) {
    std::ostringstream output;
    output << '"';
    for (const auto character : value) {
        switch (character) {
        case '"': output << "\\\""; break;
        case '\\': output << "\\\\"; break;
        case '\b': output << "\\b"; break;
        case '\f': output << "\\f"; break;
        case '\n': output << "\\n"; break;
        case '\r': output << "\\r"; break;
        case '\t': output << "\\t"; break;
        default:
            if (static_cast<unsigned char>(character) < 0x20) {
                output << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                       << static_cast<unsigned int>(static_cast<unsigned char>(character))
                       << std::dec << std::setfill(' ');
            } else output << character;
        }
    }
    output << '"';
    return output.str();
}

} // namespace

RBMidHeader parse_rbmid_header(const std::filesystem::path& path) {
    BoundedReader reader(path);
    const auto format = read_format(reader);
    return {format, reader.size()};
}

RBMidStructuralPrefix parse_rbmid_structural_prefix(const std::filesystem::path& path) {
    BoundedReader reader(path);
    RBMidStructuralPrefix result;
    result.header.format = read_format(reader);
    result.header.file_size = reader.size();
    const auto track_count = reader.u32();
    if (track_count > 10) throw std::runtime_error("RBMID lyric track count exceeds verified maximum 10");
    result.lyric_tracks.reserve(track_count);
    for (std::uint32_t track_index = 0; track_index < track_count; ++track_index) {
        RBMidLyricTrackSummary track;
        track.track_name = reader.string();
        const auto lyric_count = reader.u32();
        if (lyric_count > reader.remaining() / 8) throw std::runtime_error("RBMID lyric count exceeds remaining bounded data");
        track.lyric_count = lyric_count;
        for (std::uint32_t lyric_index = 0; lyric_index < lyric_count; ++lyric_index) {
            const auto tick = reader.u32();
            (void)reader.string();
            if (lyric_index == 0) track.first_tick = tick;
            track.last_tick = tick;
        }
        track.unknown_one = reader.i32();
        track.unknown_two = reader.i32();
        track.unknown_three = reader.byte();
        result.total_lyric_count += track.lyric_count;
        result.lyric_tracks.push_back(std::move(track));
    }
    result.drum_fills_offset = reader.offset();
    const auto drum_track_count = reader.u32();
    if (drum_track_count > track_count) throw std::runtime_error("RBMID drum-fill track count exceeds lyric track count");
    result.drum_fill_tracks.reserve(drum_track_count);
    for (std::uint32_t track_index = 0; track_index < drum_track_count; ++track_index) {
        RBMidDrumFillTrackSummary track;
        const auto lane_count = reader.u32();
        if (lane_count > reader.remaining() / 8) throw std::runtime_error("RBMID drum lane-marker count exceeds remaining bounded data");
        track.lane_marker_count = lane_count;
        for (std::uint32_t lane_index = 0; lane_index < lane_count; ++lane_index) {
            const auto tick = reader.u32();
            (void)reader.u32();
            if (lane_index == 0) track.first_tick = tick;
            track.last_tick = tick;
        }
        const auto fill_count = reader.u32();
        if (fill_count > reader.remaining() / 9) throw std::runtime_error("RBMID drum-fill count exceeds remaining bounded data");
        track.fill_count = fill_count;
        for (std::uint32_t fill_index = 0; fill_index < fill_count; ++fill_index) {
            const auto start_tick = reader.u32();
            const auto end_tick = reader.u32();
            const auto is_big_rock_ending = reader.byte();
            if (is_big_rock_ending > 1) throw std::runtime_error("RBMID drum-fill BRE flag is not boolean");
            if (end_tick < start_tick) throw std::runtime_error("RBMID drum-fill end tick precedes start tick");
            if (track.lane_marker_count == 0 && fill_index == 0) track.first_tick = start_tick;
            track.last_tick = std::max(track.last_tick, end_tick);
            track.big_rock_ending_count += is_big_rock_ending;
        }
        result.total_drum_lane_marker_count += track.lane_marker_count;
        result.total_drum_fill_count += track.fill_count;
        result.total_big_rock_ending_count += track.big_rock_ending_count;
        result.drum_fill_tracks.push_back(track);
    }
    result.animations_offset = reader.offset();
    const auto animation_track_count = reader.u32();
    if (animation_track_count > track_count) throw std::runtime_error("RBMID animation track count exceeds lyric track count");
    result.animation_tracks.reserve(animation_track_count);
    for (std::uint32_t track_index = 0; track_index < animation_track_count; ++track_index) {
        RBMidAnimationTrackSummary track;
        track.track_name = reader.string();
        track.unknown_one = reader.i32();
        track.unknown_two = reader.i32();
        const auto event_count = reader.u32();
        if (event_count > reader.remaining() / 22) throw std::runtime_error("RBMID animation event count exceeds remaining bounded data");
        track.event_count = event_count;
        for (std::uint32_t event_index = 0; event_index < event_count; ++event_index) {
            const auto start_millis = reader.f32();
            const auto start_tick = reader.u32();
            (void)reader.u16();
            (void)reader.u16();
            (void)reader.i32();
            (void)reader.i32();
            (void)reader.i16();
            if (!std::isfinite(start_millis)) throw std::runtime_error("RBMID animation start time is not finite");
            if (event_index == 0) {
                track.first_tick = start_tick;
                track.first_millis = start_millis;
            }
            track.last_tick = start_tick;
            track.last_millis = start_millis;
        }
        track.unknown_three = reader.i32();
        result.total_animation_event_count += track.event_count;
        result.animation_tracks.push_back(std::move(track));
    }
    result.pro_markers_offset = reader.offset();
    const auto pro_marker_track_count = reader.u32();
    if (pro_marker_track_count > track_count) throw std::runtime_error("RBMID pro-marker track count exceeds lyric track count");
    result.pro_marker_tracks.reserve(pro_marker_track_count);
    for (std::uint32_t track_index = 0; track_index < pro_marker_track_count; ++track_index) {
        RBMidProMarkerTrackSummary track;
        const auto marker_count = reader.u32();
        if (marker_count > reader.remaining() / 8) throw std::runtime_error("RBMID pro-marker count exceeds remaining bounded data");
        track.marker_count = marker_count;
        std::set<std::uint32_t> flags;
        for (std::uint32_t marker_index = 0; marker_index < marker_count; ++marker_index) {
            const auto tick = reader.u32();
            const auto marker_flags = reader.u32();
            if (marker_index == 0) track.first_tick = tick;
            track.last_tick = tick;
            track.flags_union |= marker_flags;
            flags.insert(marker_flags);
        }
        track.distinct_flags.assign(flags.begin(), flags.end());
        track.unknown_one = reader.i32();
        track.unknown_two = reader.i32();
        result.total_pro_marker_count += track.marker_count;
        result.pro_marker_tracks.push_back(std::move(track));
    }
    result.lane_markers_offset = reader.offset();
    const auto lane_track_count = reader.u32();
    if (lane_track_count > track_count) throw std::runtime_error("RBMID lane-marker track count exceeds lyric track count");
    result.lane_marker_tracks.reserve(lane_track_count);
    for (std::uint32_t track_index = 0; track_index < lane_track_count; ++track_index) {
        RBMidLaneMarkerTrackSummary track;
        const auto difficulty_count = reader.u32();
        if (difficulty_count > reader.remaining() / 4) throw std::runtime_error("RBMID lane-marker difficulty count exceeds remaining bounded data");
        track.difficulty_count = difficulty_count;
        std::set<std::uint32_t> lane_masks;
        bool has_marker = false;
        for (std::uint32_t difficulty_index = 0; difficulty_index < difficulty_count; ++difficulty_index) {
            const auto marker_count = reader.u32();
            if (marker_count > reader.remaining() / 12) throw std::runtime_error("RBMID lane-marker count exceeds remaining bounded data");
            track.markers_per_difficulty.push_back(marker_count);
            for (std::uint32_t marker_index = 0; marker_index < marker_count; ++marker_index) {
                const auto start_tick = reader.u32();
                const auto end_tick = reader.u32();
                const auto lanes = reader.u32();
                if (end_tick < start_tick) throw std::runtime_error("RBMID lane-marker end tick precedes start tick");
                if (!has_marker) track.first_tick = start_tick;
                has_marker = true;
                track.last_tick = std::max(track.last_tick, end_tick);
                track.lanes_union |= lanes;
                lane_masks.insert(lanes);
                ++track.marker_count;
            }
        }
        track.distinct_lane_masks.assign(lane_masks.begin(), lane_masks.end());
        result.total_lane_marker_count += track.marker_count;
        result.lane_marker_tracks.push_back(std::move(track));
    }
    result.trill_markers_offset = reader.offset();
    const auto trill_track_count = reader.u32();
    if (trill_track_count > track_count) throw std::runtime_error("RBMID trill-marker track count exceeds lyric track count");
    result.trill_marker_tracks.reserve(trill_track_count);
    for (std::uint32_t track_index = 0; track_index < trill_track_count; ++track_index) {
        RBMidTrillMarkerTrackSummary track;
        const auto difficulty_count = reader.u32();
        if (difficulty_count > reader.remaining() / 4) throw std::runtime_error("RBMID trill-marker difficulty count exceeds remaining bounded data");
        track.difficulty_count = difficulty_count;
        std::set<std::int32_t> first_frets;
        std::set<std::int32_t> second_frets;
        bool has_marker = false;
        for (std::uint32_t difficulty_index = 0; difficulty_index < difficulty_count; ++difficulty_index) {
            const auto marker_count = reader.u32();
            if (marker_count > reader.remaining() / 16) throw std::runtime_error("RBMID trill-marker count exceeds remaining bounded data");
            track.markers_per_difficulty.push_back(marker_count);
            for (std::uint32_t marker_index = 0; marker_index < marker_count; ++marker_index) {
                const auto start_tick = reader.u32();
                const auto end_tick = reader.u32();
                const auto first_fret = reader.i32();
                const auto second_fret = reader.i32();
                if (end_tick < start_tick) throw std::runtime_error("RBMID trill-marker end tick precedes start tick");
                if (!has_marker) track.first_tick = start_tick;
                has_marker = true;
                track.last_tick = std::max(track.last_tick, end_tick);
                first_frets.insert(first_fret);
                second_frets.insert(second_fret);
                ++track.marker_count;
            }
        }
        track.distinct_first_frets.assign(first_frets.begin(), first_frets.end());
        track.distinct_second_frets.assign(second_frets.begin(), second_frets.end());
        result.total_trill_marker_count += track.marker_count;
        result.trill_marker_tracks.push_back(std::move(track));
    }
    result.drum_mixes_offset = reader.offset();
    const auto drum_mix_track_count = reader.u32();
    if (drum_mix_track_count > track_count) throw std::runtime_error("RBMID drum-mix track count exceeds lyric track count");
    result.drum_mix_tracks.reserve(drum_mix_track_count);
    for (std::uint32_t track_index = 0; track_index < drum_mix_track_count; ++track_index) {
        RBMidDrumMixTrackSummary track;
        const auto difficulty_count = reader.u32();
        if (difficulty_count > reader.remaining() / 4) throw std::runtime_error("RBMID drum-mix difficulty count exceeds remaining bounded data");
        track.difficulty_count = difficulty_count;
        std::set<std::string> distinct_text;
        bool has_event = false;
        for (std::uint32_t difficulty_index = 0; difficulty_index < difficulty_count; ++difficulty_index) {
            const auto event_count = reader.u32();
            if (event_count > reader.remaining() / 8) throw std::runtime_error("RBMID drum-mix event count exceeds remaining bounded data");
            track.events_per_difficulty.push_back(event_count);
            for (std::uint32_t event_index = 0; event_index < event_count; ++event_index) {
                const auto tick = reader.u32();
                const auto text = reader.string();
                if (!has_event) track.first_tick = tick;
                has_event = true;
                track.last_tick = tick;
                distinct_text.insert(text);
                ++track.event_count;
            }
        }
        track.distinct_text_count = distinct_text.size();
        result.total_drum_mix_event_count += track.event_count;
        result.drum_mix_tracks.push_back(std::move(track));
    }
    result.gem_tracks_offset = reader.offset();
    const auto gem_track_count = reader.u32();
    if (gem_track_count > track_count) throw std::runtime_error("RBMID gem-track count exceeds lyric track count");
    result.gem_tracks.reserve(gem_track_count);
    for (std::uint32_t track_index = 0; track_index < gem_track_count; ++track_index) {
        RBMidGemTrackSummary track;
        const auto difficulty_count = reader.u32();
        if (difficulty_count > reader.remaining() / 8) throw std::runtime_error("RBMID gem difficulty count exceeds remaining bounded data");
        track.difficulty_count = difficulty_count;
        bool has_gem = false;
        for (std::uint32_t difficulty_index = 0; difficulty_index < difficulty_count; ++difficulty_index) {
            track.difficulty_unknown_words.push_back(reader.u32());
            const auto gem_count = reader.u32();
            if (gem_count > reader.remaining() / 22) throw std::runtime_error("RBMID gem count exceeds remaining bounded data");
            track.gems_per_difficulty.push_back(gem_count);
            track.geometry_per_difficulty.emplace_back();
            track.geometry_per_difficulty.back().reserve(gem_count);
            for (std::uint32_t gem_index = 0; gem_index < gem_count; ++gem_index) {
                const auto start_millis = reader.f32();
                const auto start_tick = reader.u32();
                const auto length_millis = reader.u16();
                const auto length_ticks = reader.u16();
                const auto lanes = reader.u32();
                const auto is_hopo = reader.byte();
                const auto no_tail = reader.byte();
                const auto pro_cymbal = reader.u32();
                track.geometry_per_difficulty.back().push_back({start_millis, start_tick, length_ticks, lanes, is_hopo != 0, no_tail != 0, pro_cymbal, length_millis});
                if (!std::isfinite(start_millis)) throw std::runtime_error("RBMID gem start time is not finite");
                if (is_hopo > 1 || no_tail > 1) throw std::runtime_error("RBMID gem boolean field is not boolean");
                if (!has_gem) track.first_tick = start_tick;
                has_gem = true;
                track.last_end_tick = std::max(track.last_end_tick, start_tick + static_cast<std::uint32_t>(length_ticks));
                track.lanes_union |= lanes;
                track.pro_cymbal_union |= pro_cymbal;
                track.hopo_count += is_hopo;
                track.no_tail_count += no_tail;
                ++track.gem_count;
            }
        }
        track.hopo_threshold = reader.i32();
        result.total_gem_count += track.gem_count;
        result.gem_tracks.push_back(std::move(track));
    }
    result.overdrive_solo_offset = reader.offset();
    const auto section_track_count = reader.u32();
    if (section_track_count > track_count) throw std::runtime_error("RBMID section track count exceeds lyric track count");
    result.section_tracks.reserve(section_track_count);
    for (std::uint32_t track_index = 0; track_index < section_track_count; ++track_index) {
        RBMidSectionTrackSummary track;
        const auto difficulty_count = reader.u32();
        if (difficulty_count > reader.remaining() / 4) throw std::runtime_error("RBMID section difficulty count exceeds remaining bounded data");
        track.difficulty_count = difficulty_count;
        bool has_section = false;
        for (std::uint32_t difficulty_index = 0; difficulty_index < difficulty_count; ++difficulty_index) {
            const auto type_count = reader.u32();
            if (type_count > reader.remaining() / 4) throw std::runtime_error("RBMID section type count exceeds remaining bounded data");
            track.type_counts_per_difficulty.push_back(type_count);
            if (track.sections_per_type.size() < type_count) track.sections_per_type.resize(type_count);
            for (std::uint32_t type_index = 0; type_index < type_count; ++type_index) {
                const auto section_count = reader.u32();
                if (section_count > reader.remaining() / 8) throw std::runtime_error("RBMID section count exceeds remaining bounded data");
                track.sections_per_type[type_index] += section_count;
                for (std::uint32_t section_index = 0; section_index < section_count; ++section_index) {
                    const auto start_tick = reader.u32();
                    const auto length_ticks = reader.u32();
                    if (length_ticks > std::numeric_limits<std::uint32_t>::max() - start_tick) throw std::runtime_error("RBMID section tick range overflows");
                    if (!has_section) track.first_tick = start_tick;
                    has_section = true;
                    track.last_end_tick = std::max(track.last_end_tick, start_tick + length_ticks);
                    ++track.section_count;
                }
            }
        }
        result.total_section_count += track.section_count;
        result.section_tracks.push_back(std::move(track));
    }
    result.vocal_tracks_offset = reader.offset();
    const auto vocal_track_count = reader.u32();
    if (vocal_track_count > 4) throw std::runtime_error("RBMID vocal-track count exceeds verified maximum 4");
    result.vocal_tracks.reserve(vocal_track_count);
    for (std::uint32_t track_index = 0; track_index < vocal_track_count; ++track_index) {
        RBMidVocalTrackSummary track;
        const auto read_phrase_markers = [&](const char* label,
                                              std::vector<RBMidVocalPhrase>& phrases) {
            const auto phrase_count = reader.u32();
            if (phrase_count > reader.remaining() / 49) throw std::runtime_error(std::string("RBMID ") + label + " count exceeds remaining bounded data");
            phrases.reserve(phrase_count);
            for (std::uint32_t unknown_index = 0; unknown_index < phrase_count; ++unknown_index) {
                RBMidVocalPhrase phrase;
                phrase.start_millis = reader.f32();
                phrase.length_millis = reader.f32();
                phrase.start_tick = reader.u32();
                phrase.length_ticks = reader.u32();
                phrase.unknown_index_a = reader.i32();
                phrase.unknown_index_b = reader.i32();
                phrase.pitched = reader.boolean("phrase pitched flag");
                phrase.unpitched = reader.boolean("phrase unpitched flag");
                for (auto& padding : phrase.padding) {
                    padding = reader.byte();
                    track.nonzero_phrase_padding_byte_count += padding != 0;
                }
                phrase.low_note = reader.f32();
                phrase.high_note = reader.f32();
                phrase.unknown_byte = reader.byte();
                phrase.percussion = reader.boolean("phrase percussion flag");
                const auto trailing_zero_a = reader.i32();
                const auto trailing_zero_b = reader.i32();
                if (trailing_zero_a != 0 || trailing_zero_b != 0) throw std::runtime_error("RBMID phrase trailing constants are not zero");
                if (!std::isfinite(phrase.start_millis) || !std::isfinite(phrase.length_millis) ||
                    !std::isfinite(phrase.low_note) || !std::isfinite(phrase.high_note))
                    throw std::runtime_error("RBMID phrase contains non-finite float");
                phrases.push_back(std::move(phrase));
            }
            return static_cast<std::size_t>(phrase_count);
        };
        track.fake_phrase_count = read_phrase_markers("fake phrase", track.fake_phrases);
        track.authored_phrase_count = read_phrase_markers("authored phrase", track.authored_phrases);
        const auto note_count = reader.u32();
        if (note_count > reader.remaining() / 39) throw std::runtime_error("RBMID vocal-note count exceeds remaining bounded data");
        track.note_count = note_count;
        std::set<std::string> lyrics;
        bool has_note = false;
        track.notes.reserve(note_count);
        for (std::uint32_t note_index = 0; note_index < note_count; ++note_index) {
            RBMidVocalNote note;
            note.unknown_index = reader.i32();
            note.midi_note = reader.i32();
            note.midi_note_two = reader.i32();
            note.start_millis = reader.f32();
            note.start_tick = reader.u32();
            note.length_millis = reader.f32();
            note.length_ticks = reader.u16();
            note.lyric = reader.string();
            note.last_note = reader.boolean("vocal last-note flag");
            if (reader.boolean("vocal reserved false flag")) throw std::runtime_error("RBMID vocal reserved flag is not false");
            note.unpitched = reader.boolean("vocal unpitched flag");
            note.generous_unpitched = reader.boolean("vocal generous-unpitched flag");
            note.range_divider = reader.boolean("vocal range-divider flag");
            note.unknown_byte = reader.byte();
            note.portamento = reader.boolean("vocal portamento flag");
            note.lyric_shift = reader.boolean("vocal lyric-shift flag");
            note.show_lyric = reader.boolean("vocal show-lyric flag");
            if (note.midi_note < 0 || note.midi_note > 127 || note.midi_note_two < 0 || note.midi_note_two > 127) throw std::runtime_error("RBMID vocal MIDI note is outside 0..127");
            if (!std::isfinite(note.start_millis) || !std::isfinite(note.length_millis)) throw std::runtime_error("RBMID vocal note contains non-finite time");
            if (!has_note) {
                track.first_note_tick = note.start_tick;
                track.minimum_midi_note = std::min(note.midi_note, note.midi_note_two);
                track.maximum_midi_note = std::max(note.midi_note, note.midi_note_two);
            }
            has_note = true;
            if (static_cast<std::uint32_t>(note.length_ticks) > std::numeric_limits<std::uint32_t>::max() - note.start_tick) throw std::runtime_error("RBMID vocal-note tick range overflows");
            track.last_note_end_tick = std::max(track.last_note_end_tick, note.start_tick + static_cast<std::uint32_t>(note.length_ticks));
            track.minimum_midi_note = std::min(track.minimum_midi_note, std::min(note.midi_note, note.midi_note_two));
            track.maximum_midi_note = std::max(track.maximum_midi_note, std::max(note.midi_note, note.midi_note_two));
            track.unpitched_note_count += note.unpitched;
            track.portamento_note_count += note.portamento;
            track.hidden_lyric_count += !note.show_lyric;
            lyrics.insert(note.lyric);
            track.notes.push_back(std::move(note));
        }
        track.distinct_lyric_count = lyrics.size();
        const auto percussion_count = reader.u32();
        if (percussion_count > reader.remaining() / 4) throw std::runtime_error("RBMID vocal percussion count exceeds remaining bounded data");
        track.percussion_count = percussion_count;
        track.percussion_ticks.reserve(percussion_count);
        for (std::uint32_t index = 0; index < percussion_count; ++index)
            track.percussion_ticks.push_back(reader.u32());
        const auto freestyle_count = reader.u32();
        if (freestyle_count > reader.remaining() / 8) throw std::runtime_error("RBMID vocal freestyle count exceeds remaining bounded data");
        track.freestyle_region_count = freestyle_count;
        track.freestyle_regions.reserve(freestyle_count);
        for (std::uint32_t index = 0; index < freestyle_count; ++index) {
            RBMidVocalFreestyleRegion region{reader.f32(), reader.f32()};
            if (!std::isfinite(region.start_millis) || !std::isfinite(region.end_millis) ||
                region.end_millis < region.start_millis)
                throw std::runtime_error("RBMID vocal freestyle region is invalid");
            track.freestyle_regions.push_back(region);
        }
        result.total_vocal_note_count += track.note_count;
        result.vocal_tracks.push_back(std::move(track));
    }
    result.global_fields_offset = reader.offset();
    if (reader.i32() != 1) throw std::runtime_error("RBMID global constant one is invalid");
    if (reader.i32() != -1) throw std::runtime_error("RBMID global constant negative one is invalid");
    const auto global_hundred = reader.f32();
    if (!std::isfinite(global_hundred) || global_hundred != 100.0F) throw std::runtime_error("RBMID global constant hundred is invalid");
    const auto tick_float_count = reader.u32();
    if (tick_float_count > reader.remaining() / 8) throw std::runtime_error("RBMID global tick/float count exceeds remaining bounded data");
    result.global_fields.tick_float_record_count = tick_float_count;
    for (std::uint32_t index = 0; index < tick_float_count; ++index) {
        const auto tick = reader.u32();
        const auto value = reader.f32();
        if (!std::isfinite(value)) throw std::runtime_error("RBMID global tick/float record contains non-finite value");
        if (index == 0) result.global_fields.first_tick_float_tick = tick;
        result.global_fields.last_tick_float_tick = tick;
    }
    const auto vocal_range_count = reader.u32();
    if (vocal_range_count > reader.remaining() / 16) throw std::runtime_error("RBMID vocal-range count exceeds remaining bounded data");
    result.global_fields.vocal_range_count = vocal_range_count;
    bool has_real_vocal_range = false;
    for (std::uint32_t index = 0; index < vocal_range_count; ++index) {
        const auto start_millis = reader.f32();
        const auto start_tick = reader.i32();
        const auto low_note = reader.f32();
        const auto high_note = reader.f32();
        if (!std::isfinite(start_millis) || !std::isfinite(low_note) || !std::isfinite(high_note))
            throw std::runtime_error("RBMID vocal-range record contains non-finite value");
        if (high_note < low_note) {
            const auto empty_rb4_sentinel = result.header.format == RBMidFormat::rb4 &&
                result.total_vocal_note_count == 0 && start_millis == 0.0F && start_tick == 0 &&
                low_note == 100.0F && high_note == 0.0F;
            if (!empty_rb4_sentinel) throw std::runtime_error("RBMID vocal-range record is invalid");
            ++result.global_fields.empty_vocal_range_sentinel_count;
            continue;
        }
        if (!has_real_vocal_range) {
            result.global_fields.minimum_vocal_range_tick = start_tick;
            result.global_fields.maximum_vocal_range_tick = start_tick;
            result.global_fields.minimum_vocal_low_note = low_note;
            result.global_fields.maximum_vocal_high_note = high_note;
            has_real_vocal_range = true;
        } else {
            result.global_fields.minimum_vocal_range_tick = std::min(result.global_fields.minimum_vocal_range_tick, start_tick);
            result.global_fields.maximum_vocal_range_tick = std::max(result.global_fields.maximum_vocal_range_tick, start_tick);
            result.global_fields.minimum_vocal_low_note = std::min(result.global_fields.minimum_vocal_low_note, low_note);
            result.global_fields.maximum_vocal_high_note = std::max(result.global_fields.maximum_vocal_high_note, high_note);
        }
    }
    result.global_fields.hopo_threshold = reader.i32();
    result.global_fields.playable_track_count = reader.u32();
    if (result.global_fields.playable_track_count != result.lyric_tracks.size()) throw std::runtime_error("RBMID playable-track count does not match lyric-track count");
    result.global_fields.final_event_tick = reader.u32();
    if (result.header.format == RBMidFormat::rbvr) result.global_fields.rbvr_tick = reader.u32();
    if (reader.byte() != 0) throw std::runtime_error("RBMID global zero byte is not zero");
    result.global_fields.preview_start_millis = reader.f32();
    result.global_fields.preview_end_millis = reader.f32();
    if (!std::isfinite(result.global_fields.preview_start_millis) || !std::isfinite(result.global_fields.preview_end_millis) || result.global_fields.preview_end_millis < result.global_fields.preview_start_millis) throw std::runtime_error("RBMID preview range is invalid");
    result.maps_offset = reader.offset();
    const auto read_map_tracks = [&](const char* label, std::vector<RBMidMapTrackSummary>& tracks, std::size_t& total_count) {
        const auto track_count = reader.u32();
        if (track_count > result.lyric_tracks.size()) throw std::runtime_error(std::string("RBMID ") + label + " track count exceeds lyric-track count");
        tracks.reserve(track_count);
        for (std::uint32_t track_index = 0; track_index < track_count; ++track_index) {
            RBMidMapTrackSummary track;
            const auto event_count = reader.u32();
            if (event_count > reader.remaining() / 8) throw std::runtime_error(std::string("RBMID ") + label + " event count exceeds remaining bounded data");
            track.event_count = event_count;
            std::set<std::int32_t> codes;
            for (std::uint32_t event_index = 0; event_index < event_count; ++event_index) {
                const auto start_time = reader.f32();
                const auto code = reader.i32();
                if (!std::isfinite(start_time)) throw std::runtime_error(std::string("RBMID ") + label + " event contains non-finite time");
                if (event_index == 0) track.first_start_time = start_time;
                track.last_start_time = start_time;
                codes.insert(code);
            }
            track.distinct_map_codes.assign(codes.begin(), codes.end());
            total_count += track.event_count;
            tracks.push_back(std::move(track));
        }
    };
    read_map_tracks("hand-map", result.hand_map_tracks, result.total_hand_map_event_count);
    const auto hand_position_track_count = reader.u32();
    if (hand_position_track_count > result.lyric_tracks.size()) throw std::runtime_error("RBMID left-hand-position track count exceeds lyric-track count");
    result.left_hand_position_tracks.reserve(hand_position_track_count);
    for (std::uint32_t track_index = 0; track_index < hand_position_track_count; ++track_index) {
        RBMidHandPositionTrackSummary track;
        const auto event_count = reader.u32();
        if (event_count > reader.remaining() / 13) throw std::runtime_error("RBMID left-hand-position count exceeds remaining bounded data");
        track.event_count = event_count;
        std::set<std::uint8_t> unknown_bytes;
        for (std::uint32_t event_index = 0; event_index < event_count; ++event_index) {
            const auto start_time = reader.f32();
            const auto length = reader.f32();
            const auto position = reader.i32();
            const auto unknown = reader.byte();
            const auto end_time = start_time + length;
            if (!std::isfinite(start_time) || !std::isfinite(length) || !std::isfinite(end_time) || length < 0.0F) throw std::runtime_error("RBMID left-hand-position event contains invalid time");
            if (event_index == 0) {
                track.first_start_time = start_time;
                track.last_end_time = end_time;
                track.minimum_position = position;
                track.maximum_position = position;
            } else {
                track.last_end_time = std::max(track.last_end_time, end_time);
            }
            track.minimum_position = std::min(track.minimum_position, position);
            track.maximum_position = std::max(track.maximum_position, position);
            unknown_bytes.insert(unknown);
        }
        track.distinct_unknown_bytes.assign(unknown_bytes.begin(), unknown_bytes.end());
        result.total_left_hand_position_count += track.event_count;
        result.left_hand_position_tracks.push_back(std::move(track));
    }
    read_map_tracks("strum-map", result.strum_map_tracks, result.total_strum_map_event_count);
    result.markup_offset = reader.offset();
    result.markup_arrays.reserve(6);
    const auto read_fixed_markup = [&](const char* label, bool has_value) {
        RBMidMarkupArraySummary summary;
        const auto count = reader.u32();
        const auto minimum_size = has_value ? 12U : 8U;
        if (count > reader.remaining() / minimum_size) throw std::runtime_error(std::string("RBMID ") + label + " count exceeds remaining bounded data");
        summary.record_count = count;
        std::set<std::int32_t> values;
        for (std::uint32_t index = 0; index < count; ++index) {
            const auto start_tick = reader.u32();
            const auto end_tick = reader.u32();
            if (end_tick < start_tick) throw std::runtime_error(std::string("RBMID ") + label + " tick range is invalid");

            if (index == 0) summary.first_tick = start_tick;
            summary.last_end_tick = std::max(summary.last_end_tick, end_tick);
            if (has_value) values.insert(reader.i32());
        }
        summary.distinct_values.assign(values.begin(), values.end());
        result.total_markup_record_count += summary.record_count;
        result.markup_arrays.push_back(std::move(summary));
    };
    read_fixed_markup("markup solo-notes-1", true);
    read_fixed_markup("markup loop-1", false);
    RBMidMarkupArraySummary chord_summary;
    const auto chord_count = reader.u32();
    if (chord_count > reader.remaining() / 12) throw std::runtime_error("RBMID markup chord count exceeds remaining bounded data");
    chord_summary.record_count = chord_count;
    std::set<std::int32_t> chord_pitches;
    for (std::uint32_t index = 0; index < chord_count; ++index) {
        const auto start_tick = reader.u32();
        const auto end_tick = reader.u32();
        if (end_tick < start_tick) throw std::runtime_error("RBMID markup chord tick range is invalid");
        if (index == 0) chord_summary.first_tick = start_tick;
        chord_summary.last_end_tick = std::max(chord_summary.last_end_tick, end_tick);
        const auto pitch_count = reader.u32();
        if (pitch_count > reader.remaining() / 4) throw std::runtime_error("RBMID markup chord pitch count exceeds remaining bounded data");
        chord_summary.nested_value_count += pitch_count;
        for (std::uint32_t pitch_index = 0; pitch_index < pitch_count; ++pitch_index) chord_pitches.insert(reader.i32());
    }
    chord_summary.distinct_values.assign(chord_pitches.begin(), chord_pitches.end());
    result.total_markup_record_count += chord_summary.record_count;
    result.total_markup_pitch_count += chord_summary.nested_value_count;
    result.markup_arrays.push_back(std::move(chord_summary));
    read_fixed_markup("markup solo-notes-2", true);
    read_fixed_markup("markup solo-notes-3", true);
    read_fixed_markup("markup loop-2", false);
    result.vr_events_offset = reader.offset();
    if (result.header.format == RBMidFormat::rbvr) {
    result.vr_event_arrays.reserve(8);
    const auto finish_vr_summary = [&](RBMidVrEventArraySummary summary, const std::set<std::string>& strings, const std::set<std::int32_t>& unknown_values, const std::set<std::uint8_t>& unknown_bytes) {
        summary.distinct_string_count = strings.size();
        summary.distinct_unknown_values.assign(unknown_values.begin(), unknown_values.end());
        summary.distinct_unknown_bytes.assign(unknown_bytes.begin(), unknown_bytes.end());
        result.total_vr_event_record_count += summary.record_count;
        result.vr_event_arrays.push_back(std::move(summary));
    };
    const auto update_vr_tick_range = [](RBMidVrEventArraySummary& summary, std::uint32_t index, std::uint32_t start_tick, std::uint32_t end_tick, const char* label) {
        if (end_tick < start_tick && start_tick - end_tick > 1) { std::ostringstream message; message << "RBMID " << label << " tick range is invalid: " << start_tick << ".." << end_tick; throw std::runtime_error(message.str()); }
        if (end_tick < start_tick) ++summary.reversed_by_one_tick_count;
        if (index == 0) summary.first_tick = start_tick;
        summary.last_end_tick = std::max(summary.last_end_tick, end_tick);
    };
    {
        RBMidVrEventArraySummary summary;
        const auto count = reader.u32();
        if (count > reader.remaining() / 16) throw std::runtime_error("RBMID beatmatch-section count exceeds remaining bounded data");
        summary.record_count = count;
        std::set<std::string> strings; std::set<std::int32_t> unknown_values; std::set<std::uint8_t> unknown_bytes;
        for (std::uint32_t index = 0; index < count; ++index) {
            if (reader.i32() != 0) throw std::runtime_error("RBMID beatmatch-section constant is not zero");
            strings.insert(reader.string());
            const auto start_tick = reader.u32(); const auto end_tick = reader.u32();
            update_vr_tick_range(summary, index, start_tick, end_tick, "beatmatch-section");
        }
        finish_vr_summary(std::move(summary), strings, unknown_values, unknown_bytes);
    }
    {
        RBMidVrEventArraySummary summary;
        const auto count = reader.u32();
        if (count > reader.remaining() / 24) throw std::runtime_error("RBMID VR structure-1 count exceeds remaining bounded data");
        summary.record_count = count;
        std::set<std::string> strings; std::set<std::int32_t> unknown_values; std::set<std::uint8_t> unknown_bytes;
        for (std::uint32_t index = 0; index < count; ++index) {
            unknown_values.insert(reader.i32());
            const auto start_percentage = reader.f32(); const auto end_percentage = reader.f32();
            const auto start_tick = reader.u32(); const auto end_tick = reader.u32();
            unknown_values.insert(reader.i32());
            if (!std::isfinite(start_percentage) || !std::isfinite(end_percentage)) throw std::runtime_error("RBMID VR structure-1 contains non-finite percentage");
            update_vr_tick_range(summary, index, start_tick, end_tick, "VR structure-1");
        }
        finish_vr_summary(std::move(summary), strings, unknown_values, unknown_bytes);
    }
    {
        RBMidVrEventArraySummary summary;
        const auto count = reader.u32();
        if (count > reader.remaining() / 12) throw std::runtime_error("RBMID VR structure-2 count exceeds remaining bounded data");
        summary.record_count = count;
        std::set<std::string> strings; std::set<std::int32_t> unknown_values; std::set<std::uint8_t> unknown_bytes;
        for (std::uint32_t index = 0; index < count; ++index) {
            unknown_values.insert(reader.i32()); strings.insert(reader.string()); const auto tick = reader.u32();
            if (index == 0) summary.first_tick = tick; summary.last_end_tick = std::max(summary.last_end_tick, tick);
        }
        finish_vr_summary(std::move(summary), strings, unknown_values, unknown_bytes);
    }
    {
        RBMidVrEventArraySummary summary;
        const auto count = reader.u32();
        if (count > reader.remaining() / 27) throw std::runtime_error("RBMID VR structure-3 count exceeds remaining bounded data");
        summary.record_count = count;
        std::set<std::string> strings; std::set<std::int32_t> unknown_values; std::set<std::uint8_t> unknown_bytes;
        for (std::uint32_t index = 0; index < count; ++index) {
            unknown_values.insert(reader.i32()); strings.insert(reader.string());
            const auto start_tick = reader.u32(); const auto end_tick = reader.u32();
            for (int flag_index = 0; flag_index < 7; ++flag_index) summary.flags_union |= reader.byte();
            unknown_values.insert(reader.i32()); update_vr_tick_range(summary, index, start_tick, end_tick, "VR structure-3");
        }
        finish_vr_summary(std::move(summary), strings, unknown_values, unknown_bytes);
    }
    {
        RBMidVrEventArraySummary summary;
        const auto count = reader.u32();
        if (count > reader.remaining() / 16) throw std::runtime_error("RBMID VR structure-4 count exceeds remaining bounded data");
        summary.record_count = count;
        std::set<std::string> strings; std::set<std::int32_t> unknown_values; std::set<std::uint8_t> unknown_bytes;
        for (std::uint32_t index = 0; index < count; ++index) {
            unknown_values.insert(reader.i32()); strings.insert(reader.string());
            const auto start_tick = reader.u32(); const auto end_tick = reader.u32(); update_vr_tick_range(summary, index, start_tick, end_tick, "VR structure-4");
        }
        finish_vr_summary(std::move(summary), strings, unknown_values, unknown_bytes);
    }
    {
        RBMidVrEventArraySummary summary;
        const auto count = reader.u32();
        if (count > reader.remaining() / 21) throw std::runtime_error("RBMID VR structure-5 count exceeds remaining bounded data");
        summary.record_count = count;
        std::set<std::string> strings; std::set<std::int32_t> unknown_values; std::set<std::uint8_t> unknown_bytes;
        for (std::uint32_t index = 0; index < count; ++index) {
            unknown_values.insert(reader.i32()); strings.insert(reader.string());
            const auto nested_count = reader.u32();
            if (nested_count > reader.remaining() / 4) throw std::runtime_error("RBMID VR structure-5 nested string count exceeds remaining bounded data");
            summary.nested_string_count += nested_count;
            for (std::uint32_t nested_index = 0; nested_index < nested_count; ++nested_index) strings.insert(reader.string());
            const auto start_tick = reader.u32(); const auto end_tick = reader.u32(); unknown_bytes.insert(reader.byte());
            update_vr_tick_range(summary, index, start_tick, end_tick, "VR structure-5");
        }
        finish_vr_summary(std::move(summary), strings, unknown_values, unknown_bytes);
    }
    {
        RBMidVrEventArraySummary summary;
        const auto count = reader.u32();
        if (count > reader.remaining() / 4) throw std::runtime_error("RBMID VR unknown-tick count exceeds remaining bounded data");
        summary.record_count = count;
        std::set<std::string> strings; std::set<std::int32_t> unknown_values; std::set<std::uint8_t> unknown_bytes;
        for (std::uint32_t index = 0; index < count; ++index) { const auto tick = reader.u32(); if (index == 0) summary.first_tick = tick; summary.last_end_tick = std::max(summary.last_end_tick, tick); }
        finish_vr_summary(std::move(summary), strings, unknown_values, unknown_bytes);
    }
    if (reader.i32() != 0) throw std::runtime_error("RBMID VR trailing constant is not zero");
    {
        RBMidVrEventArraySummary summary;
        const auto count = reader.u32();
        if (count > reader.remaining() / 8) throw std::runtime_error("RBMID VR structure-6 count exceeds remaining bounded data");
        summary.record_count = count;
        std::set<std::string> strings; std::set<std::int32_t> unknown_values; std::set<std::uint8_t> unknown_bytes;
        for (std::uint32_t index = 0; index < count; ++index) { const auto tick = reader.u32(); unknown_values.insert(reader.i32()); if (index == 0) summary.first_tick = tick; summary.last_end_tick = std::max(summary.last_end_tick, tick); }
        finish_vr_summary(std::move(summary), strings, unknown_values, unknown_bytes);
    }
    }
    result.midi_resource_offset = reader.offset();
    if (reader.i32() != 2) throw std::runtime_error("RBMID embedded MIDI magic is not 2");
    result.last_track_final_tick = reader.u32();
    const auto midi_track_count = reader.u32();
    if (midi_track_count > 1024) throw std::runtime_error("RBMID embedded MIDI track count exceeds safety limit");
    result.midi_tracks.reserve(midi_track_count);
    for (std::uint32_t track_index = 0; track_index < midi_track_count; ++track_index) {
        RBMidMidiTrackSummary track;
        track.unknown_header_byte = reader.byte();
        track.unknown_header_value = reader.i32();
        const auto event_count = reader.u32();
        if (event_count > reader.remaining() / 8) throw std::runtime_error("RBMID embedded MIDI event count exceeds remaining bounded data");
        track.event_count = event_count;
        std::set<std::uint8_t> event_kinds;
        std::set<std::uint8_t> midi_types;
        std::set<std::uint8_t> text_types;
        std::vector<std::uint16_t> text_indices;
        std::uint32_t previous_tick = 0;
        for (std::uint32_t event_index = 0; event_index < event_count; ++event_index) {
            const auto tick = reader.u32();
            const auto kind = reader.byte();
            const auto payload_one = reader.byte();
            const auto payload_two = reader.byte();
            const auto payload_three = reader.byte();
            if (event_index != 0 && tick < previous_tick) throw std::runtime_error("RBMID embedded MIDI event ticks are not monotonic");
            if (event_index == 0) track.first_tick = tick;
            track.last_tick = tick;
            previous_tick = tick;
            event_kinds.insert(kind);
            switch (kind) {
            case 1:
                midi_types.insert(static_cast<std::uint8_t>(payload_one >> 4U));
                break;
            case 2:
            case 4:
                break;
            case 8:
                text_types.insert(payload_one);
                text_indices.push_back(static_cast<std::uint16_t>(payload_two | (static_cast<std::uint16_t>(payload_three) << 8U)));
                ++track.text_event_count;
                break;
            default:
                throw std::runtime_error("RBMID embedded MIDI event kind is unsupported");
            }
        }
        const auto string_count = reader.u32();
        if (string_count > reader.remaining() / 4) throw std::runtime_error("RBMID embedded MIDI string count exceeds remaining bounded data");
        track.string_pool_count = string_count;
        std::set<std::string> strings;
        for (std::uint32_t string_index = 0; string_index < string_count; ++string_index) strings.insert(reader.string());
        for (const auto text_index : text_indices) if (text_index >= string_count) throw std::runtime_error("RBMID embedded MIDI text index exceeds string pool");
        track.distinct_string_count = strings.size();
        track.distinct_event_kinds.assign(event_kinds.begin(), event_kinds.end());
        track.distinct_midi_message_types.assign(midi_types.begin(), midi_types.end());
        track.distinct_text_types.assign(text_types.begin(), text_types.end());
        result.total_midi_event_count += track.event_count;
        result.total_midi_text_event_count += track.text_event_count;
        result.midi_tracks.push_back(std::move(track));
    }
    result.midi_timing_offset = reader.offset();
    const auto final_tick_or_revision = reader.u32();
    if (final_tick_or_revision == 0x56455223U) {
        result.midi_timing.fuser_revision = reader.i32();
        result.midi_timing.final_tick = reader.u32();
    } else {
        result.midi_timing.final_tick = final_tick_or_revision;
    }
    result.midi_timing.measure_count = reader.u32();
    result.midi_timing.unknown_words.reserve(6);
    for (int index = 0; index < 6; ++index) result.midi_timing.unknown_words.push_back(reader.u32());
    if (result.midi_timing.final_tick == 0 || reader.u32() != result.midi_timing.final_tick - 1) throw std::runtime_error("RBMID embedded MIDI final-tick-minus-one invariant failed");
    result.midi_timing.unknown_floats.reserve(4);
    for (int index = 0; index < 4; ++index) {
        const auto value = reader.f32();
        if (!std::isfinite(value)) throw std::runtime_error("RBMID embedded MIDI unknown float is non-finite");
        result.midi_timing.unknown_floats.push_back(value);
    }
    const auto tempo_count = reader.u32();
    if (tempo_count > reader.remaining() / 12) throw std::runtime_error("RBMID embedded MIDI tempo count exceeds remaining bounded data");
    result.midi_timing.tempo_count = tempo_count;
    for (std::uint32_t index = 0; index < tempo_count; ++index) {
        const auto start_millis = reader.f32(); (void)reader.u32(); (void)reader.i32();
        if (!std::isfinite(start_millis)) throw std::runtime_error("RBMID embedded MIDI tempo contains non-finite time");
    }
    const auto time_signature_count = reader.u32();
    if (time_signature_count > reader.remaining() / 12) throw std::runtime_error("RBMID embedded MIDI time-signature count exceeds remaining bounded data");
    result.midi_timing.time_signature_count = time_signature_count;
    for (std::uint32_t index = 0; index < time_signature_count; ++index) {
        (void)reader.i32(); (void)reader.u32(); (void)reader.i16(); (void)reader.i16();
    }
    const auto beat_count = reader.u32();
    if (beat_count > reader.remaining() / 8) throw std::runtime_error("RBMID embedded MIDI beat count exceeds remaining bounded data");
    result.midi_timing.beat_count = beat_count;
    std::set<std::int32_t> downbeat_values;
    for (std::uint32_t index = 0; index < beat_count; ++index) {
        (void)reader.u32(); const auto downbeat = reader.i32(); downbeat_values.insert(downbeat); result.midi_timing.downbeat_count += downbeat != 0;
    }
    result.midi_timing.distinct_downbeat_values.assign(downbeat_values.begin(), downbeat_values.end());
    if (reader.i32() != 0) throw std::runtime_error("RBMID embedded MIDI trailing constant is not zero");
    if (result.midi_timing.fuser_revision == 2) {
        result.midi_timing.fuser_revision_two = reader.i32();
        const auto blob_count = reader.u32();
        result.midi_timing.fuser_blob_count = blob_count;
        for (std::uint32_t blob_index = 0; blob_index < blob_count; ++blob_index) {
            const auto payload_count = reader.u32();
            if (reader.remaining() < 8 || payload_count > reader.remaining() - 8) throw std::runtime_error("RBMID embedded MIDI Fuser blob exceeds remaining bounded data");
            const auto stored_count = static_cast<std::uint64_t>(payload_count) + 8;
            result.midi_timing.fuser_blob_byte_count += stored_count;
            for (std::uint64_t byte_index = 0; byte_index < stored_count; ++byte_index) (void)reader.byte();
        }
    }
    const auto track_name_count = reader.u32();
    if (track_name_count != result.midi_tracks.size()) throw std::runtime_error("RBMID embedded MIDI track-name count does not match track count");
    result.midi_timing.track_name_count = track_name_count;
    std::set<std::string> track_names;
    for (std::uint32_t index = 0; index < track_name_count; ++index) track_names.insert(reader.string());
    result.midi_timing.distinct_track_name_count = track_names.size();
    result.file_end_offset = reader.offset();
    result.remaining_bytes = reader.remaining();
    if (result.remaining_bytes != 0) throw std::runtime_error("RBMID has trailing bytes after embedded MIDI resource");
    return result;
}

std::string format_rbmid_structural_prefix_json(const RBMidStructuralPrefix& prefix) {
    std::ostringstream output;
    output << "{\n  \"schemaVersion\":1,\n  \"scope\":\"complete-rbmid-structure\","
           << "\n  \"format\":" << static_cast<std::uint32_t>(prefix.header.format)
           << ",\n  \"fileSize\":" << prefix.header.file_size
           << ",\n  \"lyricTrackCount\":" << prefix.lyric_tracks.size()
           << ",\n  \"totalLyricCount\":" << prefix.total_lyric_count
           << ",\n  \"drumFillsOffset\":" << prefix.drum_fills_offset
           << ",\n  \"drumFillTrackCount\":" << prefix.drum_fill_tracks.size()
           << ",\n  \"totalDrumLaneMarkerCount\":" << prefix.total_drum_lane_marker_count
           << ",\n  \"totalDrumFillCount\":" << prefix.total_drum_fill_count
           << ",\n  \"totalBigRockEndingCount\":" << prefix.total_big_rock_ending_count
           << ",\n  \"animationsOffset\":" << prefix.animations_offset
           << ",\n  \"animationTrackCount\":" << prefix.animation_tracks.size()
           << ",\n  \"totalAnimationEventCount\":" << prefix.total_animation_event_count
           << ",\n  \"proMarkersOffset\":" << prefix.pro_markers_offset
           << ",\n  \"proMarkerTrackCount\":" << prefix.pro_marker_tracks.size()
           << ",\n  \"totalProMarkerCount\":" << prefix.total_pro_marker_count
           << ",\n  \"laneMarkersOffset\":" << prefix.lane_markers_offset
           << ",\n  \"laneMarkerTrackCount\":" << prefix.lane_marker_tracks.size()
           << ",\n  \"totalLaneMarkerCount\":" << prefix.total_lane_marker_count
           << ",\n  \"trillMarkersOffset\":" << prefix.trill_markers_offset
           << ",\n  \"trillMarkerTrackCount\":" << prefix.trill_marker_tracks.size()
           << ",\n  \"totalTrillMarkerCount\":" << prefix.total_trill_marker_count
           << ",\n  \"drumMixesOffset\":" << prefix.drum_mixes_offset
           << ",\n  \"drumMixTrackCount\":" << prefix.drum_mix_tracks.size()
           << ",\n  \"totalDrumMixEventCount\":" << prefix.total_drum_mix_event_count
           << ",\n  \"gemTracksOffset\":" << prefix.gem_tracks_offset
           << ",\n  \"gemTrackCount\":" << prefix.gem_tracks.size()
           << ",\n  \"totalGemCount\":" << prefix.total_gem_count
           << ",\n  \"overdriveSoloOffset\":" << prefix.overdrive_solo_offset
           << ",\n  \"sectionTrackCount\":" << prefix.section_tracks.size()
           << ",\n  \"totalSectionCount\":" << prefix.total_section_count
           << ",\n  \"vocalTracksOffset\":" << prefix.vocal_tracks_offset
           << ",\n  \"vocalTrackCount\":" << prefix.vocal_tracks.size()
           << ",\n  \"totalVocalNoteCount\":" << prefix.total_vocal_note_count
           << ",\n  \"globalFieldsOffset\":" << prefix.global_fields_offset
           << ",\n  \"mapsOffset\":" << prefix.maps_offset
           << ",\n  \"handMapTrackCount\":" << prefix.hand_map_tracks.size()
           << ",\n  \"totalHandMapEventCount\":" << prefix.total_hand_map_event_count
           << ",\n  \"leftHandPositionTrackCount\":" << prefix.left_hand_position_tracks.size()
           << ",\n  \"totalLeftHandPositionCount\":" << prefix.total_left_hand_position_count
           << ",\n  \"strumMapTrackCount\":" << prefix.strum_map_tracks.size()
           << ",\n  \"totalStrumMapEventCount\":" << prefix.total_strum_map_event_count
           << ",\n  \"markupOffset\":" << prefix.markup_offset
           << ",\n  \"markupArrayCount\":" << prefix.markup_arrays.size()
           << ",\n  \"totalMarkupRecordCount\":" << prefix.total_markup_record_count
           << ",\n  \"totalMarkupPitchCount\":" << prefix.total_markup_pitch_count
           << ",\n  \"vrEventsOffset\":" << prefix.vr_events_offset
           << ",\n  \"vrEventArrayCount\":" << prefix.vr_event_arrays.size()
           << ",\n  \"totalVrEventRecordCount\":" << prefix.total_vr_event_record_count
           << ",\n  \"midiResourceOffset\":" << prefix.midi_resource_offset
           << ",\n  \"midiTrackCount\":" << prefix.midi_tracks.size()
           << ",\n  \"totalMidiEventCount\":" << prefix.total_midi_event_count
           << ",\n  \"totalMidiTextEventCount\":" << prefix.total_midi_text_event_count
           << ",\n  \"lastTrackFinalTick\":" << prefix.last_track_final_tick
           << ",\n  \"midiTimingOffset\":" << prefix.midi_timing_offset
           << ",\n  \"fileEndOffset\":" << prefix.file_end_offset
           << ",\n  \"remainingBytes\":" << prefix.remaining_bytes
           << ",\n  \"tracks\":[";
    for (std::size_t index = 0; index < prefix.lyric_tracks.size(); ++index) {
        const auto& track = prefix.lyric_tracks[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"trackName\":" << quote_json(track.track_name)
               << ",\"lyricCount\":" << track.lyric_count
               << ",\"firstTick\":" << track.first_tick
               << ",\"lastTick\":" << track.last_tick
               << ",\"unknownOne\":" << track.unknown_one
               << ",\"unknownTwo\":" << track.unknown_two
               << ",\"unknownThree\":" << static_cast<unsigned int>(track.unknown_three) << '}';
    }
    output << "\n  ],\n  \"drumFillTracks\":[";
    for (std::size_t index = 0; index < prefix.drum_fill_tracks.size(); ++index) {
        const auto& track = prefix.drum_fill_tracks[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"laneMarkerCount\":" << track.lane_marker_count
               << ",\"fillCount\":" << track.fill_count
               << ",\"firstTick\":" << track.first_tick
               << ",\"lastTick\":" << track.last_tick
               << ",\"bigRockEndingCount\":" << track.big_rock_ending_count << '}';
    }
    output << "\n  ],\n  \"animationTracks\":[";
    for (std::size_t index = 0; index < prefix.animation_tracks.size(); ++index) {
        const auto& track = prefix.animation_tracks[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"trackName\":" << quote_json(track.track_name)
               << ",\"eventCount\":" << track.event_count
               << ",\"firstTick\":" << track.first_tick
               << ",\"lastTick\":" << track.last_tick
               << ",\"firstMillis\":" << track.first_millis
               << ",\"lastMillis\":" << track.last_millis
               << ",\"unknownOne\":" << track.unknown_one
               << ",\"unknownTwo\":" << track.unknown_two
               << ",\"unknownThree\":" << track.unknown_three << '}';
    }
    output << "\n  ],\n  \"proMarkerTracks\":[";
    for (std::size_t index = 0; index < prefix.pro_marker_tracks.size(); ++index) {
        const auto& track = prefix.pro_marker_tracks[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"markerCount\":" << track.marker_count
               << ",\"firstTick\":" << track.first_tick
               << ",\"lastTick\":" << track.last_tick
               << ",\"flagsUnion\":" << track.flags_union
               << ",\"distinctFlags\":[";
        for (std::size_t flag_index = 0; flag_index < track.distinct_flags.size(); ++flag_index) {
            output << (flag_index == 0 ? "" : ",") << track.distinct_flags[flag_index];
        }
        output << "],\"unknownOne\":" << track.unknown_one
               << ",\"unknownTwo\":" << track.unknown_two << '}';
    }
    output << "\n  ],\n  \"laneMarkerTracks\":[";
    for (std::size_t index = 0; index < prefix.lane_marker_tracks.size(); ++index) {
        const auto& track = prefix.lane_marker_tracks[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"difficultyCount\":" << track.difficulty_count
               << ",\"markerCount\":" << track.marker_count
               << ",\"firstTick\":" << track.first_tick
               << ",\"lastTick\":" << track.last_tick
               << ",\"lanesUnion\":" << track.lanes_union
               << ",\"markersPerDifficulty\":[";
        for (std::size_t value_index = 0; value_index < track.markers_per_difficulty.size(); ++value_index) {
            output << (value_index == 0 ? "" : ",") << track.markers_per_difficulty[value_index];
        }
        output << "],\"distinctLaneMasks\":[";
        for (std::size_t value_index = 0; value_index < track.distinct_lane_masks.size(); ++value_index) {
            output << (value_index == 0 ? "" : ",") << track.distinct_lane_masks[value_index];
        }
        output << "]}";
    }
    output << "\n  ],\n  \"trillMarkerTracks\":[";
    for (std::size_t index = 0; index < prefix.trill_marker_tracks.size(); ++index) {
        const auto& track = prefix.trill_marker_tracks[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"difficultyCount\":" << track.difficulty_count
               << ",\"markerCount\":" << track.marker_count
               << ",\"firstTick\":" << track.first_tick
               << ",\"lastTick\":" << track.last_tick
               << ",\"markersPerDifficulty\":[";
        for (std::size_t value_index = 0; value_index < track.markers_per_difficulty.size(); ++value_index) output << (value_index == 0 ? "" : ",") << track.markers_per_difficulty[value_index];
        output << "],\"distinctFirstFrets\":[";
        for (std::size_t value_index = 0; value_index < track.distinct_first_frets.size(); ++value_index) output << (value_index == 0 ? "" : ",") << track.distinct_first_frets[value_index];
        output << "],\"distinctSecondFrets\":[";
        for (std::size_t value_index = 0; value_index < track.distinct_second_frets.size(); ++value_index) output << (value_index == 0 ? "" : ",") << track.distinct_second_frets[value_index];
        output << "]}";
    }
    output << "\n  ],\n  \"drumMixTracks\":[";
    for (std::size_t index = 0; index < prefix.drum_mix_tracks.size(); ++index) {
        const auto& track = prefix.drum_mix_tracks[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"difficultyCount\":" << track.difficulty_count
               << ",\"eventCount\":" << track.event_count
               << ",\"firstTick\":" << track.first_tick
               << ",\"lastTick\":" << track.last_tick
               << ",\"distinctTextCount\":" << track.distinct_text_count
               << ",\"eventsPerDifficulty\":[";
        for (std::size_t value_index = 0; value_index < track.events_per_difficulty.size(); ++value_index) output << (value_index == 0 ? "" : ",") << track.events_per_difficulty[value_index];
        output << "]}";
    }
    output << "\n  ],\n  \"gemTracks\":[";
    for (std::size_t index = 0; index < prefix.gem_tracks.size(); ++index) {
        const auto& track = prefix.gem_tracks[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"difficultyCount\":" << track.difficulty_count
               << ",\"gemCount\":" << track.gem_count
               << ",\"firstTick\":" << track.first_tick
               << ",\"lastEndTick\":" << track.last_end_tick
               << ",\"lanesUnion\":" << track.lanes_union
               << ",\"proCymbalUnion\":" << track.pro_cymbal_union
               << ",\"hopoCount\":" << track.hopo_count
               << ",\"noTailCount\":" << track.no_tail_count
               << ",\"hopoThreshold\":" << track.hopo_threshold
               << ",\"difficultyUnknownWords\":[";
        for (std::size_t value_index = 0; value_index < track.difficulty_unknown_words.size(); ++value_index) output << (value_index == 0 ? "" : ",") << track.difficulty_unknown_words[value_index];
        output << "],\"gemsPerDifficulty\":[";
        for (std::size_t value_index = 0; value_index < track.gems_per_difficulty.size(); ++value_index) output << (value_index == 0 ? "" : ",") << track.gems_per_difficulty[value_index];
        output << "]}";
    }
    output << "\n  ],\n  \"sectionTracks\":[";
    for (std::size_t index = 0; index < prefix.section_tracks.size(); ++index) {
        const auto& track = prefix.section_tracks[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"difficultyCount\":" << track.difficulty_count
               << ",\"sectionCount\":" << track.section_count
               << ",\"firstTick\":" << track.first_tick
               << ",\"lastEndTick\":" << track.last_end_tick
               << ",\"typeCountsPerDifficulty\":[";
        for (std::size_t value_index = 0; value_index < track.type_counts_per_difficulty.size(); ++value_index) output << (value_index == 0 ? "" : ",") << track.type_counts_per_difficulty[value_index];
        output << "],\"sectionsPerType\":[";
        for (std::size_t value_index = 0; value_index < track.sections_per_type.size(); ++value_index) output << (value_index == 0 ? "" : ",") << track.sections_per_type[value_index];
        output << "]}";
    }
    output << "\n  ],\n  \"vocalTracks\":[";
    for (std::size_t index = 0; index < prefix.vocal_tracks.size(); ++index) {
        const auto& track = prefix.vocal_tracks[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"fakePhraseCount\":" << track.fake_phrase_count
               << ",\"authoredPhraseCount\":" << track.authored_phrase_count
               << ",\"noteCount\":" << track.note_count
               << ",\"percussionCount\":" << track.percussion_count
               << ",\"freestyleRegionCount\":" << track.freestyle_region_count
               << ",\"distinctLyricCount\":" << track.distinct_lyric_count
               << ",\"unpitchedNoteCount\":" << track.unpitched_note_count
               << ",\"portamentoNoteCount\":" << track.portamento_note_count
               << ",\"hiddenLyricCount\":" << track.hidden_lyric_count
               << ",\"nonzeroPhrasePaddingByteCount\":" << track.nonzero_phrase_padding_byte_count
               << ",\"firstNoteTick\":" << track.first_note_tick
               << ",\"lastNoteEndTick\":" << track.last_note_end_tick
               << ",\"minimumMidiNote\":" << track.minimum_midi_note
               << ",\"maximumMidiNote\":" << track.maximum_midi_note << '}';
    }
    output << "\n  ],\n  \"globalFields\":{"
           << "\"tickFloatRecordCount\":" << prefix.global_fields.tick_float_record_count
           << ",\"firstTickFloatTick\":" << prefix.global_fields.first_tick_float_tick
           << ",\"lastTickFloatTick\":" << prefix.global_fields.last_tick_float_tick
           << ",\"vocalRangeCount\":" << prefix.global_fields.vocal_range_count
           << ",\"emptyVocalRangeSentinelCount\":" << prefix.global_fields.empty_vocal_range_sentinel_count
           << ",\"minimumVocalRangeTick\":" << prefix.global_fields.minimum_vocal_range_tick
           << ",\"maximumVocalRangeTick\":" << prefix.global_fields.maximum_vocal_range_tick
           << ",\"minimumVocalLowNote\":" << prefix.global_fields.minimum_vocal_low_note
           << ",\"maximumVocalHighNote\":" << prefix.global_fields.maximum_vocal_high_note
           << ",\"hopoThreshold\":" << prefix.global_fields.hopo_threshold
           << ",\"playableTrackCount\":" << prefix.global_fields.playable_track_count
           << ",\"finalEventTick\":" << prefix.global_fields.final_event_tick
           << ",\"rbvrTick\":" << prefix.global_fields.rbvr_tick
           << ",\"previewStartMillis\":" << prefix.global_fields.preview_start_millis
           << ",\"previewEndMillis\":" << prefix.global_fields.preview_end_millis << "},\n  \"handMapTracks\":[";
    for (std::size_t index = 0; index < prefix.hand_map_tracks.size(); ++index) {
        const auto& track = prefix.hand_map_tracks[index];
        output << (index == 0 ? "\n" : ",\n") << "    {\"eventCount\":" << track.event_count
               << ",\"firstStartTime\":" << track.first_start_time << ",\"lastStartTime\":" << track.last_start_time
               << ",\"distinctMapCodes\":[";
        for (std::size_t code_index = 0; code_index < track.distinct_map_codes.size(); ++code_index) output << (code_index == 0 ? "" : ",") << track.distinct_map_codes[code_index];
        output << "]}";
    }
    output << "\n  ],\n  \"leftHandPositionTracks\":[";
    for (std::size_t index = 0; index < prefix.left_hand_position_tracks.size(); ++index) {
        const auto& track = prefix.left_hand_position_tracks[index];
        output << (index == 0 ? "\n" : ",\n") << "    {\"eventCount\":" << track.event_count
               << ",\"firstStartTime\":" << track.first_start_time << ",\"lastEndTime\":" << track.last_end_time
               << ",\"minimumPosition\":" << track.minimum_position << ",\"maximumPosition\":" << track.maximum_position
               << ",\"distinctUnknownBytes\":[";
        for (std::size_t value_index = 0; value_index < track.distinct_unknown_bytes.size(); ++value_index) output << (value_index == 0 ? "" : ",") << static_cast<std::uint32_t>(track.distinct_unknown_bytes[value_index]);
        output << "]}";
    }
    output << "\n  ],\n  \"strumMapTracks\":[";
    for (std::size_t index = 0; index < prefix.strum_map_tracks.size(); ++index) {
        const auto& track = prefix.strum_map_tracks[index];
        output << (index == 0 ? "\n" : ",\n") << "    {\"eventCount\":" << track.event_count
               << ",\"firstStartTime\":" << track.first_start_time << ",\"lastStartTime\":" << track.last_start_time
               << ",\"distinctMapCodes\":[";
        for (std::size_t code_index = 0; code_index < track.distinct_map_codes.size(); ++code_index) output << (code_index == 0 ? "" : ",") << track.distinct_map_codes[code_index];
        output << "]}";
    }
    output << "\n  ],\n  \"markupArrays\":[";
    static constexpr std::array<const char*, 6> markup_labels = {"soloNotes1", "loop1", "chords1", "soloNotes2", "soloNotes3", "loop2"};
    for (std::size_t index = 0; index < prefix.markup_arrays.size(); ++index) {
        const auto& summary = prefix.markup_arrays[index];
        output << (index == 0 ? "\n" : ",\n") << "    {\"label\":\"" << markup_labels[index] << "\",\"recordCount\":" << summary.record_count
               << ",\"firstTick\":" << summary.first_tick << ",\"lastEndTick\":" << summary.last_end_tick
               << ",\"nestedValueCount\":" << summary.nested_value_count << ",\"distinctValues\":[";
        for (std::size_t value_index = 0; value_index < summary.distinct_values.size(); ++value_index) output << (value_index == 0 ? "" : ",") << summary.distinct_values[value_index];
        output << "]}";
    }
    output << "\n  ],\n  \"vrEventArrays\":[";
    static constexpr std::array<const char*, 8> vr_labels = {"beatmatchSections", "unknown1", "unknown2", "unknown3", "unknown4", "unknown5", "unknownTicks", "unknown6"};
    for (std::size_t index = 0; index < prefix.vr_event_arrays.size(); ++index) {
        const auto& summary = prefix.vr_event_arrays[index];
        output << (index == 0 ? "\n" : ",\n") << "    {\"label\":\"" << vr_labels[index] << "\",\"recordCount\":" << summary.record_count
               << ",\"nestedStringCount\":" << summary.nested_string_count << ",\"distinctStringCount\":" << summary.distinct_string_count
               << ",\"firstTick\":" << summary.first_tick << ",\"lastEndTick\":" << summary.last_end_tick
               << ",\"flagsUnion\":" << static_cast<std::uint32_t>(summary.flags_union) << ",\"reversedByOneTickCount\":" << summary.reversed_by_one_tick_count << ",\"distinctUnknownValues\":[";
        for (std::size_t value_index = 0; value_index < summary.distinct_unknown_values.size(); ++value_index) output << (value_index == 0 ? "" : ",") << summary.distinct_unknown_values[value_index];
        output << "],\"distinctUnknownBytes\":[";
        for (std::size_t value_index = 0; value_index < summary.distinct_unknown_bytes.size(); ++value_index) output << (value_index == 0 ? "" : ",") << static_cast<std::uint32_t>(summary.distinct_unknown_bytes[value_index]);
        output << "]}";
    }
    output << "\n  ],\n  \"midiTracks\":[";
    for (std::size_t index = 0; index < prefix.midi_tracks.size(); ++index) {
        const auto& track = prefix.midi_tracks[index];
        output << (index == 0 ? "\n" : ",\n") << "    {\"eventCount\":" << track.event_count << ",\"textEventCount\":" << track.text_event_count
               << ",\"stringPoolCount\":" << track.string_pool_count << ",\"distinctStringCount\":" << track.distinct_string_count
               << ",\"firstTick\":" << track.first_tick << ",\"lastTick\":" << track.last_tick
               << ",\"unknownHeaderValue\":" << track.unknown_header_value << ",\"unknownHeaderByte\":" << static_cast<std::uint32_t>(track.unknown_header_byte)
               << ",\"distinctEventKinds\":[";
        for (std::size_t value_index = 0; value_index < track.distinct_event_kinds.size(); ++value_index) output << (value_index == 0 ? "" : ",") << static_cast<std::uint32_t>(track.distinct_event_kinds[value_index]);
        output << "],\"distinctMidiMessageTypes\":[";
        for (std::size_t value_index = 0; value_index < track.distinct_midi_message_types.size(); ++value_index) output << (value_index == 0 ? "" : ",") << static_cast<std::uint32_t>(track.distinct_midi_message_types[value_index]);
        output << "],\"distinctTextTypes\":[";
        for (std::size_t value_index = 0; value_index < track.distinct_text_types.size(); ++value_index) output << (value_index == 0 ? "" : ",") << static_cast<std::uint32_t>(track.distinct_text_types[value_index]);
        output << "]}";
    }
    output << "\n  ],\n  \"midiTiming\":{"
           << "\"fuserRevision\":" << prefix.midi_timing.fuser_revision
           << ",\"fuserRevisionTwo\":" << prefix.midi_timing.fuser_revision_two
           << ",\"finalTick\":" << prefix.midi_timing.final_tick
           << ",\"measureCount\":" << prefix.midi_timing.measure_count
           << ",\"tempoCount\":" << prefix.midi_timing.tempo_count
           << ",\"timeSignatureCount\":" << prefix.midi_timing.time_signature_count
           << ",\"beatCount\":" << prefix.midi_timing.beat_count
           << ",\"downbeatCount\":" << prefix.midi_timing.downbeat_count
           << ",\"fuserBlobCount\":" << prefix.midi_timing.fuser_blob_count
           << ",\"fuserBlobByteCount\":" << prefix.midi_timing.fuser_blob_byte_count
           << ",\"trackNameCount\":" << prefix.midi_timing.track_name_count
           << ",\"distinctTrackNameCount\":" << prefix.midi_timing.distinct_track_name_count
           << ",\"unknownWords\":[";
    for (std::size_t index = 0; index < prefix.midi_timing.unknown_words.size(); ++index) output << (index == 0 ? "" : ",") << prefix.midi_timing.unknown_words[index];
    output << "],\"unknownFloats\":[";
    for (std::size_t index = 0; index < prefix.midi_timing.unknown_floats.size(); ++index) output << (index == 0 ? "" : ",") << prefix.midi_timing.unknown_floats[index];
    output << "],\"distinctDownbeatValues\":[";
    for (std::size_t index = 0; index < prefix.midi_timing.distinct_downbeat_values.size(); ++index) output << (index == 0 ? "" : ",") << prefix.midi_timing.distinct_downbeat_values[index];
    output << "]}\n}\n";
    return output.str();
}

RBMidSemanticAudit audit_rbmid_semantics(const RBMidStructuralPrefix& prefix) {
    RBMidSemanticAudit audit;
    audit.complete_file = prefix.remaining_bytes == 0 && prefix.file_end_offset == prefix.header.file_size;
    audit.unique_track_names = prefix.midi_timing.track_name_count == prefix.midi_tracks.size() &&
                               prefix.midi_timing.distinct_track_name_count == prefix.midi_tracks.size();
    audit.playable_track_count_matches_gem_tracks =
        prefix.global_fields.playable_track_count == prefix.gem_tracks.size();
    audit.final_tick_minus_global_event = static_cast<std::int64_t>(prefix.midi_timing.final_tick) -
                                          static_cast<std::int64_t>(prefix.global_fields.final_event_tick);
    audit.final_tick_minus_embedded_track = static_cast<std::int64_t>(prefix.midi_timing.final_tick) -
                                            static_cast<std::int64_t>(prefix.last_track_final_tick);
    audit.final_tick_covers_global_event = audit.final_tick_minus_global_event > 0;
    audit.final_tick_covers_embedded_tracks = audit.final_tick_minus_embedded_track >= 0;
    audit.preview_range_ordered = prefix.global_fields.preview_end_millis >=
                                  prefix.global_fields.preview_start_millis;
    audit.vocal_range_ordered = prefix.vocal_tracks.empty() ||
        prefix.global_fields.minimum_vocal_low_note <= prefix.global_fields.maximum_vocal_high_note;
    audit.measure_minus_downbeat_count = static_cast<std::int64_t>(prefix.midi_timing.measure_count) -
                                         static_cast<std::int64_t>(prefix.midi_timing.downbeat_count);
    return audit;
}

std::string format_rbmid_semantic_audit_json(const RBMidStructuralPrefix& prefix,
                                              const RBMidSemanticAudit& audit) {
    const auto boolean = [](bool value) { return value ? "true" : "false"; };
    std::ostringstream output;
    output << "{\n  \"schemaVersion\":1,\n  \"scope\":\"rbmid-semantic-baseline\""
           << ",\n  \"format\":" << static_cast<std::uint32_t>(prefix.header.format)
           << ",\n  \"evidencePolicy\":\"derived-relations-only\""
           << ",\n  \"completeFile\":" << boolean(audit.complete_file)
           << ",\n  \"uniqueTrackNames\":" << boolean(audit.unique_track_names)
           << ",\n  \"playableTrackCountMatchesGemTracks\":" << boolean(audit.playable_track_count_matches_gem_tracks)
           << ",\n  \"finalTickCoversGlobalEvent\":" << boolean(audit.final_tick_covers_global_event)
           << ",\n  \"finalTickCoversEmbeddedTracks\":" << boolean(audit.final_tick_covers_embedded_tracks)
           << ",\n  \"previewRangeOrdered\":" << boolean(audit.preview_range_ordered)
           << ",\n  \"vocalRangeOrdered\":" << boolean(audit.vocal_range_ordered)
           << ",\n  \"finalTickMinusGlobalEvent\":" << audit.final_tick_minus_global_event
           << ",\n  \"finalTickMinusEmbeddedTrack\":" << audit.final_tick_minus_embedded_track
           << ",\n  \"measureMinusDownbeatCount\":" << audit.measure_minus_downbeat_count
           << "\n}\n";
    return output.str();
}
} // namespace rb4pc::runtime