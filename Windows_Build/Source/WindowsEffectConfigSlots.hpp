#pragma once

// Five unnamed, user-level snapshots for each supported effect section.
// Stored outside patch/session state so the slots are shared by patches and
// plugin instances. The line format is intentionally plain text and versioned.
//
//   # Synth2+ effect configurations v1
//   FX 1 77=1 78=10 79=64 80=40 81=90
//
// Parameter IDs are written alongside values so future versions can safely
// add/reorder a section without silently applying the wrong control values.

#include <windows.h>

#include <atomic>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace oxo::wineffectslots {
inline constexpr int kSlotCount = 5;
inline constexpr const char* kFileName = "effect_config_slots.txt";
inline constexpr std::string_view kHeader = "# Synth2+ effect configurations v1";

namespace detail {
inline void TrimCarriageReturn(std::string& line) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
}

inline bool ParseInt(std::string_view text, int& value) {
    if (text.empty()) return false;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

inline bool ParseIdentity(const std::string& line, std::string& section, int& slot) {
    std::istringstream input(line);
    return bool(input >> section >> slot);
}

inline bool ReadRecord(const std::string& line, std::string& section, int& slot,
                       std::map<int, int>& values) {
    std::istringstream input(line);
    if (!(input >> section >> slot)) return false;
    std::string pair;
    while (input >> pair) {
        const size_t equals = pair.find('=');
        if (equals == std::string::npos) return false;
        int id = 0, value = 0;
        if (!ParseInt(std::string_view(pair).substr(0, equals), id) ||
            !ParseInt(std::string_view(pair).substr(equals + 1), value) ||
            !values.emplace(id, value).second)
            return false;
    }
    return !values.empty();
}

class SaveMutex {
public:
    SaveMutex() : handle_(CreateMutexW(nullptr, FALSE, L"Local\\OxoSynth2_EffectConfigSlots_v1")) {
        if (!handle_) return;
        const DWORD result = WaitForSingleObject(handle_, 5000);
        acquired_ = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
        if (!acquired_) {
            CloseHandle(handle_);
            handle_ = nullptr;
        }
    }
    ~SaveMutex() {
        if (handle_) {
            if (acquired_) ReleaseMutex(handle_);
            CloseHandle(handle_);
        }
    }
    explicit operator bool() const { return acquired_; }

private:
    HANDLE handle_ = nullptr;
    bool acquired_ = false;
};

inline bool IdentityMatches(const std::string& line, std::string_view wantedSection, int wantedSlot) {
    std::string section;
    int slot = 0;
    return ParseIdentity(line, section, slot) && section == wantedSection && slot == wantedSlot;
}
} // namespace detail

inline bool ReadSlot(const std::filesystem::path& path, std::string_view section, int slot,
                     const std::vector<int>& parameterIds, std::vector<int>& output) {
    output.clear();
    if (slot < 1 || slot > kSlotCount || section.empty() || parameterIds.empty()) return false;

    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::string header;
    if (!std::getline(file, header)) return false;
    detail::TrimCarriageReturn(header);
    if (header != kHeader) return false;

    bool found = false;
    std::vector<int> values;
    std::string line;
    while (std::getline(file, line)) {
        detail::TrimCarriageReturn(line);
        std::string rowSection;
        int rowSlot = 0;
        std::map<int, int> parsed;
        if (!detail::ReadRecord(line, rowSection, rowSlot, parsed) ||
            rowSection != section || rowSlot != slot)
            continue;
        if (found) return false; // duplicate records are ambiguous; never guess
        values.reserve(parameterIds.size());
        for (const int id : parameterIds) {
            const auto it = parsed.find(id);
            if (it == parsed.end()) return false;
            values.push_back(it->second);
        }
        found = true;
    }
    if (!found || file.bad()) return false;
    output = std::move(values);
    return true;
}

inline bool HasSlot(const std::filesystem::path& path, std::string_view section, int slot,
                    const std::vector<int>& parameterIds) {
    std::vector<int> ignored;
    return ReadSlot(path, section, slot, parameterIds, ignored);
}

inline bool SaveSlot(const std::filesystem::path& path, std::string_view section, int slot,
                     const std::vector<int>& parameterIds, const std::vector<int>& values) {
    if (slot < 1 || slot > kSlotCount || section.empty() || parameterIds.empty() ||
        parameterIds.size() != values.size())
        return false;

    detail::SaveMutex mutex;
    if (!mutex) return false;

    std::vector<std::string> retained;
    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);
    if (ec) return false;
    if (exists) {
        std::ifstream existing(path, std::ios::binary);
        if (!existing) return false; // unreadable files are never replaced
        std::string header;
        if (!std::getline(existing, header)) return false;
        detail::TrimCarriageReturn(header);
        if (header != kHeader) return false; // preserve unknown/future formats
        std::string line;
        while (std::getline(existing, line)) {
            detail::TrimCarriageReturn(line);
            if (!detail::IdentityMatches(line, section, slot))
                retained.push_back(std::move(line));
        }
        if (existing.bad()) return false;
    }

    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) return false;
    }

    static std::atomic<unsigned long long> sequence{0};
    const auto suffix = std::to_wstring(GetCurrentProcessId()) + L"." +
                        std::to_wstring(GetTickCount64()) + L"." +
                        std::to_wstring(++sequence);
    std::filesystem::path temporary = path;
    temporary += L".tmp." + suffix;
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        if (!file) return false;
        file << kHeader << '\n';
        for (const auto& line : retained) file << line << '\n';
        file << section << ' ' << slot;
        for (size_t i = 0; i < parameterIds.size(); ++i)
            file << ' ' << parameterIds[i] << '=' << values[i];
        file << '\n';
        file.flush();
        if (!file) {
            file.close();
            std::filesystem::remove(temporary, ec);
            return false;
        }
    }

    if (!MoveFileExW(temporary.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::filesystem::remove(temporary, ec);
        return false;
    }
    return true;
}
} // namespace oxo::wineffectslots
