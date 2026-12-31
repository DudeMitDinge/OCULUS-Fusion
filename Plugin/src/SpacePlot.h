#pragma once
#include "Controls.h"
#include "Spectrum.h"

namespace fusion::ui {
class SpacePlot final : public Component, public SettableTooltipClient {
    Plugin& fx;
    std::array<Label,2> edge;
    Spectrum meter;
    static constexpr int x0=65,x1=1005,top=99;
    int base=283;
    static float map(double hz) {return float(x0+(x1-x0)*Spectrum::position(hz));}
    static float xx(int i) {return float(x0)+float(x1-x0)*i/(Spectrum::bins-1);}
    static String value(double f,int places=1) {return String(f,places).replaceCharacter('.',',');}
    static String hz(double f) {return value(f)+" Hz";}
    static String gain(float db) {return (db<.05f?String("0,0"):String(u8"−")+value(db))+" dB";}
    int dragging=-1,over=-1;
    double initial=0;
    float pointer=-1;
    bool frozen=false;
    static int param(int i) {return i?High:Low;}
    int grip(Point<float> p) const {
        if (p.y<top-13 || p.y>base+3 || frozen) return -1;
        const auto l=std::abs(p.x-map(fx.value(Low))),r=std::abs(p.x-map(fx.value(High)));
        return std::min(l,r)<=12?(l<r?0:1):-1;
    }
    void end() {
        if (dragging>=0) fx.controls[param(dragging)]->endChangeGesture();
        dragging=-1;
    }
    void clearHover() {
        pointer=-1;over=-1;setTooltip({});setMouseCursor(MouseCursor::NormalCursor);
    }
    void drawInput(Graphics& g,const Spectrum::Values& data,Colour col,float opacity) {
        Path p;
        for (int i=0;i<Spectrum::bins;++i) {
            const float y=top+(base-top)*std::clamp(-data[i]/60.f,0.f,1.f);
            if (!i) p.startNewSubPath(xx(i),y);else p.lineTo(xx(i),y);
        }
        linePath(g,p,col,1.8f);
        p.lineTo(x1,base);p.lineTo(x0,base);p.closeSubPath();
        g.setGradientFill(ColourGradient(col.withAlpha(opacity),0,top,col.withAlpha(.025f),0,base,false));
        g.fillPath(p);
    }
    void drawCut(Graphics& g,const Spectrum::Curve& cut,bool reference,float range,float opacity=1.f) {
        if (cut.maxCut()<.05f) return;
        Path p;
        for (int i=0;i<Spectrum::bins;++i) {
            const float y=top+(base-top)*std::min(cut.db[i]/range,1.f);
            if (!i) p.startNewSubPath(xx(i),y);else p.lineTo(xx(i),y);
        }
        if (reference) {
            const float intervals[]{4,5};
            Path dashed;PathStrokeType(1.6f).createDashedStroke(dashed,p,intervals,2);
            g.setColour(sky.withAlpha(.86f));g.fillPath(dashed);
            float x=xx(cut.index),y=top+(base-top)*std::min(cut.maxCut()/range,1.f);
            g.setColour(panel);g.fillEllipse(x-4,y-4,8,8);
            g.setColour(sky);g.drawEllipse(x-3.5f,y-3.5f,7,7,1.8f);
        } else {
            linePath(g,p,panel.withAlpha(opacity),4.7f);linePath(g,p,sky.withAlpha(opacity),2.7f);
            p.lineTo(x1,top);p.lineTo(x0,top);p.closeSubPath();
            g.setGradientFill(ColourGradient(sky.withAlpha(.36f*opacity),0,top,blue.withAlpha(.1f*opacity),0,base,false));
            g.fillPath(p);
        }
    }
    double lastFrame=0,lastSync=0,lastPoll=0;
    void readMeter(double now) {
        const double elapsed=lastPoll>0 && getPeer()?std::max(0.,now-lastPoll):0.;
        lastPoll=now;
        const bool active=fx.value(SpaceOn)>.5 && fx.value(Bypass)<.5 && fx.value(SpaceMix)>0;
        meter.update(fx.meter,fx.scope.resets.load(),60000./fx.scope.tempo.load(),isVisible(),frozen,active,elapsed);
    }
    // Follow the screen instead of the slower control timer. Drop whole
    // refreshes only on very fast displays. A host without vblank falls back
    // to the normal timer. Never run two animations or touch the audio path.
    VBlankAttachment frames{this,[this](double stamp) {
        if (!isShowing() || frozen || (stamp>=lastSync && stamp-lastSync<.010)) return;
        lastSync=stamp;
        lastFrame=Time::getMillisecondCounterHiRes();
        readMeter(lastFrame);
        repaint(0,89,getWidth(),getHeight()-89);
    }};
public:
    explicit SpacePlot(Plugin& processor):fx(processor) {
        setComponentID("SpacePlot");setName("SPACE");
        for (int i=0;i<2;++i) {
            auto& field=edge[i];
            field.setComponentID(i?"SpectrumHigh":"SpectrumLow");
            field.setName(i?String(u8"SPACE  ·  Obergrenze"):String(u8"SPACE  ·  Untergrenze"));
            field.setTooltip(i?String(u8"Höchster Messpunkt. Ziehe die rechte Grenze oder gib die Frequenz in Hz ein."):
                               String(u8"Tiefster Messpunkt. Ziehe die linke Grenze oder gib die Frequenz in Hz ein."));
            field.setBounds(i?929:799,56,103,30);
            editable(field);field.setJustificationType(Justification::centred);field.setFont(digits(16));
            field.setColour(Label::textColourId,sky);
            field.onTextChange=[this,i] {
                auto* par=fx.controls[param(i)];
                auto text=edge[i].getText();
                if (numeric(text)) setValue(par,par->getValueForText(text));
                syncFields();
            };
            addAndMakeVisible(field);
        }
    }
    ~SpacePlot() override {end();}
    void resized() override {
        base=std::max(top+1,getHeight()-91);
        clearHover();
    }
    void syncFields() {
        for (int i=0;i<2;++i) if (!edge[i].isBeingEdited())
            edge[i].setText(hz(fx.value(param(i))),dontSendNotification);
    }
    void update(bool hold) {
        if (hold && !frozen) {end();clearHover();}
        const bool change=frozen!=hold;
        frozen=hold;
        const auto now=Time::getMillisecondCounterHiRes();
        if (change || frozen || !isShowing() || !lastFrame || now-lastFrame>55.) readMeter(now);
        if (!isVisible()) return;
        syncFields();repaint();
    }
    const Spectrum::View& view() const {return meter.shown;}
    void visibilityChanged() override {
        lastSync=lastFrame=0;
        if (!isVisible()) {end();clearHover();}
    }
    void mouseExit(const MouseEvent&) override {clearHover();repaint();}
    void mouseMove(const MouseEvent& e) override {
        over=grip(e.position);
        pointer=e.x>=x0 && e.x<=x1 && e.y>=top && e.y<=base ? e.position.x:-1;
        setMouseCursor(over>=0?MouseCursor::LeftRightResizeCursor:pointer>0?MouseCursor::CrosshairCursor:MouseCursor::NormalCursor);
        setTooltip(over>=0?String(u8"Grenze nach links oder rechts ziehen. Mit Umschalt stellst du die Frequenz feiner ein."):String());
        repaint();
    }
    void mouseDown(const MouseEvent& e) override {
        end();
        if (!e.mods.isLeftButtonDown()) return;
        dragging=grip(e.position);
        if (dragging>=0) {
            initial=fx.value(param(dragging));
            fx.controls[param(dragging)]->beginChangeGesture();
        }
    }
    void mouseDrag(const MouseEvent& e) override {
        if (dragging<0) return;
        auto* par=fx.controls[param(dragging)];
        const double dx=e.getDistanceFromDragStartX()*(e.mods.isShiftDown()?.1:1.)/(x1-x0);
        const auto freq=Spectrum::hz(Spectrum::position(initial)+dx);
        par->setValueNotifyingHost(par->convertTo0to1(float(std::round(freq*10)*.1)));
        pointer=map(fx.value(param(dragging)));syncFields();repaint();
    }
    void mouseUp(const MouseEvent& e) override {end();mouseMove(e);}
    void mouseDoubleClick(const MouseEvent& e) override {
        const int i=grip(e.position);
        if (i>=0) {end();auto* p=fx.controls[param(i)];setValue(p,p->getDefaultValue());}
    }
    void paint(Graphics& g) override {
        const auto& s=view();
        const auto peak=s.peak.maxCut();
        const auto live=s.live.maxCut();
        const int interval=s.interval;
        const bool cut=live>=.05f,hold=peak>=.05f;
        const auto a=map(fx.value(Low)),b=map(fx.value(High));
        const auto plot=Rectangle<float>(x0,top,x1-x0,base-top);
        auto key=[&](int x,String name,Colour c,int type) {
            g.setColour(c);
            if (type==2) {for(int j=0;j<3;++j)g.fillRect(x+8*j,70,5,2);}
            else g.fillRoundedRectangle(float(x),type==1?69.f:68.f,21,type?3.f:5.f,1.5f);
            label(g,{x+30,56,153,29},name,15.5f,c,true);
        };
        key(27,"Kick",orange,0);key(126,"Bass",mint,0);
        key(233,String(u8"Absenkung geglättet"),sky,1);key(434,"Maximum",sky,2);
        label(g,{620,56,167,29},"Frequenzbereich",15.5f,milk,true,Justification::centredRight);
        for (auto& f:edge) well(g,f.getBounds().toFloat(),sky,true,f.isMouseOver(true) || f.isBeingEdited());
        g.setColour(line);g.fillRect(909,70,12,1);
        fill(g,plot,5,Colour(0xff081115),Colour(0xff142127));
        g.setColour(sky.withAlpha(.067f));g.fillRect(a,float(top),b-a,float(base-top));
        for (int i=0;i<=6;++i) {
            int y=top+i*(base-top)/6;
            g.setColour(line.withAlpha(i?.135f:.6f));g.drawHorizontalLine(y,x0,x1);
            reading(g,{5,y-10,50,21},i?String(-10*i):String("dBFS"),14.7f,line);
            reading(g,{x1+10,y-10,53,21},i?String(-interval*i):String("0 dB"),14.7f,sky,Justification::centredLeft);
        }
        for (int f:{20,30,40,50,60,80,100,150,200,300,400}) {
            const int x=roundToInt(map(f));
            g.setColour(line.withAlpha(.13f));g.drawVerticalLine(x,top,base);
            reading(g,{x-34,base+4,68,24},String(f)+(f==400?" Hz":""),14.7f,line,Justification::centred);
        }
        {
            Graphics::ScopedSaveState save(g);g.reduceClipRegion(plot.toNearestInt().expanded(0,2));
            if (s.ready) {drawInput(g,s.kick,orange,.39f);drawInput(g,s.bass,mint,.32f);}
            drawCut(g,s.peak,true,float(interval*6));
            const float fading=s.display.maxCut()>.05f?std::clamp(live/s.display.maxCut(),0.f,1.f):1.f;
            drawCut(g,s.display,false,float(interval*6),.61f+.39f*fading);
            g.setColour(sky.withAlpha(cut?1.f:.55f));g.fillRect(float(x0),float(top)-.75f,float(x1-x0),1.5f);
        }
        for (int i=0;i<2;++i) {
            const float x=i?b:a;
            const auto c=dragging==i || over==i?milk:sky;
            g.setColour(c.withAlpha(.76f));g.drawVerticalLine(roundToInt(x),top-2,base);
            if (!frozen) {
                Path p;p.startNewSubPath(x-8,top-6);p.lineTo(x+8,top-6);p.lineTo(x+8,top+3);p.lineTo(x,top+10);p.lineTo(x-8,top+3);p.closeSubPath();
                g.setColour(c);g.fillPath(p);
                g.setColour(panel);g.fillRect(x-3,top-2.f,6.f,1.5f);
            }
        }
        if (!s.ready) label(g,{x0,(top+base)/2-21,x1-x0,42},"Warte auf Audiosignal",19,line,true,Justification::centred);
        const auto readout=[&](int x,int width,String title,String data,Colour c){
            label(g,{x,base+36,width,19},title,14,line,true);
            reading(g,{x,base+56,width,24},data,17.f,c,Justification::centredLeft);
        };
        if (pointer>=0 && s.ready) {
            const auto f=std::clamp((pointer-x0)/(x1-x0),0.f,1.f);
            const int i=roundToInt(f*(Spectrum::bins-1));
            g.setColour(milk.withAlpha(.86f));g.drawVerticalLine(roundToInt(pointer),top,base);
            readout(30,165,"Frequenz",hz(Spectrum::hz(f)),milk);
            readout(215,187,"Kick",value(s.kick[i])+" dBFS",orange);
            readout(406,188,"Bass",value(s.bass[i])+" dBFS",mint);
            readout(608,179,"Filter jetzt",gain(s.live.db[i]),sky);
            readout(797,238,"Maximum",gain(s.peak.db[i]),sky);
        } else {
            String state=frozen?"Gehalten":fx.value(Bypass)>.5?"Bypass":cut?"SPACE senkt ab":fx.value(SpaceOn)<.5?"SPACE aus":
                fx.value(SpaceMix)==0?String(u8"Stärke auf 0 %"):(hold || s.display.maxCut()>=.05f)?"Eingriff beendet":
                fx.scope.hits.load()==0?"Warte auf Trigger":String(u8"Keine Absenkung");
            label(g,{27,base+36,350,43},state,19,cut?sky:milk,true);
            readout(393,245,frozen?"Filter im Standbild":"Filter jetzt",cut?gain(live)+"  /  "+hz(s.live.focus()):gain(live),sky);
            readout(652,371,"Maximum im Schlag",hold?gain(peak)+"  /  "+hz(s.peak.focus()):String(u8"–"),hold?sky:line);
        }
    }
};
} // namespace fusion::ui
