#include "rb4pc/runtime/rbmid_writer.hpp"

#include "rb4pc/runtime/rbmid_parser.hpp"

#include <algorithm>
#include <array>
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
    LittleEndianWriter() = default;
    explicit LittleEndianWriter(std::vector<std::uint8_t> bytes) : bytes_(std::move(bytes)) {}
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

RB4LyricPrefix build_rb4_drum_fill_prefix(const MidiFileSummary& midi) {
    struct Fill {
        std::uint32_t start_tick = 0;
        std::uint32_t end_tick = 0;
        std::uint32_t lanes = 0;
    };
    struct TrackFills {
        std::string_view name;
        std::uint8_t rank = 0;
        std::vector<Fill> fills;
    };

    auto prefix = build_rb4_lyric_prefix(midi);
    std::vector<TrackFills> tracks;
    for (const auto& track : midi.tracks) {
        TrackConstants constants;
        if (!constants_for_track(track.name, constants)) continue;
        std::map<std::uint64_t, Fill> grouped;
        for (const auto& note : track.notes) {
            if (note.key < 120 || note.key > 124) continue;
            if (note.start_tick > 0xffffffffULL || note.end_tick > 0xffffffffULL)
                throw std::runtime_error("RB4 drum-fill tick exceeds 32-bit range");
            auto& fill = grouped[note.start_tick];
            fill.start_tick = static_cast<std::uint32_t>(note.start_tick);
            fill.end_tick = std::max(fill.end_tick, static_cast<std::uint32_t>(note.end_tick));
            fill.lanes |= 1U << (note.key - 120);
        }
        TrackFills data{track.name, constants.rank, {}};
        for (const auto& [tick, fill] : grouped) {
            (void)tick;
            data.fills.push_back(fill);
        }
        tracks.push_back(std::move(data));
    }
    std::stable_sort(tracks.begin(), tracks.end(), [](const auto& left, const auto& right) {
        return left.rank < right.rank;
    });
    if (tracks.size() != prefix.track_count)
        throw std::runtime_error("RB4 drum-fill track set differs from lyric-prefix track set");

    auto has_matching_fill = [&tracks](std::string_view name, const Fill& candidate) {
        const auto track = std::find_if(tracks.begin(), tracks.end(), [name](const auto& value) {
            return value.name == name;
        });
        if (track == tracks.end()) return false;
        return std::any_of(track->fills.begin(), track->fills.end(), [&candidate](const auto& value) {
            return value.start_tick == candidate.start_tick && value.end_tick == candidate.end_tick;
        });
    };
    auto is_bre = [&has_matching_fill](const Fill& fill) {
        return has_matching_fill("PART DRUMS", fill) &&
               has_matching_fill("PART BASS", fill) &&
               has_matching_fill("PART GUITAR", fill);
    };

    if (tracks.size() > 0xffffffffULL)
        throw std::runtime_error("RB4 drum-fill track count exceeds 32-bit range");
    LittleEndianWriter writer(std::move(prefix.bytes));
    writer.u32(static_cast<std::uint32_t>(tracks.size()));
    for (const auto& track : tracks) {
        if (track.fills.size() > 0xffffffffULL)
            throw std::runtime_error("RB4 drum-fill event count exceeds 32-bit range");
        writer.u32(static_cast<std::uint32_t>(track.fills.size()));
        for (const auto& fill : track.fills) {
            writer.u32(fill.start_tick);
            writer.u32(fill.lanes);
            ++prefix.drum_lane_marker_count;
        }
        writer.u32(static_cast<std::uint32_t>(track.fills.size()));
        for (const auto& fill : track.fills) {
            writer.u32(fill.start_tick);
            writer.u32(fill.end_tick);
            const bool bre = is_bre(fill);
            writer.byte(static_cast<std::uint8_t>(bre));
            ++prefix.drum_fill_count;
            prefix.big_rock_ending_count += bre;
        }
    }
    prefix.bytes = writer.take();
    return prefix;
}

