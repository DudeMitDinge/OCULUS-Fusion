#pragma once
#include "Plugin.h"
#include "PhasePitch.h"
#include "SurfaceArt.h"

namespace fusion::ui {
inline void setValue(RangedAudioParameter* p,float value) {
    p->beginChangeGesture();
    p->setValueNotifyingHost(jlimit(0.f,1.f,value));
    p->endChangeGesture();
}

enum class Page { duck, phase, space };

inline String ms(double t) {return String(t,2).replaceCharacter('.',',')+" ms";}
inline String percent(double v) {return String(v,2).replaceCharacter('.',',')+" %";}
inline bool numeric(String s) {
    for (auto unit:{"ms","%","Hz","dB","deg"}) if (s.endsWithIgnoreCase(unit)) s=s.dropLastCharacters(int(std::strlen(unit))).trimEnd();
    s=s.trim().replaceCharacter(',','.');
    if (s.startsWithChar('-') || s.startsWithChar('+')) s=s.substring(1);
    return s.containsAnyOf("0123456789") && s.containsOnly("0123456789.") &&
        !s.fromFirstOccurrenceOf(".",false,false).contains(".") && std::isfinite(s.getDoubleValue());
}

class Chip final : public TextButton {
public:
    Colour highlight=teal;
    bool dark=false, section=false, processing=false;
    bool tab=false,quiet=false;
    int group=0;
    void segment(int i,int n) {group=i==0?1:i==n-1?3:2;}
    String status;
    void paintButton(Graphics& g,bool over,bool pressed) override {
        const auto bounds=getLocalBounds();
        const auto hot=lightFor(highlight);
        const bool on=getToggleState();
        if (getComponentID()=="Focus") {
            const auto c=on?highlight:ink;
            if (over || on) {
                g.setColour(c.withAlpha(over?.14f:.08f));g.fillRoundedRectangle(bounds.toFloat().reduced(2),6);
            }
            Path p;
            for (float dx:{-1.f,1.f}) for (float dy:{-1.f,1.f}) {
                const float x=bounds.getCentreX()+dx*(on?3.f:8.f),y=bounds.getCentreY()+dy*(on?3.f:8.f);
                const float arm=on?5.f:-5.f;
                p.startNewSubPath(x+dx*arm,y);p.lineTo(x,y);p.lineTo(x,y+dy*arm);
            }
            linePath(g,p,c,1.85f);
        } else if (getComponentID()=="TriggerMenu") {
            if (over) {
                g.setColour(highlight.withAlpha(.075f));g.fillRoundedRectangle(bounds.toFloat(),6);
            }
            ringLight(g,{12,14},4.25f,highlight,processing);
            label(g,{24,1,83,26},getButtonText(),16.6f,ink,true);
            icon(g,on?Symbol::expand:Symbol::collapse,108,8,13,muted);
            reading(g,{6,26,122,26},status,16.3f,muted,Justification::centredLeft);
        } else if (getComponentID()=="Tooltips") {
            const auto c=on?teal:muted;
            auto r=bounds.toFloat().reduced(5);
            r=r.reduced(2);
            if (over || on) {g.setColour(on?teal:teal.withAlpha(.12f));g.fillEllipse(r);}
            g.setColour(c);g.drawEllipse(r,1.5f);
            label(g,bounds.translated(0,pressed?1:0),"?",18,on?milk:c,true,Justification::centred);
        } else if (tab) {
            const auto col=on?hot:over?milk:line;
            label(g,bounds.translated(0,-2),getButtonText(),16.5f,col,true,Justification::centred);
            if (on || over) {
                g.setColour(col.withAlpha(on?1.f:.4f));
                g.fillRoundedRectangle(8.f,float(getHeight()-3),float(getWidth()-16),on?2.5f:1.f,1.f);
            }
        } else if (quiet) {
            if (over || on) {
                g.setColour(highlight.withAlpha(on?.12f:.07f));
                g.fillRoundedRectangle(bounds.toFloat().reduced(1.5f,2),5);
            }
            label(g,bounds.translated(0,pressed?1:0),getButtonText(),16.4f,
                  on?highlight:over?ink:muted,on||over,Justification::centred);
        } else if (group) {
            auto a=bounds.toFloat().reduced(0,1);
            auto bg=dark?Colour(0xff26353c):Colour(0xffe6ddd1);
            auto paint=[&](Colour tint,float inset) {
                auto b=a.reduced(inset);
                Path p;p.addRoundedRectangle(b.getX(),b.getY(),b.getWidth(),b.getHeight(),6,6,
                    group==1,group==3,group==1,group==3);
                g.setColour(tint);g.fillPath(p);
            };
            paint(over?bg.interpolatedWith(highlight,.13f):bg,0);
            if (on) paint(dark?bg.interpolatedWith(hot,.16f):highlight,.8f);
            label(g,bounds.translated(0,pressed?1:0),getButtonText(),16,
                  on?(dark?hot:milk):dark?(over?milk:line):ink,on || over,Justification::centred);
        } else if (section) {
            const int tab=getButtonText()=="DUCK"?0:getButtonText()=="PHASE"?1:2;
            moduleSelector(g,getLocalBounds(),getButtonText(),tab,highlight,getToggleState(),processing,over,pressed);
        } else {
            keycap(g,getLocalBounds(),getComponentID(),getButtonText(),highlight,dark,getToggleState(),over,pressed);
        }
        if (hasKeyboardFocus(false))
            focusMark(g,getLocalBounds().toFloat(),dark||getToggleState()?gold:highlight);
    }
};

inline void editable(Label& value) {
    value.setEditable(true,true,false);
    value.setMouseCursor(MouseCursor::IBeamCursor);
    value.setColour(Label::backgroundWhenEditingColourId,sand::paper);
    value.setColour(Label::textWhenEditingColourId,ink);
    value.setColour(TextEditor::textColourId,ink);
    value.setColour(TextEditor::highlightColourId,teal);
    value.setColour(TextEditor::backgroundColourId,sand::paper);
    value.setColour(TextEditor::focusedOutlineColourId,teal);
    value.onEditorShow=[&value] {
        auto* e=value.getCurrentTextEditor();
        e->setJustification(Justification::centred);
        e->selectAll();
    };
}

struct EntryStep : Button {
    int sign;
    explicit EntryStep(int d) : Button(d<0?"Halbton tiefer":String(u8"Halbton höher")),sign(d) {
        setComponentID(d<0?"CentreDown":"CentreUp");
        setMouseCursor(MouseCursor::PointingHandCursor);
    }
    void paintButton(Graphics& g,bool over,bool down) override {
        const auto c=getLocalBounds().toFloat().getCentre();
        if (over && isEnabled()) {
            g.setColour(violet.withAlpha(down?.17f:.09f));
            g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(1),5);
        }
        Path p;p.startNewSubPath(c.x-sign*2,c.y-4);
        p.lineTo(c.x+sign*2,c.y);p.lineTo(c.x-sign*2,c.y+4);
        linePath(g,p,violet.withAlpha(isEnabled()?1.f:.25f),1.65f);
        if (hasKeyboardFocus(false)) focusMark(g,getLocalBounds().toFloat(),violet);
    }
};

