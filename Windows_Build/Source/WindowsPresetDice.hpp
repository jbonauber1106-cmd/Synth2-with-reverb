#pragma once

// User-editable keyword list for the preset dice buttons.
// One UTF-8 keyword per line; blank lines and lines beginning with # are ignored.
// The file is created with ten useful defaults the first time it is needed.

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <unordered_set>
#include <vector>

namespace oxo::windice {
inline constexpr const char* kFileName = "preset_dice_keywords.txt";
inline constexpr std::size_t kMaxKeywords = 64;

inline std::vector<std::string> DefaultKeywords() {
    return {
        "lead",
        "percussion",
        "keys",
        "pad",
        "bass",
        "kick",
        "snare",
        "pluck",
        "arp",
        "fx"
    };
}

namespace detail {
inline void Trim(std::string& value) {
    const auto first = std::find_if_not(value.begin(), value.end(),
        [](unsigned char ch) { return std::isspace(ch) != 0; });
    const auto last = std::find_if_not(value.rbegin(), value.rend(),
        [](unsigned char ch) { return std::isspace(ch) != 0; }).base();
    if (first >= last) {
        value.clear();
        return;
    }
    value = std::string(first, last);
}

inline std::string DuplicateKey(const std::string& value) {
    std::string key = value;
    std::transform(key.begin(), key.end(), key.begin(),
        [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return key;
}

inline bool WriteDefaults(const std::filesystem::path& path) {
    if (path.empty()) return false;
    std::error_code ec;
    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) return false;
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file << "# Synth2+ preset dice keywords v1\n"
            "# One keyword per line. Edit these words to match your preset names.\n";
    for (const auto& keyword : DefaultKeywords()) file << keyword << '\n';
    file.flush();
    return bool(file);
}
} // namespace detail

inline std::vector<std::string> ParseKeywords(std::istream& file) {
    std::vector<std::string> keywords;
    std::unordered_set<std::string> seen;
    std::string line;
    while (keywords.size() < kMaxKeywords && std::getline(file, line)) {
        if (keywords.empty() && line.size() >= 3 &&
            static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF)
            line.erase(0, 3);
        detail::Trim(line);
        if (line.empty() || line.front() == '#') continue;
        const auto key = detail::DuplicateKey(line);
        if (seen.insert(key).second) keywords.push_back(line);
    }
    return keywords;
}

inline std::vector<std::string> LoadKeywords(const std::filesystem::path& path) {
    if (path.empty()) return DefaultKeywords();

    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);
    if (ec) return DefaultKeywords();
    if (!exists) {
        detail::WriteDefaults(path);
        return DefaultKeywords();
    }

    std::ifstream file(path, std::ios::binary);
    if (!file) return DefaultKeywords();

    auto keywords = ParseKeywords(file);
    return keywords.empty() ? DefaultKeywords() : keywords;
}
} // namespace oxo::windice
