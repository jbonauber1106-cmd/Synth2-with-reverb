#include "Windows_Build/Source/WindowsPresetDice.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

int main() {
    const fs::path folder = fs::temp_directory_path() / "synth2_preset_dice_tests";
    const fs::path file = folder / oxo::windice::kFileName;
    std::error_code ec;
    fs::remove_all(folder, ec);

    const auto defaults = oxo::windice::DefaultKeywords();
    const auto created = oxo::windice::LoadKeywords(file);
    if (created != defaults || !fs::exists(file)) {
        std::cerr << "Missing config file did not create the ten defaults.\n";
        return 1;
    }

    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << "\xEF\xBB\xBF# user keyword list\r\n"
               "\r\n"
               "  Lead  \r\n"
               "pad\r\n"
               "lead\r\n"
               "# ignore me\r\n"
               "  vintage keys \r\n";
        if (!out) {
            std::cerr << "Could not write test config.\n";
            return 1;
        }
    }

    const auto custom = oxo::windice::LoadKeywords(file);
    const std::vector<std::string> expected{"Lead", "pad", "vintage keys"};
    if (custom != expected) {
        std::cerr << "Custom keywords were not trimmed, deduplicated, or read correctly.\n";
        return 1;
    }

    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << "# Empty custom list\n\n";
    }
    if (oxo::windice::LoadKeywords(file) != defaults) {
        std::cerr << "An empty config did not fall back to defaults.\n";
        return 1;
    }

    fs::remove_all(folder, ec);
    std::cout << "Preset dice keyword tests passed.\n";
    return 0;
}
