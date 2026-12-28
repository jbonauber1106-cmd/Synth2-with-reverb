#include "Windows_Build/Source/WindowsEffectConfigSlots.hpp"

#include <chrono>
#include <cstdio>
#include <iterator>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {
bool Check(bool ok, const char* message) {
    if (!ok) std::cerr << "[FAIL] " << message << '\n';
    return ok;
}
}

int main() {
    const fs::path root = fs::temp_directory_path() /
        ("oxo_effect_config_test_" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const fs::path file = root / oxo::wineffectslots::kFileName;
    const std::vector<int> effectIds{77, 78, 79, 80, 81};
    const std::vector<int> delayIds{35, 36, 37, 65, 82, 83, 98};
    const std::vector<int> effectA{1, 10, 24, 88, 96};
    const std::vector<int> effectB{0, 3, 72, 40, 12};
    const std::vector<int> delayA{12, 91, 25, 1, 2, 65, 44};
    const std::vector<int> eqPanIds{61, 62, 63, 60, 90};
    const std::vector<int> eqWarm{72, 38, 64, 91, 54};
    const std::vector<int> eqBright{24, 88, 42, 110, 64};
    std::error_code ec;
    if (!Check(oxo::wineffectslots::kSlotCount == 5, "each section exposes exactly five slots"))
        return 1;
    auto fail = [&](const char* message) {
        fs::remove_all(root, ec);
        return Check(false, message) ? 0 : 1;
    };

    if (!Check(oxo::wineffectslots::SaveSlot(file, "FX", 1, effectIds, effectA, L"Warm"),
               "save first effect slot")) return fail("save first effect slot");
    if (!Check(oxo::wineffectslots::HasSlot(file, "FX", 1, effectIds),
               "saved slot is reported as occupied")) return fail("occupied slot detection");

    std::vector<int> loaded;
    std::wstring loadedName;
    if (!Check(oxo::wineffectslots::ReadSlot(file, "FX", 1, effectIds, loaded, &loadedName) &&
               loaded == effectA && loadedName == L"Warm",
               "named effect slot round-trip")) return fail("named effect slot round-trip");
    if (!Check(oxo::wineffectslots::SaveSlot(file, "FX", 5, effectIds, effectA),
               "save the fifth and final slot")) return fail("save slot five");
    if (!Check(oxo::wineffectslots::ReadSlot(file, "FX", 5, effectIds, loaded) && loaded == effectA,
               "fifth slot round-trip")) return fail("fifth slot round-trip");
    if (!Check(oxo::wineffectslots::SaveSlot(file, "FX", 2, effectIds, effectB),
               "save a second slot")) return fail("save a second slot");
    if (!Check(oxo::wineffectslots::SaveSlot(file, "TD", 1, delayIds, delayA),
               "save a different section")) return fail("save a different section");

    if (!Check(oxo::wineffectslots::SaveSlot(file, "EQ", 3, eqPanIds, eqWarm, L"Warm"),
               "save named EQ/Pan section")) return fail("save named EQ/Pan section");
    if (!Check(oxo::wineffectslots::ReadSlot(file, "EQ", 3, eqPanIds, loaded, &loadedName) &&
               loaded == eqWarm && loadedName == L"Warm",
               "EQ/Pan slot round-trip")) return fail("EQ/Pan slot round-trip");
    if (!Check(oxo::wineffectslots::SaveSlot(file, "EQ", 3, eqPanIds, eqBright, L"Bright"),
               "rename an EQ/Pan slot")) return fail("rename EQ/Pan slot");
    if (!Check(oxo::wineffectslots::ReadSlot(file, "EQ", 3, eqPanIds, loaded, &loadedName) &&
               loaded == eqBright && loadedName == L"Bright",
               "overwritten EQ/Pan name and values")) return fail("overwritten EQ/Pan name and values");

    if (!Check(oxo::wineffectslots::SaveSlot(file, "EQ", 4, eqPanIds, eqWarm, L""),
               "blank name falls back to the slot number")) return fail("blank name fallback save");
    if (!Check(oxo::wineffectslots::ReadSlot(file, "EQ", 4, eqPanIds, loaded, &loadedName) &&
               loadedName == L"Slot 4" && loaded == eqWarm,
               "blank name is stored as Slot 4")) return fail("blank name fallback read");

    if (!Check(oxo::wineffectslots::SaveSlot(file, "FX", 1, effectIds, effectB),
               "overwrite an existing slot")) return fail("overwrite an existing slot");
    if (!Check(oxo::wineffectslots::ReadSlot(file, "FX", 1, effectIds, loaded) && loaded == effectB,
               "overwritten values are returned")) return fail("overwritten values are returned");
    if (!Check(oxo::wineffectslots::ReadSlot(file, "FX", 2, effectIds, loaded) && loaded == effectB,
               "other slots survive an overwrite")) return fail("other slots survive an overwrite");
    if (!Check(oxo::wineffectslots::ReadSlot(file, "TD", 1, delayIds, loaded) && loaded == delayA,
               "other sections survive an overwrite")) return fail("other sections survive an overwrite");
    if (!Check(!oxo::wineffectslots::HasSlot(file, "CH", 1, effectIds),
               "empty section stays empty")) return fail("empty section stays empty");

    const fs::path legacy = root / "legacy.txt";
    {
        std::ofstream out(legacy, std::ios::binary);
        out << "# Synth2+ effect configurations v1" << '\n'
            << "FX 4 77=1 78=2 79=3 80=4 81=5" << '\n';
    }
    if (!Check(oxo::wineffectslots::ReadSlot(legacy, "FX", 4, effectIds, loaded, &loadedName) &&
               loadedName == L"Slot 4" && loaded == std::vector<int>({1,2,3,4,5}),
               "legacy unnamed slot remains readable as Slot 4"))
        return fail("legacy slot read compatibility");
    if (!Check(oxo::wineffectslots::SaveSlot(legacy, "EQ", 1, eqPanIds, eqWarm, L"Warm"),
               "saving a legacy file upgrades it")) return fail("legacy file migration");
    if (!Check(oxo::wineffectslots::ReadSlot(legacy, "FX", 4, effectIds, loaded, &loadedName) &&
               loadedName == L"Slot 4" && loaded == std::vector<int>({1,2,3,4,5}),
               "legacy values survive v2 migration")) return fail("legacy migration preservation");

    const fs::path unknown = root / "unknown.txt";
    { std::ofstream out(unknown, std::ios::binary); out << "future format\nkeep me\n"; }
    if (!Check(!oxo::wineffectslots::SaveSlot(unknown, "FX", 1, effectIds, effectA),
               "unknown format is not overwritten")) return fail("unknown format is not overwritten");
    std::string unchanged;
    { std::ifstream in(unknown, std::ios::binary); unchanged.assign(std::istreambuf_iterator<char>(in), {}); }
    if (!Check(unchanged == "future format\nkeep me\n",
               "unknown file remains byte-for-byte intact")) return fail("unknown file remains intact");

    fs::remove_all(root, ec);
    if (ec) return Check(false, "temporary test data cleaned up") ? 0 : 1;
    std::puts("[PASS] named section configuration slot tests");
    return 0;
}
