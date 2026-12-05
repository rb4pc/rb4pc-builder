#include "rb4pc/runtime/input.hpp"
#include "rb4pc/runtime/five_fret_input.hpp"

#include <algorithm>
#include <array>
#include <utility>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <Xinput.h>
#if __has_include(<GameInput.h>)
#include <GameInput.h>
#define RB4PC_HAS_GAMEINPUT
#endif
#endif

namespace rb4pc::runtime {
bool is_xbox_one_stratocaster(GameInputIdentity identity) {
    return identity.vendor == 0x0738 && identity.product == 0x4161;
}

#ifdef RB4PC_HAS_GAMEINPUT
namespace {
struct GameInputEnumeration {
    std::vector<GameInputIdentity> devices;
    bool failed = false;
    IGameInputDevice* stratocaster = nullptr;
    bool retain_stratocaster = false;
};

void CALLBACK collect_gameinput_device(GameInputCallbackToken, void* context, IGameInputDevice* device,
                                       std::uint64_t, GameInputDeviceStatus status, GameInputDeviceStatus) {
    if ((status & GameInputDeviceConnected) == 0) return;
    const auto* info = device->GetDeviceInfo();
    if (!info) return;
    auto& enumeration = *static_cast<GameInputEnumeration*>(context);
    try {
        const GameInputIdentity identity{info->vendorId, info->productId};
        enumeration.devices.push_back(identity);
        if (enumeration.retain_stratocaster && !enumeration.stratocaster &&
            (info->supportedInput & GameInputKindRawDeviceReport) && is_xbox_one_stratocaster(identity)) {
            device->AddRef();
            enumeration.stratocaster = device;
        }
    } catch (...) {
        enumeration.failed = true;
    }
}
}
#endif

std::optional<std::vector<GameInputIdentity>> enumerate_gameinput_devices() {
#ifdef RB4PC_HAS_GAMEINPUT
    const auto module = LoadLibraryExW(L"GameInput.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) return std::nullopt;

    const auto create = reinterpret_cast<decltype(&GameInputCreate)>(
        GetProcAddress(module, "GameInputCreate"));
    IGameInput* input = nullptr;
    if (!create || FAILED(create(&input)) || !input) {
        FreeLibrary(module);
        return std::nullopt;
    }

    GameInputEnumeration enumeration;
    GameInputCallbackToken token{};
    const auto kinds = static_cast<GameInputKind>(
        GameInputKindRawDeviceReport | GameInputKindController | GameInputKindGamepad);
    const auto result = input->RegisterDeviceCallback(
        nullptr, kinds, GameInputDeviceConnected, GameInputBlockingEnumeration,
        &enumeration, collect_gameinput_device, &token);
    if (SUCCEEDED(result)) input->UnregisterCallback(token, UINT64_MAX);
    input->Release();
    FreeLibrary(module);
    if (SUCCEEDED(result) && !enumeration.failed) return std::move(enumeration.devices);
#endif
    return std::nullopt;
}

std::optional<ControllerState> decode_stratocaster_gip(
    GameInputIdentity identity, std::uint32_t report_id, std::span<const std::uint8_t> payload) {
    // GameInput supplies the command ID separately from the ten-byte input payload.
    if (!is_xbox_one_stratocaster(identity) || report_id != 0x20 || payload.size() != 10)
        return std::nullopt;

    ControllerState state;
    state.connected = true;
    state.buttons = static_cast<std::uint16_t>((payload[1] & 0x03U) |
                                               ((payload[0] & 0x04U) ? 0x0010U : 0));
    state.stratocaster = StratocasterControls{
        payload[3], payload[2],
        static_cast<std::uint8_t>(payload[5] & 0x1f),
        static_cast<std::uint8_t>(payload[6] & 0x1f)};
    const auto frets = state.stratocaster->upper_frets | state.stratocaster->solo_frets;
    const auto profile = default_xinput_five_fret_profile();
    for (std::size_t lane = 0; lane < profile.fret_buttons.size(); ++lane)
        if (frets & (1U << lane)) state.buttons |= profile.fret_buttons[lane];
    return state;
}

struct GameInputStratocaster::Backend {
#ifdef RB4PC_HAS_GAMEINPUT
    HMODULE module = nullptr;
    IGameInput* input = nullptr;
    IGameInputDevice* device = nullptr;

    ~Backend() {
        if (device) device->Release();
        if (input) input->Release();
        if (module) FreeLibrary(module);
    }
#endif
};

GameInputStratocaster::GameInputStratocaster() {
#ifdef RB4PC_HAS_GAMEINPUT
    auto backend = std::make_unique<Backend>();
    backend->module = LoadLibraryExW(L"GameInput.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!backend->module) return;
    const auto create = reinterpret_cast<decltype(&GameInputCreate)>(
        GetProcAddress(backend->module, "GameInputCreate"));
    if (!create || FAILED(create(&backend->input)) || !backend->input) return;

    GameInputEnumeration enumeration;
    enumeration.retain_stratocaster = true;
    GameInputCallbackToken token{};
    const auto result = backend->input->RegisterDeviceCallback(
        nullptr, GameInputKindRawDeviceReport, GameInputDeviceConnected, GameInputBlockingEnumeration,
        &enumeration, collect_gameinput_device, &token);
    if (SUCCEEDED(result)) backend->input->UnregisterCallback(token, UINT64_MAX);
    backend->device = enumeration.stratocaster;
    if (SUCCEEDED(result) && backend->device) backend_ = std::move(backend);
#endif
}

GameInputStratocaster::~GameInputStratocaster() = default;

std::optional<ControllerState> GameInputStratocaster::poll() const {
#ifdef RB4PC_HAS_GAMEINPUT
    if (!backend_ || (backend_->device->GetDeviceStatus() & GameInputDeviceConnected) == 0)
        return std::nullopt;

    IGameInputReading* reading = nullptr;
    if (FAILED(backend_->input->GetCurrentReading(GameInputKindRawDeviceReport, backend_->device, &reading)) ||
        !reading) return std::nullopt;
    IGameInputRawDeviceReport* report = nullptr;
    const bool has_report = reading->GetRawReport(&report);
    reading->Release();
    if (!has_report || !report) return std::nullopt;

    std::optional<ControllerState> state;
    std::array<std::uint8_t, 10> payload{};
    const auto* report_info = report->GetReportInfo();
    const auto* device_info = backend_->device->GetDeviceInfo();
    if (report_info && device_info && report->GetRawDataSize() == payload.size() &&
        report->GetRawData(payload.size(), payload.data()) == payload.size()) {
        state = decode_stratocaster_gip(
            {device_info->vendorId, device_info->productId}, report_info->id, payload);
    }
    report->Release();
    return state;
#else
    return std::nullopt;
#endif
}

bool input_backend_available() {
#ifdef _WIN32
    return true;
#else
    return false;
#endif
}
std::vector<ControllerState> poll_controllers() {
    std::vector<ControllerState> result;
#ifdef _WIN32
    result.reserve(XUSER_MAX_COUNT);
    for (DWORD index = 0; index < XUSER_MAX_COUNT; ++index) {
        XINPUT_STATE state{};
        const auto connected = XInputGetState(index, &state) == ERROR_SUCCESS;
        ControllerState item; item.index = index; item.connected = connected;
        if (connected) {
            item.buttons = state.Gamepad.wButtons;
            item.left_trigger = state.Gamepad.bLeftTrigger; item.right_trigger = state.Gamepad.bRightTrigger;
            item.left_x = state.Gamepad.sThumbLX; item.left_y = state.Gamepad.sThumbLY;
            item.right_x = state.Gamepad.sThumbRX; item.right_y = state.Gamepad.sThumbRY;
        }
        result.push_back(item);
    }
#endif
    return result;
}

std::optional<std::uint8_t> controller_subtype(std::uint32_t index) {
#ifdef _WIN32
    XINPUT_CAPABILITIES capabilities{};
    if (index < XUSER_MAX_COUNT && XInputGetCapabilities(index, 0, &capabilities) == ERROR_SUCCESS)
        return capabilities.SubType;
#else
    (void)index;
#endif
    return std::nullopt;
}

bool supported_gameplay_key(int key) {
    return (key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z') ||
           key == 0x20 || (key >= 0x25 && key <= 0x28) || (key >= 0x60 && key <= 0x69);
}

KeyboardState poll_drum_keyboard(const std::array<int, 8>& keys) {
    KeyboardState result;
#ifdef _WIN32
    result.available = true;
    constexpr std::array<std::uint16_t, 5> masks{0x1000, 0x2000, 0x8000, 0x4000, 0x0200};
    for (std::size_t index = 0; index < keys.size(); ++index) {
        if (!(GetAsyncKeyState(keys[index]) & 0x8000)) continue;
        if (index < masks.size()) result.gameplay_buttons |= masks[index];
        else result.drum_cymbals |= static_cast<std::uint8_t>(1U << (index - 3));
    }
#else
    (void)keys;
#endif
    return result;
}

KeyboardState poll_keyboard(const KeyboardBindings& bindings) {
    KeyboardState result;
#ifdef _WIN32
    result.available = true;
    const auto pressed = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
    for (unsigned lane = 0; lane < 3; ++lane)
        if (pressed(bindings.first_cymbal_key + lane)) result.drum_cymbals |= static_cast<std::uint8_t>(1U << (lane + 2));
    if (pressed(VK_UP)) result.navigation_buttons |= 0x0001;
    if (pressed(VK_DOWN)) result.navigation_buttons |= 0x0002;
    if (pressed(VK_RETURN)) result.navigation_buttons |= 0x1000;
    if (pressed(VK_ESCAPE)) result.navigation_buttons |= 0x2000;
    constexpr std::array<std::uint16_t, 8> masks{0x1000, 0x2000, 0x8000, 0x4000, 0x0200, 0x0001, 0x0002, 0x0010};
    for (std::size_t index = 0; index < masks.size(); ++index)
        if (pressed(bindings.keys[index])) result.gameplay_buttons |= masks[index];
#else
    (void)bindings;
#endif
    return result;
}

std::optional<ControllerState> select_connected_controller(
    const std::vector<ControllerState>& states,
    std::optional<std::uint32_t> preferred_index) {
    if (preferred_index) {
        const auto preferred = std::find_if(states.begin(), states.end(), [&](const auto& state) {
            return state.connected && state.index == *preferred_index;
        });
        if (preferred != states.end()) return *preferred;
    }
    const auto first = std::find_if(states.begin(), states.end(), [](const auto& state) {
        return state.connected;
    });
    return first == states.end() ? std::nullopt : std::optional<ControllerState>(*first);
}
} // namespace rb4pc::runtime
