#include "Windows_Build/Source/WindowsNudge.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <random>
#include <vector>

namespace {
using oxo::winudge::Candidate;

int fail(const char* message) {
    std::cerr << message << '\n';
    return 1;
}

Candidate knob(int id,int current=64) {
    return {id,0,127,current,true,false,false};
}
}

int main() {
    using namespace oxo::s2;
    using namespace oxo::winudge;

    const std::array<int,8> pitchAndTuning{{
        kOsc2Pitch,kOsc2Fine,kOscKeyShift,kBendRange,
        kOscFineTune,kUnisonDetune,kOsc1Detune,kUnisonPitch
    }};
    for(const int id:pitchAndTuning)
        if(!IsProtectedParameter(id))
            return fail("A pitch/tuning parameter was not protected.");

    const std::array<int,7> gainAndLevel{{
        kAmpGain,kDelayDryWet,kChorusLevel,kEqLevel,kEffectLevel,kSubGain,kVolumeParamId
    }};
    for(const int id:gainAndLevel)
        if(!IsProtectedParameter(id))
            return fail("A gain/level/volume parameter was not protected.");

    const std::array<int,4> ampEnvelope{{
        kAmpAttack,kAmpDecay,kAmpSustain,kAmpRelease
    }};
    for(const int id:ampEnvelope)
        if(!IsAmpEnvelopeParameter(id))
            return fail("An Amp ADSR parameter was not excluded.");

    std::mt19937 random(0x51A7u);
    std::vector<Candidate> pool{
        knob(kOscMix),knob(kOscPulseWidth),knob(kModEnvAmount),
        knob(kModEnvAttack),knob(kModEnvDecay),knob(kLfo1Speed)
    };
    const auto changes=CreateChanges(pool,random);
    if(changes.size()!=2)
        return fail("Nudge All did not select approximately one third of six knobs.");
    for(const auto& change:changes) {
        const int delta=std::abs(change.after-change.before);
        if(delta<12 || delta>31)
            return fail("A normal nudge was outside the 10-25% range.");
        if(change.after<0 || change.after>127 || change.after==change.before)
            return fail("A nudge produced an invalid or unchanged value.");
    }

    std::mt19937 cutoffRandom(0xC070FFu);
    const auto cutoff=CreateChanges({knob(kFilterFreq)},cutoffRandom);
    if(cutoff.size()!=1 ||
       std::abs(cutoff[0].after-cutoff[0].before)>12)
        return fail("Filter cutoff exceeded its 10% nudge cap.");

    auto locked=knob(kOscPulseWidth);
    locked.locked=true;
    auto discrete=knob(kOsc1Shape);
    discrete.isKnob=false;
    auto arp=knob(kArpGate);
    arp.inArpeggiator=true;
    std::vector<Candidate> mixed{
        knob(kOscMix),locked,discrete,arp,knob(kAmpAttack),
        knob(kOsc2Pitch),knob(kEffectLevel)
    };
    std::mt19937 exclusionsRandom(0xE1C1u);
    const auto onlySafe=CreateChanges(mixed,exclusionsRandom);
    if(onlySafe.size()!=1 || onlySafe[0].id!=kOscMix)
        return fail("Nudge All included a locked/discrete/arp/envelope/protected knob.");

    auto atMaximum=knob(kLfo2Depth,127);
    std::mt19937 edgeRandom(0xED6Eu);
    const auto edge=CreateChanges({atMaximum},edgeRandom);
    if(edge.size()!=1 || edge[0].after>=127 || edge[0].after<0)
        return fail("A boundary nudge did not move safely back into range.");

    std::cout << "Nudge All tests passed.\n";
    return 0;
}
