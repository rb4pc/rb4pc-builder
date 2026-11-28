#include "rb4pc/runtime/venue_timeline.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace rb4pc::runtime {
namespace {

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

VenueTimeline build_venue_timeline(
    const inspector::NativeRbsongTreeSummary& tree,
    const MidiFileSummary& midi) {
    if (midi.header.division == 0 || (midi.header.division & 0x8000U) != 0) {
        throw std::runtime_error("venue timeline requires a positive MIDI PPQ division");
    }
    VenueTimeline result;
    result.midi_division = midi.header.division;
    const auto tracks = inspector::summarize_native_rbsong_venue(tree);
    for (std::size_t track_index = 0; track_index < tracks.size(); ++track_index) {
        const auto& track = tracks[track_index];
        for (std::size_t key_index = 0; key_index < track.symbol_keys.size(); ++key_index) {
            const auto& key = track.symbol_keys[key_index];
            result.events.push_back({
                key.frame,
                midi_quarter_note_to_seconds(midi, key.frame),
                track.class_name,
                track.property_name,
                key.value,
                track_index,
                key_index});
        }
    }
    std::stable_sort(result.events.begin(), result.events.end(), [](const auto& left, const auto& right) {
        return left.quarter_note < right.quarter_note;
    });
    return result;
}

std::string format_venue_timeline_json(const VenueTimeline& timeline) {
    std::ostringstream output;
    output << std::setprecision(12)
           << "{\n  \"schemaVersion\":1,\n  \"timeUnit\":\"quarter-note\",\n  \"midiDivision\":"
           << timeline.midi_division << ",\n  \"eventCount\":" << timeline.events.size()
           << ",\n  \"events\":[";
    for (std::size_t index = 0; index < timeline.events.size(); ++index) {
        const auto& event = timeline.events[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"quarterNote\":" << event.quarter_note
               << ",\"seconds\":" << event.seconds
               << ",\"className\":" << quote_json(event.class_name)
               << ",\"propertyName\":" << quote_json(event.property_name)
               << ",\"value\":" << quote_json(event.value)
               << ",\"sourceTrackIndex\":" << event.source_track_index
               << ",\"sourceKeyIndex\":" << event.source_key_index << '}';
    }
    output << "\n  ]\n}\n";
    return output.str();
}

VenueEventScheduler::VenueEventScheduler(VenueTimeline timeline) : timeline_(std::move(timeline)) {}

std::vector<VenueTimelineEvent> VenueEventScheduler::advance_to(double seconds) {
    if (!std::isfinite(seconds)) throw std::runtime_error("venue scheduler time must be finite");
    if (seconds < seconds_) throw std::runtime_error("venue scheduler cannot advance backwards; seek explicitly");
    std::vector<VenueTimelineEvent> emitted;
    while (cursor_ < timeline_.events.size() && timeline_.events[cursor_].seconds <= seconds) {
        emitted.push_back(timeline_.events[cursor_++]);
    }
    seconds_ = seconds;
    return emitted;
}

void VenueEventScheduler::seek(double seconds) {
    if (!std::isfinite(seconds)) throw std::runtime_error("venue scheduler seek time must be finite");
    cursor_ = static_cast<std::size_t>(std::upper_bound(
        timeline_.events.begin(), timeline_.events.end(), seconds,
        [](double value, const VenueTimelineEvent& event) { return value < event.seconds; }) - timeline_.events.begin());
    seconds_ = seconds;
}

void VenueEventScheduler::reset() {
    cursor_ = 0;
    seconds_ = -std::numeric_limits<double>::infinity();
}

double VenueEventScheduler::seconds() const { return seconds_; }
std::size_t VenueEventScheduler::pending_event_count() const { return timeline_.events.size() - cursor_; }
const VenueTimeline& VenueEventScheduler::timeline() const { return timeline_; }

} // namespace rb4pc::runtime