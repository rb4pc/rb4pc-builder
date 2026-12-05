#include "launcher_settings.hpp"

#include "rb4pc/runtime/mogg_mix.hpp"
#include "rb4pc/runtime/mogg_parser.hpp"
#include "rb4pc/runtime/text.hpp"
#include "rb4pc/runtime/ui.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <string>
#include <utility>

namespace rb4pc::runtime {
namespace {
constexpr auto white = 0xfff4f6f8U;
constexpr auto amber = 0xffffd166U;

std::string key_label(int key) {
    switch (key) {
    case 0x20: return "SPACE";
    case 0x25: return "LEFT";
    case 0x26: return "UP";
    case 0x27: return "RIGHT";
    case 0x28: return "DOWN";
    default: return std::string(1, static_cast<char>(key));
    }
}

void row(SoftwareFramebuffer& framebuffer, std::size_t index, bool selected,
         std::string_view label, std::string_view value) {
    const auto y = static_cast<std::uint32_t>(122 + index * 48);
    fill_rect(framebuffer, {80, y, 600, 40}, selected ? 0xffd08a28 : 0xff263d52);
    render_text(framebuffer, label, 94, y + 11, white, 2);
    render_text(framebuffer, value, 480, y + 11, white, 2);
}

void save_settings(AppConfig& config, const AppConfig& draft, std::string& status) {
    try {
        save_app_config(profile_file("rb4pc.ini"), draft);
        config = draft;
        status = "SETTINGS SAVED";
    } catch (const std::exception& error) {
        status = error.what();
    }
}
} // namespace

void open_keyboard_settings(RuntimeWindow& window, SoftwareFramebuffer& framebuffer, AppConfig& config) {
    constexpr std::array labels{"GREEN", "RED", "YELLOW", "BLUE", "ORANGE", "STRUM UP", "STRUM DOWN", "PAUSE"};
    auto draft = config;
    std::size_t selected = 0;
    bool close = false;
    bool capturing = false;
    std::string status;
    window.run_frames("RB4PC Keyboard Controls", framebuffer, [&] {
        if (close) return false;
        framebuffer.clear(0xff0e1219);
        render_text(framebuffer, "KEYBOARD CONTROLS", 80, 64, white, 4);
        for (std::size_t index = 0; index < labels.size(); ++index)
            row(framebuffer, index, index == selected, labels[index],
                capturing && index == selected ? "PRESS A KEY" : key_label(draft.keyboard.keys[index]));
        render_text(framebuffer, status, 80, 522, amber, 2);
        render_text(framebuffer, "UP/DOWN SELECT    ENTER BIND    S SAVE    R DEFAULTS    ESC BACK", 80, 635, white, 2);
        return true;
    }, {}, [&](int key) {
        if (capturing) {
            if (key == 0x1b) {
                capturing = false;
                status.clear();
            } else if (!supported_gameplay_key(key)) {
                status = "USE A LETTER, DIGIT, ARROW, OR SPACE";
            } else {
                auto& keys = draft.keyboard.keys;
                const auto used = std::find(keys.begin(), keys.end(), key);
                if (used != keys.end() && used != keys.begin() + selected)
                    status = "KEY IS ALREADY ASSIGNED";
                else {
                    keys[selected] = key;
                    capturing = false;
                    status.clear();
                }
            }
        } else if (key == 0x1b) close = true;
        else if (key == 0x0d) capturing = true;
        else if (key == 0x26) selected = (selected + labels.size() - 1) % labels.size();
        else if (key == 0x28) selected = (selected + 1) % labels.size();
        else if (key == 'S') save_settings(config, draft, status);
        else if (key == 'R') {
            draft.keyboard = {};
            status = "DEFAULT BINDINGS LOADED";
        }
    });
}

void open_mix_settings(RuntimeWindow& window, SoftwareFramebuffer& framebuffer,
                       const SongDirectoryFiles& files, AppConfig& config) {
    const auto header = parse_mogg_header(files.mogg);
    const auto vorbis = inspect_ogg_vorbis(files.mogg, header.ogg_offset);
    const auto metadata = parse_mogg_mix_metadata(files.mix_metadata, vorbis.channels);
    auto draft = config;
    std::size_t selected = 0;
    const auto count = metadata.stems.size() + 1;
    bool close = false;
    std::string status;

    const auto level = [&](std::size_t index) {
        if (index == 0) return draft.master_volume;
        const auto it = draft.stem_levels.find(metadata.stems[index - 1].name);
        return it == draft.stem_levels.end() ? 1.0F : it->second;
    };
    window.run_frames("RB4PC Audio Mixer", framebuffer, [&] {
        if (close) return false;
        framebuffer.clear(0xff0e1219);
        render_text(framebuffer, "AUDIO MIXER", 80, 64, white, 4);
        constexpr std::size_t visible = 8;
        const auto first = selected >= visible ? selected + 1 - visible : 0;
        for (auto index = first; index < std::min(count, first + visible); ++index) {
            const auto label = index == 0 ? "MASTER" : metadata.stems[index - 1].name;
            row(framebuffer, index - first, index == selected, label,
                std::to_string(std::lround(level(index) * 100.0F)) + "%");
        }
        render_text(framebuffer, status, 80, 522, amber, 2);
        render_text(framebuffer, "UP/DOWN SELECT    LEFT/RIGHT VOLUME    ENTER SAVE    ESC BACK", 80, 635, white, 2);
        return true;
    }, [&](MenuKey key) {
        if (key == MenuKey::back) close = true;
        else if (key == MenuKey::up) selected = (selected + count - 1) % count;
        else if (key == MenuKey::down) selected = (selected + 1) % count;
        else if (key == MenuKey::left || key == MenuKey::right) {
            const auto current = static_cast<int>(std::lround(level(selected) * 100.0F));
            const auto delta = key == MenuKey::left ? -5 : 5;
            const auto updated = std::clamp(current + delta, 0, 100) / 100.0F;
            if (selected == 0) draft.master_volume = updated;
            else draft.stem_levels[metadata.stems[selected - 1].name] = updated;
            status.clear();
        } else if (key == MenuKey::confirm) save_settings(config, draft, status);
    });
}
} // namespace rb4pc::runtime