// One visible centre frequency. The original host lane still spans 35–140 Hz.
// A second, normally silent trim covers 24–35 Hz without rescaling old automation.
class CentreEntry {
    Plugin& fx;
    Label& number;
    Label note;
    EntryStep down{-1},up{1};
    float last=-1;
    double warnUntil=0;
    bool mainGesture=false,trimGesture=false;
    void change(int id,float hz,bool drag) {
        auto* p=fx.controls[id];
        const float value=p->convertTo0to1(hz);
        if (p->getValue()==value) return;
        if (!drag) {setValue(p,value);return;}
        bool& active=id==Centre?mainGesture:trimGesture;
        if (!active) {p->beginChangeGesture();active=true;}
        p->setValueNotifyingHost(value);
    }
    void apply(double hz,bool drag=false) {
        warnUntil=0;last=-1;
        const double base=std::max(hz,pitch::split);
        change(Centre,float(base),drag);
        change(CentreTrim,float(hz-base),drag);
        sync();
    }
    void enter(String text) {
        double f=0.;
        bool parsed=pitch::parse(text,f);
        if (parsed && pitch::valid(f)) {apply(f);return;}
        warnUntil=Time::getMillisecondCounterHiRes()+1800.;
        last=-1;sync();
        note.setColour(Label::textColourId,amber);
        note.setText(parsed?"24-140 Hz":"z. B. A#0",dontSendNotification);
    }
public:
    CentreEntry(Component& parent,Plugin& processor,Label& value) : fx(processor),number(value) {
        note.setComponentID("centre.note");note.setName("Mitte in Noten");
        note.setJustificationType(Justification::centred);
        note.setBorderSize(BorderSize<int>(0));editable(note);
        number.setName("Mitte in Hz");
        note.onTextChange=[this]{enter(note.getText());};
        number.onTextChange=[this]{enter(number.getText());};
        for (auto* b:{&down,&up}) {
            b->onClick=[this,b]{step(b->sign);};
            parent.addAndMakeVisible(*b);
        }
        parent.addAndMakeVisible(note);
    }
    ~CentreEntry() {end();}
    void end() {
        if (mainGesture) fx.controls[Centre]->endChangeGesture();
        if (trimGesture) fx.controls[CentreTrim]->endChangeGesture();
        mainGesture=trimGesture=false;
    }
    void step(int direction) {
        const double f=pitch::hz(pitch::adjacent(fx.centreHz(),direction));
        if (pitch::valid(f)) apply(f);
    }
    void reset() {apply(60.);}
    float position() const {return float((fx.centreHz()-pitch::low)/(pitch::high-pitch::low));}
    void move(float pos,bool drag) {apply(pitch::low+std::clamp(pos,0.f,1.f)*(pitch::high-pitch::low),drag);}
    void resized() {
        down.setBounds(56,0,24,27);note.setBounds(80,0,86,27);up.setBounds(166,0,24,27);
    }
    bool overNote(Point<int> pos) const {return note.getBounds().contains(pos);}
    void paint(Graphics& g) const {
        well(g,{56.f,0.f,134.f,27.f},violet,false,note.isBeingEdited() || note.isMouseOver(true));
    }
    void sync() {
        if (number.isBeingEdited() || note.isBeingEdited()) return;
        const float hz=fx.centreHz();
        if (hz==last && (!warnUntil || Time::getMillisecondCounterHiRes()<warnUntil)) return;
        if (last>=0) warnUntil=0;
        last=hz;
        const auto text=pitch::display(hz);
        note.setFont(digits(text.length()>4 || warnUntil?15.f:17.5f));
        note.setColour(Label::textColourId,violet);
        note.setText(text,dontSendNotification);
        number.setText(String(hz,2).replaceCharacter('.',',')+" Hz",dontSendNotification);
        for (auto* b:{&down,&up}) b->setEnabled(pitch::valid(pitch::hz(pitch::adjacent(hz,b->sign))));
        number.getParentComponent()->repaint();
    }
};

