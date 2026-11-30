#include "rb4pc/runtime/rbmid_writer.hpp"

#include "rb4pc/runtime/rbmid_parser.hpp"
#include "rb4pc/runtime/five_fret_chart.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <array>
#include <fstream>
#include <map>
#include <optional>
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

    void u16(std::uint16_t value) {
        bytes_.push_back(static_cast<std::uint8_t>(value));
        bytes_.push_back(static_cast<std::uint8_t>(value >> 8));
    }

    void f32(float value) { u32(std::bit_cast<std::uint32_t>(value)); }

    void string(std::string_view value) {
        if (value.size() > 0xffffffffULL)
            throw std::runtime_error("RB4 lyric-prefix string exceeds 32-bit length");
        u32(static_cast<std::uint32_t>(value.size()));
        bytes_.insert(bytes_.end(), value.begin(), value.end());
    }

    [[nodiscard]] std::size_t size() const { return bytes_.size(); }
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
RB4LyricPrefix build_rb4_gem_track_prefix(const MidiFileSummary& midi) {
    auto prefix = build_rb4_drum_mix_prefix(midi);
    struct Gem {
        float start_millis = 0.0F;
        std::uint32_t start_tick = 0;
        std::uint16_t length_millis = 0;
        std::uint16_t length_ticks = 0;
        std::uint32_t lanes = 0;
        bool is_hopo = false;
        bool no_tail = false;
        std::uint32_t final_field = 0;
        std::uint64_t source_order = 0;
    };
    struct TrackGems {
        std::uint8_t rank = 0;
        std::array<std::vector<Gem>, 4> difficulties;
    };
    constexpr std::array<ChartDifficulty, 4> difficulties{
        ChartDifficulty::easy, ChartDifficulty::medium,
        ChartDifficulty::hard, ChartDifficulty::expert};
    constexpr std::array<std::uint8_t, 4> first_keys{60, 72, 84, 96};

    const auto checked_tick = [](std::uint64_t tick) {
        if (tick > std::numeric_limits<std::uint32_t>::max())
            throw std::runtime_error("RB4 gem tick exceeds 32-bit range");
        return static_cast<std::uint32_t>(tick);
    };
    const auto checked_length_ticks = [](std::uint64_t length) {
        if (length > std::numeric_limits<std::uint16_t>::max())
            throw std::runtime_error("RB4 gem duration exceeds 16-bit tick range");
        return static_cast<std::uint16_t>(length);
    };
    const auto timing = [&midi](std::uint64_t start_tick, std::uint64_t end_tick) {
        const auto start_seconds = forge_midi_tick_to_seconds(midi, start_tick);
        const auto end_seconds = forge_midi_tick_to_seconds(midi, end_tick);
        const auto duration_millis = (end_seconds - start_seconds) * 1000.0;
        if (!std::isfinite(start_seconds) || !std::isfinite(duration_millis) ||
            duration_millis < 0.0 || duration_millis > std::numeric_limits<std::uint16_t>::max())
            throw std::runtime_error("RB4 gem millisecond timing is not representable");
        return std::pair{static_cast<float>(start_seconds) * 1000.0F,
                         static_cast<std::uint16_t>(duration_millis)};
    };
    const auto marker_active = [](const MidiTrackSummary& track, std::uint8_t key,
                                  std::uint64_t tick, std::uint64_t anticipation) {
        return std::any_of(track.notes.begin(), track.notes.end(), [&](const MidiNote& note) {
            return note.key == key && note.start_tick <= tick + anticipation && tick < note.end_tick;
        });
    };

    std::vector<TrackGems> tracks;
    for (const auto& track : midi.tracks) {
        TrackConstants constants;
        if (!constants_for_track(track.name, constants)) continue;
        TrackGems data;
        data.rank = constants.rank;
        for (std::size_t difficulty_index = 0; difficulty_index < difficulties.size(); ++difficulty_index) {
            auto& output = data.difficulties[difficulty_index];
            const auto base = first_keys[difficulty_index];
            if (track.name == "PART DRUMS") {
                for (const auto& note : track.notes) {
                    if (note.key < base || note.key >= base + 5) continue;
                    const auto [start_millis, length_millis] = timing(note.start_tick, note.end_tick);
                    const auto lane = static_cast<std::uint32_t>(note.key - base);
                    const auto cymbal = lane >= 2 &&
                        !marker_active(track, static_cast<std::uint8_t>(108 + lane), note.start_tick,
                                       difficulty_index >= 2 ? 3U : 0U);
                    output.push_back({start_millis, checked_tick(note.start_tick), length_millis,
                                      checked_length_ticks(note.end_tick - note.start_tick),
                                      1U << lane, false, true, cymbal ? 1U : 0U,
                                      note.source_order});
                }
                std::sort(output.begin(), output.end(), [](const Gem& left, const Gem& right) {
                    if (left.start_tick != right.start_tick) return left.start_tick < right.start_tick;
                    if (left.length_ticks != right.length_ticks) return left.length_ticks < right.length_ticks;
                    return left.source_order < right.source_order;
                });
                continue;
            }
            if (track.name != "PART GUITAR" && track.name != "PART BASS") continue;
            const auto chart = build_five_fret_chart(track, difficulties[difficulty_index]);
            for (const auto& chord : chart.chords) {
                const MidiNote* highest = nullptr;
                std::array<bool, 5> seen{};
                bool duplicate = false;
                for (const auto& note : track.notes) {
                    if (note.start_tick != chord.start_tick || note.key < base || note.key >= base + 5) continue;
                    const auto lane = static_cast<std::size_t>(note.key - base);
                    duplicate = duplicate || seen[lane];
                    seen[lane] = true;
                    if (highest == nullptr || note.key > highest->key) highest = &note;
                }
                if (highest == nullptr) throw std::runtime_error("RB4 five-fret chord has no component note");
                const auto end_tick = duplicate ? chord.start_tick : highest->end_tick;
                const auto [start_millis, length_millis] = timing(chord.start_tick, end_tick);
                const auto length_ticks = checked_length_ticks(end_tick - chord.start_tick);
                bool automatic_hopo = false;
                if (!output.empty()) {
                    const auto& previous = output.back();
                    const auto single_lane = chord.lane_mask != 0 &&
                        (chord.lane_mask & (chord.lane_mask - 1U)) == 0;
                    automatic_hopo = single_lane && (chord.lane_mask & previous.lanes) == 0 &&
                        chord.start_tick - previous.start_tick < 170U;
                }
                const auto force_hopo = marker_active(track, static_cast<std::uint8_t>(base + 5), chord.start_tick, 0);
                const auto force_strum = marker_active(track, static_cast<std::uint8_t>(base + 6), chord.start_tick, 0);
                const auto is_hopo = difficulty_index < 2 ? false :
                    (force_strum ? false : (force_hopo ? true : automatic_hopo));
                const auto no_tail = difficulty_index == 3
                    ? (length_ticks <= 120U || (is_hopo && length_ticks <= 160U))
                    : length_ticks <= 160U;
                output.push_back({start_millis, checked_tick(chord.start_tick), length_millis,
                                  length_ticks, chord.lane_mask, is_hopo, no_tail,
                                  (chord.lane_mask & 3U) == 0 ? 1U : 0U, 0});
            }
        }
        tracks.push_back(std::move(data));
    }
    std::stable_sort(tracks.begin(), tracks.end(), [](const TrackGems& left, const TrackGems& right) {
        return left.rank < right.rank;
    });
    if (tracks.size() != prefix.track_count || tracks.size() > std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("RB4 gem-track set is not representable");

    LittleEndianWriter writer(std::move(prefix.bytes));
    writer.u32(static_cast<std::uint32_t>(tracks.size()));
    for (const auto& track : tracks) {
        writer.u32(4);
        for (const auto& gems : track.difficulties) {
            if (gems.size() > std::numeric_limits<std::uint32_t>::max())
                throw std::runtime_error("RB4 gem count exceeds 32-bit range");
            writer.u32(170);
            writer.u32(static_cast<std::uint32_t>(gems.size()));
            for (const auto& gem : gems) {
                writer.f32(gem.start_millis);
                writer.u32(gem.start_tick);
                writer.u16(gem.length_millis);
                writer.u16(gem.length_ticks);
                writer.u32(gem.lanes);
                writer.byte(static_cast<std::uint8_t>(gem.is_hopo));
                writer.byte(static_cast<std::uint8_t>(gem.no_tail));
                writer.u32(gem.final_field);
                ++prefix.gem_count;
            }
        }
        writer.i32(170);
    }
    prefix.bytes = writer.take();
    return prefix;
}
RB4LyricPrefix build_rb4_section_prefix(const MidiFileSummary& midi) {
    auto prefix = build_rb4_gem_track_prefix(midi);
    struct Section {
        std::uint32_t start_tick = 0;
        std::uint32_t length_ticks = 0;
        std::uint64_t source_order = 0;
    };
    struct TrackSections {
        std::uint8_t rank = 0;
        std::array<std::vector<Section>, 2> types;
    };

    std::vector<TrackSections> tracks;
    for (const auto& track : midi.tracks) {
        TrackConstants constants;
        if (!constants_for_track(track.name, constants)) continue;
        TrackSections data;
        data.rank = constants.rank;
        for (const auto& note : track.notes) {
            const auto instrument_track = track.name == "PART DRUMS" ||
                track.name == "PART GUITAR" || track.name == "PART BASS";
            const auto type = note.key == 116 ? 0 : note.key == 103 && instrument_track ? 1 : -1;
            if (type < 0) continue;
            if (note.start_tick > std::numeric_limits<std::uint32_t>::max() ||
                note.end_tick < note.start_tick ||
                note.end_tick - note.start_tick > std::numeric_limits<std::uint32_t>::max())
                throw std::runtime_error("RB4 overdrive/solo section is not representable");
            data.types[static_cast<std::size_t>(type)].push_back({
                static_cast<std::uint32_t>(note.start_tick),
                static_cast<std::uint32_t>(note.end_tick - note.start_tick),
                note.source_order});
        }
        for (auto& sections : data.types) {
            std::stable_sort(sections.begin(), sections.end(), [](const Section& left, const Section& right) {
                if (left.start_tick != right.start_tick) return left.start_tick < right.start_tick;
                return left.source_order < right.source_order;
            });
        }
        tracks.push_back(std::move(data));
    }
    std::stable_sort(tracks.begin(), tracks.end(), [](const TrackSections& left, const TrackSections& right) {
        return left.rank < right.rank;
    });
    if (tracks.size() != prefix.track_count || tracks.size() > std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("RB4 section track set is not representable");

    LittleEndianWriter writer(std::move(prefix.bytes));
    writer.u32(static_cast<std::uint32_t>(tracks.size()));
    for (const auto& track : tracks) {
        writer.u32(4);
        for (std::size_t difficulty = 0; difficulty < 4; ++difficulty) {
            (void)difficulty;
            writer.u32(6);
            for (std::size_t type = 0; type < 6; ++type) {
                if (type >= track.types.size()) {
                    writer.u32(0);
                    continue;
                }
                const auto& sections = track.types[type];
                if (sections.size() > std::numeric_limits<std::uint32_t>::max())
                    throw std::runtime_error("RB4 section count exceeds 32-bit range");
                writer.u32(static_cast<std::uint32_t>(sections.size()));
                for (const auto& section : sections) {
                    writer.u32(section.start_tick);
                    writer.u32(section.length_ticks);
                    ++prefix.section_count;
                }
            }
        }
    }
    prefix.bytes = writer.take();
    return prefix;
}
RB4LyricPrefix build_rb4_vocal_prefix(const MidiFileSummary& midi) {
    auto prefix = build_rb4_section_prefix(midi);
    struct Phrase {
        float start_millis = 0.0F;
        float length_millis = 0.0F;
        std::uint32_t start_tick = 0;
        std::uint32_t length_ticks = 0;
        std::int32_t start_note_index = -1;
        std::int32_t end_note_index = -1;
        bool pitched = false;
        bool unpitched = false;
        float low_note = std::numeric_limits<float>::max();
        float high_note = -std::numeric_limits<float>::max();
        std::uint8_t flags = 0;
        bool percussion = false;
    };
    struct VocalNote {
        std::int32_t phrase_index = 0;
        std::int32_t midi_note = 0;
        std::int32_t midi_note_two = 0;
        float start_millis = 0.0F;
        std::uint32_t start_tick = 0;
        float length_millis = 0.0F;
        std::uint16_t length_ticks = 0;
        std::string lyric;
        bool last_note = false;
        bool unpitched = false;
        bool generous_unpitched = false;
        bool range_divider = false;
        std::uint8_t phrase_flags = 0;
        bool portamento = false;
        bool show_lyric = true;
    };
    struct Freestyle { float start_millis = 0.0F; float end_millis = 0.0F; };
    struct VocalTrack {
        std::string_view name;
        std::vector<Phrase> fake_phrases;
        std::vector<Phrase> authored_phrases;
        std::vector<VocalNote> notes;
        std::vector<std::uint32_t> percussion;
        std::vector<Freestyle> freestyle;
    };
    struct Event {
        std::uint64_t tick = 0;
        std::uint32_t priority = 0;
        std::uint64_t source_order = 0;
        const MidiNote* note = nullptr;
        std::string text;
    };
    constexpr std::array<std::string_view, 4> names{"PART VOCALS", "HARM1", "HARM2", "HARM3"};
    const auto checked_u32 = [](std::uint64_t value, const char* label) {
        if (value > std::numeric_limits<std::uint32_t>::max()) throw std::runtime_error(label);
        return static_cast<std::uint32_t>(value);
    };
    const auto forge_millis = [&midi](std::uint64_t tick) {
        return static_cast<float>(forge_midi_tick_to_seconds(midi, tick)) * 1000.0F;
    };
    const auto note_length_millis = [&midi](const MidiNote& note) {
        return static_cast<float>(forge_midi_tick_to_seconds(midi, note.end_tick) -
                                  forge_midi_tick_to_seconds(midi, note.start_tick)) * 1000.0F;
    };
    const auto trim_spaces = [](std::string value) {
        const auto first = value.find_first_not_of(' ');
        if (first == std::string::npos) return std::string{};
        const auto last = value.find_last_not_of(' ');
        return value.substr(first, last - first + 1);
    };
    const auto clean_lyric = [](std::string value) {
        for (const char marker : {'$', '#', '^'})
            value.erase(std::remove(value.begin(), value.end(), marker), value.end());
        return value;
    };
    std::map<std::uint64_t, std::string> harmony_one_lyrics;
    const auto harmony_one = std::find_if(midi.tracks.begin(), midi.tracks.end(),
        [](const MidiTrackSummary& track) { return track.name == "HARM1"; });
    if (harmony_one != midi.tracks.end()) {
        for (const auto& event : harmony_one->text_events) {
            if (event.type == 1) harmony_one_lyrics.try_emplace(event.tick, event.text);
            if (event.type == 5) harmony_one_lyrics[event.tick] = event.text;
        }
    }
    const auto measure_ticks = forge_midi_measure_ticks(midi);
    if (measure_ticks.empty()) throw std::runtime_error("RB4 vocal writer requires a completed MIDI measure");
    const auto& final_signature = midi.time_signature_changes.back();
    const auto final_measure_length = 480ULL * final_signature.numerator * 4ULL /
                                      final_signature.denominator;
    const auto final_measure_end = checked_u32(measure_ticks.back() + final_measure_length,
        "RB4 vocal final measure exceeds 32-bit range");

    std::vector<VocalTrack> vocals;
    float global_low_note = std::numeric_limits<float>::max();
    float global_high_note = -std::numeric_limits<float>::max();
    for (std::size_t name_index = 0; name_index < names.size(); ++name_index) {
        const auto track_iterator = std::find_if(midi.tracks.begin(), midi.tracks.end(), [&](const auto& track) {
            return track.name == names[name_index];
        });
        if (track_iterator == midi.tracks.end()) continue;
        const auto& track = *track_iterator;
        const bool copy_previous_phrases = name_index >= 2;
        VocalTrack output;
        output.name = names[name_index];
        if (copy_previous_phrases) {
            if (vocals.empty()) throw std::runtime_error("RB4 harmony phrase inheritance has no previous vocal track");
            for (const auto& source : vocals.back().fake_phrases) {
                Phrase phrase;
                phrase.start_millis = source.start_millis;
                phrase.length_millis = source.length_millis;
                phrase.start_tick = source.start_tick;
                phrase.length_ticks = source.length_ticks;
                phrase.start_note_index = source.start_note_index == -1 ? -1 : 0;
                phrase.end_note_index = source.end_note_index == -1 ? -1 : 0;
                phrase.flags = source.flags;
                output.fake_phrases.push_back(phrase);
            }
        } else {
            output.fake_phrases.emplace_back();
        }
        std::size_t current_fake = 0;
        std::optional<std::size_t> current_authored;
        bool has_pitched = false;
        std::vector<Event> events;
        std::uint64_t text_order = 0;
        std::set<std::uint64_t> own_lyric_ticks;
        for (const auto& text : track.text_events) {
            if (text.type != 1 && text.type != 5) continue;
            events.push_back({text.tick, 0, text_order++, nullptr, text.text});
            if (!text.text.empty() && text.text.front() != '[') own_lyric_ticks.insert(text.tick);
        }
        if (copy_previous_phrases) {
            for (const auto& note : track.notes) {
                if (note.key < 36 || note.key > 84 || own_lyric_ticks.contains(note.start_tick)) continue;
                const auto inherited = harmony_one_lyrics.find(note.start_tick);
                if (inherited != harmony_one_lyrics.end())
                    events.push_back({note.start_tick, 0, text_order++, nullptr, inherited->second});
            }
        }
        for (const auto& note : track.notes)
            events.push_back({note.start_tick, 128U - note.key, note.source_order, &note, {}});
        std::stable_sort(events.begin(), events.end(), [](const Event& left, const Event& right) {
            if (left.tick != right.tick) return left.tick < right.tick;
            if (left.priority != right.priority) return left.priority < right.priority;
            return left.source_order < right.source_order;
        });
        std::vector<std::string> lyrics;
        for (const auto& event : events) {
            if (event.note == nullptr) {
                if (!event.text.empty() && event.text.front() != '[') lyrics.push_back(trim_spaces(event.text));
                continue;
            }
            const auto& note = *event.note;
            if (note.key == 105 || note.key == 106) {
                const auto flag = static_cast<std::uint8_t>(note.key == 105 ? 1 : 2);
                if (current_authored && output.authored_phrases[*current_authored].start_tick == note.start_tick) {
                    output.authored_phrases[*current_authored].flags = static_cast<std::uint8_t>(
                        output.authored_phrases[*current_authored].flags + flag);
                    output.fake_phrases[current_fake].flags = output.authored_phrases[*current_authored].flags;
                    continue;
                }
                if (!copy_previous_phrases) {
                    if (!output.notes.empty()) output.notes.back().last_note = true;
                    auto& previous = output.fake_phrases[current_fake];
                    if (previous.start_tick == 0) {
                        if (note.start_tick < 640) throw std::runtime_error("RB4 vocal phrase begins before Forge padding");
                        previous.length_ticks = static_cast<std::uint32_t>(note.start_tick - 640);
                        previous.length_millis = forge_millis(previous.length_ticks);
                    }
                    const auto start = previous.start_tick + previous.length_ticks;
                    const auto end = checked_u32(note.end_tick, "RB4 vocal phrase end exceeds 32-bit range");
                    Phrase generated;
                    generated.start_tick = start;
                    generated.length_ticks = end - start;
                    generated.start_millis = forge_millis(start);
                    generated.length_millis = forge_millis(end) - forge_millis(start);
                    generated.start_note_index = static_cast<std::int32_t>(output.notes.size());
                    generated.end_note_index = static_cast<std::int32_t>(output.notes.size());
                    generated.flags = flag;
                    output.fake_phrases.push_back(generated);
                    current_fake = output.fake_phrases.size() - 1;
                }
                Phrase authored;
                authored.start_tick = checked_u32(note.start_tick, "RB4 authored phrase tick exceeds 32-bit range");
                authored.length_ticks = checked_u32(note.end_tick - note.start_tick,
                    "RB4 authored phrase length exceeds 32-bit range");
                authored.start_note_index = name_index == 2 ? -1 : static_cast<std::int32_t>(output.notes.size());
                authored.end_note_index = authored.start_note_index;
                authored.flags = flag;
                output.authored_phrases.push_back(authored);
                current_authored = output.authored_phrases.size() - 1;
                continue;
            }
            if (note.key == 96 || note.key == 97) {
                output.fake_phrases[current_fake].percussion = true;
                if (note.key == 96) output.percussion.push_back(checked_u32(note.start_tick,
                    "RB4 vocal percussion tick exceeds 32-bit range"));
                continue;
            }
            if (note.key == 116) continue;
            if (note.key < 36 || note.key > 84) continue;
            if (lyrics.empty()) throw std::runtime_error("RB4 vocal note has no lyric");
            if (copy_previous_phrases) {
                const auto found = std::find_if(output.fake_phrases.begin(), output.fake_phrases.end(),
                    [&note](const Phrase& phrase) { return phrase.start_tick + phrase.length_ticks > note.start_tick; });
                if (found == output.fake_phrases.end())
                    throw std::runtime_error("RB4 harmony note is outside inherited phrase coverage");
                const auto next_fake = static_cast<std::size_t>(std::distance(output.fake_phrases.begin(), found));
                if (next_fake != current_fake) {
                    current_fake = next_fake;
                    if (output.fake_phrases[current_fake].start_note_index == 0)
                        output.fake_phrases[current_fake].start_note_index = static_cast<std::int32_t>(output.notes.size());
                    if (!output.notes.empty()) output.notes.back().last_note = true;
                }
            }
            const auto raw_lyric = lyrics.back();
            const auto cleaned = clean_lyric(raw_lyric);
            if (cleaned == "+") {
                if (output.notes.empty()) throw std::runtime_error("RB4 vocal track starts with a continuation lyric");
                const auto& previous = output.notes.back();
                VocalNote bridge;
                bridge.phrase_index = previous.phrase_index;
                bridge.midi_note = previous.midi_note_two;
                bridge.midi_note_two = note.key;
                bridge.start_millis = previous.start_millis + previous.length_millis;
                bridge.start_tick = previous.start_tick + previous.length_ticks;
                const auto current_start = forge_millis(note.start_tick);
                bridge.length_millis = current_start - (previous.start_millis + previous.length_millis);
                const auto bridge_ticks = note.start_tick - bridge.start_tick;
                if (bridge_ticks > std::numeric_limits<std::uint16_t>::max())
                    throw std::runtime_error("RB4 vocal portamento exceeds 16-bit tick range");
                bridge.length_ticks = static_cast<std::uint16_t>(bridge_ticks);
                bridge.phrase_flags = previous.phrase_flags;
                bridge.portamento = true;
                bridge.show_lyric = previous.show_lyric;
                output.notes.push_back(std::move(bridge));
            }
            const auto last_end = output.notes.empty() ? 0.0F :
                output.notes.back().start_millis + output.notes.back().length_millis;
            const auto current_start = forge_millis(note.start_tick);
            const auto gap = current_start - last_end;
            if (gap > 600.0F) {
                const auto padding = gap <= 800.0F ? 50.0F : 100.0F;
                output.freestyle.push_back({last_end + padding, current_start - padding});
            }
            VocalNote authored;
            authored.phrase_index = static_cast<std::int32_t>(current_fake);
            authored.midi_note = note.key;
            authored.midi_note_two = note.key;
            authored.start_millis = current_start;
            authored.start_tick = checked_u32(note.start_tick, "RB4 vocal note tick exceeds 32-bit range");
            authored.length_millis = note_length_millis(note);
            const auto length_ticks = note.end_tick - note.start_tick;
            if (length_ticks > std::numeric_limits<std::uint16_t>::max())
                throw std::runtime_error("RB4 vocal note exceeds 16-bit tick range");
            authored.length_ticks = static_cast<std::uint16_t>(length_ticks);
            authored.lyric = cleaned == "+" ? std::string{} : cleaned;
            authored.unpitched = raw_lyric.find('#') != std::string::npos || raw_lyric.find('^') != std::string::npos;
            authored.generous_unpitched = raw_lyric.find('^') != std::string::npos;
            authored.range_divider = raw_lyric.find('%') != std::string::npos;
            authored.phrase_flags = output.fake_phrases[current_fake].flags;
            authored.portamento = cleaned == "+";
            authored.show_lyric = raw_lyric.find('$') == std::string::npos;
            output.notes.push_back(authored);
            auto& phrase = output.fake_phrases[current_fake];
            if (authored.unpitched) phrase.unpitched = true;
            else {
                has_pitched = true;
                phrase.pitched = true;
                phrase.low_note = std::min(phrase.low_note, static_cast<float>(note.key));
                phrase.high_note = std::max(phrase.high_note, static_cast<float>(note.key));
            }
            phrase.end_note_index = static_cast<std::int32_t>(output.notes.size());
            if (current_authored && name_index < 2) {
                auto& authored_phrase = output.authored_phrases[*current_authored];
                authored_phrase.end_note_index = phrase.end_note_index;
                authored_phrase.unpitched = phrase.unpitched;
            }
            global_low_note = std::min(global_low_note, static_cast<float>(note.key));
            global_high_note = std::max(global_high_note, static_cast<float>(note.key));
        }
        if (output.notes.empty()) continue;
        output.freestyle.push_back({output.notes.back().start_millis +
            output.notes.back().length_millis + 100.0F, forge_millis(final_measure_end)});
        output.notes.back().last_note = true;
        if (has_pitched) {
            for (auto& phrase : output.fake_phrases) {
                phrase.low_note = global_low_note;
                phrase.high_note = global_high_note;
            }
        }
        if (name_index == 3 && copy_previous_phrases) {
            output.authored_phrases.clear();
            output.freestyle = vocals.back().freestyle;
        }
        vocals.push_back(std::move(output));
    }

    const auto write_phrase = [&prefix](LittleEndianWriter& writer, const Phrase& phrase) {
        writer.f32(phrase.start_millis); writer.f32(phrase.length_millis);
        writer.u32(phrase.start_tick); writer.u32(phrase.length_ticks);
        writer.i32(phrase.start_note_index); writer.i32(phrase.end_note_index);
        writer.byte(static_cast<std::uint8_t>(phrase.pitched));
        writer.byte(static_cast<std::uint8_t>(phrase.unpitched));
        for (int index = 0; index < 9; ++index) writer.byte(0);
        writer.f32(phrase.low_note); writer.f32(phrase.high_note);
        writer.byte(phrase.flags); writer.byte(static_cast<std::uint8_t>(phrase.percussion));
        writer.i32(0); writer.i32(0);
        ++prefix.vocal_phrase_count;
    };
    LittleEndianWriter writer(std::move(prefix.bytes));
    if (vocals.size() > std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("RB4 vocal track count exceeds 32-bit range");
    writer.u32(static_cast<std::uint32_t>(vocals.size()));
    prefix.vocal_track_count = vocals.size();
    for (const auto& track : vocals) {
        writer.u32(static_cast<std::uint32_t>(track.fake_phrases.size()));
        for (const auto& phrase : track.fake_phrases) write_phrase(writer, phrase);
        writer.u32(static_cast<std::uint32_t>(track.authored_phrases.size()));
        for (const auto& phrase : track.authored_phrases) write_phrase(writer, phrase);
        writer.u32(static_cast<std::uint32_t>(track.notes.size()));
        for (const auto& note : track.notes) {
            writer.i32(note.phrase_index); writer.i32(note.midi_note); writer.i32(note.midi_note_two);
            writer.f32(note.start_millis); writer.u32(note.start_tick); writer.f32(note.length_millis);
            writer.u16(note.length_ticks); writer.string(note.lyric);
            writer.byte(static_cast<std::uint8_t>(note.last_note)); writer.byte(0);
            writer.byte(static_cast<std::uint8_t>(note.unpitched));
            writer.byte(static_cast<std::uint8_t>(note.generous_unpitched));
            writer.byte(static_cast<std::uint8_t>(note.range_divider)); writer.byte(note.phrase_flags);
            writer.byte(static_cast<std::uint8_t>(note.portamento)); writer.byte(0);
            writer.byte(static_cast<std::uint8_t>(note.show_lyric));
            ++prefix.vocal_note_count;
        }
        writer.u32(static_cast<std::uint32_t>(track.percussion.size()));
        for (const auto tick : track.percussion) { writer.u32(tick); ++prefix.vocal_percussion_count; }
        writer.u32(static_cast<std::uint32_t>(track.freestyle.size()));
        for (const auto& region : track.freestyle) {
            writer.f32(region.start_millis); writer.f32(region.end_millis);
            ++prefix.vocal_freestyle_count;
        }
    }
    prefix.bytes = writer.take();
    return prefix;
}
RB4LyricPrefix build_rb4_global_prefix(const MidiFileSummary& midi) {
    auto prefix = build_rb4_vocal_prefix(midi);
    float low_note = 100.0F;
    float high_note = 0.0F;
    for (const auto& track : midi.tracks) {
        if (track.name != "PART VOCALS" && track.name != "HARM1" &&
            track.name != "HARM2" && track.name != "HARM3") continue;
        for (const auto& note : track.notes) {
            if (note.key < 36 || note.key > 84) continue;
            low_note = std::min(low_note, static_cast<float>(note.key));
            high_note = std::max(high_note, static_cast<float>(note.key));
        }
    }
    const auto events = std::find_if(midi.tracks.begin(), midi.tracks.end(),
        [](const MidiTrackSummary& track) { return track.name == "EVENTS"; });
    if (events == midi.tracks.end()) throw std::runtime_error("RB4 global writer requires an EVENTS track");
    float preview_start = 0.0F;
    float preview_end = 0.0F;
    for (const auto& event : events->text_events) {
        const auto millis = static_cast<float>(forge_midi_tick_to_seconds(midi, event.tick) * 1000.0);
        if (event.text == "[preview_start]") preview_start = millis;
        else if (event.text == "[preview_end]") preview_end = millis;
        else if (event.text == "[preview]") {
            preview_start = millis;
            preview_end = preview_start + 30000.0F;
        }
    }
    if (events->end_tick > std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("RB4 final EVENTS tick exceeds 32-bit range");

    LittleEndianWriter writer(std::move(prefix.bytes));
    writer.i32(1);
    writer.i32(-1);
    writer.f32(100.0F);
    writer.u32(0);
    prefix.vocal_range_count_offset = writer.size();
    prefix.empty_rb4_vocal_range_sentinel = high_note < low_note;
    writer.u32(1);
    writer.f32(0.0F);
    writer.i32(0);
    writer.f32(low_note);
    writer.f32(high_note);
    writer.i32(170);
    writer.u32(static_cast<std::uint32_t>(prefix.track_count));
    writer.u32(static_cast<std::uint32_t>(events->end_tick));
    prefix.rbvr_tick_insertion_offset = writer.size();
    writer.byte(0);
    writer.f32(preview_start);
    writer.f32(preview_end);
    prefix.bytes = writer.take();
    return prefix;
}
RB4LyricPrefix build_rb4_map_prefix(const MidiFileSummary& midi) {
    struct MapEvent { float start_time = 0.0F; std::int32_t code = 0; };
    struct HandPosition {
        float start_time = 0.0F;
        float length = 0.0F;
        std::int32_t position = 0;
    };
    struct TrackMaps {
        std::uint8_t rank = 0;
        std::vector<MapEvent> hand_maps;
        std::vector<HandPosition> hand_positions;
        std::vector<MapEvent> strum_maps;
    };
    static const std::map<std::string_view, std::int32_t> hand_codes = {
        {"HandMap_Default", 0}, {"HandMap_AllBend", 1}, {"HandMap_AllChords", 2},
        {"HandMap_Chord_A", 3}, {"HandMap_Chord_C", 4}, {"HandMap_Chord_D", 5},
        {"HandMap_DropD", 6}, {"HandMap_DropD2", 7}, {"HandMap_NoChords", 8},
        {"HandMap_Solo", 9}
    };
    static const std::map<std::string_view, std::int32_t> strum_codes = {
        {"StrumMap_Default", 0}, {"StrumMap_Pick", 1}, {"StrumMap_SlapBass", 2}
    };
    const auto command = [](std::string_view text, std::string_view prefix)
        -> std::optional<std::string_view> {
        constexpr std::string_view suffix = "]";
        if (!text.starts_with(prefix) || !text.ends_with(suffix)) return std::nullopt;
        return text.substr(prefix.size(), text.size() - prefix.size() - suffix.size());
    };

    auto prefix = build_rb4_global_prefix(midi);
    std::vector<TrackMaps> tracks;
    for (const auto& track : midi.tracks) {
        TrackConstants constants;
        if (!constants_for_track(track.name, constants)) continue;
        TrackMaps maps;
        maps.rank = constants.rank;
        if (track.name == "PART GUITAR" || track.name == "PART BASS") {
            std::vector<const MidiNote*> notes;
            for (const auto& note : track.notes)
                if (note.key >= 40 && note.key <= 59) notes.push_back(&note);
            std::stable_sort(notes.begin(), notes.end(), [](const auto* left, const auto* right) {
                if (left->start_tick != right->start_tick) return left->start_tick < right->start_tick;
                return left->source_order < right->source_order;
            });
            for (const auto* note : notes) {
                maps.hand_positions.push_back({
                    static_cast<float>(forge_midi_tick_to_seconds(midi, note->start_tick)),
                    static_cast<float>((forge_midi_tick_to_seconds(midi, note->end_tick) -
                                        forge_midi_tick_to_seconds(midi, note->start_tick))),
                    static_cast<std::int32_t>(note->key) - 40});
            }
            auto texts = track.text_events;
            std::stable_sort(texts.begin(), texts.end(), [](const auto& left, const auto& right) {
                return left.tick < right.tick;
            });
            for (const auto& event : texts) {
                if (const auto name = command(event.text, "[map "); name) {
                    const auto time = static_cast<float>(forge_midi_tick_to_seconds(midi, event.tick));
                    if (const auto found = hand_codes.find(*name); found != hand_codes.end())
                        maps.hand_maps.push_back({time, found->second});
                    else if (const auto found = strum_codes.find(*name); found != strum_codes.end())
                        maps.strum_maps.push_back({time, found->second});
                }
            }
        }
        tracks.push_back(std::move(maps));
    }
    std::stable_sort(tracks.begin(), tracks.end(), [](const auto& left, const auto& right) {
        return left.rank < right.rank;
    });
    if (tracks.size() != prefix.track_count)
        throw std::runtime_error("RB4 map writer track ordering diverged from lyric prefix");
    if (tracks.size() > std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("RB4 map writer track count exceeds 32-bit range");

    LittleEndianWriter writer(std::move(prefix.bytes));
    writer.u32(static_cast<std::uint32_t>(tracks.size()));
    for (const auto& track : tracks) {
        writer.u32(static_cast<std::uint32_t>(track.hand_maps.size()));
        for (const auto& event : track.hand_maps) {
            writer.f32(event.start_time); writer.i32(event.code); ++prefix.hand_map_event_count;
        }
    }
    writer.u32(static_cast<std::uint32_t>(tracks.size()));
    for (const auto& track : tracks) {
        writer.u32(static_cast<std::uint32_t>(track.hand_positions.size()));
        for (const auto& position : track.hand_positions) {
            writer.f32(position.start_time); writer.f32(position.length);
            writer.i32(position.position); writer.byte(0); ++prefix.left_hand_position_count;
        }
    }
    writer.u32(static_cast<std::uint32_t>(tracks.size()));
    for (const auto& track : tracks) {
        writer.u32(static_cast<std::uint32_t>(track.strum_maps.size()));
        for (const auto& event : track.strum_maps) {
            writer.f32(event.start_time); writer.i32(event.code); ++prefix.strum_map_event_count;
        }
    }
    prefix.bytes = writer.take();
    return prefix;
}

RB4LyricPrefix build_rb4_markup_prefix(const MidiFileSummary& midi) {
    struct SoloNote { std::uint32_t start = 0; std::uint32_t end = 0; std::int32_t offset = 0; };
    struct TwoTicks { std::uint32_t start = 0; std::uint32_t end = 0; };
    struct Chord { std::uint32_t start = 0; std::uint32_t end = 0x7fffffffU; std::vector<std::int32_t> pitches; };
    auto prefix = build_rb4_map_prefix(midi);
    const auto markup = std::find_if(midi.tracks.begin(), midi.tracks.end(),
        [](const MidiTrackSummary& track) { return track.name == "MARKUP"; });
    std::vector<SoloNote> solo_one;
    std::vector<TwoTicks> loop_one;
    std::vector<Chord> chords;
    std::vector<SoloNote> solo_two;
    std::vector<SoloNote> solo_three;
    std::vector<TwoTicks> loop_two;
    if (markup != midi.tracks.end()) {
        auto notes = markup->notes;
        std::stable_sort(notes.begin(), notes.end(), [](const auto& left, const auto& right) {
            if (left.start_tick != right.start_tick) return left.start_tick < right.start_tick;
            return left.source_order < right.source_order;
        });
        for (const auto& note : notes) {
            if (note.start_tick > 0xffffffffULL || note.end_tick > 0xffffffffULL)
                throw std::runtime_error("RB4 markup note tick exceeds 32-bit range");
            const auto start = static_cast<std::uint32_t>(note.start_tick);
            const auto end = static_cast<std::uint32_t>(note.end_tick);
            if (note.key >= 36 && note.key <= 64) {
                const auto pitch = static_cast<std::int32_t>(note.key % 12);
                if (chords.empty() || chords.back().start != start) {
                    if (!chords.empty()) chords.back().end = start;
                    chords.push_back({start, 0x7fffffffU, {pitch}});
                } else if (std::find(chords.back().pitches.begin(), chords.back().pitches.end(), pitch) ==
                           chords.back().pitches.end()) {
                    chords.back().pitches.push_back(pitch);
                    std::sort(chords.back().pitches.begin(), chords.back().pitches.end());
                }
            } else if (note.key <= 11) {
                solo_one.push_back({start, end, static_cast<std::int32_t>(note.key)});
            } else if (note.key >= 12 && note.key <= 23) {
                solo_three.push_back({start, end, static_cast<std::int32_t>(note.key) - 12});
            } else if (note.key == 127) {
                solo_two.push_back({start, end, static_cast<std::int32_t>(note.velocity)});
            }
        }
        const auto measures = forge_midi_measure_ticks(midi);
        for (const auto& event : markup->text_events) {
            constexpr std::string_view open = "[sololoop ";
            if (!event.text.starts_with(open) || !event.text.ends_with("]")) continue;
            const auto number = std::string_view(event.text).substr(open.size(), event.text.size() - open.size() - 1);
            if (number.empty() || !std::all_of(number.begin(), number.end(), [](char c) { return c >= '0' && c <= '9'; }))
                continue;
            std::uint64_t measure = 0;
            for (const char c : number) {
                measure = measure * 10 + static_cast<unsigned>(c - '0');
                if (measure > measures.size()) throw std::runtime_error("RB4 markup sololoop measure is out of range");
            }
            if (measure == 0 || event.tick > 0xffffffffULL)
                throw std::runtime_error("RB4 markup sololoop measure is invalid");
            const TwoTicks loop{static_cast<std::uint32_t>(event.tick), measures[measure - 1]};
            loop_one.push_back(loop); loop_two.push_back(loop);
        }
    }
    LittleEndianWriter writer(std::move(prefix.bytes));
    const auto write_solos = [&writer, &prefix](const std::vector<SoloNote>& records) {
        writer.u32(static_cast<std::uint32_t>(records.size()));
        for (const auto& record : records) {
            writer.u32(record.start); writer.u32(record.end); writer.i32(record.offset);
            ++prefix.markup_record_count;
        }
    };
    const auto write_loops = [&writer, &prefix](const std::vector<TwoTicks>& records) {
        writer.u32(static_cast<std::uint32_t>(records.size()));
        for (const auto& record : records) {
            writer.u32(record.start); writer.u32(record.end); ++prefix.markup_record_count;
        }
    };
    write_solos(solo_one);
    write_loops(loop_one);
    writer.u32(static_cast<std::uint32_t>(chords.size()));
    for (const auto& chord : chords) {
        writer.u32(chord.start); writer.u32(chord.end);
        writer.u32(static_cast<std::uint32_t>(chord.pitches.size()));
        for (const auto pitch : chord.pitches) { writer.i32(pitch); ++prefix.markup_pitch_count; }
        ++prefix.markup_record_count;
    }
    write_solos(solo_two);
    write_solos(solo_three);
    write_loops(loop_two);
    prefix.vr_events_insertion_offset = writer.size();
    prefix.bytes = writer.take();
    return prefix;
}
RB4LyricPrefix build_rb4_embedded_midi_prefix(const MidiFileSummary& midi) {
    auto prefix = build_rb4_markup_prefix(midi);
    if (midi.tracks.empty()) throw std::runtime_error("RB4 embedded MIDI writer requires tracks");
    if (midi.tracks.size() > std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("RB4 embedded MIDI track count exceeds 32-bit range");
    if (midi.tracks.back().end_tick > 0xffffffffULL)
        throw std::runtime_error("RB4 embedded MIDI last-track tick exceeds 32-bit range");
    LittleEndianWriter writer(std::move(prefix.bytes));
    writer.i32(2);
    writer.u32(static_cast<std::uint32_t>(midi.tracks.back().end_tick));
    writer.u32(static_cast<std::uint32_t>(midi.tracks.size()));
    for (std::size_t track_index = 0; track_index < midi.tracks.size(); ++track_index) {
        const auto& track = midi.tracks[track_index];
        if (track.raw_events.size() > std::numeric_limits<std::uint32_t>::max())
            throw std::runtime_error("RB4 embedded MIDI event count exceeds 32-bit range");
        writer.byte(1);
        writer.i32(track_index == 0 || track.name == "EVENTS" ? -1 : 0);
        writer.u32(static_cast<std::uint32_t>(track.raw_events.size()));
        std::vector<std::string_view> strings;
        for (const auto& event : track.raw_events) {
            if (event.tick > 0xffffffffULL)
                throw std::runtime_error("RB4 embedded MIDI event tick exceeds 32-bit range");
            writer.u32(static_cast<std::uint32_t>(event.tick));
            writer.byte(event.kind);
            writer.byte(event.payload_one);
            if (event.kind == 8) {
                if (strings.size() > 0xffffU)
                    throw std::runtime_error("RB4 embedded MIDI text index exceeds 16-bit range");
                const auto index = static_cast<std::uint16_t>(strings.size());
                writer.byte(static_cast<std::uint8_t>(index));
                writer.byte(static_cast<std::uint8_t>(index >> 8));
                strings.push_back(event.text);
            } else {
                writer.byte(event.payload_two);
                writer.byte(event.payload_three);
            }
            ++prefix.embedded_midi_event_count;
        }
        writer.u32(static_cast<std::uint32_t>(strings.size()));
        for (const auto value : strings) { writer.string(value); ++prefix.embedded_midi_string_count; }
        ++prefix.embedded_midi_track_count;
    }
    prefix.bytes = writer.take();
    return prefix;
}
RB4LyricPrefix build_rb4_native(const MidiFileSummary& midi) {
    auto prefix = build_rb4_embedded_midi_prefix(midi);
    std::uint64_t final_tick_64 = 0;
    for (const auto& track : midi.tracks) final_tick_64 = std::max(final_tick_64, track.end_tick);
    if (final_tick_64 == 0 || final_tick_64 > 0xffffffffULL)
        throw std::runtime_error("RB4 native final tick is outside the 32-bit nonzero range");
    const auto final_tick = static_cast<std::uint32_t>(final_tick_64);
    std::vector<std::uint32_t> resource_measures{0};
    MidiTimeSignatureChange resource_previous = midi.time_signature_changes.front();
    std::uint64_t resource_measure_count = 0;
    for (const auto& change : midi.time_signature_changes) {
        if (change.tick > 0) {
            const auto beat_ticks = 1920U / resource_previous.denominator;
            resource_measure_count += (change.tick - resource_previous.tick) /
                                      beat_ticks / resource_previous.numerator;
            auto last = resource_measures.back();
            while (resource_measures.size() < resource_measure_count) {
                last += 480U * resource_previous.numerator * 4U / resource_previous.denominator;
                resource_measures.push_back(last);
            }
        }
        resource_previous = change;
    }
    const auto final_measure_length = 480ULL * resource_previous.numerator * 4ULL /
                                      resource_previous.denominator;
    auto resource_candidate = static_cast<std::uint64_t>(resource_measures.back()) + final_measure_length;
    while (resource_candidate < final_tick_64) {
        if (resource_candidate > 0xffffffffULL)
            throw std::runtime_error("RB4 native measure tick exceeds 32-bit range");
        resource_measures.push_back(static_cast<std::uint32_t>(resource_candidate));
        resource_candidate += final_measure_length;
    }
    if (resource_measures.size() > 0xffffffffULL)
        throw std::runtime_error("RB4 native measure count exceeds 32-bit range");

    LittleEndianWriter writer(std::move(prefix.bytes));
    writer.u32(final_tick);
    writer.u32(static_cast<std::uint32_t>(resource_measures.size()));
    for (int index = 0; index < 6; ++index) writer.u32(0);
    writer.u32(final_tick - 1);
    for (int index = 0; index < 4; ++index) writer.f32(-1.0F);

    if (midi.tempo_changes.size() > 0xffffffffULL)
        throw std::runtime_error("RB4 native tempo count exceeds 32-bit range");
    writer.u32(static_cast<std::uint32_t>(midi.tempo_changes.size()));
    for (const auto& tempo : midi.tempo_changes) {
        if (tempo.tick > 0xffffffffULL)
            throw std::runtime_error("RB4 native tempo tick exceeds 32-bit range");
        writer.f32(static_cast<float>(forge_midi_tick_to_seconds(midi, tempo.tick) * 1000.0));
        writer.u32(static_cast<std::uint32_t>(tempo.tick));
        const auto bpm = static_cast<float>(60'000'000.0 / tempo.microseconds_per_quarter);
        writer.i32(static_cast<std::int32_t>(60'000'000.0F / bpm));
        ++prefix.midi_tempo_count;
    }

    if (midi.time_signature_changes.size() > 0xffffffffULL)
        throw std::runtime_error("RB4 native time-signature count exceeds 32-bit range");
    writer.u32(static_cast<std::uint32_t>(midi.time_signature_changes.size()));
    std::uint64_t measure = 0;
    MidiTimeSignatureChange previous = midi.time_signature_changes.front();
    for (const auto& signature : midi.time_signature_changes) {
        if (signature.tick > 0) {
            const auto beat_ticks = 1920U / previous.denominator;
            measure += (signature.tick - previous.tick) / beat_ticks / previous.numerator;
        }
        if (measure > 0x7fffffffULL || signature.tick > 0xffffffffULL)
            throw std::runtime_error("RB4 native time-signature field exceeds range");
        writer.i32(static_cast<std::int32_t>(measure));
        writer.u32(static_cast<std::uint32_t>(signature.tick));
        writer.u16(signature.numerator); writer.u16(signature.denominator);
        previous = signature;
        ++prefix.midi_time_signature_count;
    }

    const auto beat_track = std::find_if(midi.tracks.begin(), midi.tracks.end(),
        [](const MidiTrackSummary& track) { return track.name == "BEAT"; });
    if (beat_track == midi.tracks.end()) throw std::runtime_error("RB4 native writer requires a BEAT track");
    std::vector<std::pair<std::uint32_t, std::int32_t>> beats;
    for (const auto& event : beat_track->raw_events) {
        if (event.kind != 1 || (event.payload_one & 0xf0U) != 0x90U || event.payload_three == 0 ||
            (event.payload_two != 12 && event.payload_two != 13)) continue;
        if (event.tick > 0xffffffffULL) throw std::runtime_error("RB4 native beat tick exceeds 32-bit range");
        beats.emplace_back(static_cast<std::uint32_t>(event.tick), event.payload_two == 12 ? 1 : 0);
    }
    writer.u32(static_cast<std::uint32_t>(beats.size()));
    for (const auto& [tick, downbeat] : beats) {
        writer.u32(tick); writer.i32(downbeat); ++prefix.midi_beat_count;
    }
    writer.i32(0);
    writer.u32(static_cast<std::uint32_t>(midi.tracks.size()));
    for (const auto& track : midi.tracks) writer.string(track.name);
    prefix.bytes = writer.take();
    return prefix;
}
RB4LyricPrefix build_rbvr_native(const MidiFileSummary& midi) {
    auto result = build_rb4_native(midi);
    if (result.bytes.size() < 4 || result.rbvr_tick_insertion_offset < 4 ||
        result.vr_events_insertion_offset < result.rbvr_tick_insertion_offset ||
        result.vr_events_insertion_offset > result.bytes.size()) {
        throw std::runtime_error("RBVR writer received invalid structural insertion offsets");
    }
    result.bytes[0] = static_cast<std::uint8_t>(static_cast<std::uint32_t>(RBMidFormat::rbvr));
    result.bytes[1] = result.bytes[2] = result.bytes[3] = 0;
    if (result.empty_rb4_vocal_range_sentinel) {
        if (result.vocal_range_count_offset + 20 > result.bytes.size() ||
            result.vocal_range_count_offset >= result.rbvr_tick_insertion_offset) {
            throw std::runtime_error("RBVR writer received an invalid empty vocal-range boundary");
        }
        std::fill_n(result.bytes.begin() + static_cast<std::ptrdiff_t>(result.vocal_range_count_offset), 4, 0);
        result.bytes.erase(
            result.bytes.begin() + static_cast<std::ptrdiff_t>(result.vocal_range_count_offset + 4),
            result.bytes.begin() + static_cast<std::ptrdiff_t>(result.vocal_range_count_offset + 20));
        result.rbvr_tick_insertion_offset -= 16;
        result.vr_events_insertion_offset -= 16;
    }
    // ForgeTool con2rbvr sets UnkVrTick to its default zero and creates an
    // empty RBVREVENTS object: seven empty arrays, one zero scalar, then one
    // final empty array (nine little-endian u32 values total).
    result.bytes.insert(result.bytes.begin() + static_cast<std::ptrdiff_t>(result.vr_events_insertion_offset),
                        9U * sizeof(std::uint32_t), 0);
    result.bytes.insert(result.bytes.begin() + static_cast<std::ptrdiff_t>(result.rbvr_tick_insertion_offset),
                        sizeof(std::uint32_t), 0);
    return result;
}
void write_rb4_lyric_prefix(const std::filesystem::path& output_path,
                            const RB4LyricPrefix& prefix) {
    if (std::filesystem::exists(output_path))
        throw std::runtime_error("RBMID output already exists");
    std::ofstream output(output_path, std::ios::binary);
    output.write(reinterpret_cast<const char*>(prefix.bytes.data()),
                 static_cast<std::streamsize>(prefix.bytes.size()));
    if (!output) throw std::runtime_error("could not write RBMID output");
}

} // namespace rb4pc::runtime
