#pragma once
#include "DuckGraph.h"
#include "SpacePlot.h"
#include "PhaseStrip.h"

namespace fusion::ui {
class Display final : public Component, public SettableTooltipClient {
    Plugin& fx;
    std::array<Chip,5> tabs;
    Page section=Page::duck;
    DuckGraph graph;
    SpacePlot spectrum;
    Chip spectrumTab,overlayTab,subTab;
    PhaseReview review;
    PhaseStrip strip{review};
    bool pinned() const {return phaseView() && review.held;}
    ClockPlan shownPlan() const {return pinned() && trace?trace->plan:fx.preview();}
    void sources() {
        subTab.setToggleState(review.sub,dontSendNotification);
        for (int i=0;i<2;++i) {
            auto& btn=bassSource[i];
            btn.setButtonText(review.sub?(i?"Mit PHASE":"Ohne PHASE"):(i?"Bass danach":"Bass vorher"));
            if (review.sub) btn.setTooltip(i?String(u8"Der Sub am Ausgang von Fusion. Die gleiche Kick, der gleiche Maßstab, jetzt mit PHASE."):
                String(u8"Sub des Basses ohne Phasenkorrektur. DUCK und SPACE bleiben in beiden Ansichten gleich."));
            else btn.setTooltip(i?String(u8"Legt den Bass am Ausgang von Fusion über die Kick. Die Anzeige verändert den Ton nicht."):
                             String(u8"Legt den unbearbeiteten Bass über die Kick. Vergleiche denselben Schlag mit Bass danach."));
        }
    }
    std::array<Chip,2> bassSource;
    static constexpr int overlayPage=6;
    bool plotAfter=true; // only the plotted trace changes
    CurvePicker presets;
    int page=2;
    bool zoom=false,frozen=false;
    const Trace* trace=nullptr;
    static constexpr int x0=26, top=118;
    int bottom=264;
    float left=0, right=290;
    float map(double ms) const {return x0+(getWidth()-2*x0)*float((ms-left)/(right-left));}
    float y(double gain) const {return float(bottom-gain*(bottom-top));}
    bool phaseView() const {return section==Page::phase;}
    bool spaceView() const {return section==Page::space;}
    void switchView(int i) {
        presets.setVisible(false);
        if (i<3 || i==5 || i==overlayPage) page=i;
        else if (i==3) zoom=!zoom;
        else if (phaseView()) {
            if (review.held) review.resume(); else review.select(review.selected);
        } else frozen=!frozen;
        graph.setVisible(page==2);
        spectrum.setVisible(page==5);
        overlayTab.setVisible(phaseView());
        strip.setVisible(phaseView());
        subTab.setVisible(phaseView());
        tabs[1].setTooltip(phaseView() && review.sub?String(u8"Legt beide Sub-Summen im gleichen Maßstab übereinander. Grau ohne PHASE, Türkis mit PHASE."):
            String(u8"Vergleicht Kick und Bass zusammen vor und nach Fusion. Die Anzeige verändert den Ton nicht."));
        tabs[4].setTooltip(phaseView()?String(u8"Hält die letzten acht Kicks zum Vergleichen fest. Live zeigt wieder den neuesten Schlag. Der Ton läuft weiter."):
            String(u8"Friert die letzte Messung ein. Die Bearbeitung läuft weiter. Erneut klicken für die Live-Ansicht."));
        overlayTab.setToggleState(page==overlayPage,dontSendNotification);
        for (auto& side:bassSource) side.setVisible(page==overlayPage);
        tabs[0].setTooltip(section==Page::duck?String(u8"Zeigt Kick, Bass vor und nach der Bearbeitung sowie die DUCK-Kurve."):
            String(u8"Zeigt die Kick oben und beide Basskurven darunter. Jede Spur nutzt ihre eigene Höhe."));
        spectrumTab.setVisible(spaceView());
        spectrumTab.setToggleState(page==5,dontSendNotification);
        for (int j=0;j<5;++j) {
            tabs[j].setToggleState(j<3?page==j:j==3?zoom:isFrozen(),dontSendNotification);
            tabs[j].setVisible(j==2?section==Page::duck:j==3?page!=2 && page!=5:j<3 || page!=2);
            tabs[j].highlight=phaseView()?violet:spaceView()?blue:teal;
            tabs[j].repaint();
        }
        resized();sync();
    }
    std::array<Chip,3> modes;
    std::array<Label,2> edges;
    int handle=-1;
    double anchor=0,origin=0;
    const Colour permission{0xffedc697},plus{0xff81d994},minus{0xffff8279},action{0xff42e5d9},spaceInk{0xff93c8ff};
    static String ms(double t) {return String(t,2).replaceCharacter('.',',')+" ms";}
    void applyEdge(int which,double t,bool gesture) {
        const auto p=fx.preview();
        t=.01*std::round(100*t);
        t=which?std::clamp(t,p.start+1.,2000.):std::clamp(t,0.,p.end-1.);
        auto* param=fx.controls[which?FreeEnd:FreeStart];
        const float u=param->convertTo0to1(float(t));
        if (gesture) param->setValueNotifyingHost(u);
        else setValue(param,u);
    }
    void refreshEdges(const ClockPlan& p) {
        for (int i=0;i<3;++i) {
            modes[i].setVisible(phaseView() && !pinned());
            modes[i].setToggleState(i==p.timing,dontSendNotification);
        }
        for (int i=0;i<2;++i) {
            auto& field=edges[i];
            field.setVisible(phaseView() && !pinned());
            const bool free=phaseView() && !pinned() && p.timing==2;
            if (field.isEditableOnSingleClick()!=free || field.getTooltip().isEmpty())
                field.setTooltip(free?(i?String(u8"Ende des Fensters ab dem Trigger. Ziehe den rechten Griff oder tippe die Zeit in ms ein."):
                                        String(u8"Frühester Eingriff ab dem Trigger. Bei 0 ms beginnt die Messung sofort. Ziehe den linken Griff oder tippe die Zeit ein.")):
                                  (i?String(u8"Hier endet das erlaubte Zeitfenster. Die Dauer stellst du unter Regler ein. In Free kannst du das Ende direkt ändern."):
                                     String(u8"Erwarteter Bassbeginn ab dem Trigger. Für eine eigene Startzeit wähle Free.")));
            if (field.isBeingEdited() && (!free || page==2)) field.hideEditor(true);
            if (field.isBeingEdited()) continue;
            field.setEditable(free,free,false);
            field.setMouseCursor(free?MouseCursor::IBeamCursor:MouseCursor::NormalCursor);
            field.setColour(Label::backgroundColourId,Colours::transparentBlack);
            field.setColour(Label::textColourId,free?permission:milk);
            field.setText(ms(i?p.end:p.start),dontSendNotification);
        }
    }
    void range(const ClockPlan& p) {
        if (handle>=0) return;
        if (page==2) return;
        if (section==Page::duck && !zoom) {left=0;right=float(p.period);return;}
        const double a=phaseView()?p.start:spaceView()?p.spaceStart:p.duck.b1;
        const double end=phaseView()?p.end:spaceView()?a+p.spaceDuration*p.spaceScale:a+58.*p.duck.scale;
        const double pad=std::max(3.,.21*(end-a));
        left=float(zoom?std::max(0.,a-pad):0.);
        right=float(zoom?end+pad:std::max(4*p.q,end+(phaseView() && p.timing==2?10.:0.)));
    }
    int nearGrip(const MouseEvent& e) const {
        auto p=fx.preview();
        if (!phaseView() || pinned() || p.timing!=2 || e.y<top-4 || e.y>bottom+3) return -1;
        const float a=std::abs(e.position.x-map(p.start)),b=std::abs(e.position.x-map(p.end));
        if (std::min(a,b)>14) return -1;
        if (std::max(a,b)<14) return e.y<(top+bottom)/2?0:1;
        return a<b?0:1;
    }
    void endGesture() {
        if (handle>=0) fx.controls[handle==0?FreeStart:FreeEnd]->endChangeGesture();
        handle=-1;
    }
public:
    std::function<void()> onTiming;
    explicit Display(Plugin& p) : fx(p),graph(p),spectrum(p),presets(p,true) {
        fx.meter.watching.store(true,std::memory_order_relaxed);
        addAndMakeVisible(graph);
        addChildComponent(spectrum);
        spectrumTab.setComponentID("Spectrum");spectrumTab.setButtonText("Spektrum");
        spectrumTab.setTooltip(String(u8"Blau zeigt die geglättete Absenkung, gestrichelt das Maximum. Unter „Filter jetzt“ liest du die aktuelle Absenkung ohne Glättung ab."));
        spectrumTab.onClick=[this]{switchView(5);};
        spectrumTab.highlight=blue;spectrumTab.dark=spectrumTab.tab=true;
        addChildComponent(spectrumTab);
        overlayTab.setComponentID("Overlay");overlayTab.setButtonText("Overlay");
        overlayTab.setTooltip(String(u8"Kick und Bass auf einer Nulllinie. Treffen sich Berge und Täler, passt die Phase an dieser Stelle."));
        overlayTab.dark=overlayTab.tab=true;overlayTab.highlight=violet;
        overlayTab.onClick=[this]{endGesture();switchView(overlayPage);};
        addChildComponent(overlayTab);
        subTab.setComponentID("PhaseSub");
        subTab.setButtonText("Sub < 100 Hz");
        subTab.dark=true;subTab.highlight=violet;
        subTab.setTooltip(String(u8"Zeigt Kick und Bass bis 100 Hz. Vergleiche denselben Schlag mit und ohne PHASE. Nur die Anzeige wechselt."));
        subTab.onClick=[this]{review.sub=!review.sub;sources();switchView(page);};
        addChildComponent(subTab);
        strip.onSelect=[this](int i){endGesture();review.select(i);sync();};
        addChildComponent(strip);
        for (int i=0;i<2;++i) {
            auto& btn=bassSource[i];
            btn.setComponentID(i?"OverlayWet":"OverlayDry");
            btn.dark=true;btn.highlight=teal;btn.segment(i,2);
            btn.onClick=[this,i]{plotAfter=i!=0;sync();};
            addChildComponent(btn);
        }
        sources();
        graph.onControlsChanged=[this]{zoom=false;if (onTiming) onTiming();};
        const String names[] {"Spuren","Summe","Kurve","B1 Zoom","Halten"};
        const String tips[]{String(u8"Zeigt Kick, Bass vor und nach der Bearbeitung sowie die DUCK-Kurve getrennt."),
            String(u8"Vergleicht Kick und Bass zusammen vor und nach Fusion. Die Anzeige verändert den Ton nicht."),
            String(u8"Öffnet den Kurveneditor. Doppelklick setzt oder löscht einen Punkt. Ziehe am offenen Kreis, um die Linie zu biegen."),
            String(u8"Vergrößert das Zeitfenster mit etwas Vor- und Nachlauf. Erneut klicken für die Gesamtansicht."),
            String(u8"Friert die letzte Messung ein. Die Bearbeitung läuft weiter. Erneut klicken für die Live-Ansicht.")};
        for (int i=0;i<5;++i) {
            auto& chip=tabs[i];
            chip.setButtonText(i==3?"Zoom":i==2?"Ducking-Kurve":names[i]); chip.setComponentID(names[i]); chip.dark=true;
            chip.tab=i<3;
            chip.onClick=[this,i]{endGesture();switchView(i);};
            chip.setTooltip(tips[i]);
            addAndMakeVisible(chip);
        }
        auto* selection=fx.controls[PhaseTiming];
        for (int i=0;i<3;++i) {
            auto& chip=modes[i];
            auto name=selection->getText(i*.5f,32);
            chip.setButtonText(name);chip.setComponentID(name);chip.dark=true;chip.highlight=violet;
            chip.segment(i,3);
            chip.onClick=[this,i]{endGesture();setValue(fx.controls[PhaseTiming],i*.5f);sync();if (onTiming) onTiming();};
            chip.setTooltip(i==2?String(u8"Lege Start und Ende ab dem Trigger selbst fest. Ziehe die Griffe oder klicke in die Zeitfelder."):
                i==1?String(u8"Das Fenster startet eine Achtelnote nach der Kick. Für den Bass zwischen den Viertelschlägen."):
                     String(u8"Das Fenster startet eine Sechzehntel nach der Kick plus B1-Versatz. Die Dauer stellst du unter Regler ein."));
            addAndMakeVisible(chip);
        }
        for (int i=0;i<2;++i) {
            auto& field=edges[i];
            field.setComponentID(i?"PhaseEnd":"PhaseStart");
            field.setName(i?String(u8"PHASE  ·  Ende"):String(u8"PHASE  ·  Start"));
            field.setJustificationType(Justification::centred);
            field.setFont(digits(17.f));
            editable(field);
            field.onTextChange=[this,i] {
                auto s=edges[i].getText().toLowerCase().replace("ms","").trim().replaceCharacter(',','.');
                if (fx.value(PhaseTiming)==2 && s.containsAnyOf("0123456789") &&
                    s.containsOnly("0123456789.-") && s.fromFirstOccurrenceOf(".",false,false).contains(".")==false &&
                    !s.substring(1).contains("-") && std::isfinite(s.getDoubleValue()))
                    applyEdge(i,s.getDoubleValue(),false);
                sync();
            };
            addAndMakeVisible(field);
        }
        graph.connectPresets(presets);
        addChildComponent(presets);
        setComponentID("Scope");
        switchView(2);
    }
    ~Display() override {
        fx.meter.watching.store(false,std::memory_order_relaxed);
        endGesture();
    }
    bool spectrumVisible() const {return page==5;}
    bool isFrozen() const {return phaseView()?review.held:frozen && page!=2;}
    const PhaseReview& history() const {return review;}
    bool presetsVisible() const {return presets.isVisible();}
    void togglePresets() {
        endGesture();graph.closeMenu();graph.sync();
        presets.open(false,0,[](int,DrawnContour&){return false;});
    }
    void rateSelected() {zoom=false;graph.full();switchView(page);}
    void open(Page target) {
        endGesture();
        setTooltip({});
        if (section!=target) frozen=false;
        section=target;
        setMouseCursor(MouseCursor::NormalCursor);
        switchView(section==Page::duck?2:spaceView()?5:overlayPage);
    }
    void sync() {
        if (phaseView()) {
            review.update(fx.scope);
            const auto* take=review.current();
            trace=take?&take->raw:nullptr;
        } else if (!frozen) trace=section==Page::duck?&fx.scope.readDuck():&fx.scope.read();
        const auto p=shownPlan();
        if (phaseView()) strip.refresh(trace && p.matches(trace->plan));
        tabs[4].setToggleState(isFrozen(),dontSendNotification);
        tabs[4].setButtonText(pinned()?"Live":"Halten");
        if (p.timing!=2 && handle>=0) endGesture();
        refreshEdges(p);range(p);
        if (page==overlayPage) {
            const bool waiting=trace && trace->count && !p.matches(trace->plan);
            const bool wet=plotAfter && !waiting;
            bassSource[0].setToggleState(!wet,dontSendNotification);
            bassSource[1].setToggleState(wet,dontSendNotification);
            bassSource[1].setEnabled(!waiting);
            bassSource[1].setAlpha(waiting?.45f:1.f);
        }
        spectrum.update(frozen);
        if (page==2) graph.showTrace(trace);
        presets.syncSelection();
        repaint();
    }
    void resized() override {
        bottom=std::max(top+1,getHeight()-110-(phaseView()?56:0));
        strip.setBounds(0,getHeight()-56,getWidth(),56);
        graph.setBounds(getLocalBounds());
        spectrum.setBounds(getLocalBounds());
        presets.setBounds(3,3,getWidth()-6,getHeight()-6);
        const int offset=section==Page::duck?146:103;
        overlayTab.setBounds(21,13,99,32);
        subTab.setBounds(325,13,135,32);
        bassSource[0].setBounds(571,13,120,31);
        bassSource[1].setBounds(691,13,120,31);
        spectrumTab.setBounds(21,13,99,32);
        tabs[2].setBounds(21,13,140,32);
        tabs[0].setBounds(21+offset,13,82,32);
        tabs[1].setBounds(109+offset,13,82,32);
        tabs[3].setBounds(getWidth()-211,13,90,32);
        tabs[4].setBounds(getWidth()-115,13,93,32);
        modes[0].setBounds(135,56,116,32);
        modes[1].setBounds(251,56,132,32);
        modes[2].setBounds(383,56,76,32);
        edges[0].setBounds(531,56,114,32);
        edges[1].setBounds(704,56,114,32);
    }
    void mouseMove(const MouseEvent& e) override {
        const int grip=nearGrip(e);
        setMouseCursor(grip>=0?MouseCursor::LeftRightResizeCursor:MouseCursor::NormalCursor);
        setTooltip(grip<0?String():grip?String(u8"Ziehe das Ende des Fensters nach links oder rechts. Mit Umschalt geht es feiner."):
            String(u8"Ziehe den Beginn des Fensters nach links oder rechts. Bei 0 ms beginnt die Analyse direkt am Trigger."));
        if (grip>=0) setName(grip?String(u8"PHASE  ·  Ende"):String(u8"PHASE  ·  Start"));
    }
    void mouseDown(const MouseEvent& e) override {
        endGesture();
        handle=nearGrip(e);
        if (handle>=0) {
            const auto p=fx.preview();
            origin=handle?p.end:p.start;anchor=e.position.x;
            fx.controls[handle?FreeEnd:FreeStart]->beginChangeGesture();
            repaint();return;
        }
    }
    void mouseDrag(const MouseEvent& e) override {
        if (handle<0 || !phaseView()) return;
        if (fx.value(PhaseTiming)!=2) {endGesture();return;}
        const double move=(e.position.x-anchor)*(right-left)/(getWidth()-2*x0);
        auto t=origin+move*(e.mods.isShiftDown()?.1:1.);
        if (!zoom && handle==1 && t>right) {
            right=float(std::min(2010.,t+20.));
            origin=t;anchor=e.position.x;
        }
        applyEdge(handle,std::clamp(t,double(left),double(right)),true);sync();
    }
    void mouseUp(const MouseEvent&) override {endGesture();sync();}
    void paint(Graphics& g) override {
        const int w=getWidth();
        screen(g,getLocalBounds().toFloat(),phaseView()?orchid:spaceView()?sky:mint);
        if (page==2 || page==5) return;
        const auto p=shownPlan();
        range(p);
        const bool show=trace && trace->count>0 && (phaseView() || trace->revision==fx.scope.resets.load());
        const bool live=show && p.matches(trace->plan);
        auto legend=[&](int x,int cy,String s,Colour c,int width) {
            g.setColour(c);g.fillRoundedRectangle(float(x),float(cy-3),13,6,2.f);
            label(g,{x+20,cy-11,width,22},s,15,c,true);
        };
        const bool overlay=page==overlayPage;
        const bool subMode=phaseView() && review.sub;
        const bool wetView=overlay && live && plotAfter;
        if (overlay) {
            legend(485,29,"Kick",orange,67);
        } else if (phaseView()) {
            if (page==0) legend(485,29,"Kick",orange,67);
            legend(page==0?572:491,29,subMode?"Ohne PHASE":page==0?"Bass vorher":"Summe vorher",line,124);
            legend(page==0?708:666,29,subMode?"Mit PHASE":page==0?"Bass danach":"Summe danach",subMode?mint:milk,127);
        } else if (page==0) {
            legend(392,29,"Kick",orange,60);legend(477,29,"Bass vorher",line,101);
            legend(609,29,"Bass danach",milk,104);if (section==Page::duck) legend(751,29,"Duck",gold,65);
        } else {
            legend(389,29,"Summe vorher",line,130);legend(557,29,"Summe danach",milk,142);
            
        }
        const double open=phaseView()?p.start:spaceView()?p.spaceStart:p.duck.b1;
        const double close=phaseView()?p.end:spaceView()?open+p.spaceDuration*p.spaceScale:open+58*p.duck.scale;
        const auto tintColour=phaseView()?permission:spaceView()?spaceInk:mint;
        if (pinned()) {
            const int pos=review.selected+1+review.size()-Scope::capacity;
            label(g,{22,56,132,32},"Kick  "+String(pos)+" / "+String(review.size()),17,orchid,true);
            label(g,{157,56,137,32},String(p.bpm,2).replaceCharacter('.',',')+" BPM",16,milk,true);
            label(g,{311,56,150,32},modes[p.timing].getButtonText(),16,orchid,true);
            label(g,{479,56,348,32},"Start    "+ms(p.start)+"       Ende    "+ms(p.end),16,milk,true);
            label(g,{832,56,218,32},"Fenster     "+ms(p.length()),16,permission,true,Justification::centredRight);
        } else if (phaseView()) {
            if (p.timing==2) for (auto& f:edges) well(g,f.getBounds().toFloat(),gold,true,f.isMouseOver(true) || f.isBeingEdited());
            label(g,{22,56,110,32},"TIMING",16,permission,true);
            label(g,{479,56,51,32},"Start",15,line,true);
            label(g,{655,56,49,32},"Ende",15,line,true);
            label(g,{832,56,218,32},"Fenster     "+ms(p.length()),16,permission,true,Justification::centredRight);
        } else {
            label(g,{22,56,185,32},spaceView()?"SPACE":"DUCK",16,tintColour,true);
            if (spaceView()) {
                reading(g,{105,56,260,32},String(fx.value(Low),1).replaceCharacter('.',',')+String(u8"  –  ")+
                        String(fx.value(High),1).replaceCharacter('.',',')+" Hz",16,sky,Justification::centredLeft);
            } else label(g,{139,56,374,32},"Periode     "+ms(p.period),16,milk,true);
            label(g,{670,56,380,32},(spaceView()?String("Zeitfenster     "):"B1     ")+ms(open)+(spaceView()?String::fromUTF8("   –   ")+ms(close):String()),16,tintColour,true,Justification::centredRight);
        }
        g.setColour(milk.withAlpha(.11f));g.drawHorizontalLine(94,20,float(w-20));
        auto visible=[&](double v){return v>=left && v<=right;};
        auto tint=[&](double a,double b) {
            const auto l=std::max(float(x0),map(a)),r=std::min(float(w-x0),map(b));
            if (r<=l) return;
            fill(g,{l,float(top),r-l,float(bottom-top)},0,
                 tintColour.withAlpha(.24f),tintColour.withAlpha(.075f));
        };
        fill(g,{float(x0),float(top),float(w-2*x0),float(bottom-top)},2.5f,Colour(0xff0a1116),Colour(0xff141e24));
        tint(open,close);
        if (phaseView() && live && trace->plan.prior>0) tint(0,trace->plan.prior);
        for (int i=0;i<=4;++i) {
            const int yy=top+i*(bottom-top)/4;
            g.setColour(milk.withAlpha(i==2?.21f:.07f));g.drawHorizontalLine(yy,x0,float(w-x0));
        }
        double increment=1000;
        for (double s:{.25,.5,1.,2.,5.,10.,15.,20.,25.,30.,40.,50.,75.,100.,150.,200.,250.,500.})
            if (s*11>=right-left) {increment=s;break;}
        int labelEnd=-1;
        for (double tick=increment*std::ceil(left/increment);tick<=right+.000001;tick+=increment) {
            const float x=map(tick);
            const int at=roundToInt(x);
            g.setColour(milk.withAlpha(.085f));g.drawVerticalLine(at,top,bottom);
            const int lx=std::clamp(at-37,0,w-74);
            if (lx>labelEnd) {
                reading(g,{lx,bottom+26,74,19},String(tick,increment<1?2:0)+" ms",13.8f,line,Justification::centred);
                labelEnd=lx+68;
            }
        }
        int lastLabel=-160;
        auto mark=[&](double t,String name,Colour c,int width) {
            if (!visible(t)) return;
            const int x=roundToInt(map(t));
            g.setColour(c.withAlpha(.32f));g.drawVerticalLine(x,top,bottom);
            const int at=std::min(x+4,w-10-width);
            if (at>=lastLabel+4) {label(g,{at,96,width,21},name,14,c,true);lastLabel=at+width;}
        };
        mark(0,"Kick",milk,40);
        if (section==Page::duck) {
            mark(open,"B1",tintColour,56);
            if (fx.value(DuckRate)==2) {mark(2*p.q,"B2",line,56);mark(3*p.q,"B3",line,56);}
        } else if (!phaseView()) {
            if (open>0) mark(open,spaceView()?"Start":"B1",tintColour,60);
            mark(close,"Ende",tintColour,64);
        } else if (!p.timing) {
            mark(p.start,"B1   "+ms(p.start),permission,115);
            mark(2*p.q,"B2   "+ms(2*p.q),milk,115);
            mark(3*p.q,"B3   "+ms(3*p.q),milk,115);
        } else if (p.timing==1) {
            mark(p.q,"1/16",line,55);
            mark(p.start,"Offbeat   "+ms(p.start),permission,150);
            mark(3*p.q,"3/16",line,55);
        } else {
            if (pinned() || map(p.start)<w-391) mark(p.start,"Start",permission,55);
            if (pinned() || map(p.end)<w-391) mark(p.end,"Ende",permission,50);
            if (!pinned()) label(g,{w-341,96,317,21},String(u8"Griffe ziehen   ·   Umschalt für Feineinstellung"),13,line,false,Justification::centredRight);
        }
        const bool stacked=page==0 && section!=Page::duck;
        if (overlay) {
            g.setColour(line.withAlpha(.42f));
            g.drawHorizontalLine((top+bottom)/2,x0,w-x0);
        }
        const auto split=top+roundToInt(.4f*(bottom-top));
        if (stacked) {
            g.setColour(line.withAlpha(.22f));g.drawHorizontalLine(split,x0,w-x0);
        }
        if (show) {
            const auto* sub=subMode?review.current():nullptr;
            const auto frame=[&](int i) {
                auto a=trace->data[i];
                if (sub) {
                    const auto& v=sub->filtered[i];
                    a.key=v.key;a.dry=v.before;a.wet=v.after;
                    // Ignore tails of the display filter in silent regions.
                    a.cross=trace->sub[i].overlap>0?v.key*(wetView?v.after:v.before):0;
                    if (std::abs(a.key)<1.e-5f) a.key=0;
                    if (std::abs(a.dry)<1.e-5f) a.dry=0;
                    if (std::abs(a.wet)<1.e-5f) a.wet=0;
                }
                return a;
            };
            float peak=sub?.0001f:.34f,keyPeak=1.e-5f,bassPeak=1.e-5f;
            for (int i=0;i<trace->count;++i) {
                const auto a=frame(i);
                keyPeak=std::max(keyPeak,std::abs(a.key));
                bassPeak=std::max({bassPeak,std::abs(a.dry),std::abs(a.wet)});
                peak=std::max({peak,std::abs(a.key),std::abs(a.dry),std::abs(a.wet),
                               std::abs(a.key+a.dry),std::abs(a.key+a.wet)});
            }
            // The same instant, baseline and vertical gain for all three traces.
            // Neither the mixed signal nor switching dry/wet resizes the overlay.
            if (overlay) peak=std::max({.0001f,keyPeak,bassPeak});
            const float scale=(bottom-top-14)*.5f/peak;
            const double step=trace->stepMs;
            const float dx=map(step)-map(0);
            Path key,dry,wet,gain;
            bool first=true,keyDrawing=false,bassDrawing=false;
            auto segment=[&](Path& path,bool& drawing,float x,float yy,float before) {
                // Leave silence on the grid, without colouring the other
                // waveform's zero crossings for the rest of the beat.
                if (yy==before && yy==.5f*(top+bottom)) {drawing=false;return;}
                if (!drawing) path.startNewSubPath(std::max(float(x0),x-dx),before);
                path.lineTo(x,yy);drawing=true;
            };
            auto add=[&](Path& path,float x,float yy){
                if (first) path.startNewSubPath(x,yy); else path.lineTo(x,yy);
            };
            for (int i=0;i<trace->count;++i) {
                const auto x=map(step*i);
                if (x<x0 || x>w-x0) continue;
                const auto a=frame(i);
                const auto wave=[&](float v){return stacked?.5f*(split+bottom)-(.5f*(bottom-split)-6.f)*v/bassPeak:.5f*(top+bottom)-scale*v;};
                if (overlay) {
                    const auto last=frame(std::max(0,i-1));
                    segment(key,keyDrawing,x,wave(a.key),wave(last.key));
                    segment(wet,bassDrawing,x,wave(wetView?a.wet:a.dry),wave(wetView?last.wet:last.dry));
                } else {
                    add(key,x,stacked?.5f*(split+top)-(.5f*(split-top)-5.f)*a.key/keyPeak:wave(a.key));
                    add(dry,x,wave(a.dry+(page?a.key:0)));
                    add(wet,x,wave(a.wet+(page?a.key:0)));
                    add(gain,x,y(a.gain));
                }
                first=false;
                const auto bar=[&](float yy,Colour c,float alpha) {
                    const float width=std::min(float(w-x0)-x,dx+.5f);
                    if (width>0) {g.setColour(c.withAlpha(alpha));g.fillRect(x,yy,width,5.f);}
                };
                const auto cross=a.cross;
                if (phaseView() && std::abs(cross)>1.e-5f)
                    bar(bottom+3.f,cross<0?minus:plus,float(std::min(1.,.36+6*std::sqrt(std::abs(cross)))));
                if (live && a.phase>0) bar(bottom+11.f,action,.95f);
                if (live && a.space>0) bar(bottom+19.f,spaceInk,.81f);
            }
            auto stroke=[&](Path& path,Colour col,float thickness) {
                linePath(g,path,panel.withAlpha(.81f),thickness+1.6f);
                linePath(g,path,col,thickness);
            };
            if (overlay) {
                // A slightly wider kick stays visible under a matching bass.
                linePath(g,key,orange.withAlpha(.22f),5.4f);
                linePath(g,key,orange,2.45f);
                linePath(g,wet,mint.withAlpha(.18f),4.4f);
                linePath(g,wet,mint,1.95f);
            } else {
                if (page==0) stroke(key,orange,1.85f);
                stroke(dry,line.withAlpha(.86f),1.45f);
                if (live) {
                    stroke(wet,sub?mint:milk,2.1f);
                    if (page==0 && !stacked) stroke(gain,gold.withAlpha(.9f),1.45f);
                }
            }
        }
        if (!live && !page && section==Page::duck) {
            const DuckPreview curve(fx);
            Path preview;
            for (int i=0;i<=960;++i) {
                const auto t=left+(right-left)*i/960.;
                float v=y(curve.gain(t));
                if (i==0) preview.startNewSubPath(map(t),v);else preview.lineTo(map(t),v);
            }
            g.setColour(gold);g.strokePath(preview,PathStrokeType(1.7f));
        }
        for (int i=0;i<2;++i) {
            const auto t=i?close:open;
            if (!visible(t)) continue;
            const auto x=map(t);
            const float cy=float(i?bottom-21:top+21);
            g.setColour(tintColour.withAlpha(.9f));g.fillRect(x-.8f,float(top),1.6f,float(bottom-top));
            if (phaseView() && !pinned() && p.timing==2) {
                g.setColour(handle==i?milk:permission);g.fillRoundedRectangle(x-9,cy-14,18,28,5);
                g.setColour(ink);
                for(float a:{-2.f,2.f})g.fillRoundedRectangle(x+a-.7f,cy-7,1.4f,14,1);
            }
        }
        if (phaseView()) {
            legend(23,bottom+63,"Fenster",tintColour,87);
            legend(126,bottom+63,subMode && wetView?String(u8"Verstärkung danach"):String(u8"Verstärkung vorher"),plus,144);
            legend(296,bottom+63,subMode && wetView?String(u8"Auslöschung danach"):String(u8"Auslöschung vorher"),minus,151);
            legend(471,bottom+63,"Korrektur",action,86);
            if (live?trace->spaceOn:fx.value(SpaceOn)>.5f) legend(586,bottom+63,"SPACE",spaceInk,76);
            if (p.sustain) label(g,{690,bottom+51,w-714,24},String(u8"Dauerton auch außerhalb des Fensters"),15,gold,true,Justification::centredRight);
        } else {
            legend(23,bottom+63,spaceView()?"SPACE-Fenster":String(u8"Rückkehr"),tintColour,124);
            if (spaceView() || fx.value(SpaceOn)>.5) legend(200,bottom+63,"SPACE aktiv",spaceInk,110);
            if (p.phase) legend(377,bottom+63,"PHASE aktiv",action,110);
        }
        String msg;
        if (!live) msg=show?String(u8"Neue Einstellungen ab dem nächsten Trigger. Letzte Eingänge sichtbar."):String(u8"Warte auf einen vollständigen Schlag.");
        else if (spaceView()) {
            int active=0;
            for (int i=0;i<trace->count;++i) active+=trace->data[i].space>0;
            msg=fx.value(SpaceOn)<.5 ? "SPACE aus" : active ? String::fromUTF8("SPACE   /   Überlappung bearbeitet") : "SPACE   /   Kein Eingriff";
        } else if (!phaseView()) {
            msg="DUCK   /   Fade "+ms(p.duck.attack)+String::fromUTF8("     ·     B1 ")+ms(p.duck.b1);
        } else {
            msg=p.phase==0?String("PHASE aus"):p.phase==1?String("Manuell"):fx.controls[GuardStrategy]->getText(float(trace->strategy)*.5f,32);
            if (trace->confirmations>0 && trace->confirmations<3)
                msg+="  "+String(trace->confirmations)+" / 3";
            if (trace->verdict)
                msg+=String(u8"   ·   ")+(trace->verdict<0?"Gegenphase am Eingang":"Eingangsphase passt")+" bei "+ms(trace->detected);
            else if (p.phase==2) msg+=String(u8"   /   Keine sichere Entscheidung");
            if (trace->first>=0) msg+=String(u8"   ·   Korrektur ab ")+ms(trace->first)+String(u8" für ")+ms(trace->applied);
            else msg+=String(u8"   ·   Keine Korrektur");
        }
        label(g,{22,bottom+77,w-173,23},msg,14,milk,true);
        String status=isFrozen()?"Gehalten":live?"Letzter Schlag":"";
        if (phaseView() && live) {
            const auto quality=review.current()->reading;
            status=quality==PhaseTake::Reading::ok?String(u8"Sub  ·  Mono"):
                   quality==PhaseTake::Reading::shortWindow?String("Fenster zu kurz"):
                   quality==PhaseTake::Reading::noOverlap?String(u8"Zu wenig Überlappung"):String("Summe zu leise");
        }
        label(g,{w-186,bottom+77,164,23},status,14,line,false,Justification::centredRight);
    }
};
} // namespace fusion::ui
