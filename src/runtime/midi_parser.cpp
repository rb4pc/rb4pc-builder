#include "rb4pc/runtime/midi_parser.hpp"
#include <algorithm>
#include <array>
#include <deque>
#include <cmath>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace rb4pc::runtime {
namespace {
std::uint32_t be32(const std::vector<unsigned char>& data, std::size_t p) {
    return (static_cast<std::uint32_t>(data[p]) << 24) | (static_cast<std::uint32_t>(data[p + 1]) << 16) |
           (static_cast<std::uint32_t>(data[p + 2]) << 8) | data[p + 3];
}
std::uint32_t vlq(const std::vector<unsigned char>& data, std::size_t& p, std::size_t end) {
    std::uint32_t value = 0;
    for (int count = 0; count < 4; ++count) {
        if (p >= end) throw std::runtime_error("truncated MIDI variable-length value");
        const auto byte = data[p++]; value = (value << 7) | (byte & 0x7f);
        if ((byte & 0x80) == 0) return value;
    }
    throw std::runtime_error("MIDI variable-length value exceeds four bytes");
}
}
MidiHeader parse_standard_midi_header(const std::filesystem::path& path) {
    if (!std::filesystem::is_regular_file(path)) throw std::runtime_error("MIDI path is not a file");
    std::ifstream input(path, std::ios::binary); std::array<unsigned char, 14> bytes{};
    input.read(reinterpret_cast<char*>(bytes.data()), bytes.size());
    if (input.gcount() != static_cast<std::streamsize>(bytes.size()) ||
        std::string(reinterpret_cast<const char*>(bytes.data()), 4) != "MThd") throw std::runtime_error("not a standard MIDI file");
    const auto be16 = [&bytes](std::size_t p) { return static_cast<std::uint16_t>((bytes[p] << 8) | bytes[p + 1]); };
    const auto header_size = (static_cast<std::uint32_t>(bytes[4]) << 24) | (static_cast<std::uint32_t>(bytes[5]) << 16) |
                             (static_cast<std::uint32_t>(bytes[6]) << 8) | bytes[7];
    if (header_size != 6) throw std::runtime_error("unsupported MIDI header length");
    return {be16(8), be16(10), be16(12), std::filesystem::file_size(path)};
}

