#include "rb4pc/runtime/window.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace rb4pc::runtime {
SoftwareFramebuffer::SoftwareFramebuffer(std::uint32_t width, std::uint32_t height)
    : width_(width), height_(height) {
    if (width == 0 || height == 0 || width > std::numeric_limits<std::size_t>::max() / height)
        throw std::runtime_error("invalid framebuffer dimensions");
    pixels_.resize(static_cast<std::size_t>(width) * height);
}
std::uint32_t SoftwareFramebuffer::width() const { return width_; }
std::uint32_t SoftwareFramebuffer::height() const { return height_; }
void SoftwareFramebuffer::clear(std::uint32_t color) { std::fill(pixels_.begin(), pixels_.end(), color); }
void SoftwareFramebuffer::set_pixel(std::uint32_t x, std::uint32_t y, std::uint32_t color) {
    if (x >= width_ || y >= height_) throw std::runtime_error("pixel is outside framebuffer");
    pixels_[static_cast<std::size_t>(y) * width_ + x] = color;
}
void SoftwareFramebuffer::copy_from(const SoftwareFramebuffer& source, std::uint32_t x, std::uint32_t y) {
    if (x >= width_ || y >= height_ || &source == this) return;
    const auto copy_width = std::min(width_ - x, source.width_);
    const auto copy_height = std::min(height_ - y, source.height_);
    for (std::size_t row = 0; row < copy_height; ++row)
        std::copy_n(source.pixels_.data() + row * source.width_, copy_width,
                    pixels_.data() + (row + y) * width_ + x);
}

const std::vector<std::uint32_t>& SoftwareFramebuffer::pixels() const { return pixels_; }
bool window_backend_available() {
#ifdef _WIN32
    return true;
#else
    return false;
#endif
}

#ifdef _WIN32
namespace {
LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_DESTROY) return 0;
    return DefWindowProcW(window, message, wparam, lparam);
}
}
#endif

void run_window(std::string_view title, SoftwareFramebuffer& framebuffer) {
    run_window_loop(title, framebuffer, [] { return true; });
}

void run_window_loop(std::string_view title, SoftwareFramebuffer& framebuffer,
                     const WindowFrameCallback& frame_callback, const WindowMenuKeyCallback& menu_key_callback, const WindowRawKeyCallback& raw_key_callback) {
    RuntimeWindow window(title, framebuffer.width(), framebuffer.height());
    window.run_frames(title, framebuffer, frame_callback, menu_key_callback, raw_key_callback);
}

RuntimeWindow::RuntimeWindow(std::string_view title, std::uint32_t width, std::uint32_t height) {
#ifdef _WIN32
    const auto instance = GetModuleHandleW(nullptr);
    const wchar_t* class_name = L"RB4PCWindow";
    WNDCLASSW window_class{}; window_class.lpfnWndProc = window_proc; window_class.hInstance = instance;
    window_class.lpszClassName = class_name; window_class.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassW(&window_class);
    const std::wstring wide_title(title.begin(), title.end());
    HWND window = CreateWindowExW(0, class_name, wide_title.c_str(), WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, static_cast<int>(width), static_cast<int>(height),
        nullptr, nullptr, instance, nullptr);
    if (!window) throw std::runtime_error("CreateWindowExW failed");
    handle_ = window;
#else
    (void)title; (void)width; (void)height;
    throw std::runtime_error("window backend is unavailable");
#endif
}

RuntimeWindow::~RuntimeWindow() {
#ifdef _WIN32
    if (is_open()) DestroyWindow(static_cast<HWND>(handle_));
#endif
}

bool RuntimeWindow::is_open() const {
#ifdef _WIN32
    return handle_ && IsWindow(static_cast<HWND>(handle_));
#else
    return false;
#endif
}

void RuntimeWindow::post_key(int key) const {
#ifdef _WIN32
    if (!is_open() || !PostMessageW(static_cast<HWND>(handle_), WM_KEYDOWN, static_cast<WPARAM>(key), 0))
        throw std::runtime_error("Could not send a key to the runtime window");
#else
    (void)key;
    throw std::runtime_error("window backend is unavailable");
#endif
}

