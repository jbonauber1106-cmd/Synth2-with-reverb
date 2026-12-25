#include "EngineCore/Effects.hpp"
#include "EngineCore/ParamFormat.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

using namespace oxo::s2;

namespace {
bool Check(bool condition, const char *message) {
    if (!condition) std::fprintf(stderr, "[FAIL] %s\n", message);
    return condition;
}

PatchValues ReverbPatch(int room, int damping, int mix) {
    PatchValues p = DefaultValues();
    p[kEffectType] = 10;
    p[kEffectCtrl1] = room;
    p[kEffectCtrl2] = damping;
    p[kEffectLevel] = mix;
    return p;
}

bool TestLabels() {
    return Check(Info(kEffectType).max == 10, "effect type range includes RVB") &&
           Check(FormatParam(kEffectType, 10) == "RVB", "effect type displays RVB") &&
           Check(std::string(DisplayName(kEffectCtrl1, 10)) == "room size", "room size label") &&
           Check(std::string(DisplayName(kEffectCtrl2, 10)) == "damping", "damping label") &&
           Check(std::string(DisplayName(kEffectLevel, 10)) == "mix", "mix label") &&
           Check(FormatParam(kEffectLevel, 100, false, 10) == "100", "RVB mix is not phaser feedback");
}

bool TestMixZeroIsTransparent() {
    EffectUnit effect;
    effect.Prepare(48000);
    effect.Reset();
    const PatchValues p = ReverbPatch(64, 64, 0);
    std::array<float, 128> left{}, right{}, originalLeft{}, originalRight{};
    for (int i = 0; i < 128; ++i) {
        left[i] = originalLeft[i] = 0.5f * std::sin(0.1f * float(i));
        right[i] = originalRight[i] = 0.25f * std::cos(0.07f * float(i));
    }
    effect.Process(left.data(), right.data(), int(left.size()), p);
    for (size_t i = 0; i < left.size(); ++i)
        if (left[i] != originalLeft[i] || right[i] != originalRight[i])
            return Check(false, "mix at zero leaves dry signal untouched");
    return true;
}

bool TestTailIsFiniteStereoAndDecays() {
    bool ok = true;
    for (const double sampleRate : {44100.0, 96000.0}) {
        EffectUnit effect;
        effect.Prepare(sampleRate);
        effect.Reset();
        const PatchValues p = ReverbPatch(64, 64, 127);
        double early = 0.0, late = 0.0, stereoDifference = 0.0;
        const int blocks = int(sampleRate * 4.0 / 256.0);
        for (int block = 0; block < blocks; ++block) {
            std::array<float, 256> left{}, right{};
            if (block == 0) left[0] = right[0] = 1.0f;
            effect.Process(left.data(), right.data(), 256, p);
            for (int i = 0; i < 256; ++i) {
                ok &= Check(std::isfinite(left[i]) && std::isfinite(right[i]),
                            "reverb output remains finite");
                const double level = std::fabs(left[i]) + std::fabs(right[i]);
                if (block > 2 && block < 40) early += level;
                if (block > blocks - 40) late += level;
                stereoDifference += std::fabs(left[i] - right[i]);
            }
        }
        ok &= Check(early > 0.0 && late < early * 0.2,
                    "impulse response decays over time");
        ok &= Check(stereoDifference > 0.0, "reverb has stereo spread");
    }
    return ok;
}

bool TestKnobExtremesStayStable() {
    bool ok = true;
    for (const double sampleRate : {44100.0, 48000.0, 96000.0, 192000.0}) {
        for (int room : {0, 64, 127}) {
            for (int damping : {0, 64, 127}) {
                EffectUnit effect;
                effect.Prepare(sampleRate);
                effect.Reset();
                const PatchValues p = ReverbPatch(room, damping, 127);
                std::array<float, 256> left{}, right{};
                left[0] = right[0] = 1.0f;
                for (int block = 0; block < 80; ++block) {
                    effect.Process(left.data(), right.data(), 256, p);
                    for (int i = 0; i < 256; ++i)
                        ok &= Check(std::isfinite(left[i]) && std::isfinite(right[i]),
                                    "all room/damping settings remain finite");
                    left.fill(0.0f);
                    right.fill(0.0f);
                }
            }
        }
    }
    return ok;
}
} // namespace

int main() {
    bool ok = true;
    ok &= TestLabels();
    ok &= TestMixZeroIsTransparent();
    ok &= TestTailIsFiniteStereoAndDecays();
    ok &= TestKnobExtremesStayStable();
    if (ok) std::puts("[PASS] RVB reverb DSP tests");
    return ok ? 0 : 1;
}
