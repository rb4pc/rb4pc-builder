#include "rb4pc/runtime/rbmid_parser.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    try {
        if (argc == 2) {
            const auto header = rb4pc::runtime::parse_rbmid_header(argv[1]);
            const auto format = header.format == rb4pc::runtime::RBMidFormat::rb4 ? "RB4" : "RBVR";
            std::cout << "RBMID size: " << header.file_size << " bytes\nFormat: " << format << '\n';
            return 0;
        }
        if (argc == 4 && std::string(argv[2]) == "--inspect-prefix") {
            const std::filesystem::path output_path = argv[3];
            if (std::filesystem::exists(output_path)) throw std::runtime_error("RBMID prefix report already exists");
            const auto prefix = rb4pc::runtime::parse_rbmid_structural_prefix(argv[1]);
            std::ofstream output(output_path, std::ios::binary);
            output << rb4pc::runtime::format_rbmid_structural_prefix_json(prefix);
            if (!output) throw std::runtime_error("could not write RBMID prefix report");
            std::cout << "RBMID prefix report: " << output_path.string()
                      << "\nLyric tracks: " << prefix.lyric_tracks.size()
                      << "\nLyrics: " << prefix.total_lyric_count
                      << "\nDrum-fill tracks: " << prefix.drum_fill_tracks.size()
                      << "\nNext section offset: " << prefix.animations_offset << '\n';
            return 0;
        }
        std::cerr << "Usage: " << argv[0] << " <input.rbmid_pc>\n"
                  << "   or: " << argv[0] << " <input.rbmid_pc> --inspect-prefix <report.json>\n";
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "rb4pc-rbmid-probe: " << error.what() << '\n';
        return 1;
    }
}