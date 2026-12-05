#pragma once

#include <cstdint>
#include <functional>
#include <string_view>
#include <vector>

namespace rb4pc::runtime {
class SoftwareFramebuffer {
public:
    SoftwareFramebuffer(std::uint32_t width, std::uint32_t height);
    [[nodiscard]] std::uint32_t width() const;
    [[nodiscard]] std::uint32_t height() const;
    void clear(std::uint32_t bgra);
    void set_pixel(std::uint32_t x, std::uint32_t y, std::uint32_t bgra);
    void copy_from(const SoftwareFramebuffer& source, std::uint32_t x, std::uint32_t y);
    [[nodiscard]] const std::vector<std::uint32_t>& pixels() const;
private:
    std::uint32_t width_, height_;
    std::vector<std::uint32_t> pixels_;
};
[[nodiscard]] bool window_backend_available();
using WindowFrameCallback = std::function<bool()>;
enum class MenuKey { up, down, confirm, back, pause, calibration, measure, test, reset, tap, left, right, bindings, queue, instrument };
using WindowMenuKeyCallback = std::function<void(MenuKey)>;
using WindowRawKeyCallback = std::function<void(int)>;

class RuntimeWindow {
public:
    RuntimeWindow(std::string_view title, std::uint32_t width, std::uint32_t height);
    ~RuntimeWindow();
    RuntimeWindow(const RuntimeWindow&) = delete;
    RuntimeWindow& operator=(const RuntimeWindow&) = delete;

    [[nodiscard]] bool is_open() const;
    void post_key(int key) const;
    void run_frames(std::string_view title, SoftwareFramebuffer& framebuffer,
                    const WindowFrameCallback& frame_callback,
                    const WindowMenuKeyCallback& menu_key_callback = {}, const WindowRawKeyCallback& raw_key_callback = {});

private:
    void* handle_ = nullptr;
};
void run_window(std::string_view title, SoftwareFramebuffer& framebuffer);
void run_window_loop(std::string_view title, SoftwareFramebuffer& framebuffer,
                     const WindowFrameCallback& frame_callback, const WindowMenuKeyCallback& menu_key_callback = {}, const WindowRawKeyCallback& raw_key_callback = {});
} // namespace rb4pc::runtime