RB4LyricPrefix build_rb4_animation_prefix(const MidiFileSummary& midi) {
    auto prefix = build_rb4_drum_fill_prefix(midi);
    LittleEndianWriter writer(std::move(prefix.bytes));
    // ForgeTool's canonical RB4 writer discards source PART KEYS_ANIM tracks.
    writer.u32(0);
    prefix.bytes = writer.take();
    return prefix;
}
RB4LyricPrefix build_rb4_pro_marker_prefix(const MidiFileSummary& midi) {
    auto prefix = build_rb4_animation_prefix(midi);
    struct TrackMarkers {
        std::uint8_t rank = 0;
        std::vector<std::pair<std::uint32_t, std::uint32_t>> markers{{0, 0}};
    };
    std::vector<TrackMarkers> tracks;
    for (const auto& track : midi.tracks) {
        TrackConstants constants;
        if (!constants_for_track(track.name, constants)) continue;
        TrackMarkers data;
        data.rank = constants.rank;
        if (track.name == "PART DRUMS") {
            std::map<std::uint64_t, std::array<std::int32_t, 3>> changes;
            for (const auto& note : track.notes) {
                if (note.key < 110 || note.key > 112) continue;
                if (note.start_tick > 0xffffffffULL || note.end_tick > 0xffffffffULL)
                    throw std::runtime_error("RB4 pro-marker tick exceeds 32-bit range");
                const auto index = static_cast<std::size_t>(note.key - 110);
                ++changes[note.start_tick][index];
                --changes[note.end_tick][index];
            }
            std::array<std::int32_t, 3> active{};
            for (const auto& [tick, delta] : changes) {
                for (std::size_t index = 0; index < active.size(); ++index) {
                    active[index] += delta[index];
                    if (active[index] < 0)
                        throw std::runtime_error("RB4 pro-marker interval state became negative");
                }
                std::uint32_t flags = 0;
                for (std::size_t index = 0; index < active.size(); ++index)
                    if (active[index] > 0) flags |= 4U << index;
                if (tick == 0 && data.markers.size() == 1) data.markers.front().second = flags;
                else data.markers.emplace_back(static_cast<std::uint32_t>(tick), flags);
            }
        }
        tracks.push_back(std::move(data));
    }
    std::stable_sort(tracks.begin(), tracks.end(), [](const auto& left, const auto& right) {
        return left.rank < right.rank;
    });
    if (tracks.size() != prefix.track_count || tracks.size() > 0xffffffffULL)
        throw std::runtime_error("RB4 pro-marker track set is not representable");

    LittleEndianWriter writer(std::move(prefix.bytes));
    writer.u32(static_cast<std::uint32_t>(tracks.size()));
    for (const auto& track : tracks) {
        if (track.markers.size() > 0xffffffffULL)
            throw std::runtime_error("RB4 pro-marker count exceeds 32-bit range");
        writer.u32(static_cast<std::uint32_t>(track.markers.size()));
        for (const auto& [tick, flags] : track.markers) {
            writer.u32(tick);
            writer.u32(flags);
            ++prefix.pro_marker_count;
        }
        writer.i32(0);
        writer.i32(0);
    }
    prefix.bytes = writer.take();
    return prefix;
}
RB4LyricPrefix build_rb4_lane_marker_prefix(const MidiFileSummary& midi) {
    auto prefix = build_rb4_pro_marker_prefix(midi);
    struct Marker {
        std::uint32_t start_tick = 0;
        std::uint32_t end_tick = 0;
        std::uint32_t lanes = 0;
        std::uint64_t source_order = 0;
    };
    struct TrackMarkers {
        std::uint8_t rank = 0;
        std::vector<Marker> markers;
    };
    std::vector<TrackMarkers> tracks;
    for (const auto& track : midi.tracks) {
        TrackConstants constants;
        if (!constants_for_track(track.name, constants)) continue;
        TrackMarkers data;
        data.rank = constants.rank;
        for (const auto& note : track.notes) {
            if (note.key != 126 && note.key != 127) continue;
            if (track.name != "PART DRUMS" && note.key == 127) continue;
            if (note.start_tick > 0xffffffffULL || note.end_tick > 0xffffffffULL)
                throw std::runtime_error("RB4 lane-marker tick exceeds 32-bit range");
            Marker marker{static_cast<std::uint32_t>(note.start_tick),
                          static_cast<std::uint32_t>(note.end_tick), 0, note.source_order};
            for (const auto& gem : track.notes) {
                if (gem.key < 96 || gem.key > 100 ||
                    gem.start_tick < note.start_tick || gem.start_tick >= note.end_tick) continue;
                const auto bit = 1U << (gem.key - 96);
                if (track.name == "PART DRUMS" && bit == 1) continue;
                marker.lanes |= bit;
            }
            data.markers.push_back(marker);
        }
        std::stable_sort(data.markers.begin(), data.markers.end(), [](const auto& left, const auto& right) {
            if (left.start_tick != right.start_tick) return left.start_tick < right.start_tick;
            return left.source_order < right.source_order;
        });
        tracks.push_back(std::move(data));
    }
    std::stable_sort(tracks.begin(), tracks.end(), [](const auto& left, const auto& right) {
        return left.rank < right.rank;
    });
    if (tracks.size() != prefix.track_count || tracks.size() > 0xffffffffULL)
        throw std::runtime_error("RB4 lane-marker track set is not representable");

    LittleEndianWriter writer(std::move(prefix.bytes));
    writer.u32(static_cast<std::uint32_t>(tracks.size()));
    for (const auto& track : tracks) {
        if (track.markers.size() > 0xffffffffULL)
            throw std::runtime_error("RB4 lane-marker count exceeds 32-bit range");
        if (track.markers.empty()) {
            writer.u32(0);
            continue;
        }
        writer.u32(4);
        writer.u32(0);
        writer.u32(0);
        writer.u32(0);
        writer.u32(static_cast<std::uint32_t>(track.markers.size()));
        for (const auto& marker : track.markers) {
            writer.u32(marker.start_tick);
            writer.u32(marker.end_tick);
            writer.u32(marker.lanes);
            ++prefix.lane_marker_count;
        }
    }
    prefix.bytes = writer.take();
    return prefix;
}
RB4LyricPrefix build_rb4_trill_marker_prefix(const MidiFileSummary& midi) {
    auto prefix = build_rb4_lane_marker_prefix(midi);
    struct Marker {
        std::uint32_t start_tick = 0;
        std::uint32_t end_tick = 0;
        std::int32_t first_fret = 0;
        std::int32_t second_fret = 0;
        std::uint64_t source_order = 0;
    };
    struct TrackMarkers {
        std::uint8_t rank = 0;
        std::vector<Marker> markers;
    };
    std::vector<TrackMarkers> tracks;
    for (const auto& track : midi.tracks) {
        TrackConstants constants;
        if (!constants_for_track(track.name, constants)) continue;
        TrackMarkers data;
        data.rank = constants.rank;
        if (track.name == "PART BASS" || track.name == "PART GUITAR") {
            for (const auto& note : track.notes) {
                if (note.key != 127) continue;
                if (note.start_tick > 0xffffffffULL || note.end_tick > 0xffffffffULL)
                    throw std::runtime_error("RB4 trill-marker tick exceeds 32-bit range");
                std::set<std::int32_t> frets;
                for (const auto& gem : track.notes) {
                    if (gem.key < 96 || gem.key > 100 ||
                        gem.start_tick < note.start_tick || gem.start_tick >= note.end_tick) continue;
                    frets.insert(static_cast<std::int32_t>(gem.key - 96));
                }
                if (frets.size() != 2)
                    throw std::runtime_error("RB4 trill marker does not contain exactly two verified expert frets");
                const auto first = frets.begin();
                const auto second = std::next(first);
                data.markers.push_back({static_cast<std::uint32_t>(note.start_tick),
                                        static_cast<std::uint32_t>(note.end_tick),
                                        *first, *second, note.source_order});
            }
        }
        std::stable_sort(data.markers.begin(), data.markers.end(), [](const auto& left, const auto& right) {
            if (left.start_tick != right.start_tick) return left.start_tick < right.start_tick;
            return left.source_order < right.source_order;
        });
        tracks.push_back(std::move(data));
    }
    std::stable_sort(tracks.begin(), tracks.end(), [](const auto& left, const auto& right) {
        return left.rank < right.rank;
    });
    if (tracks.size() != prefix.track_count || tracks.size() > 0xffffffffULL)
        throw std::runtime_error("RB4 trill-marker track set is not representable");

    LittleEndianWriter writer(std::move(prefix.bytes));
    writer.u32(static_cast<std::uint32_t>(tracks.size()));
    for (const auto& track : tracks) {
        if (track.markers.empty()) {
            writer.u32(0);
            continue;
        }
        if (track.markers.size() > 0xffffffffULL)
            throw std::runtime_error("RB4 trill-marker count exceeds 32-bit range");
        writer.u32(4);
        writer.u32(0);
        writer.u32(0);
        writer.u32(0);
        writer.u32(static_cast<std::uint32_t>(track.markers.size()));
        for (const auto& marker : track.markers) {
            writer.u32(marker.start_tick);
            writer.u32(marker.end_tick);
            writer.i32(marker.first_fret);
            writer.i32(marker.second_fret);
            ++prefix.trill_marker_count;
        }
    }
    prefix.bytes = writer.take();
    return prefix;
}
RB4LyricPrefix build_rb4_drum_mix_prefix(const MidiFileSummary& midi) {
    auto prefix = build_rb4_trill_marker_prefix(midi);
    struct MixEvent {
        std::uint32_t tick = 0;
        std::string text;
        std::size_t source_order = 0;
    };
    struct TrackMixes {
        std::uint8_t rank = 0;
        std::array<std::vector<MixEvent>, 4> difficulties;
    };
    std::vector<TrackMixes> tracks;
    for (const auto& track : midi.tracks) {
        TrackConstants constants;
        if (!constants_for_track(track.name, constants)) continue;
        TrackMixes data;
        data.rank = constants.rank;
        if (track.name == "PART DRUMS") {
            for (std::size_t source_order = 0; source_order < track.text_events.size(); ++source_order) {
                const auto& event = track.text_events[source_order];
                if (!event.text.starts_with("[mix ") || !event.text.ends_with(']')) continue;
                const auto body = std::string_view(event.text).substr(5, event.text.size() - 6);
                if (body.size() < 3 || body[0] < '0' || body[0] > '3' || body[1] != ' ')
                    throw std::runtime_error("RB4 drum-mix command has unsupported syntax");
                if (event.tick > 0xffffffffULL)
                    throw std::runtime_error("RB4 drum-mix tick exceeds 32-bit range");
                const auto difficulty = static_cast<std::size_t>(body[0] - '0');
                data.difficulties[difficulty].push_back({static_cast<std::uint32_t>(event.tick),
                                                         std::string(body.substr(2)), source_order});
            }
            for (auto& difficulty : data.difficulties)
                std::stable_sort(difficulty.begin(), difficulty.end(), [](const auto& left, const auto& right) {
                    if (left.tick != right.tick) return left.tick < right.tick;
                    return left.source_order < right.source_order;
                });
        }
        tracks.push_back(std::move(data));
    }
    std::stable_sort(tracks.begin(), tracks.end(), [](const auto& left, const auto& right) {
        return left.rank < right.rank;
    });
    if (tracks.size() != prefix.track_count || tracks.size() > 0xffffffffULL)
        throw std::runtime_error("RB4 drum-mix track set is not representable");

    LittleEndianWriter writer(std::move(prefix.bytes));
    writer.u32(static_cast<std::uint32_t>(tracks.size()));
    for (const auto& track : tracks) {
        writer.u32(4);
        for (const auto& difficulty : track.difficulties) {
            if (difficulty.size() > 0xffffffffULL)
                throw std::runtime_error("RB4 drum-mix event count exceeds 32-bit range");
            writer.u32(static_cast<std::uint32_t>(difficulty.size()));
            for (const auto& event : difficulty) {
                writer.u32(event.tick);
                writer.string(event.text);
                ++prefix.drum_mix_event_count;
            }
        }
    }
    prefix.bytes = writer.take();
    return prefix;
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