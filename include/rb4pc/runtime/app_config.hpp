#pragma once

#include "rb4pc/runtime/input.hpp"
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>

#include <cstdint>
#include <filesystem>

namespace rb4pc::runtime {

enum class InputPlayer { guitar, bass, drums, vocals };
enum class LatencyDevice { keyboard, gameinput };

struct AppConfig {
    float master_volume = 1.0F;
    std::int32_t latency_ms = 0;
    bool no_fail = false;
    std::string audio_output_name;
    KeyboardBindings keyboard;
    std::unordered_map<std::string, float> stem_levels;
    std::array<std::optional<int>, 3> player_offsets;
    std::array<std::optional<int>, 2> device_offsets;
    std::array<int, 8> drum_keys{0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67};
    std::optional<unsigned> microphone_index;
    int vocal_capture_ms = 0;
    std::array<std::optional<int>, 2> duet_capture_ms;

    [[nodiscard]] int latency(InputPlayer player) const;
    void set_latency(InputPlayer player, int value);
    [[nodiscard]] int latency_for_device(InputPlayer player, std::optional<LatencyDevice> device) const;
    [[nodiscard]] bool shared_drum_keys() const;
};

void select_local_profile(std::string_view name, bool remember = false);
void restore_local_profile();
[[nodiscard]] std::string_view local_profile_name();
[[nodiscard]] std::filesystem::path profile_file(const std::filesystem::path& relative);
[[nodiscard]] std::vector<std::string> local_profiles();

[[nodiscard]] AppConfig load_app_config(const std::filesystem::path& path);
[[nodiscard]] AppConfig load_or_create_app_config(const std::filesystem::path& path);
void save_app_config(const std::filesystem::path& path, const AppConfig& config);

} // namespace rb4pc::runtime
