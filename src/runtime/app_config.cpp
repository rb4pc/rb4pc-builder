#include "rb4pc/runtime/app_config.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <string>

namespace rb4pc::runtime {
namespace {
bool valid_stem(std::string_view name) {
    return !name.empty() && name.find_first_of("=\r\n") == std::string_view::npos;
}
std::string active_profile = "default";

bool valid_profile(std::string_view name) {
    return !name.empty() && name.size() <= 32 && std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
    });
}

constexpr std::array device_keys{"keyboard_latency_ms", "gameinput_latency_ms"};
constexpr std::array offset_keys{"bass_latency_ms", "drums_latency_ms", "vocals_latency_ms"};

void parse_keys(std::string_view remaining, auto& target) {
    for (std::size_t index = 0; index < target.size(); ++index) {
        const auto separator = remaining.find(',');
        const auto field = remaining.substr(0, separator);
        const auto end = field.data() + field.size();
        const auto [last, error] = std::from_chars(field.data(), end, target[index]);
        const bool final = index + 1 == target.size();
        if (error != std::errc{} || last != end || (separator == remaining.npos) != final)
            throw std::runtime_error("invalid keyboard setting");
        if (!final) remaining.remove_prefix(separator + 1);
    }
}

void validate(const AppConfig& config) {
    for (const auto delay : config.duet_capture_ms)
        if (delay && (*delay < 0 || *delay > 500))
            throw std::runtime_error("duet capture delay must be between 0 and 500 ms");
    if (config.vocal_capture_ms < 0 || config.vocal_capture_ms > 500)
        throw std::runtime_error("vocal capture delay must be between 0 and 500 ms");
    auto drums = config.drum_keys;
    std::ranges::sort(drums);
    if (!std::ranges::all_of(drums, supported_gameplay_key) ||
        std::adjacent_find(drums.begin(), drums.end()) != drums.end())
        throw std::runtime_error("drum bindings must be supported and distinct");
    for (const auto offset : config.player_offsets)
        if (offset && (*offset < -250 || *offset > 250))
            throw std::runtime_error("player latency must be between -250 and 250");
    for (const auto offset : config.device_offsets)
        if (offset && (*offset < -250 || *offset > 250))
            throw std::runtime_error("device latency must be between -250 and 250");
    if (config.audio_output_name.size() > 256 || config.audio_output_name.find_first_of("\r\n") != std::string::npos)
        throw std::runtime_error("invalid audio output device name");
    auto keys = config.keyboard.keys;
    std::sort(keys.begin(), keys.end());
    if (!std::all_of(keys.begin(), keys.end(), supported_gameplay_key) ||
        std::adjacent_find(keys.begin(), keys.end()) != keys.end())
        throw std::runtime_error("keyboard bindings must be supported and distinct");
    for (const auto& [stem, level] : config.stem_levels)
        if (!valid_stem(stem) || !std::isfinite(level) || level < 0.0F || level > 1.0F)
            throw std::runtime_error("invalid stem volume");
    if (!std::isfinite(config.master_volume) || config.master_volume < 0.0F ||
        config.master_volume > 1.0F)
        throw std::runtime_error("master_volume must be between 0.0 and 1.0");
    if (config.latency_ms < -250 || config.latency_ms > 250)
        throw std::runtime_error("latency_ms must be between -250 and 250");
}
} // namespace