MidiFileSummary parse_standard_midi(const std::filesystem::path& path) {
    MidiFileSummary result; result.header = parse_standard_midi_header(path);
    std::ifstream input(path, std::ios::binary);
    std::vector<unsigned char> data(static_cast<std::size_t>(result.header.file_size));
    input.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    std::size_t position = 14;
    double forge_track_time = 0.0;
    std::uint32_t forge_track_tempo = 500000;
    for (std::uint16_t track_index = 0; track_index < result.header.track_count; ++track_index) {
        if (position + 8 > data.size() || std::string(reinterpret_cast<const char*>(data.data() + position), 4) != "MTrk")
            throw std::runtime_error("missing MIDI track chunk");
        const auto length = be32(data, position + 4); position += 8;
        if (length > data.size() - position) throw std::runtime_error("MIDI track exceeds file bounds");
        const auto end = position + length; MidiTrackSummary track; std::uint8_t running = 0; std::uint64_t tick = 0;
        struct ActiveNote { std::uint64_t start_tick; std::uint8_t velocity; std::uint64_t source_order; };
        std::array<std::array<std::deque<ActiveNote>, 128>, 16> active_notes;
        std::uint64_t note_source_order = 0;
        std::uint64_t raw_source_order = 0;
        while (position < end) {
            const auto delta = vlq(data, position, end);
            tick += delta;
            if (track_index == 0) {
                forge_track_time += (static_cast<double>(delta) / result.header.division) *
                                    (static_cast<double>(forge_track_tempo) / 1'000'000.0);
            }
            if (position >= end) throw std::runtime_error("truncated MIDI event");
            auto status = data[position];
            if (status < 0x80) { if (running == 0) throw std::runtime_error("MIDI running status without status byte"); status = running; }
            else { ++position; if (status < 0xf0) running = status; }
            ++track.event_count;
            track.event_ticks.push_back(tick);
            if (status == 0xff) {
                running = 0;
                if (position >= end) throw std::runtime_error("truncated MIDI meta event");
                const auto type = data[position++]; const auto size = vlq(data, position, end);
                if (size > end - position) throw std::runtime_error("MIDI meta event exceeds track");
                if (type == 0x03 && track.name.empty()) track.name.assign(reinterpret_cast<const char*>(data.data() + position), size);
                if (type >= 0x01 && type <= 0x09) {
                    const std::string text(reinterpret_cast<const char*>(data.data() + position), size);
                    track.text_events.push_back({tick, type, text});
                    track.raw_events.push_back({tick, raw_source_order++, 8,
                        static_cast<std::uint8_t>(type == 3 ? 3 : type == 5 ? 5 : 1), 0, 0, text});
                }
                if (type == 0x51) {
                    if (size != 3) throw std::runtime_error("invalid MIDI tempo event length");
                    ++result.tempo_events;
                    const auto tempo = (static_cast<std::uint32_t>(data[position]) << 16) |
                                       (static_cast<std::uint32_t>(data[position + 1]) << 8) |
                                       data[position + 2];
                    if (tempo == 0) throw std::runtime_error("MIDI tempo cannot be zero");
                    result.tempo_changes.push_back({tick, tempo});
                    track.raw_events.push_back({tick, raw_source_order++, 2,
                        static_cast<std::uint8_t>(tempo >> 16),
                        static_cast<std::uint8_t>(tempo),
                        static_cast<std::uint8_t>(tempo >> 8), {}});
                    if (track_index == 0) forge_track_tempo = tempo;
                }                if (type == 0x58 && track_index == 0) {
                    if (size != 4) throw std::runtime_error("invalid MIDI time-signature event length");
                    if (data[position] == 0 || data[position + 1] > 7)
                        throw std::runtime_error("MIDI time signature is not representable");
                    const auto denominator = static_cast<std::uint8_t>(1U << data[position + 1]);
                    result.time_signature_changes.push_back({tick, data[position], denominator});
                    track.raw_events.push_back({tick, raw_source_order++, 4, data[position], denominator, 0, {}});
                }
                if (track_index == 0 && (type == 0x51 || type == 0x58)) {
                    if (!result.forge_timing_anchors.empty() && result.forge_timing_anchors.back().tick == tick) {
                        result.forge_timing_anchors.back().microseconds_per_quarter = forge_track_tempo;
                    } else {
                        result.forge_timing_anchors.push_back({tick, forge_track_time, forge_track_tempo});
                    }
                }
                position += size;
            } else if (status == 0xf0 || status == 0xf7) {
                running = 0;
                const auto size = vlq(data, position, end); if (size > end - position) throw std::runtime_error("MIDI SysEx exceeds track"); position += size;
            } else {
                if (status >= 0xf0) throw std::runtime_error("unsupported MIDI system event");
                const auto kind = status & 0xf0; const auto bytes = (kind == 0xc0 || kind == 0xd0) ? 1U : 2U;
                if (bytes > end - position) throw std::runtime_error("MIDI channel event exceeds track");
                const auto first = data[position]; const auto second = bytes == 2 ? data[position + 1] : 0;
                if (first >= 0x80 || second >= 0x80) throw std::runtime_error("invalid MIDI channel data byte");
                const auto channel = status & 0x0f;
                if (kind >= 0x80 && kind <= 0xe0) {
                    const auto normalized_status = static_cast<std::uint8_t>(
                        kind == 0x90 && second == 0 ? (0x80 | channel) : status);
                    track.raw_events.push_back({tick, raw_source_order++, 1, normalized_status,
                        first, static_cast<std::uint8_t>(bytes == 2 ? second : 0), {}});
                }
                if (kind == 0x90 && second != 0) {
                    ++track.note_on_count;
                    active_notes[channel][first].push_back({tick, static_cast<std::uint8_t>(second), note_source_order++});
                }
                if (kind == 0x80 || (kind == 0x90 && second == 0)) {
                    ++track.note_off_count;
                    auto& active = active_notes[channel][first];
                    if (active.empty()) ++track.unmatched_note_off_count;
                    else {
                        const auto started = active.front(); active.pop_front();
                        track.notes.push_back({static_cast<std::uint8_t>(channel), first, started.velocity, started.start_tick, tick, started.source_order});
                    }
                }
                position += bytes;
            }
        }
        for (const auto& channels : active_notes) for (const auto& notes : channels) track.dangling_note_on_count += notes.size();
        track.end_tick = tick; result.tracks.push_back(std::move(track)); position = end;
    }
    std::stable_sort(result.tempo_changes.begin(), result.tempo_changes.end(),
                     [](const auto& left, const auto& right) { return left.tick < right.tick; });
    return result;
}

