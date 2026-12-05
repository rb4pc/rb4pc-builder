#pragma once

#include <cstdint>
#include <array>
#include <memory>
#include <span>
#include <optional>
#include <vector>

namespace rb4pc::runtime {
struct GameInputIdentity {
    std::uint16_t vendor = 0;
    std::uint16_t product = 0;
};

[[nodiscard]] bool is_xbox_one_stratocaster(GameInputIdentity identity);
[[nodiscard]] std::optional<std::vector<GameInputIdentity>> enumerate_gameinput_devices();

struct StratocasterControls {
    std::uint8_t whammy = 0;
    std::uint8_t tilt = 0;
    std::uint8_t upper_frets = 0;
    std::uint8_t solo_frets = 0;
};

struct ControllerState {
    std::uint32_t index = 0;
    bool connected = false;
    std::uint16_t buttons = 0;
    std::uint8_t left_trigger = 0;
    std::uint8_t right_trigger = 0;
    std::int16_t left_x = 0, left_y = 0, right_x = 0, right_y = 0;
    std::optional<StratocasterControls> stratocaster;
    std::uint8_t drum_cymbals = 0;
};
[[nodiscard]] std::optional<ControllerState> decode_stratocaster_gip(
    GameInputIdentity identity, std::uint32_t report_id, std::span<const std::uint8_t> payload);

class GameInputStratocaster {
public:
    GameInputStratocaster();
    ~GameInputStratocaster();
    [[nodiscard]] std::optional<ControllerState> poll() const;

private:
    struct Backend;
    std::unique_ptr<Backend> backend_;
};

struct KeyboardState {
    bool available = false;
    std::uint16_t navigation_buttons = 0;
    std::uint16_t gameplay_buttons = 0;
    std::uint8_t drum_cymbals = 0;
};
[[nodiscard]] bool input_backend_available();
[[nodiscard]] std::vector<ControllerState> poll_controllers();
[[nodiscard]] std::optional<std::uint8_t> controller_subtype(std::uint32_t index);
struct KeyboardBindings {
    // Green, red, yellow, blue, orange, strum up, strum down, pause.
    std::array<int, 8> keys{'1', '2', '3', '4', '5', 0x26, 0x28, 'P'};
    int first_cymbal_key = 0x36;
};
[[nodiscard]] bool supported_gameplay_key(int key);
[[nodiscard]] KeyboardState poll_drum_keyboard(const std::array<int, 8>& keys);
[[nodiscard]] KeyboardState poll_keyboard(const KeyboardBindings& bindings = {});
[[nodiscard]] std::optional<ControllerState> select_connected_controller(
    const std::vector<ControllerState>& states,
    std::optional<std::uint32_t> preferred_index = std::nullopt);
} // namespace rb4pc::runtime
