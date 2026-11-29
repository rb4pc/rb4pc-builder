#include "rb4pc/runtime/venue_timeline.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>
#include <string_view>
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

std::vector<VenuePropertyClassification> classify_venue_properties(
    const inspector::NativeRbsongTreeSummary& tree) {
    struct Aggregate {
        VenuePropertyClassification result;
        std::set<std::string> values;
    };
    std::map<std::string, Aggregate> properties;
    for (const auto& track : inspector::summarize_native_rbsong_venue(tree)) {
        auto& aggregate = properties[track.property_name];
        aggregate.result.property_name = track.property_name;
        ++aggregate.result.track_count;
        aggregate.result.key_count += track.symbol_keys.size();
        if (!track.symbol_keys.empty() && track.symbol_keys.front().frame <= 0.0F) {
            ++aggregate.result.starts_at_or_before_zero_count;
        }
        for (std::size_t index = 0; index < track.symbol_keys.size(); ++index) {
            aggregate.values.insert(track.symbol_keys[index].value);
            if (index != 0 && track.symbol_keys[index].value == track.symbol_keys[index - 1].value) {
                ++aggregate.result.adjacent_repeat_count;
            }
        }
    }
    std::vector<VenuePropertyClassification> result;
    result.reserve(properties.size());
    for (auto& [name, aggregate] : properties) {
        auto& classification = aggregate.result;
        classification.distinct_value_count = aggregate.values.size();
        if (name == "lightpreset_keyframe" || name == "world_event") {
            classification.behavior_candidate = "momentary-command";
            classification.confidence = name == "lightpreset_keyframe" ? "high" : "moderate";
            classification.rationale = name == "lightpreset_keyframe"
                ? "command vocabulary (first/next/prev) and repeated adjacent commands"
                : "event vocabulary (verse/chorus/bonusfx/none) aligned with MIDI text events";
        } else if (name == "pattern_keys") {
            classification.behavior_candidate = "authoring-marker";
            classification.confidence = "moderate";
            classification.rationale = "start/end and named pattern-marker vocabulary";
        } else if (name == "manual_cams") {
            classification.behavior_candidate = "unclassified";
            classification.confidence = "insufficient-corpus";
            classification.rationale = "observed in only one strict corpus record";
        } else {
            classification.behavior_candidate = "persistent-step-state";
            classification.confidence = "structural-candidate";
            classification.rationale = "symbol-key track selects a discrete value until another key replaces it";
        }
        result.push_back(std::move(classification));
    }
    return result;
}

std::string format_venue_property_classification_json(
    const inspector::NativeRbsongTreeSummary& tree) {
    const auto classifications = classify_venue_properties(tree);
    std::ostringstream output;
    output << "{\n  \"schemaVersion\":1,\n  \"classificationStatus\":\"candidate-not-renderer-contract\","
           << "\n  \"propertyCount\":" << classifications.size() << ",\n  \"properties\":[";
    for (std::size_t index = 0; index < classifications.size(); ++index) {
        const auto& property = classifications[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"propertyName\":" << quote_json(property.property_name)
               << ",\"behaviorCandidate\":" << quote_json(property.behavior_candidate)
               << ",\"confidence\":" << quote_json(property.confidence)
               << ",\"rationale\":" << quote_json(property.rationale)
               << ",\"trackCount\":" << property.track_count
               << ",\"keyCount\":" << property.key_count
               << ",\"distinctValueCount\":" << property.distinct_value_count
               << ",\"adjacentRepeatCount\":" << property.adjacent_repeat_count
               << ",\"startsAtOrBeforeZeroCount\":" << property.starts_at_or_before_zero_count << '}';
    }
    output << "\n  ]\n}\n";
    return output.str();
}

VenueSeekState reconstruct_venue_seek_state(
    const VenueTimeline& timeline,
    const std::vector<VenuePropertyClassification>& classifications,
    double seconds) {
    if (!std::isfinite(seconds)) throw std::runtime_error("venue seek-state time must be finite");
    std::map<std::string, std::string> behavior_by_property;
    for (const auto& classification : classifications) {
        behavior_by_property[classification.property_name] = classification.behavior_candidate;
    }
    std::map<std::string, VenueTimelineEvent> latest_persistent_state;
    VenueSeekState result;
    result.seconds = seconds;
    for (const auto& event : timeline.events) {
        if (event.seconds > seconds) break;
        const auto found = behavior_by_property.find(event.property_name);
        const auto behavior = found == behavior_by_property.end() ? std::string_view{} : std::string_view(found->second);
        if (behavior == "persistent-step-state") {
            latest_persistent_state[event.property_name] = event;
        } else if (behavior == "momentary-command") {
            ++result.excluded_momentary_command_count;
        } else if (behavior == "authoring-marker") {
            ++result.excluded_authoring_marker_count;
        } else {
            ++result.excluded_unclassified_count;
        }
    }
    result.persistent_states.reserve(latest_persistent_state.size());
    for (auto& [property, event] : latest_persistent_state) {
        (void)property;
        result.persistent_states.push_back(std::move(event));
    }
    return result;
}

std::string format_venue_seek_state_json(const VenueSeekState& state) {
    std::ostringstream output;
    output << std::setprecision(12)
           << "{\n  \"schemaVersion\":1,\n  \"semanticsStatus\":\"candidate-not-renderer-contract\","
           << "\n  \"seconds\":" << state.seconds
           << ",\n  \"persistentStateCount\":" << state.persistent_states.size()
           << ",\n  \"excludedMomentaryCommandCount\":" << state.excluded_momentary_command_count
           << ",\n  \"excludedAuthoringMarkerCount\":" << state.excluded_authoring_marker_count
           << ",\n  \"excludedUnclassifiedCount\":" << state.excluded_unclassified_count
           << ",\n  \"persistentStates\":[";
    for (std::size_t index = 0; index < state.persistent_states.size(); ++index) {
        const auto& event = state.persistent_states[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"propertyName\":" << quote_json(event.property_name)
               << ",\"value\":" << quote_json(event.value)
               << ",\"sourceSeconds\":" << event.seconds
               << ",\"sourceQuarterNote\":" << event.quarter_note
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