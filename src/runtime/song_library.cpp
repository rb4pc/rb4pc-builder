#include "rb4pc/runtime/song_library.hpp"

#include "rb4pc/builder/song_metadata_writer.hpp"
#include "rb4pc/runtime/midi_parser.hpp"
#include "rb4pc/runtime/vocal_session.hpp"

#include <algorithm>
#include <stdexcept>

namespace rb4pc::runtime {

SongLibrary scan_song_library(const std::filesystem::path& root) {
    if (!std::filesystem::is_directory(root)) throw std::runtime_error("song library root is not a directory");
    SongLibrary result;
    result.root = std::filesystem::weakly_canonical(root);
    std::vector<std::filesystem::path> directories;
    for (const auto& entry : std::filesystem::directory_iterator(result.root))
        if (entry.is_directory()) directories.push_back(entry.path());
    std::sort(directories.begin(), directories.end(), [](const auto& left, const auto& right) {
        return left.filename().string() < right.filename().string();
    });
    for (const auto& directory : directories) {
        SongLibraryEntry entry;
        entry.short_name = directory.filename().string();
        entry.directory = directory;
        try {
            entry.files = resolve_song_directory(directory);
            entry.valid = entry.files.integrity_verified;
            if (entry.valid) {
                ++result.valid_entries;
                try {
                    const auto midi = parse_standard_midi(entry.files.midi);
                    const auto discover = [&](std::string_view track_name, auto& available) {
                        const auto track = std::ranges::find(midi.tracks, track_name, &MidiTrackSummary::name);
                        if (track == midi.tracks.end()) return false;
                        for (std::size_t index = 0; index < available.size(); ++index) {
                            const auto base = 60 + 12 * index;
                            available[index] = std::ranges::any_of(track->notes, [&](const auto& note) {
                                return note.key >= base && note.key <= base + 4;
                            });
                        }
                        return std::ranges::any_of(available, [](bool enabled) { return enabled; });
                    };
                    entry.has_guitar = discover("PART GUITAR", entry.guitar_difficulties);
                    entry.has_bass = discover("PART BASS", entry.bass_difficulties);
                    entry.has_drums = discover("PART DRUMS", entry.drum_difficulties);
                    entry.has_vocals = !build_vocal_chart(midi).notes.empty();
                    if (!entry.has_guitar && !entry.has_bass && !entry.has_drums && !entry.has_vocals)
                        entry.chart_error = "No supported instrument chart in notes.mid";
                } catch (const std::exception& error) {
                    entry.chart_error = error.what();
                }
                const auto ini = directory / "song.ini";
                if (std::filesystem::is_regular_file(ini)) {
                    try {
                        const auto metadata = builder::parse_song_ini(ini);
                        entry.title = metadata.title;
                        entry.artist = metadata.artist;
                    } catch (const std::exception&) {
                        // Older packages and incomplete metadata use the short name.
                    }
                }
            }
        } catch (const std::exception& error) {
            entry.error = error.what();
        }
        result.entries.push_back(std::move(entry));
    }
    return result;
}

} // namespace rb4pc::runtime