void select_local_profile(std::string_view name, bool remember) {
    if (!valid_profile(name)) throw std::invalid_argument("Profile names use up to 32 lowercase letters, digits or hyphens");
    if (name != "default") std::filesystem::create_directories(std::filesystem::path("profiles") / name);
    if (remember) {
        const auto pending = std::filesystem::path("active-profile.txt." +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp");
        try {
            std::ofstream marker(pending);
            marker.exceptions(std::ios::badbit | std::ios::failbit);
            marker << name << '\n';
            marker.close();
            std::filesystem::rename(pending, "active-profile.txt");
        } catch (...) {
            std::error_code ignored;
            std::filesystem::remove(pending, ignored);
            throw;
        }
    }
    active_profile = name;
}

void restore_local_profile() {
    std::ifstream marker("active-profile.txt");
    std::string name;
    if (marker >> name && valid_profile(name)) select_local_profile(name);
}

std::string_view local_profile_name() { return active_profile; }

std::filesystem::path profile_file(const std::filesystem::path& relative) {
    return active_profile == "default" ? relative : std::filesystem::path("profiles") / active_profile / relative;
}

std::vector<std::string> local_profiles() {
    std::vector<std::string> result{"default"};
    if (!std::filesystem::is_directory("profiles")) return result;
    for (const auto& entry : std::filesystem::directory_iterator("profiles")) {
        const auto name = entry.path().filename().string();
        if (entry.is_directory() && valid_profile(name) && name != "default") result.push_back(name);
    }
    std::ranges::sort(result);
    return result;
}

int AppConfig::latency(InputPlayer player) const {
    return player == InputPlayer::guitar ? latency_ms :
        player_offsets.at(static_cast<std::size_t>(player) - 1).value_or(latency_ms);
}

int AppConfig::latency_for_device(InputPlayer player, std::optional<LatencyDevice> device) const {
    const auto fallback = latency(player);
    return device ? device_offsets.at(static_cast<std::size_t>(*device)).value_or(fallback) : fallback;
}

void AppConfig::set_latency(InputPlayer player, int value) {
    if (player == InputPlayer::guitar) latency_ms = value;
    else player_offsets.at(static_cast<std::size_t>(player) - 1) = value;
}

bool AppConfig::shared_drum_keys() const {
    return std::ranges::any_of(drum_keys, [&](int key) { return std::ranges::find(keyboard.keys, key) != keyboard.keys.end(); });
}

AppConfig load_app_config(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("could not open RB4PC configuration: " + path.string());
    AppConfig config;
    bool found_volume = false;
    bool found_latency = false;
    bool found_no_fail = false;
    bool found_keyboard = false;
    bool found_drums = false;
    bool found_capture_delay = false;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line.front() == '#') continue;
        const auto separator = line.find('=');
        if (separator == std::string::npos) throw std::runtime_error("malformed RB4PC configuration line");
        const auto key = line.substr(0, separator);
        const auto value = line.substr(separator + 1);
        try {
            if (key == "master_volume") {
                if (found_volume) throw std::runtime_error("duplicate master_volume setting");
                std::size_t consumed = 0;
                config.master_volume = std::stof(value, &consumed);
                if (consumed != value.size()) throw std::runtime_error("invalid master_volume setting");
                found_volume = true;
            } else if (key == "latency_ms") {
                if (found_latency) throw std::runtime_error("duplicate latency_ms setting");
                std::size_t consumed = 0;
                config.latency_ms = std::stoi(value, &consumed);
                if (consumed != value.size()) throw std::runtime_error("invalid latency_ms setting");
                found_latency = true;
            } else if (key == "audio_output") {
                if (!config.audio_output_name.empty() || value.empty()) throw std::runtime_error("invalid or duplicate audio output");
                config.audio_output_name = value;
            } else if (key == "no_fail") {
                if (found_no_fail) throw std::runtime_error("duplicate no_fail setting");
                if (value != "true" && value != "false")
                    throw std::runtime_error("no_fail must be true or false");
                config.no_fail = value == "true";
                found_no_fail = true;
            } else if (key == "keyboard") {
                if (found_keyboard) throw std::runtime_error("duplicate keyboard setting");
                found_keyboard = true;
                parse_keys(value, config.keyboard.keys);
            } else if (key == "drum_keyboard") {
                if (found_drums) throw std::runtime_error("duplicate drum keyboard setting");
                found_drums = true;
                parse_keys(value, config.drum_keys);
            } else if (key == "duet_capture_left_ms" || key == "duet_capture_right_ms") {
                auto& delay = config.duet_capture_ms[key == "duet_capture_left_ms" ? 0 : 1];
                const auto edge = value.data() + value.size();
                int parsed = 0;
                const auto [end, error] = std::from_chars(value.data(), edge, parsed);
                if (delay || end != edge || error != std::errc{}) throw std::runtime_error("invalid duet capture delay");
                delay = parsed;
            } else if (key == "vocal_capture_ms") {
                const auto edge = value.data() + value.size();
                const auto [end, error] = std::from_chars(value.data(), edge, config.vocal_capture_ms);
                if (found_capture_delay || error != std::errc{} || end != edge)
                    throw std::runtime_error("invalid or duplicate vocal capture delay");
                found_capture_delay = true;
            } else if (key == "microphone") {
                unsigned index = 0;
                const auto edge = value.data() + value.size();
                const auto [end, error] = std::from_chars(value.data(), edge, index);
                if (config.microphone_index || error != std::errc{} || end != edge)
                    throw std::runtime_error("invalid or duplicate microphone");
                config.microphone_index = index;
            } else if (const auto match = std::ranges::find(offset_keys, key); match != offset_keys.end()) {
                auto& target = config.player_offsets[static_cast<std::size_t>(match - offset_keys.begin())];
                int offset = 0;
                const auto edge = value.data() + value.size();
                const auto [end, error] = std::from_chars(value.data(), edge, offset);
                if (target || error != std::errc{} || end != edge)
                    throw std::runtime_error("invalid or duplicate player latency");
                target = offset;
            } else if (const auto match = std::ranges::find(device_keys, key); match != device_keys.end()) {
                auto& target = config.device_offsets[static_cast<std::size_t>(match - device_keys.begin())];
                int offset = 0;
                const auto edge = value.data() + value.size();
                const auto [end, error] = std::from_chars(value.data(), edge, offset);
                if (target || error != std::errc{} || end != edge)
                    throw std::runtime_error("invalid or duplicate device latency");
                target = offset;
            } else if (key.starts_with("stem.")) {
                std::size_t parsed = 0;
                const auto level = std::stof(value, &parsed);
                if (parsed != value.size() || !config.stem_levels.emplace(key.substr(5), level).second)
                    throw std::runtime_error("invalid or duplicate stem volume");
            } else {
                throw std::runtime_error("unknown RB4PC configuration setting: " + key);
            }
        } catch (const std::invalid_argument&) {
            throw std::runtime_error("invalid value in RB4PC configuration");
        } catch (const std::out_of_range&) {
            throw std::runtime_error("out-of-range value in RB4PC configuration");
        }
    }
    if (!found_volume || !found_latency)
        throw std::runtime_error("RB4PC configuration is missing a required setting");
    validate(config);
    return config;
}

