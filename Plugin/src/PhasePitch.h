#pragma once
#include <juce_core/juce_core.h>
#include <cmath>

namespace fusion::pitch {
// Live's equal-tempered note names. MIDI 60 = C3, 69 = A3.
constexpr double low=24., high=140., split=35.;
inline double hz(double midi) {return 440.*std::exp2((midi-69.)/12.);}
inline double midi(double frequency) {return 69.+12.*std::log2(frequency/440.);}
inline bool valid(double frequency) {return frequency>=low && frequency<=high;}
inline int adjacent(double frequency,int direction) {
    // At an exact note, skip the current pitch even after float conversion.
    const auto p=midi(frequency);
    return direction>0?int(std::floor(p+.00001))+1:int(std::ceil(p-.00001))-1;
}
inline juce::String display(double frequency) {
    static constexpr const char* names[]{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    const double m=midi(frequency);
    const int n=int(std::floor(m+.50001)), cents=juce::roundToInt((m-n)*100.);
    const int key=(n%12+12)%12;
    auto label=juce::String(names[key])+juce::String((n-key)/12-2);
    if (cents!=0) label+=" "+juce::String(cents>0?"+":"")+juce::String(cents)+"ct";
    return label;
}
inline bool decimal(juce::String s,double& x) {
    if (s.startsWithChar('+')) s=s.substring(1);
    if (!s.containsAnyOf("0123456789") || !s.containsOnly("0123456789.") ||
        s.fromFirstOccurrenceOf(".",false,false).contains(".")) return false;
    x=s.getDoubleValue();
    return std::isfinite(x);
}
// Accept explicit octave, accidentals and optional signed cents, or Hz.
// Keep syntax errors separate from valid pitches outside the working band.
inline bool parse(juce::String raw,double& frequency) {
    auto s=raw.trim().replaceCharacter(0x2212,'-').replaceCharacter(0x266f,'#')
                     .replaceCharacter(0x266d,'b').replaceCharacter(',','.');
    if (s.isEmpty() || s.length()>32) return false;
    const auto letter=juce::CharacterFunctions::toUpperCase(s[0]);
    const int degree=juce::String("CDEFGABH").indexOfChar(letter);
    if (degree<0) {
        if (s.endsWithIgnoreCase("Hz")) s=s.dropLastCharacters(2).trimEnd();
        return decimal(s,frequency);
    }
    static constexpr int steps[]{0,2,4,5,7,9,11,11};
    int semitone=steps[degree];
    s=s.substring(1).trimStart();
    if (s.startsWithChar('#') || s.startsWithIgnoreCase("b")) {
        semitone+=s[0]=='#'?1:-1;
        s=s.substring(1).trimStart();
    }
    const int sign=s.startsWithChar('-')?-1:1;
    if (sign<0 || s.startsWithChar('+')) s=s.substring(1);
    auto digits=s.initialSectionContainingOnly("0123456789");
    if (digits.isEmpty() || digits.length()>2) return false;
    const int octave=sign*digits.getIntValue();
    s=s.substring(digits.length()).trimStart();
    double cents=0.;
    if (s.isNotEmpty()) {
        const bool minus=s.startsWithChar('-');
        if ((!minus && !s.startsWithChar('+')) || !s.endsWithIgnoreCase("ct")) return false;
        s=s.substring(1).dropLastCharacters(2).trim();
        if (s.startsWithChar('+') || !decimal(s,cents) || cents>=100.) return false;
        if (minus) cents=-cents;
    }
    frequency=hz(12*(octave+2)+semitone+.01*cents);
    return true;
}
} // namespace fusion::pitch