double midi_tick_to_seconds(const MidiFileSummary& midi, std::uint64_t tick) {
    if ((midi.header.division & 0x8000U) != 0 || midi.header.division == 0)
        throw std::runtime_error("SMPTE or zero MIDI division is unsupported");
    std::uint64_t previous_tick = 0; std::uint32_t tempo = 500000; double seconds = 0.0;
    for (const auto& change : midi.tempo_changes) {
        if (change.tick > tick) break;
        if (change.tick > previous_tick) {
            seconds += static_cast<double>(change.tick - previous_tick) * tempo /
                       (static_cast<double>(midi.header.division) * 1'000'000.0);
        }
        previous_tick = change.tick; tempo = change.microseconds_per_quarter;
    }
    seconds += static_cast<double>(tick - previous_tick) * tempo /
               (static_cast<double>(midi.header.division) * 1'000'000.0);
    return seconds;
}

double forge_midi_tick_to_seconds(const MidiFileSummary& midi, std::uint64_t tick) {
    if (midi.forge_timing_anchors.empty())
        throw std::runtime_error("MIDI has no Forge tempo/time-signature anchor");
    const MidiForgeTimingAnchor* anchor = nullptr;
    for (const auto& candidate : midi.forge_timing_anchors) {
        if (candidate.tick > tick) break;
        anchor = &candidate;
    }
    if (anchor == nullptr)
        throw std::runtime_error("MIDI tick precedes the first Forge tempo/time-signature anchor");
    const auto bpm = 60.0 / (static_cast<double>(anchor->microseconds_per_quarter) / 1'000'000.0);
    return anchor->time_seconds +
           (static_cast<double>(tick - anchor->tick) / 480.0) * (60.0 / bpm);
}
std::vector<std::uint32_t> forge_midi_measure_ticks(const MidiFileSummary& midi) {
    if (midi.time_signature_changes.empty())
        throw std::runtime_error("MIDI has no time-signature event");
    std::vector<std::uint32_t> measures;
    MidiTimeSignatureChange previous = midi.time_signature_changes.front();
    std::uint64_t measure_count = 0;
    for (const auto& change : midi.time_signature_changes) {
        if (change.numerator == 0 || change.denominator == 0)
            throw std::runtime_error("MIDI time signature has a zero component");
        if (change.tick > 0) {
            if (change.tick < previous.tick)
                throw std::runtime_error("MIDI time signatures are not ordered");
            const auto beat_ticks = 1920U / previous.denominator;
            if (beat_ticks == 0)
                throw std::runtime_error("MIDI time-signature denominator is unsupported");
            measure_count += (change.tick - previous.tick) / beat_ticks / previous.numerator;
            auto last_tick = measures.empty() ? 0U : measures.back();
            while (measures.size() < measure_count) {
                const auto length = 480ULL * previous.numerator * 4ULL / previous.denominator;
                if (length == 0 || last_tick > std::numeric_limits<std::uint32_t>::max() - length)
                    throw std::runtime_error("MIDI measure tick exceeds 32-bit range");
                last_tick += static_cast<std::uint32_t>(length);
                measures.push_back(last_tick);
            }
        }
        previous = change;
    }
    std::uint64_t maximum_tick = 0;
    for (const auto& track : midi.tracks) maximum_tick = std::max(maximum_tick, track.end_tick);
    const auto length = 480ULL * previous.numerator * 4ULL / previous.denominator;
    if (length == 0) throw std::runtime_error("MIDI final measure length is zero");
    std::uint64_t candidate = (measures.empty() ? 0ULL : measures.back()) + length;
    while (candidate < maximum_tick) {
        if (candidate > std::numeric_limits<std::uint32_t>::max())
            throw std::runtime_error("MIDI measure tick exceeds 32-bit range");
        measures.push_back(static_cast<std::uint32_t>(candidate));
        candidate += length;
    }
    return measures;
}
double midi_quarter_note_to_seconds(const MidiFileSummary& midi, double quarter_note) {
    if ((midi.header.division & 0x8000U) != 0 || midi.header.division == 0)
        throw std::runtime_error("SMPTE or zero MIDI division is unsupported");
    if (!std::isfinite(quarter_note))
        throw std::runtime_error("MIDI quarter-note position must be finite");
    const auto target_tick = quarter_note * midi.header.division;
    double previous_tick = 0.0;
    std::uint32_t tempo = 500000;
    double seconds = 0.0;
    for (const auto& change : midi.tempo_changes) {
        const auto change_tick = static_cast<double>(change.tick);
        if (change_tick > target_tick) break;
        if (change_tick > previous_tick) {
            seconds += (change_tick - previous_tick) * tempo /
                       (static_cast<double>(midi.header.division) * 1'000'000.0);
        }
        previous_tick = change_tick;
        tempo = change.microseconds_per_quarter;
    }
    seconds += (target_tick - previous_tick) * tempo /
               (static_cast<double>(midi.header.division) * 1'000'000.0);
    return seconds;
}} // namespace rb4pc::runtime