void RuntimeWindow::run_frames(std::string_view title, SoftwareFramebuffer& framebuffer,
                               const WindowFrameCallback& frame_callback,
                               const WindowMenuKeyCallback& menu_key_callback, const WindowRawKeyCallback& raw_key_callback) {
#ifdef _WIN32
    if (!frame_callback) throw std::runtime_error("window frame callback is empty");
    if (!is_open()) return;
    const auto window = static_cast<HWND>(handle_);
    const std::wstring wide_title(title.begin(), title.end());
    SetWindowTextW(window, wide_title.c_str());
    BITMAPINFO bitmap{}; bitmap.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmap.bmiHeader.biWidth = static_cast<LONG>(framebuffer.width());
    bitmap.bmiHeader.biHeight = -static_cast<LONG>(framebuffer.height()); bitmap.bmiHeader.biPlanes = 1;
    bitmap.bmiHeader.biBitCount = 32; bitmap.bmiHeader.biCompression = BI_RGB;
    MSG message{}; bool running = true;
    while (running) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) running = false;
            if (message.hwnd == window && message.message == WM_KEYDOWN &&
                (message.lParam & (1L << 30)) == 0) {
                if (raw_key_callback) raw_key_callback(static_cast<int>(message.wParam));
                if (menu_key_callback) switch (message.wParam) {
                case VK_UP: menu_key_callback(MenuKey::up); break;
                case VK_DOWN: menu_key_callback(MenuKey::down); break;
                case VK_RETURN: menu_key_callback(MenuKey::confirm); break;
                case VK_ESCAPE: menu_key_callback(MenuKey::back); break;
                case 'P': menu_key_callback(MenuKey::pause); break;
                case 'C': menu_key_callback(MenuKey::calibration); break;
                case 'K': menu_key_callback(MenuKey::bindings); break;
                case 'I': menu_key_callback(MenuKey::instrument); break;
                case 'Q': menu_key_callback(MenuKey::queue); break;
                case 'M': menu_key_callback(MenuKey::measure); break;
                case 'T': menu_key_callback(MenuKey::test); break;
                case 'R': menu_key_callback(MenuKey::reset); break;
                case VK_SPACE: menu_key_callback(MenuKey::tap); break;
                case VK_LEFT: menu_key_callback(MenuKey::left); break;
                case VK_RIGHT: menu_key_callback(MenuKey::right); break;
                }
            }
            TranslateMessage(&message); DispatchMessageW(&message);
        }
        if (!running || !is_open()) break;
        if (!frame_callback()) break;
        RECT client{};
        GetClientRect(window, &client);
        if (client.right <= 0 || client.bottom <= 0) {
            Sleep(16);
            continue;
        }
        const auto client_width = static_cast<std::int64_t>(client.right);
        const auto client_height = static_cast<std::int64_t>(client.bottom);
        const auto source_width = static_cast<std::int64_t>(framebuffer.width());
        const auto source_height = static_cast<std::int64_t>(framebuffer.height());
        const auto width = static_cast<int>(std::max<std::int64_t>(1, std::min(client_width, client_height * source_width / source_height)));
        const auto height = static_cast<int>(std::max<std::int64_t>(1, std::min(client_height, client_width * source_height / source_width)));
        const auto left = (client.right - width) / 2;
        const auto top = (client.bottom - height) / 2;
        HDC dc = GetDC(window);
        if (width < client.right) {
            PatBlt(dc, 0, 0, left, client.bottom, BLACKNESS);
            PatBlt(dc, left + width, 0, client.right - left - width, client.bottom, BLACKNESS);
        }
        if (height < client.bottom) {
            PatBlt(dc, 0, 0, client.right, top, BLACKNESS);
            PatBlt(dc, 0, top + height, client.right, client.bottom - top - height, BLACKNESS);
        }
        StretchDIBits(dc, left, top, width, height, 0, 0, framebuffer.width(), framebuffer.height(),
            framebuffer.pixels().data(), &bitmap, DIB_RGB_COLORS, SRCCOPY);
        ReleaseDC(window, dc); Sleep(16);
    }

#else
    (void)title; (void)framebuffer; (void)frame_callback; (void)menu_key_callback; (void)raw_key_callback;
    throw std::runtime_error("window backend is unavailable");
#endif
}
} // namespace rb4pc::runtime
