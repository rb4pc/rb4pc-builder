#pragma once

#include "rb4pc/runtime/app_config.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace rb4pc::runtime {

class RuntimeWindow;
class SoftwareFramebuffer;

class LatencySamples {
public:
    static constexpr int beat_interval_ms = 1000;
    static constexpr std::size_t beat_count = 10;

    [[nodiscard]] bool tap(int position_ms);
    [[nodiscard]] std::size_t count() const;
    [[nodiscard]] std::optional<int> suggested_offset() const;

private:
    std::array<std::optional<int>, beat_count> differences_{};
};

[[nodiscard]] LatencySamples simulate_latency_samples(int delay_ms);
void run_latency_calibration(RuntimeWindow& window, SoftwareFramebuffer& framebuffer, AppConfig& config,
                             std::optional<int> simulated_delay = std::nullopt, InputPlayer player = InputPlayer::guitar,
                             std::optional<LatencyDevice> device = std::nullopt);

} // namespace rb4pc::runtime
