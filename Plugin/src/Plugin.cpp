#include "Plugin.h"
#include "CurveStore.h"
#include <bit>

namespace fusion {
using namespace juce;
Plugin::Plugin() : AudioProcessor(BusesProperties()
        .withInput("Bass",AudioChannelSet::stereo(),true)
        .withInput("Sidechain",AudioChannelSet::stereo(),false)
        .withOutput("Bass",AudioChannelSet::stereo(),true)) {
    auto number = [this](int i, String id, String label, float lo, float hi, float def,
                         String suffix, int digits=1) {
        auto attrs=AudioParameterFloatAttributes()
            .withStringFromValueFunction([suffix,digits](float x,int){return String(x,digits)+suffix;})
            .withValueFromStringFunction([lo,hi,def](const String& s) {
                auto x=s.trimStart().replaceCharacter(',','.').getFloatValue();
                return std::isfinite(x) ? std::clamp(x,lo,hi) : def;
            });
        controls[i]=new AudioParameterFloat(ParameterID{id,1},label,
            NormalisableRange<float>(lo,hi),def,attrs);
    };
    number(Fusion,"fusion","Fusion",0,100,100," %");
    number(Depth,"depth","Duck Depth",0,100,100," %");
    number(Threshold,"threshold","Key Threshold",-60,-3,-30," dB");
    number(Attack,"attack","Duck Fade",.2f,10,2," ms",2);
    number(Offset,"offset","B1 Offset",-12,12,0," ms",2);
    controls[Trigger]=new AudioParameterChoice(ParameterID{"trigger",1},"Trigger",
                                               StringArray{"Audio","MIDI","Host 1/4"},0);
    controls[Bypass]=new AudioParameterBool(ParameterID{"bypass",1},"Bypass",false);
    controls[PhaseMode]=new AudioParameterChoice(ParameterID{"phase",1},"Phase",
                                                 StringArray{"Off","Manual","Guard"},0);
    number(Angle,"angle","Phase Angle",-180,180,0," deg");
    number(Centre,"centre","Phase Centre",35,140,60," Hz");
    number(Width,"width","Phase Width",20,130,46," Hz");
    number(PhaseMix,"phaseMix","Phase Mix",0,100,60," %");
    controls[SpaceOn]=new AudioParameterBool(ParameterID{"space",1},"Space",false);
    number(SpaceMix,"spaceMix","Space Amount",0,100,25," %");
    number(Low,"low","Space Low",20,75,32," Hz");
    number(High,"high","Space High",85,260,130," Hz");
    number(Release,"release","Space Release",1,100,12," ms");
    for (size_t i=0;i<dna.size();++i)
        number(Knot+int(i),"k"+String(int(times[i])),"B1 "+String(int(times[i]))+" ms",
               0,100,float(100*dna[i])," %",2);
    controls[Align]=new AudioParameterChoice(ParameterID{"align",1},"B1 Timing",
                                             StringArray{"Fixed","Learn and Lock","Adaptive"},0);
    controls[PhaseLock]=new AudioParameterBool(ParameterID{"phaseLock",1},"Phase Learn and Lock",false);
    controls[PhaseHold]=new AudioParameterBool(ParameterID{"phaseHold",1},"Phase Sustain",false);
    auto choice=[this](int i,String id,String name,StringArray names,int def=0){
        controls[i]=new AudioParameterChoice(ParameterID{id,1},name,names,def);
    };
    choice(DuckRate,"duckRate","Duck Rate",{"1/16","1/8","1/4","1/2","1 Bar","Free"},2);
    number(DuckMs,"duckMs","Duck Free",10,8000,290," ms",2);
    choice(PhaseTiming,"phaseTiming","Phase Timing",{"1/16 Roll","1/8 Offbeat","Free"});
    choice(PhaseWindow,"phaseWindow","Phase Window",{"Auto","Sync","ms"});
    choice(PhaseSync,"phaseSync","Phase Division",{"1/64","1/32","1/16","1/8","1/4"},1);
    number(PhaseMs,"phaseMs","Phase Length",1,2000,45," ms",2);
    number(FreeStart,"phaseStart","Phase Start",0,1999,0," ms",2);
    number(FreeEnd,"phaseEnd","Phase End",1,2000,112," ms",2);
    choice(SpaceTiming,"spaceTiming","Space Timing",{"1/16","1/8","Key"});
    choice(GuardStrategy,"guardStrategy","Guard Strategy",{"FAST","SUB","MEMORY"});
    number(CentreTrim,"centreTrim","Phase Centre Trim",-11,0,0," Hz",3);
    choice(WidthUnit,"phaseWidthUnit","Phase Width Unit",{"Hz","HT"});
    const auto semitones=AudioParameterFloatAttributes()
        .withStringFromValueFunction([](float n,int) {return String(n,1)+" HT";})
        .withValueFromStringFunction([](const String& s) {
            return s.removeCharacters(String(u8"± ")).replaceCharacter(',','.').getFloatValue();
        });
    controls[PhaseRadius]=new AudioParameterFloat(ParameterID{"phaseRadius",1},"Phase Radius",
        NormalisableRange<float>(.5f,24.f,.5f),3.f,semitones);
    for (auto* p:controls) addParameter(p);
    ui::StartupPreset::applyToNewInstance(*this);
}
bool Plugin::isBusesLayoutSupported(const BusesLayout& layout) const {
    auto main=layout.getMainInputChannelSet();
    if (layout.inputBuses.size()!=2 || layout.outputBuses.size()!=1 ||
        main!=layout.getMainOutputChannelSet() ||
        (main!=AudioChannelSet::mono() && main!=AudioChannelSet::stereo())) return false;
    auto key=layout.inputBuses[1];
    return key.isDisabled() || key==AudioChannelSet::mono() || key==AudioChannelSet::stereo();
}
Curve Plugin::curve() const noexcept {
    Curve c;
    for (size_t i=0;i<c.size();++i) c[i]=value(Knot+int(i))*.01;
    return c;
}
Drawing Plugin::drawing() const noexcept {
    const SpinLock::ScopedLockType guardLock(drawLock);
    return edited;
}
void Plugin::changeDrawing(const Drawing& next,bool notify) {
    if (!next.valid()) return;
    {
        const SpinLock::ScopedLockType guardLock(drawLock);
        if (edited==next) return;
        edited=next;
        drawingRevision.fetch_add(1,std::memory_order_relaxed);
    }
    if (notify) updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
}
ClockPlan Plugin::plan(double bpm,double bar,double offset) const noexcept {
    ClockPlan p;
    p.bpm=bpm;p.bar=bar;p.q=15000./bpm;
    const auto q=p.q;
    const auto hundredths=[this](int id){return .01*std::round(double(value(id))*100.);};
    p.phase=roundToInt(value(PhaseMode));
    p.timing=roundToInt(value(PhaseTiming));
    p.window=roundToInt(value(PhaseWindow));
    p.sustain=p.phase==2 && value(PhaseHold)>.5 && value(PhaseMix)>0;
    if (p.timing==2) {
        p.start=std::clamp(hundredths(FreeStart),0.,1999.);
        p.end=std::clamp(hundredths(FreeEnd),p.start+1.,2000.);
    } else {
        const double interval=p.timing==0?q:2*q;
        p.start=p.timing==0 ? q+offset : interval;
        const double divisions[]{.25,.5,1,2,4};
        const double duration=p.window==1 ? q*divisions[roundToInt(value(PhaseSync))] :
            p.window==2 ? hundredths(PhaseMs) : p.timing==0 ? 60. : 120.;
        p.end=std::min(p.start+duration,2*interval-.6);
    }

    p.setDuckTiming(roundToInt(value(DuckRate)),hundredths(DuckMs),offset,value(Attack));
    p.spaceMode=roundToInt(value(SpaceTiming));
    const auto original=Timing::make(bpm,offset,value(Attack));
    p.spaceStart=p.spaceMode==0?original.b1:p.spaceMode==1?2*q:0.;
    p.spaceScale=p.spaceMode==0?original.scale:1.;
    p.spaceDuration=p.spaceMode==0?56.:4*q-p.spaceStart-.6;
    p.stamp=1469598103934665603ull;
    for (auto* c:controls)
        p.stamp=(p.stamp^std::bit_cast<uint32_t>(c->getValue()))*1099511628211ull;
    p.stamp^=drawingRevision.load(std::memory_order_relaxed);
    return p;
}
void Plugin::prepareToPlay(double hz,int) {
    rate=hz;
    reset();
}
void Plugin::reset() {resetSignal(false);}
void Plugin::resetSignal(bool keepHistory) {
    age=-1;ducking=false;
    fading=-1;
    lastGain=initial=1;
    lastTrigger=-1;
    detector={};
    overlap={};
    guard={};rendered=0;
    started=wasPlaying=haveTime=false;
    scope.clear(keepHistory);
    meter.reset();
    scope.reduction.store(0);
}
void Plugin::processBlock(AudioBuffer<float>& b,MidiBuffer& midi) {render(b,midi,false);}
void Plugin::processBlockBypassed(AudioBuffer<float>& b,MidiBuffer& midi) {render(b,midi,true);}

// Only the additive phase correction needs a smooth gain. The existing
// dry and SPACE paths keep the exact piecewise-linear DNA. This is the
// local integral of a symmetric quartic kernel at a change of slope.
// Only the already latched curve is read, no future input or automation.
static double phaseCorner(double pos,const Curve& shape,double fusion) noexcept {
    constexpr double h=1.65;
    if (pos<times[1]-h || pos>times.back()+h) return 0.;
    auto knot=[&](size_t i) {return i<shape.size() ? shape[i] : 1.;};
    double extra=0.;
    for (size_t j=1;j<times.size();++j) {
        const double a=std::abs(pos-times[j])/h;
        if (a>=1) continue;
        const double before=(knot(j)-knot(j-1))/(times[j]-times[j-1]);
        const double after=j<shape.size() ? (knot(j+1)-knot(j))/(times[j+1]-times[j]) : 0.;
        const double a2=a*a;
        extra+=(after-before)*(h*15./16.)*(1./6.-a*8./15.+a2*(.5+a2*(-1./6.+a2/30.)));
    }
    const double tight=pos<=30?.5:.25*(1+std::cos(pi*(pos-30)/28));
    return extra*(1-(1-fusion)*tight);
}

void Plugin::render(AudioBuffer<float>& buffer,MidiBuffer& midi,bool hostBypass) {
    ScopedNoDenormals noDenormals;
    const auto n=buffer.getNumSamples();
    if (n==0 || !buffer.getNumChannels()) {midi.clear(); return;}
    const int mode=roundToInt(value(Trigger));
    bool playing=false;
    Optional<int64> clock;
    Optional<double> ppq;
    double bpm=207,bar=4;
    if (auto* head=getPlayHead()) if (auto info=head->getPosition()) {
        playing=info->getIsPlaying();
        if (auto meter=info->getTimeSignature();meter && meter->numerator>0 && meter->denominator>0)
            bar=std::clamp(4.*meter->numerator/meter->denominator,.25,32.);
        clock=info->getTimeInSamples();
        if (auto speed=info->getBpm(); speed && *speed>=30 && *speed<=400) {
            bpm=*speed;
            ppq=info->getPpqPosition();
        }
    }
    // A seek, loop or restart must not replay a stale envelope.
    const bool restoring=restorePending.exchange(false);
    if (restoring || (started && (playing!=wasPlaying ||
        (playing && haveTime && clock && *clock!=nextSample)))) resetSignal(!restoring && wasPlaying);
    if (restoring) alignment.restore(alignment.pending.snapshot());
    alignment.select(roundToInt(value(Align)));
    memory.select(value(PhaseLock)>.5 && roundToInt(value(PhaseMode))==2,
                  restoring ? memory.pending.load() : -1);
    haveTime=clock.hasValue();
    if (clock) nextSample=*clock+n;
    wasPlaying=playing;
    scope.tempo.store(float(bpm),std::memory_order_relaxed);
    scope.bar.store(float(bar),std::memory_order_relaxed);

    const int smoothing=started ? int(std::ceil(.002*rate)) : 0;
    amount.aim(.01*value(Fusion),smoothing);
    depth.aim(.01*value(Depth),smoothing);
    wet.aim(hostBypass || value(Bypass)>.5 ? 0. : 1.,smoothing);
    const auto strategy=roundToInt(value(GuardStrategy));
    if (lastTrigger!=mode) { detector={}; lastTrigger=mode;guard.forget(); }
    guard.select(strategy);
    if (hostBypass || value(Bypass)>.5) guard.forget();
    started=true;

    const auto band=phaseBand();
    const auto params=OverlapSettings {roundToInt(value(PhaseMode)),value(Angle),band.centre,
        band.width,.01*value(PhaseMix),value(SpaceOn)>.5 ? .01*value(SpaceMix) : 0.,
        value(Low),value(High),value(Release)};
    const auto offset=value(Offset);
    const bool holdTone=value(PhaseHold)>.5;
    if (params.phaseMode!=2 || params.phaseAmount<=0) {
        guard.forget();
        guard.done=true;
        guard.rot.stop(2.5);
    } else if (guard.rot.held && !holdTone) guard.rot.stop(2.5);
    const auto triggerLevel=std::pow(10.,value(Threshold)/20.);
    const bool analyse=meter.watching.load(std::memory_order_relaxed);
    if (!analyse) meter.reset();
    const int quiet=int(std::ceil(.008*rate)), hold=int(std::ceil(.045*rate));
    const int main=getChannelCountOfBus(true,0);
    const int side=std::min(getChannelCountOfBus(true,1),buffer.getNumChannels()-main);
    auto* l=buffer.getWritePointer(0);
    auto* r=main==2 ? buffer.getWritePointer(1) : nullptr;
    auto* kl=side>0 ? buffer.getReadPointer(main) : nullptr;
    auto* kr=side>1 ? buffer.getReadPointer(main+1) : kl;
    auto event=midi.cbegin();
    const double beat=rate*60/bpm;
    double grid=1.e20;
    if (mode==2 && playing && ppq && std::isfinite(*ppq)) {
        // Nearest sample, including boundaries that round onto the next block.
        grid=(std::ceil(*ppq-.5/beat)-*ppq)*beat;
    }
    for (int i=0;i<n;++i) {
        const Stereo key {kl ? kl[i] : 0.,kr ? kr[i] : 0.};
        bool hit=false;
        if (mode==0) hit=detector.step(std::max(std::abs(key[0]),std::abs(key[1])),triggerLevel,quiet,hold);
        else if (mode==1) {
            while (event!=midi.cend() && (*event).samplePosition<=i) {
                const auto msg=*event++;
                // Inspect bytes directly. A large SysEx must never allocate here.
                if (msg.numBytes==3 && (msg.data[0]&0xf0)==0x90 && msg.data[2]) hit=true;
            }
        } else if (i+.5>grid) {
            hit=true;
            grid+=beat;
        }
        if (hit) {
            fading=-1;
            if (age>=0 && (overlap.phase>0 || overlap.space>0)) {
                previous=overlap;
                previousAge=age;
                previousPlan=clockPlan;
                fading=0;
            }
            initial=lastGain;
            clockPlan=plan(bpm,bar,std::clamp(offset+alignment.offset(),-12.,12.));
            if (fading==0 && previous.phase>0)
                clockPlan.prior=std::clamp(previousPlan.end-age*1000./rate,0.,3.);
            clockPlan.prior=std::max(clockPlan.prior,guard.remaining());
            alignment.arm(clockPlan.q);
            shape=curve();
            {
                // Never wait on the editor. A concurrent update can only
                // defer publication by a hit, never expose half a curve.
                const SpinLock::ScopedTryLockType read(drawLock);
                if (read.isLocked()) latched=edited;
                else clockPlan.stamp=0;
            }
            envelope.prepare(latched,clockPlan,shape);
            age=0;ducking=true;
            overlap.start(params,rate);
            guard.start(rate,clockPlan.start,clockPlan.length(),clockPlan.q,band,
                        params.phaseMode==2 ? params.phaseAmount : 0.,holdTone,
                        clockPlan.timing==0 && clockPlan.window==0,rendered+i);
            scope.arm(clockPlan,rate,strategy,params.spaceAmount>0);
        }
        const auto f=amount.next(), d=depth.next(), mix=wet.next();
        const Stereo dry {l[i],r ? r[i] : l[i]};
        auto out=dry;
        float phaseFreeL=float(dry[0]),phaseFreeR=float(dry[1]);
        double gain=1,actual=0,spaceEffect=0;
        double spaceWet=0,spaceFade=0;
        if (age>=0) {
            const auto& p=clockPlan;
            const double elapsed=age*1000./rate;
            if (alignment.collecting)
                alignment.step(elapsed,std::max(std::abs(dry[0]),std::abs(dry[1])),rate);
            const double pos=p.duck.position(elapsed);
            lastGain=ducking ? envelope.gain(p.duck,shape,elapsed,f,initial) : 1.;
            gain=1-mix*d*(1-lastGain);
            auto plain=overlap.spacePath(dry,key,p.spacePosition(elapsed),p.spaceDuration);
            auto manualLength=[](const ClockPlan& cp) {
                if (cp.timing==0 && cp.window==0)
                    return std::min(cp.length(),56.*std::min(1.,(2*cp.q-cp.start)/60.));
                return cp.length();
            };
            auto colored=overlap.manual(plain,elapsed-p.start,manualLength(p));
            if (fading>=0) {
                const double t=previousAge++*1000./rate;
                const double blend=1-fade(fading++/(.003*rate));
                spaceFade=blend;
                const auto old=previous.spacePath(dry,key,previousPlan.spacePosition(t),previousPlan.spaceDuration);
                const auto oldColor=previous.manual(old,t-previousPlan.start,manualLength(previousPlan));
                for (size_t c=0;c<2;++c) {
                    plain[c]+=blend*(old[c]-dry[c]);
                    colored[c]+=blend*(oldColor[c]-dry[c]);
                }
                if (blend<=0) fading=-1;
            }
            const auto beforeGuard=colored;
            const auto guardWeight=guard.process(dry,key,colored,memory);
            const auto wetGain=mix*(1-d*(1-lastGain));
            spaceWet=wetGain;
            const double corner=envelope.originalCorners && guardWeight>0 && d>0 && mix>0 ? mix*d*phaseCorner(pos,shape,f) : 0.;
            for (size_t c=0;c<2;++c) {
                out[c]=dry[c]*gain+wetGain*(colored[c]-dry[c])+corner*(colored[c]-beforeGuard[c]);
                // Compare actual post-gain samples to the counterfactual
                // without PHASE. A closed duck or bypass cannot light the strip.
                const float neutral=float(dry[c]*gain+wetGain*(plain[c]-dry[c]));
                if (c==0) phaseFreeL=neutral; else phaseFreeR=neutral;
                actual=std::max(actual,double(std::abs(float(out[c])-neutral)));
                spaceEffect=std::max(spaceEffect,double(std::abs(neutral-float(dry[c]*gain))));
            }
            if (envelope.stock ? pos>=58 : elapsed>=p.period) {ducking=false;lastGain=1;}
            ++age;
            if (!ducking && !alignment.collecting && !guard.tracking && !guard.rot.on &&
                fading<0 && elapsed>=p.end && (!overlap.setting.spaceAmount ||
                p.spacePosition(elapsed)>=p.spaceDuration)) age=-1;
        }
        if (out[0]!=dry[0]) l[i]=float(out[0]);
        if (r && out[1]!=dry[1]) r[i]=float(out[1]);
        if (analyse && meter.push(dry,key))
            meter.publish(rate,scope.hits.load(std::memory_order_relaxed),scope.resets.load(std::memory_order_relaxed),
                          overlap,previous,spaceEffect>0 && gain>1.e-8 ? spaceWet/gain : 0.,spaceFade);
        const float kMono=float((key[0]+key[1])*.5);
        const float pre=.5f*(phaseFreeL+phaseFreeR),post=.5f*(l[i]+(r?r[i]:l[i]));
        scope.push({kMono,float((dry[0]+dry[1])*.5),
                    float((out[0]+out[1])*.5),float(gain),
                    float(actual),float(spaceEffect),
                    float(.5*(key[0]*dry[0]+key[1]*dry[1]))},guard.verdict,guard.rot.held,guard.history.count,
                   {kMono,pre,post,std::abs(kMono)>1.e-4f && std::abs(pre)>1.e-4f?1.f:0.f});
    }
    rendered+=n;
    scope.reduction.store(float((1-lastGain)*wet.now*depth.now),std::memory_order_relaxed);
    midi.clear();
}

void Plugin::setCurrentProgram(int index) {
    if (index==0) changeDrawing(Drawing{},false);
    if (index==0) for (auto* p:controls) p->setValueNotifyingHost(p->getDefaultValue());
}
void Plugin::getStateInformation(MemoryBlock& out) {
    XmlElement root("OCULUS_FUSION");
    root.setAttribute("version",1);
    for (auto* p:controls) {
        if ((p==controls[CentreTrim] || p==controls[WidthUnit] || p==controls[PhaseRadius])
            && p->getValue()==p->getDefaultValue()) continue;
        root.setAttribute(p->paramID,double(p->getValue()));
    }
    const auto d=(restorePending.load()?alignment.pending:alignment.display).snapshot();
    if (d.mode!=0 && d.mode==roundToInt(value(Align))) {
        auto* child=root.createNewChildElement("timing");
        child->setAttribute("count",d.count);
        child->setAttribute("valid",d.valid);
        child->setAttribute("offset",d.offset);
        for (int i=0;i<d.count;++i) child->setAttribute("t"+String(i),d.onset[i]);
    }
    if (value(PhaseLock)>.5 && roundToInt(value(PhaseMode))==2)
        root.setAttribute("guardState",restorePending.load()?memory.pending.load():memory.display.load());
    const auto custom=drawing();
    if (custom==Drawing::starter()) root.setAttribute("compact",true);
    else if (!(custom==Drawing::original())) {
        auto* list=root.createNewChildElement("drawing");
        for (int i=0;i<custom.count;++i) {
            const auto& k=custom.point[i];
            auto* p=list->createNewChildElement("point");
            p->setAttribute("x",k.key);
            p->setAttribute("y",k.level);
            p->setAttribute("bend",k.bend);
            p->setAttribute("source",k.source);
            p->setAttribute("smooth",k.smooth);
            if (k.profile) p->setAttribute("profile",k.profile);
        }
    }
    copyXmlToBinary(root,out);
}
void Plugin::setStateInformation(const void* data,int bytes) {
    auto xml=getXmlFromBinary(data,bytes);
    if (!xml || !xml->hasTagName("OCULUS_FUSION") || xml->getIntAttribute("version")!=1) return;
    std::array<float,Count> v;
    for (size_t i=0;i<v.size();++i) {
        auto* p=controls[i];
        double x=xml->getDoubleAttribute(p->paramID,p->getDefaultValue());
        if (!std::isfinite(x) || x<0 || x>1) return;
        v[i]=float(x);
    }
    auto next=xml->getBoolAttribute("compact")?Drawing::starter():Drawing::original();
    if (auto* list=xml->getChildByName("drawing")) {
        next.count=0;
        for (auto* p:list->getChildWithTagNameIterator("point")) {
            if (next.count==Drawing::limit) return;
            next.point[next.count++]={p->getDoubleAttribute("x",-1),p->getDoubleAttribute("y",-1),
                p->getDoubleAttribute("bend"),p->getIntAttribute("source",-1),p->getBoolAttribute("smooth"),p->getIntAttribute("profile",0)};
        }
        if (!next.valid()) return;
    }
    Alignment::Data d;
    d.mode=roundToInt(2*v[Align]);
    if (auto* child=xml->getChildByName("timing"); d.mode && child) {
        d.count=std::clamp(child->getIntAttribute("count"),0,16);
        d.valid=d.count==16 && child->getBoolAttribute("valid");
        d.offset=d.valid ? std::clamp(child->getIntAttribute("offset"),-12000,12000) : 0;
        for (int i=0;i<d.count;++i)
            d.onset[i]=std::clamp(child->getIntAttribute("t"+String(i)),-12000,12000);
    }
    changeDrawing(next,false);
    alignment.pending.publish(d);
    memory.pending.store(xml->getIntAttribute("guardState",0));
    for (size_t i=0;i<v.size();++i) controls[i]->setValueNotifyingHost(v[i]);
    scope.discardHistory();
    scope.resets.fetch_add(1,std::memory_order_relaxed);
    restorePending.store(true);
}
} // namespace fusion
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {return new fusion::Plugin();}
