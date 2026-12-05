#pragma once

#include "rb4pc/runtime/app_config.hpp"
#include "rb4pc/runtime/song_directory.hpp"
#include "rb4pc/runtime/window.hpp"

namespace rb4pc::runtime {
void open_keyboard_settings(RuntimeWindow& window, SoftwareFramebuffer& framebuffer, AppConfig& config);
void open_mix_settings(RuntimeWindow& window, SoftwareFramebuffer& framebuffer,
                       const SongDirectoryFiles& files, AppConfig& config);
} // namespace rb4pc::runtime
