#include "rb4pc/runtime/five_fret_session.hpp"
#include "rb4pc/runtime/input.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace {
int simulate_gameinput() {
    struct DeviceCase {
        std::uint16_t vendor;
        std::uint16_t product;
        bool stratocaster;
    };
    constexpr std::array devices{
        DeviceCase{0x0738, 0x4161, true},
        DeviceCase{0x0738, 0x4262, false},
        DeviceCase{0x0738, 0x4164, false},
        DeviceCase{0x045e, 0x4161, false},
        DeviceCase{0, 0, false}
    };
    for (const auto& device : devices) {
        if (rb4pc::runtime::is_xbox_one_stratocaster({device.vendor, device.product}) != device.stratocaster)
            return 1;
    }
    std::cout << "Synthetic GameInput identification: " << devices.size() << " cases passed\n";
    return 0;
}

int probe_gameinput() {
    using namespace rb4pc::runtime;
    const auto devices = enumerate_gameinput_devices();
    if (!devices) {
        std::cerr << "Windows GameInput enumeration is unavailable\n";
        return 1;
    }
    for (const auto& device : *devices) {
        std::cout << "GameInput VID=0x" << std::hex << device.vendor << " PID=0x" << device.product
                  << std::dec << (is_xbox_one_stratocaster(device) ? " Mad Catz Xbox One Stratocaster" : "")
                  << '\n';
    }
    std::cout << "GameInput connected devices: " << devices->size() << '\n';
    return 0;
}
bool differs(const rb4pc::runtime::ControllerState& left,
             const rb4pc::runtime::ControllerState& right) {
    return left.connected != right.connected || left.buttons != right.buttons ||
           left.left_trigger != right.left_trigger || left.right_trigger != right.right_trigger ||
           left.left_x != right.left_x || left.left_y != right.left_y ||
           left.right_x != right.right_x || left.right_y != right.right_y;
}

