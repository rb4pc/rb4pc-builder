#include "rb4pc/runtime/rbmid_writer.hpp"

#include "rb4pc/runtime/rbmid_parser.hpp"

#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace rb4pc::runtime {
namespace {

class LittleEndianWriter {
public:
    void byte(std::uint8_t value) { bytes_.push_back(value); }

    void u32(std::uint32_t value) {
        bytes_.push_back(static_cast<std::uint8_t>(value));
        bytes_.push_back(static_cast<std::uint8_t>(value >> 8));
        bytes_.push_back(static_cast<std::uint8_t>(value >> 16));
        bytes_.push_back(static_cast<std::uint8_t>(value >> 24));
    }

    void i32(std::int32_t value) { u32(static_cast<std::uint32_t>(value)); }

    void string(std::string_view value) {
        if (value.size() > 0xffffffffULL)
            throw std::runtime_error("RB4 lyric-prefix string exceeds 32-bit length");
        u32(static_cast<std::uint32_t>(value.size()));
        bytes_.insert(bytes_.end(), value.begin(), value.end());
    }

    [[nodiscard]] std::vector<std::uint8_t> take() { return std::move(bytes_); }

private:
    std::vector<std::uint8_t> bytes_;
};

struct TrackConstants {
    std::uint8_t rank = 0;
    std::int32_t one = 0;
    std::int32_t two = 0;
    std::uint8_t three = 0;
};

bool constants_for_track(std::string_view name, TrackConstants& constants) {
    if (name == "PART DRUMS") { constants = {0, 0, 0, 1}; return true; }
    if (name == "PART GUITAR") { constants = {2, 1, 1, 0}; return true; }
    if (name == "PART BASS") { constants = {1, 2, 2, 0}; return true; }
    if (name == "PART VOCALS" || name == "HARM1" ||
        name == "HARM2" || name == "HARM3") {
        constants = {static_cast<std::uint8_t>(name == "PART VOCALS" ? 3 :
            name == "HARM1" ? 4 : name == "HARM2" ? 5 : 6), 3, 3, 0};
        return true;
    }
    return false;
}

} // namespace

RB4LyricPrefix build_rb4_lyric_prefix(const MidiFileSummary& midi) {
    struct TrackData {
        const MidiTrackSummary* track = nullptr;
        TrackConstants constants;
        std::map<std::uint64_t, std::string> lyrics;
    };

    std::vector<TrackData> tracks;
    for (const auto& track : midi.tracks) {
        TrackConstants constants;
        if (!constants_for_track(track.name, constants)) continue;
        TrackData data{&track, constants, {}};
        if (constants.one == 3) {
            std::set<std::uint64_t> authored_ticks;
            for (const auto& note : track.notes)
                if (note.key >= 36 && note.key <= 84) authored_ticks.insert(note.start_tick);
            for (const auto& event : track.text_events) {
                if (!authored_ticks.contains(event.tick)) continue;
                if (event.text.size() >= 2 && event.text.front() == '[' && event.text.back() == ']') continue;
                if (event.type == 1) data.lyrics.try_emplace(event.tick, event.text);
                if (event.type == 5) data.lyrics[event.tick] = event.text;
            }
            if (data.lyrics.size() != authored_ticks.size())
                throw std::runtime_error("RB4 lyric-prefix track has authored notes without unique text tokens: " + track.name);
        }
        tracks.push_back(std::move(data));
    }
    std::stable_sort(tracks.begin(), tracks.end(), [](const auto& left, const auto& right) {
        return left.constants.rank < right.constants.rank;
    });
    if (tracks.empty()) throw std::runtime_error("RB4 lyric prefix requires at least one supported playable track");
    if (tracks.size() > 0xffffffffULL)
        throw std::runtime_error("RB4 lyric-prefix track count exceeds 32-bit range");

    LittleEndianWriter writer;
    writer.u32(static_cast<std::uint32_t>(RBMidFormat::rb4));
    writer.u32(static_cast<std::uint32_t>(tracks.size()));
    std::size_t lyric_count = 0;
    for (const auto& data : tracks) {
        writer.string(data.track->name);
        writer.u32(static_cast<std::uint32_t>(data.lyrics.size()));
        for (const auto& [tick, lyric] : data.lyrics) {
            if (tick > 0xffffffffULL)
                throw std::runtime_error("RB4 lyric-prefix tick exceeds 32-bit range");
            writer.u32(static_cast<std::uint32_t>(tick));
            writer.string(lyric);
        }
        writer.i32(data.constants.one);
        writer.i32(data.constants.two);
        writer.byte(data.constants.three);
        lyric_count += data.lyrics.size();
    }
    return {writer.take(), tracks.size(), lyric_count};
}

void write_rb4_lyric_prefix(const std::filesystem::path& output_path,
                            const RB4LyricPrefix& prefix) {
    if (std::filesystem::exists(output_path))
        throw std::runtime_error("RB4 lyric-prefix output already exists");
    std::ofstream output(output_path, std::ios::binary);
    output.write(reinterpret_cast<const char*>(prefix.bytes.data()),
                 static_cast<std::streamsize>(prefix.bytes.size()));
    if (!output) throw std::runtime_error("could not write RB4 lyric prefix");
}

} // namespace rb4pc::runtime