AppConfig load_or_create_app_config(const std::filesystem::path& path) {
    if (std::filesystem::exists(path)) return load_app_config(path);
    const AppConfig config;
    save_app_config(path, config);
    return config;
}

void save_app_config(const std::filesystem::path& path, const AppConfig& config) {
    validate(config);
    if (path.empty()) throw std::runtime_error("RB4PC configuration path is empty");
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto prefix = path.filename().string() + ".pending-" + std::to_string(stamp) + "-";
    std::filesystem::path pending;
    for (unsigned suffix = 0; ; ++suffix) {
        pending = path.parent_path() / (prefix + std::to_string(suffix));
        if (std::filesystem::create_directory(pending)) break;
    }
    try {
        const auto temporary_file = pending / "config.ini";
        std::ofstream output(temporary_file, std::ios::binary);
        output.exceptions(std::ios::failbit | std::ios::badbit);
        output << "# RB4PC user settings\n"
               << "master_volume=" << config.master_volume << "\n"
               << "latency_ms=" << config.latency_ms << "\n"
               << "no_fail=" << (config.no_fail ? "true" : "false") << "\n";
        output << "keyboard=";
        for (std::size_t index = 0; index < config.keyboard.keys.size(); ++index) {
            if (index != 0) output << ',';
            output << config.keyboard.keys[index];
        }
        output << '\n';
        output << "drum_keyboard=";
        for (std::size_t index = 0; index < config.drum_keys.size(); ++index) {
            if (index) output << ',';
            output << config.drum_keys[index];
        }
        output << '\n';
        output << "vocal_capture_ms=" << config.vocal_capture_ms << '\n';
        if (config.duet_capture_ms[0]) output << "duet_capture_left_ms=" << *config.duet_capture_ms[0] << '\n';
        if (config.duet_capture_ms[1]) output << "duet_capture_right_ms=" << *config.duet_capture_ms[1] << '\n';
        if (config.microphone_index) output << "microphone=" << *config.microphone_index << '\n';
        for (std::size_t index = 0; index < offset_keys.size(); ++index)
            if (config.player_offsets[index]) output << offset_keys[index] << '=' << *config.player_offsets[index] << '\n';
        if (!config.audio_output_name.empty()) output << "audio_output=" << config.audio_output_name << '\n';
        for (std::size_t index = 0; index < device_keys.size(); ++index)
            if (config.device_offsets[index]) output << device_keys[index] << '=' << *config.device_offsets[index] << '\n';
        for (const auto& [stem, level] : config.stem_levels)
            output << "stem." << stem << '=' << level << '\n';
        output.close();
        std::filesystem::rename(temporary_file, path);
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove_all(pending, ignored);
        throw;
    }
    std::error_code ignored;
    std::filesystem::remove(pending, ignored);
}

} // namespace rb4pc::runtime