void print_state(const rb4pc::runtime::ControllerState& state) {
    std::cout << "Controller " << state.index << ": "
              << (state.connected ? "connected" : "not connected");
    if (state.connected)
        std::cout << ", buttons=0x" << std::hex << state.buttons << std::dec
                  << ", LT=" << static_cast<unsigned int>(state.left_trigger)
                  << ", RT=" << static_cast<unsigned int>(state.right_trigger)
                  << ", LX=" << state.left_x << ", LY=" << state.left_y
                  << ", RX=" << state.right_x << ", RY=" << state.right_y;
    std::cout << '\n';
}
int watch_stratocaster(int duration_seconds) {
    rb4pc::runtime::GameInputStratocaster guitar;
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    const auto deadline = start + std::chrono::seconds(duration_seconds);
    std::optional<std::array<unsigned, 5>> previous;
    bool observed = false;
    std::cout << "Watching physical Stratocaster reports for " << duration_seconds << " seconds\n";
    while (Clock::now() < deadline) {
        const auto state = guitar.poll();
        std::optional<std::array<unsigned, 5>> current;
        if (state && state->stratocaster) {
            const auto& controls = *state->stratocaster;
            current = {state->buttons, controls.upper_frets, controls.solo_frets, controls.whammy, controls.tilt};
            observed = true;
        }
        if (current != previous) {
            std::cout << std::chrono::duration<double>(Clock::now() - start).count() << " s: ";
            if (current) {
                const auto& [buttons, upper, solo, whammy, tilt] = *current;
                std::cout << "buttons=0x" << std::hex << buttons << " upper=0x" << upper
                          << " solo=0x" << solo << std::dec << " whammy=" << whammy << " tilt=" << tilt;
            } else {
                std::cout << "No decodable Stratocaster report";
            }
            std::cout << '\n';
            previous = current;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    std::cout << "Physical Stratocaster reports observed: " << (observed ? "yes" : "no") << '\n';
    return observed ? 0 : 1;
}

int simulate_instrument(std::string_view class_id) {
    using namespace rb4pc::runtime;
    constexpr std::string_view stratocaster_class = "MadCatz.Xbox.Guitar.Stratocaster";
    if (class_id != stratocaster_class) {
        std::cerr << "Unrecognized simulated instrument class: " << class_id << '\n';
        return 2;
    }

    constexpr std::array<std::string_view, 5> frets{"green", "red", "yellow", "blue", "orange"};
    constexpr std::array<std::uint16_t, 5> fret_buttons{0x1000, 0x2000, 0x8000, 0x4000, 0x0200};
    constexpr std::array<std::uint16_t, 2> strum_buttons{0x0001, 0x0002};
    constexpr std::array<std::string_view, 2> directions{"up", "down"};

    TimedFiveFretChart chart;
    for (std::size_t lane = 0; lane < frets.size(); ++lane) {
        for (std::size_t direction = 0; direction < directions.size(); ++direction) {
            const auto seconds = static_cast<double>(chart.chords.size() + 1);
            chart.chords.push_back({0, 0, seconds, seconds, static_cast<std::uint8_t>(1U << lane)});
        }
    }

    FiveFretSession session(std::move(chart));
    ControllerState simulated;
    simulated.connected = true;
    std::cout << "Simulated device: Mad Catz Rock Band 4 Stratocaster (" << class_id << ")\n";
    for (std::size_t lane = 0; lane < frets.size(); ++lane) {
        for (std::size_t direction = 0; direction < directions.size(); ++direction) {
            const auto chord = lane * directions.size() + direction;
            const auto seconds = static_cast<double>(chord + 1);
            simulated.buttons = fret_buttons[lane];
            const auto ready = session.step_to(seconds - 0.25, simulated);
            simulated.buttons |= strum_buttons[direction];
            const auto hit = session.step_to(seconds, simulated);
            const auto held = session.step_to(seconds + 0.05, simulated);
            if (ready.input.lane_mask != (1U << lane) || ready.input.strum_pressed ||
                !hit.input.strum_pressed || !hit.hit || hit.hit->chord_index != chord ||
                held.input.strum_pressed || held.hit) {
                std::cerr << "Failed: " << frets[lane] << " / strum " << directions[direction] << '\n';
                return 1;
            }
            std::cout << frets[lane] << " / strum " << directions[direction] << ": hit\n";
        }
    }
    std::cout << "Hits: " << session.gameplay().hit_count()
              << ", misses: " << session.gameplay().miss_count() << '\n';
    return session.gameplay().hit_count() == frets.size() * directions.size() &&
                   session.gameplay().miss_count() == 0 ? 0 : 1;
}
}

int main(int argc, char* argv[]) {
    if (argc == 2 && std::string_view(argv[1]) == "--simulate-gameinput")
        return simulate_gameinput();
    if (argc == 2 && std::string_view(argv[1]) == "--gameinput")
        return probe_gameinput();
    if (argc == 3 && std::string_view(argv[1]) == "--simulate-instrument")
        return simulate_instrument(argv[2]);

    if (!rb4pc::runtime::input_backend_available()) {
        std::cerr << "No input backend available\n";
        return 1;
    }
    int watch_seconds = 0;
    const bool watch_guitar = argc == 3 && std::string_view(argv[1]) == "--watch-stratocaster";
    try {
        if (watch_guitar || (argc == 3 && std::string_view(argv[1]) == "--watch")) {
            watch_seconds = std::stoi(argv[2]);
            if (watch_seconds < 1 || watch_seconds > 120)
                throw std::runtime_error("watch duration must be between 1 and 120 seconds");
        } else if (argc != 1) {
            std::cerr << "Usage: " << argv[0] << " [--watch <seconds> | --watch-stratocaster <seconds> | --gameinput | --simulate-gameinput | --simulate-instrument <class-id>]\n";
            return 2;
        }
    } catch (const std::exception& error) {
        std::cerr << "rb4pc-input-probe: " << error.what() << '\n';
        return 2;
    }

    if (watch_guitar) return watch_stratocaster(watch_seconds);

    auto states = rb4pc::runtime::poll_controllers();
    for (const auto& state : states) {
        print_state(state);
        if (!state.connected) continue;
        if (const auto subtype = rb4pc::runtime::controller_subtype(state.index)) {
            std::cout << "  XInput subtype: 0x" << std::hex << static_cast<unsigned int>(*subtype)
                      << std::dec << '\n';
        }
    }
    if (watch_seconds == 0) return 0;

    std::array<bool, 4> observed{};
    std::array<std::uint16_t, 4> buttons_seen{};
    std::array<std::uint8_t, 4> max_left_trigger{}, max_right_trigger{};
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(watch_seconds);
    while (std::chrono::steady_clock::now() < deadline) {
        const auto current = rb4pc::runtime::poll_controllers();
        for (std::size_t index = 0; index < current.size() && index < observed.size(); ++index) {
            if (current[index].connected) {
                observed[index] = true;
                buttons_seen[index] = static_cast<std::uint16_t>(buttons_seen[index] | current[index].buttons);
                max_left_trigger[index] = std::max(max_left_trigger[index], current[index].left_trigger);
                max_right_trigger[index] = std::max(max_right_trigger[index], current[index].right_trigger);
            }
            if (index >= states.size() || differs(states[index], current[index])) print_state(current[index]);
        }
        states = current;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    std::cout << "Observation summary:\n";
    for (std::size_t index = 0; index < observed.size(); ++index)
        std::cout << "  Controller " << index << ": observed=" << (observed[index] ? "yes" : "no")
                  << ", buttonsSeen=0x" << std::hex << buttons_seen[index] << std::dec
                  << ", maxLT=" << static_cast<unsigned int>(max_left_trigger[index])
                  << ", maxRT=" << static_cast<unsigned int>(max_right_trigger[index]) << '\n';
    return std::any_of(observed.begin(), observed.end(), [](bool value) { return value; }) ? 0 : 1;
}
