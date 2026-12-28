#pragma once

#include "EngineCore/Params.hpp"

#include <algorithm>
#include <cstdint>
#include <random>
#include <vector>

namespace oxo::winudge {

struct Candidate {
    int id = -1;
    int minimum = 0;
    int maximum = 127;
    int current = 0;
    bool isKnob = true;
    bool locked = false;
    bool inArpeggiator = false;
};

struct Change {
    int id = -1;
    int before = 0;
    int after = 0;
};

inline bool IsAmpEnvelopeParameter(int id) {
    return id==s2::kAmpAttack || id==s2::kAmpDecay ||
           id==s2::kAmpSustain || id==s2::kAmpRelease;
}

inline bool IsProtectedParameter(int id) {
    // Pitch, tuning and transposition are deliberately left untouched.
    switch(id) {
    case s2::kOsc2Pitch:
    case s2::kOsc2Fine:
    case s2::kOscKeyShift:
    case s2::kBendRange:
    case s2::kOscFineTune:
    case s2::kUnisonDetune:
    case s2::kOsc1Detune:
    case s2::kUnisonPitch:
    // Never change output/gain/level controls during a sound-design nudge.
    case s2::kAmpGain:
    case s2::kDelayDryWet:
    case s2::kChorusLevel:
    case s2::kEqLevel:
    case s2::kEffectLevel:
    case s2::kSubGain:
    case s2::kVolumeParamId:
        return true;
    default:
        return false;
    }
}

template <typename RandomEngine>
std::vector<Change> CreateChanges(const std::vector<Candidate>& source,
                                  RandomEngine& random) {
    std::vector<Candidate> eligible;
    eligible.reserve(source.size());
    for(const auto& candidate:source) {
        if(!candidate.isKnob || candidate.locked || candidate.inArpeggiator ||
           IsAmpEnvelopeParameter(candidate.id) ||
           IsProtectedParameter(candidate.id) ||
           candidate.minimum>=candidate.maximum ||
           candidate.current<candidate.minimum ||
           candidate.current>candidate.maximum)
            continue;
        eligible.push_back(candidate);
    }
    if(eligible.empty()) return {};

    // Pick roughly one third of the eligible knobs, without replacement.
    std::shuffle(eligible.begin(),eligible.end(),random);
    const std::size_t count=std::max<std::size_t>(1,eligible.size()/3);
    std::vector<Change> changes;
    changes.reserve(count);

    for(std::size_t i=0;i<count;++i) {
        const auto& candidate=eligible[i];
        const bool filterCutoff=candidate.id==s2::kFilterFreq;
        std::uniform_int_distribution<int> percent(
            filterCutoff ? 5 : 10, filterCutoff ? 10 : 25);
        std::uniform_int_distribution<int> direction(0,1);

        const int amountPercent=percent(random);
        const int span=candidate.maximum-candidate.minimum;
        const int amount=std::max(1,int((std::int64_t(span)*amountPercent)/100));
        int sign=direction(random)==0 ? -1 : 1;

        // If the chosen direction would cross a boundary, reverse it instead.
        if(sign>0 && candidate.current+amount>candidate.maximum) sign=-1;
        else if(sign<0 && candidate.current-amount<candidate.minimum) sign=1;

        const int next=candidate.current+sign*amount;
        if(next!=candidate.current &&
           next>=candidate.minimum && next<=candidate.maximum)
            changes.push_back({candidate.id,candidate.current,next});
    }
    return changes;
}

} // namespace oxo::winudge