// Hz is a full bandwidth. HT is an equal interval on each side of the
// centre. Each unit remembers its own value, including after host recall.
class WidthEntry {
    Plugin& fx;
    Label& number;
    Chip ht,hz;
    EntryStep down{-1},up{1};
    float last=-1;
    int mode=-1;
    double warnUntil=0;
    bool useNotes() const {return fx.value(WidthUnit)>.5f;}
    void select(bool notes) {
        warnUntil=0;last=-1;
        if (notes!=useNotes()) setValue(fx.controls[WidthUnit],notes?1.f:0.f);
        sync();
    }
    void apply(bool notes,float value) {
        auto* p=fx.controls[notes?PhaseRadius:Width];
        auto normal=p->convertTo0to1(value);
        if (normal!=p->getValue()) setValue(p,normal);
        select(notes);
    }
    void enter(String text) {
        auto s=text.trim().replaceCharacter(',','.');
        bool notes=useNotes();
        if (s.endsWithIgnoreCase("HT") || s.endsWithIgnoreCase("st") || s.endsWithIgnoreCase("Hz")) {
            notes=!s.endsWithIgnoreCase("Hz");
            s=s.dropLastCharacters(2).trimEnd();
        }
        if (s.startsWith(String(u8"±")) || s.startsWith("+/-")) {
            notes=true;
            s=s.substring(s.startsWith("+/-")?3:1).trimStart();
        }
        double x=0;
        if (pitch::decimal(s,x) && (notes ? x>=.5 && x<=24. && x*2==std::round(x*2)
                                         : x>=20. && x<=130.)) {
            apply(notes,float(x));return;
        }
        warnUntil=Time::getMillisecondCounterHiRes()+1600.;
        last=-1;sync();
        number.setColour(Label::textColourId,amber);
        number.setText(notes?"0,5-24 HT":"20-130 Hz",dontSendNotification);
    }
public:
    WidthEntry(Component& parent,Plugin& processor,Label& value) : fx(processor),number(value) {
        for (auto* b:{&ht,&hz}) {
            const bool notes=b==&ht;
            b->setComponentID(notes?"WidthHT":"WidthHz");
            b->setName(notes?String(u8"Halbtöne je Seite"):"Gesamtbreite in Hz");
            b->setButtonText(notes?"HT":"Hz");
            b->highlight=violet;
            b->segment(notes?0:1,2);
            b->onClick=[this,notes]{select(notes);};
            parent.addAndMakeVisible(*b);
        }
        for (auto* b:{&down,&up}) {
            b->setComponentID(b==&down?"WidthDown":"WidthUp");
            b->setName(b==&down?"Schmaler":"Breiter");
            b->onClick=[this,b]{step(b->sign,false);};
            parent.addAndMakeVisible(*b);
        }
        number.setName("Breite");
        number.onTextChange=[this]{enter(number.getText());};
    }
    RangedAudioParameter* active() const {return fx.controls[useNotes()?PhaseRadius:Width];}
    float position() const {return active()->getValue();}
    void step(int direction,bool fine) {
        const bool notes=useNotes();
        const auto v=fx.value(notes?PhaseRadius:Width);
        float next=v+direction*(fine?(notes?.5f:.1f):1.f);
        if (notes && v==.5f && direction>0) next=1.f;
        apply(notes,next);
    }
    void reset() {
        auto* p=active();setValue(p,p->getDefaultValue());sync();
    }
    void resized() {
        ht.setBounds(56,-1,45,29);hz.setBounds(101,-1,45,29);
        down.setBounds(155,0,24,27);number.setBounds(179,0,100,27);up.setBounds(279,0,24,27);
    }
    void paint(Graphics& g) const {
        well(g,{155.f,0.f,148.f,27.f},violet,false,number.isBeingEdited() || number.isMouseOver(true));
    }
    void sync() {
        if (number.isBeingEdited()) return;
        const bool notes=useNotes();
        const auto x=fx.value(notes?PhaseRadius:Width);
        if (x==last && mode==int(notes) && (!warnUntil || Time::getMillisecondCounterHiRes()<warnUntil)) return;
        if (last>=0) warnUntil=0;
        last=x;mode=int(notes);
        ht.setToggleState(notes,dontSendNotification);
        hz.setToggleState(!notes,dontSendNotification);
        const auto value=notes?String(u8"±")+String(x,x==std::floor(x)?0:1)+" HT":String(x,1)+" Hz";
        number.setColour(Label::textColourId,violet);
        number.setText(value.replaceCharacter('.',','),dontSendNotification);
        down.setEnabled(x>(notes?.5f:20.f));
        up.setEnabled(x<(notes?24.f:130.f));
        number.getParentComponent()->repaint();
    }
};

