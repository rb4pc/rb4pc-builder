#pragma once

#include "rb4pc/inspector/native_rbsong.hpp"
#include "rb4pc/runtime/midi_parser.hpp"

#include <cstddef>
#include <limits>
#include <string>
#include <vector>

namespace rb4pc::runtime {

struct VenueTimelineEvent {
    float quarter_note = 0.0F;
    double seconds = 0.0;
    std::string class_name;
    std::string property_name;
    std::string value;
    std::size_t source_track_index = 0;
    std::size_t source_key_index = 0;
};

struct VenuePropertyClassification {
    std::string property_name;
    std::string behavior_candidate;
    std::string confidence;
    std::string rationale;
    std::size_t track_count = 0;
    std::size_t key_count = 0;
    std::size_t distinct_value_count = 0;
    std::size_t adjacent_repeat_count = 0;
    std::size_t starts_at_or_before_zero_count = 0;
};

struct VenueTimeline {
    std::uint16_t midi_division = 0;
    std::vector<VenueTimelineEvent> events;
};

struct VenueSeekState {
    double seconds = 0.0;
    std::vector<VenueTimelineEvent> persistent_states;
    std::size_t excluded_momentary_command_count = 0;
    std::size_t excluded_authoring_marker_count = 0;
    std::size_t excluded_unclassified_count = 0;
};

[[nodiscard]] VenueTimeline build_venue_timeline(
    const inspector::NativeRbsongTreeSummary& tree,
    const MidiFileSummary& midi);
[[nodiscard]] std::string format_venue_timeline_json(const VenueTimeline& timeline);
[[nodiscard]] std::vector<VenuePropertyClassification> classify_venue_properties(
    const inspector::NativeRbsongTreeSummary& tree);
[[nodiscard]] std::string format_venue_property_classification_json(
    const inspector::NativeRbsongTreeSummary& tree);
[[nodiscard]] VenueSeekState reconstruct_venue_seek_state(
    const VenueTimeline& timeline,
    const std::vector<VenuePropertyClassification>& classifications,
    double seconds);
[[nodiscard]] std::string format_venue_seek_state_json(const VenueSeekState& state);

class VenueEventScheduler {
public:
    explicit VenueEventScheduler(VenueTimeline timeline);
    [[nodiscard]] std::vector<VenueTimelineEvent> advance_to(double seconds);
    void seek(double seconds);
    void reset();
    [[nodiscard]] double seconds() const;
    [[nodiscard]] std::size_t pending_event_count() const;
    [[nodiscard]] const VenueTimeline& timeline() const;
private:
    VenueTimeline timeline_;
    std::size_t cursor_ = 0;
    double seconds_ = -std::numeric_limits<double>::infinity();
};

} // namespace rb4pc::runtime