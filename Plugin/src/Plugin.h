#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Overlap.h"
#include "Scope.h"
#include "SpaceMeter.h"
#include "DuckDrawing.h"
#include "Alignment.h"

namespace fusion {
enum Param : int {
    Fusion, Depth, Threshold, Attack, Offset, Trigger, Bypass,
    PhaseMode, Angle, Centre, Width, PhaseMix, SpaceOn, SpaceMix, Low, High, Release,
    Knot, Align=Knot+int(dna.size()), PhaseLock, PhaseHold,
    DuckRate, DuckMs, PhaseTiming, PhaseWindow, PhaseSync, PhaseMs, FreeStart, FreeEnd, SpaceTiming, GuardStrategy, CentreTrim, WidthUnit, PhaseRadius, Count
};
class Plugin final : public juce::AudioProcessor {
public:
    Plugin();
    const juce::String getName() const override { return "OCULUS Fusion"; }
    bool acceptsMidi() const override {return true;}
    bool producesMidi() const override {return false;}
    bool isMidiEffect() const override {return false;}
    double getTailLengthSeconds() const override {return 0;}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void prepareToPlay(double,int) override;
    void releaseResources() override {reset();}
    void reset() override;
private:
    void resetSignal(bool keepHistory);
public:
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    bool hasEditor() const override {return true;}
    juce::AudioProcessorEditor* createEditor() override;
    int getNumPrograms() override {return 1;}
    int getCurrentProgram() override {return 0;}
    void setCurrentProgram(int) override;
    const juce::String getProgramName(int) override {return "Init";}
    void changeProgramName(int,const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*,int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override {return controls[Bypass];}
    std::array<juce::RangedAudioParameter*, Count> controls{};
    float value(int id) const noexcept {
        auto* p=controls[id];
        return p->convertFrom0to1(p->getValue());
    }
    // Keep the 0.16.2 Centre lane and its full transfer function intact.
    // The editor only needs the additive extension below 35 Hz.
    float centreHz() const noexcept {return value(Centre)+value(CentreTrim);}
    PhaseBand phaseBand() const noexcept {
        return PhaseBand::make(centreHz(),value(Width),value(WidthUnit)>.5f?value(PhaseRadius):0.);
    }
    ClockPlan plan(double bpm,double bar,double offset) const noexcept;
    ClockPlan preview() const noexcept {
        return plan(scope.tempo.load(),scope.bar.load(),displayedOffset());
    }
    Curve curve() const noexcept;
    Drawing drawing() const noexcept;
    void changeDrawing(const Drawing&,bool notify=true);
    std::atomic<uint32_t> drawingRevision{0};
    Scope scope;
    SpaceMeter meter;
    Alignment alignment;
    PhaseMemory memory;
    double displayedOffset() const noexcept {return displayedOffset(value(Offset));}
    double displayedOffset(double manual) const noexcept {
        const auto d=(restorePending.load()?alignment.pending:alignment.display).snapshot();
        const double learned=d.valid && d.mode==juce::roundToInt(value(Align))?.001*d.offset:0.;
        return std::clamp(manual+learned,-12.,12.);
    }
private:
    struct Ramp {
        double now=0, target=0, step=0;
        int left=0;
        void aim(double v,int n) noexcept {
            if (n==0) {now=target=v; left=0;}
            else if (target!=v) {target=v; step=(target-now)/n; left=n;}
        }
        double next() noexcept {
            if (left>0) { now+=step; if (--left==0) now=target; }
            return now;
        }
    };
    void render(juce::AudioBuffer<float>&,juce::MidiBuffer&,bool);
    double rate=44100;
    Detector detector;
    Guard guard;
    ClockPlan clockPlan, previousPlan;
    Overlap overlap, previous;
    // A hit may interrupt a phase rotation. Continue the old filters for
    // at most 3 ms, fading the difference signal into the uncoloured path.
    int previousAge=0, fading=-1;
    Ramp amount, depth, wet;
    Curve shape=dna;
    mutable juce::SpinLock drawLock;
    Drawing edited{},latched{}; // Same two unity endpoints as the empty shape in the editor.
    DrawnContour envelope;
    int age=-1, lastTrigger=-1;
    bool ducking=false;
    double initial=1, lastGain=1;
    bool started=false, wasPlaying=false, haveTime=false;
    juce::int64 nextSample=0, rendered=0;
    std::atomic<bool> restorePending {false};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Plugin)
};
} // namespace fusion