// The UI and the hit detector share the same bounds, including the cutoffs.
inline PhaseBand::Edges displayedBand(const Plugin& fx) {
    const auto band=fx.phaseBand();
    return fx.value(PhaseMode)==1 ? band.manual(fx.getSampleRate()) : band.search;
}
inline void drawPhaseRange(Graphics& g,const Plugin& fx) {
    const auto band=fx.phaseBand();
    const auto bounds=displayedBand(fx);
    const bool manual=fx.value(PhaseMode)==1;
    String title=manual?"Filterband":fx.value(PhaseMode)==2?"Suchbereich":"Bereich";
    if (!manual && band.clipped)
        title=bounds.low==PhaseBand::floorHz ? (bounds.high==PhaseBand::ceilingHz?String(u8"24 – 210 Hz"):"Ab 24 Hz"):"Bis 210 Hz";
    label(g,{392,580,97,25},title,15.5f,muted,true);
    const auto text=pitch::display(bounds.low)+String(u8"  –  ")+pitch::display(bounds.high);
    reading(g,{486,580,209,25},text,16.3f,violet,Justification::centredRight);
}

class Field final : public Component, public SettableTooltipClient {
    RangedAudioParameter* param=nullptr;
    String title;
    Colour colour;
    Label number;
    std::unique_ptr<CentreEntry> centre;
    std::unique_ptr<WidthEntry> widthEntry;
    RangedAudioParameter* dragged=nullptr;
    bool compact=false, dragging=false;
    float start=0, shown=-1;
    void drawAmount(Graphics& g,float p) const {
        const Point<float> c(24.f,27.f);
        constexpr float a=3.88f, b=8.68637f;
        const float angle=a+(b-a)*p;
        const auto accent=isMouseOverOrDragging()?colour.brighter(.17f):colour;
        Path arc,amount;
        arc.addCentredArc(c.x,c.y,18.5f,18.5f,0,a,b,true);
        amount.addCentredArc(c.x,c.y,18.5f,18.5f,0,a,angle,true);
        linePath(g,arc,sand::edge,2.7f);
        if(p>0) linePath(g,amount,accent,2.9f);
        g.setColour(sand::shadow.withAlpha(.13f));g.fillEllipse(c.x-14,c.y-12,28,28);
        g.setGradientFill(ColourGradient(Colour(0xff3d4040),c.x,c.y-14,ink,c.x,c.y+14,false));
        g.fillEllipse(c.x-14,c.y-14,28,28);
        g.setColour(milk);
        g.drawLine(Line<float>(c.getPointOnCircumference(6,angle),c.getPointOnCircumference(12,angle)),2);
        label(g,{54,1,getWidth()-54,24},title,17.f,ink,true);
        if (number.isMouseOver(true) || number.isBeingEdited()) {
            g.setColour(accent);g.drawHorizontalLine(51,54.f,float(getWidth()-6));
        }
    }
public:
    String helpTitle() const {
        if (param->paramID=="fusion") return "FUSION";
        const auto section=colour==violet?"PHASE":colour==blue?"SPACE":param->paramID=="threshold"?"Trigger":"DUCK";
        return String(section)+String(u8"  ·  ")+title;
    }
    Colour helpColour() const {return lightFor(colour);}
    void explain(const String& tip) {setTooltip(tip);number.setTooltip(tip);}
    void bind(Plugin& processor,int id,String caption,Colour c,String tip) {
        param=processor.controls[id];
        setComponentID(param->paramID); setName(param->getName(80));
        title=caption; colour=c;
        compact=id==Fusion || id==Depth || id==PhaseMix || id==SpaceMix || id==Release || id==Angle;
        explain(tip);
        setMouseCursor(MouseCursor::DraggingHandCursor);
        number.setComponentID(param->paramID+".value");
        number.setFont(digits(compact?18.f:16.7f));
        number.setJustificationType(compact?Justification::centredLeft:Justification::centred);
        number.setColour(Label::textColourId,colour);
        number.setBorderSize(BorderSize<int>(0));
        editable(number);
        number.onTextChange=[this]{
            if (numeric(number.getText()))
                setValue(param,param->getValueForText(number.getText()));
            shown=-1; sync();
        };
        addAndMakeVisible(number);
        if (id==Width) widthEntry=std::make_unique<WidthEntry>(*this,processor,number);
        if (id==Centre) centre=std::make_unique<CentreEntry>(*this,processor,number);
        sync();
    }
    void resized() override {
        if (compact) number.setBounds(54,24,getWidth()-57,27);
        else {
            int w=std::min(104,getWidth()/2);
            number.setBounds(getWidth()-w,0,w,27);
            if (centre) centre->resized();
            if (widthEntry) widthEntry->resized();
        }
    }
    void sync() {
        if (widthEntry) {widthEntry->sync();return;}
        if (centre) {centre->sync();return;}
        if (number.isBeingEdited() || shown==param->getValue()) return;
        shown=param->getValue();
        number.setText(param->getText(shown,40).replaceCharacter('.',','),dontSendNotification);
        repaint();
    }
    void paint(Graphics& g) override {
        const auto p=centre?centre->position():widthEntry?widthEntry->position():param->getValue();
        if (compact) {drawAmount(g,p);return;}
        label(g,{0,0,getWidth()-number.getWidth()-2,27},title,17,ink,true);
        if (centre) centre->paint(g);
        const auto box=number.getBounds().toFloat();
        if (widthEntry) widthEntry->paint(g);
        else well(g,box,colour,false,number.isMouseOver(true) || number.isBeingEdited());
        sliderArt(g,float(getWidth()),43,p,colour,isMouseOverOrDragging(),param->paramID=="offset" || param->paramID=="angle");
    }
    void mouseEnter(const MouseEvent&) override {repaint();}
    void mouseExit(const MouseEvent&) override {repaint();}
    void visibilityChanged() override {
        if (!isVisible()) endDrag();
    }
    void endDrag() {
        if (!dragging) return;
        if (centre) centre->end();else dragged->endChangeGesture();
        dragged=nullptr;
        dragging=false;
    }
    ~Field() override {endDrag();}
    void mouseDown(const MouseEvent& e) override {
        if (!param || e.getNumberOfClicks()>1) return;
        dragged=widthEntry?widthEntry->active():param;
        start=centre?centre->position():dragged->getValue(); dragging=true;
        if (!centre) dragged->beginChangeGesture();
        if (!compact && !e.mods.isShiftDown() && e.y>=29) {
            start=std::clamp((e.x-8.f)/(getWidth()-16),0.f,1.f);
            if (centre) centre->move(start,true);
            else {dragged->setValueNotifyingHost(start);sync();}
        }
    }
    void mouseDrag(const MouseEvent& e) override {
        if (!dragging) return;
        const float delta=compact ? (e.getDistanceFromDragStartX()-e.getDistanceFromDragStartY())/170.f
                                 : float(e.getDistanceFromDragStartX())/(getWidth()-16);
        const auto next=std::clamp(start+delta*(e.mods.isShiftDown()?.1f:1.f),0.f,1.f);
        if (centre) centre->move(next,true);
        else {dragged->setValueNotifyingHost(next);sync();}
    }
    void mouseUp(const MouseEvent&) override {
        endDrag();
    }
    void mouseDoubleClick(const MouseEvent&) override {
        if (widthEntry) widthEntry->reset();
        else if (centre) centre->reset();
        else {setValue(param,param->getDefaultValue());sync();}
    }
    void mouseWheelMove(const MouseEvent& e,const MouseWheelDetails& w) override {
        if (dragging || w.deltaY==0) return;
        const int direction=w.deltaY>0?1:-1;
        if (widthEntry) {widthEntry->step(direction,e.mods.isShiftDown());return;}
        const float delta=direction*(e.mods.isShiftDown()?.001f:.01f);
        if (centre) {
            if (centre->overNote(e.getPosition())) centre->step(direction);
            else centre->move(centre->position()+delta,false);
            return;
        }
        setValue(param,param->getValue()+delta);
        sync();
    }
};
} // namespace fusion::ui
