#include "rb4pc/runtime/archive_file_system.hpp"
#include "rb4pc/runtime/artwork_texture.hpp"

#include <charconv>
#include <iomanip>
#include <iostream>

int main(int argc, char* argv[]) {
    if ((argc == 4 || argc == 5) && std::string_view(argv[2]) == "--render-texture") {
        try {
            const auto archive = rb4pc::runtime::ArchiveFileSystem::mount(argv[1]);
            std::size_t mip_level = 0;
            if (argc == 5) {
                const std::string_view level(argv[4]);
                const auto [end, error] = std::from_chars(level.data(), level.data() + level.size(), mip_level);
                if (error != std::errc{} || end != level.data() + level.size())
                    throw std::runtime_error("invalid texture mipmap index");
            }
            const auto artwork = rb4pc::runtime::decode_artwork_texture(archive, argv[3], mip_level);
            rb4pc::runtime::SoftwareFramebuffer framebuffer(128, 128);
            rb4pc::runtime::render_artwork(framebuffer, artwork, 0, 0, 128, 128);
            std::uint64_t pixel_checksum = 0;
            for (const auto pixel : framebuffer.pixels()) pixel_checksum = pixel_checksum * 31 + pixel;
            std::cout << "Texture rendered: " << artwork.width << 'x' << artwork.height
                      << "\nFramebuffer checksum: " << pixel_checksum << '\n';
            return 0;
        } catch (const std::exception& error) {
            std::cerr << "rb4pc-runtime-probe: " << error.what() << '\n';
            return 1;
        }
    }
    if (argc == 4 && std::string_view(argv[2]) == "--list-extension") {
        try {
            const auto vfs = rb4pc::runtime::ArchiveFileSystem::mount(argv[1]);
            for (const auto& path : vfs.list_paths("", vfs.file_count()))
                if (std::string_view(path).ends_with(argv[3])) std::cout << path << '\n';
            return 0;
        } catch (const std::exception& error) {
            std::cerr << "rb4pc-runtime-probe: " << error.what() << '\n';
            return 1;
        }
    }
    if (argc == 4 && std::string(argv[2]) == "--list") {
        try {
            const auto vfs = rb4pc::runtime::ArchiveFileSystem::mount(argv[1]);
            const auto paths = vfs.list_paths(argv[3], 100);
            for (const auto& path : paths) std::cout << path << '\n';
            std::cout << "Listed paths: " << paths.size() << '\n'; return 0;
        } catch (const std::exception& error) { std::cerr << "rb4pc-runtime-probe: " << error.what() << '\n'; return 1; }
    }
    if (argc != 3) {
        std::cerr << "Usage: " << argv[0] << " <header.hdr> <internal-path>\n"
                  << "   or: " << argv[0] << " <header.hdr> --list <prefix>\n";
        return 2;
    }
    try {
        const auto vfs = rb4pc::runtime::ArchiveFileSystem::mount(argv[1]);
        const auto size = vfs.file_size(argv[2]);
        if (!size) throw std::runtime_error("internal path was not found");
        const auto preview_size = static_cast<std::size_t>(std::min<std::uint64_t>(*size, 32));
        const auto bytes = vfs.read(argv[2], 0, preview_size);
        std::cout << "Mounted records: " << vfs.file_count() << '\n'
                  << "File size: " << *size << " bytes\nPreview:";
        for (const auto value : bytes) std::cout << ' ' << std::hex << std::setw(2) << std::setfill('0') << std::to_integer<unsigned int>(value);
        std::cout << '\n';
    } catch (const std::exception& error) {
        std::cerr << "rb4pc-runtime-probe: " << error.what() << '\n';
        return 1;
    }
}
