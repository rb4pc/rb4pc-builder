#include "rb4pc/runtime/rbmid_parser.hpp"

#include <array>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <limits>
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
    result.remaining_bytes = reader.remaining();
    return result;
}

std::string format_rbmid_structural_prefix_json(const RBMidStructuralPrefix& prefix) {
    std::ostringstream output;
    output << "{\n  \"schemaVersion\":1,\n  \"scope\":\"format-and-lyrics-prefix\","
           << "\n  \"format\":" << static_cast<std::uint32_t>(prefix.header.format)
           << ",\n  \"fileSize\":" << prefix.header.file_size
           << ",\n  \"lyricTrackCount\":" << prefix.lyric_tracks.size()
           << ",\n  \"totalLyricCount\":" << prefix.total_lyric_count
           << ",\n  \"drumFillsOffset\":" << prefix.drum_fills_offset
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
    output << "\n  ]\n}\n";
    return output.str();
}

} // namespace rb4pc::runtime