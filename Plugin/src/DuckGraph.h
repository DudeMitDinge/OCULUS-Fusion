#pragma once
#include "CurvePicker.h"

namespace fusion::ui {
struct DuckPreview {
    ClockPlan plan;
    Timing clock;
    DuckAxis axis;
    Drawing line;
    Curve shape;
    DrawnContour envelope;
    double fusion,depth;
    bool bypass;
    explicit DuckPreview(const Plugin& fx) : plan(fx.preview()),clock(plan.duck),axis(plan),
        line(fx.drawing()),shape(fx.curve()),fusion(fx.value(Fusion)*.01),
        depth(fx.value(Depth)*.01),bypass(fx.value(Bypass)>.5) {
        envelope.prepare(line,plan,shape);
    }
    double gain(double t) const noexcept {
        return bypass?1.:1.-depth*(1.-envelope.gain(clock,shape,t,fusion));
    }
    bool differs() const noexcept {return bypass || depth<.999999 || fusion<.999999;}
    double time(int i) const noexcept {return envelope.knots[i].time;}
    double level(int i) const noexcept {return envelope.knots[i].level;}
};

class DuckGraph final : public Component, public SettableTooltipClient {
    Plugin& fx;
    Label number,when;
    Chip prev,next,detail,plus,remove,back,forward,forms,snap;
    CurvePicker picker;
    const Trace* trace=nullptr;
    static constexpr int x0=72,x1=1040,span=x1-x0;
    int top=118,base=282;
    int kickMid() const {return (top+42)/2;}
    int selected=3,over=-1,handle=-1,drag=-1,grid=0,rate=-1;
    double viewStart=0,viewSpan=1,period=0;
    bool adding=false;
    enum class Mode { none,node,bend,level,step } mode=Mode::none;
    Point<float> mouse{-100,-100};
    using Edit=CurveEdit;
    Edit initial;
    std::vector<Edit> history,future;
    uint32_t known=0;
    std::array<bool,10> changing{};
    struct Axis {
        double left,width;
        int top,base;
        float map(double ms) const {return x0+span*float((ms-left)/width);}
        double time(float x) const {return left+width*unit((double(x)-x0)/span);}
        float y(double gain) const {return float(base-gain*(base-top));}
        double level(float y) const {return unit(double(base-y)/(base-top));}
        Point<float> dot(const DuckPreview& p,int i) const {return {map(p.time(i)),y(p.level(i))};}
        Point<float> mid(const DuckPreview& p,int i) const {
            auto t=(p.time(i)+p.time(i+1))*.5;
            return {map(t),y(p.envelope.raw(t))};
        }
    };
    Axis range(const DuckPreview& p) const {return {viewStart*p.plan.period,viewSpan*p.plan.period,top,base};}
    bool inPlot(Point<float> pt) const {
        return pt.x>=x0-6 && pt.x<=x1+6 && pt.y>=top-8 && pt.y<=base+8;
    }
    double snapped(double t,const DuckPreview& p,bool fine=false) const {
        return grid && !fine?std::round(t*grid/p.plan.period)*p.plan.period/grid:t;
    }
    Edit read() const {
        Edit s;
        s.d=fx.drawing();s.index=selected;
        for (int j=0;j<10;++j) s.levels[j]=fx.controls[Knot+j]->getValue();
        return s;
    }
    Edit readPreset() const {
        auto s=read();
        for (int i=0;i<Count;++i) if (Edit::setting(i)) s.params[i]=fx.controls[i]->getValue();
        return s;
    }
    Edit readLike(const Edit& target) const {
        auto s=read();
        for (int i=0;i<Count;++i) if (target.params[i]) s.params[i]=fx.controls[i]->getValue();
        return s;
    }
    void apply(const Edit& s,bool gesture=false) {
        if (!s.d.valid()) return;
        bool controlsChanged=false;
        if (!gesture) for (int i=0;i<Count;++i) if (s.params[i] && Edit::setting(i)) {
            if (fx.controls[i]->getValue()==*s.params[i]) continue;
            setValue(fx.controls[i],*s.params[i]);
            controlsChanged=true;
        }
        for (int j=0;j<10;++j) {
            auto* p=fx.controls[Knot+j];
            if (s.levels[j]==p->getValue()) continue;
            if (gesture) {
                if (!changing[j]) {changing[j]=true;p->beginChangeGesture();}
                p->setValueNotifyingHost(s.levels[j]);
            } else setValue(p,s.levels[j]);
        }
        fx.changeDrawing(s.d,!gesture);
        known=fx.drawingRevision.load();
        selected=s.index;
        sync();
        if (controlsChanged && onControlsChanged) onControlsChanged();
    }
    void remember(const Edit& s) {
        if (history.size()>=64) history.erase(history.begin());
        history.push_back(s);future.clear();
    }
    void change(const Edit& s) {
        auto old=readLike(s);
        if (!s.same(old)) {
            // Undo only those controls that were changed by this load.
            for (int i=0;i<Count;++i) if (old.params[i]==s.params[i]) old.params[i].reset();
            remember(old);
        }
        apply(s);
    }
    void travel(bool redo) {
        picker.setVisible(false);finish();
        auto& from=redo?future:history;
        auto& to=redo?history:future;
        if (from.empty()) return;
        const auto e=from.back();
        to.push_back(readLike(e));
        from.pop_back();
        adding=false;over=handle=-1;
        apply(e);
        reveal();
    }
    void finish(bool keep=true) {
        if (mode==Mode::none) return;
        for (int j=0;j<10;++j) if (changing[j]) {
            changing[j]=false;fx.controls[Knot+j]->endChangeGesture();
        }
        mode=Mode::none;drag=-1;
        if (keep) {
            const auto now=read();
            if (!initial.same(now)) remember(initial);
            if (!(initial.d==now.d)) fx.updateHostDisplay(AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
        }
    }
    void reveal() {
        if (viewSpan>=1 || !selected) return;
        const DuckPreview p(fx);
        const auto x=p.time(selected)/p.plan.period;
        if (x<viewStart || x>viewStart+viewSpan) viewStart=std::clamp(x-.5*viewSpan,0.,1.-viewSpan);
        repaint();
    }
    void choose(int dir) {
        if (number.isBeingEdited()) number.hideEditor(false);
        if (when.isBeingEdited()) when.hideEditor(false);
        const int n=fx.drawing().count-2;
        if (n>0) selected=1+(selected-1+dir+n)%n;
        sync();reveal();
    }
    static void setLevel(Edit& s,int i,double level) {
        auto& k=s.d.point[i];
        if (k.profile) k.profile=DuckPoint::curved;
        if (i>0 && s.d.point[i-1].profile) s.d.point[i-1].profile=DuckPoint::curved;
        if (k.source<0) k.level=unit(level);
        else s.levels[k.source]=float(unit(level));
    }
    static void setTime(Edit& s,int i,double t,const DuckPreview& p) {
        const auto lo=s.d.point[i-1].key+Drawing::gap,hi=s.d.point[i+1].key-Drawing::gap;
        if (lo>hi) return;
        const auto margin=std::min(.05,(p.axis.time(hi)-p.axis.time(lo))*.2);
        t=std::clamp(t,p.axis.time(lo)+margin,p.axis.time(hi)-margin);
        s.d.point[i].key=std::clamp(p.axis.position(t),lo,hi);
    }
    void enter(bool time) {
        auto& field=time?when:number;
        const String text=field.getText().replaceCharacter(',','.');
        auto s=read();
        if (selected>0 && selected<s.d.count-1 && numeric(text)) {
            const auto v=text.getDoubleValue();
            if (time) setTime(s,selected,v,DuckPreview(fx)); else setLevel(s,selected,v*.01);
            change(s);reveal();
        }
        sync();
    }
    void erase(int i) {
        auto s=read();
        if (!s.d.erase(i)) return;
        s.index=std::min(i,s.d.count-2);
        adding=false;over=handle=-1;change(s);
    }
    void insert(Point<float> pt,bool fine) {
        const DuckPreview p(fx);const auto a=range(p);
        auto s=read();
        const auto t=snapped(a.time(pt.x),p,fine);
        const int existing=p.envelope.segment(t);
        const auto closest=std::abs(p.time(existing)-t)<std::abs(p.time(existing+1)-t)?existing:existing+1;
        if (std::abs(p.time(closest)-t)<.00001) {
            if (closest>0 && closest<p.line.count-1) {
                setLevel(s,closest,a.level(pt.y));s.index=closest;
                adding=false;change(s);
            }
            return;
        }
        const int at=s.d.add(p.axis.position(t),a.level(pt.y));
        if (at<0) return;
        s.index=at;adding=false;handle=-1;over=at;change(s);
    }
    Mode kind(const DuckPreview& p,int i) const {
        const auto a=range(p);
        if (std::abs(p.level(i+1)-p.level(i))<.002) return Mode::level;
        if (a.map(p.time(i+1))-a.map(p.time(i))<14 && i && i+2<p.line.count) return Mode::step;
        return Mode::bend;
    }
    static bool hasHandle(const DuckPreview& p,const Axis& a,int i) {
        const auto u=a.dot(p,i),w=a.dot(p,i+1),mid=a.mid(p,i);
        return mid.x>x0+7 && mid.x<x1-7 && u.getDistanceFrom(mid)>13 && w.getDistanceFrom(mid)>13;
    }
    void hover(Point<float> pt) {
        over=handle=-1;mouse=pt;
        auto cursor=MouseCursor::NormalCursor;
        Mode grip=Mode::none;
        if (inPlot(pt)) {
            const DuckPreview p(fx);const auto a=range(p);
            float best=10.5f;
            for (int i=1;i<p.line.count-1;++i) {
                const auto k=a.dot(p,i);
                const auto d=k.getDistanceFrom(pt);
                if (d<best && k.x>=x0 && k.x<=x1) {best=d;over=i;}
            }
            if (over<0 && !adding && p.line.count>2) {
                for (int i=0;i<p.line.count-1;++i) if (hasHandle(p,a,i)) {
                    const auto mid=a.mid(p,i);
                    if (pt.getDistanceFrom(mid)<9 ||
                        (kind(p,i)==Mode::level && pt.x>a.dot(p,i).x && pt.x<a.dot(p,i+1).x && std::abs(pt.y-mid.y)<6)) {
                        handle=i;break;
                    }
                }
            }
            if (handle>=0) grip=kind(p,handle);
            cursor=over>=0?MouseCursor::DraggingHandCursor:handle<0?MouseCursor::CrosshairCursor:
                   grip==Mode::step?MouseCursor::LeftRightResizeCursor:MouseCursor::UpDownResizeCursor;
        }
        String tip;
        if (over>0) tip=String(u8"Ziehe den Punkt nach oben für mehr Bass oder seitlich für ein anderes Timing. Doppelklick löscht ihn.");
        else if (handle>=0) {
            if (grip==Mode::step)
                tip=String(u8"Ziehe nach links oder rechts, um beide Punkte der Stufe zusammen zu verschieben.");
            else if (grip==Mode::level)
                tip=String(u8"Ziehe die flache Linie nach oben oder unten, um den Pegel dieses Abschnitts zu ändern.");
            else tip=String(u8"Ziehe den offenen Kreis nach oben oder unten, um die Linie zwischen den beiden Punkten zu biegen.");
        }
        setTooltip(tip);
        setMouseCursor(cursor);repaint();
    }
    void popup(bool gridMenu) {
        over=handle=-1;adding=false;mouse={-100,-100};
        const DuckPreview p(fx);
        picker.open(gridMenu,grid,[&](int id,DrawnContour& out){
            return picker.render(makePreset(id,p),out);
        });
        sync();
    }
    Edit makePreset(int id,const DuckPreview& p) const {
        Edit s=read();s.d=Drawing();s.index=0;
        if (id>=2) {
            s.d.point[0].smooth=true;
            auto at=[&](double t,double y,bool smooth=false) {
                int i=s.d.add(p.axis.position(t),y);
                if (i>0) s.d.point[i].smooth=smooth;
            };
            at(p.clock.attack,0);
            at(p.plan.period*(id==2?.12:.20),0,true);
            at(p.plan.period*(id==2?.29:id==3?.75:.45),1);
            if (id==4) {
                at(p.plan.period*.5,1,true);at(p.plan.period*.55,.18,true);
                at(p.plan.period*.89,1);
            }
            s.index=1;
        }
        return s;
    }
public:
    std::function<void()> onControlsChanged;
    void setGrid(int steps) {grid=steps;sync();}
    void preset(int id) {
        const auto s=makePreset(id,DuckPreview(fx));
        adding=false;full();change(s);
    }
    explicit DuckGraph(Plugin& processor) : fx(processor),picker(fx),known(fx.drawingRevision.load()) {
        setComponentID("DuckGraph");setName("Ducking-Kurve");setWantsKeyboardFocus(true);
        auto button=[&](Chip& b,String id,String name,int x,int y,int w,String help,auto action) {
            b.setComponentID(id);b.setButtonText(name);b.setTooltip(help);b.onClick=action;
            b.dark=true;b.highlight=teal;b.setBounds(x,y,w,32);
            b.setMouseCursor(MouseCursor::PointingHandCursor);
            addAndMakeVisible(b);
        };
        button(forms,"DuckForms",String(u8"Formen  ▾"),450,13,113,String(u8"Nur die Kurvenform speichern oder laden. Für alle Einstellungen oben Presets öffnen."),[this]{popup(false);});
        button(snap,"DuckGrid","",574,13,140,String(u8"Zeit frei setzen oder an Schritten der Periode ausrichten. Umschalt setzt das Raster aus."),[this]{popup(true);});
        button(back,"DuckUndo",String(u8"Zurück"),757,13,49,String(u8"Kurvenänderung oder Presetwechsel zurücknehmen."),[this]{travel(false);});
        button(forward,"DuckRedo","Wiederholen",811,13,49,String(u8"Kurvenänderung oder Presetwechsel wiederholen."),[this]{travel(true);});
        button(detail,"DuckZoom","Zoom",919,13,132,String(u8"Zum Punkt zoomen. Mit dem Mausrad direkt am Zeiger zoomen."),[this] {
            picker.setVisible(false);
            if (viewSpan<1) {full();return;}
            const DuckPreview p(fx);
            const auto t=selected?p.time(selected):p.clock.b1;
            const bool b1=t>=p.clock.b1-.01 && t<=p.clock.b1+40.01*p.clock.scale;
            viewSpan=std::clamp(b1?48*p.clock.scale/p.plan.period:.2,.008,.5);
            viewStart=std::clamp((b1?(p.clock.b1-4.*p.clock.scale)/p.plan.period:t/p.plan.period-.1),0.,1.-viewSpan);
            sync();
        });
        button(prev,"PrevPoint",String(u8"‹"),21,326,33,String(u8"Voriger Punkt"),[this]{choose(-1);});
        button(next,"NextPoint",String(u8"›"),175,326,33,String(u8"Nächster Punkt"),[this]{choose(1);});
        button(plus,"DuckAdd","+ Punkt",829,326,103,String(u8"In die Kurve klicken, um einen Punkt zu setzen."),[this]{adding=!adding;sync();});
        button(remove,"DuckDelete",String(u8"Löschen"),940,326,111,String(u8"Punkt entfernen. Auch per Doppelklick oder Entf."),[this]{erase(selected);});
        auto field=[&](Label& f,bool isTime,int x) {
            f.setComponentID(isTime?"KnotTime":"KnotValue");
            f.setBounds(x,326,119,32);f.setFont(digits(17.5f));f.setJustificationType(Justification::centred);
            editable(f);f.setColour(Label::backgroundColourId,Colours::transparentBlack);
            f.setColour(Label::outlineColourId,Colours::transparentBlack);f.setColour(Label::textColourId,gold);
            f.setName(isTime?String(u8"Kurvenpunkt  ·  Zeit"):String(u8"Kurvenpunkt  ·  Basis"));
            f.setTooltip(isTime?String(u8"Zeitpunkt des gewählten Punkts in Millisekunden ab dem Trigger. Anklicken und eingeben."):
                                String(u8"So viel Bass lässt der Punkt durch, bevor Depth und FUSION wirken. Klicke für eine genaue Eingabe."));
            f.onTextChange=[this,isTime]{enter(isTime);};
            addAndMakeVisible(f);
        };
        field(when,true,280);field(number,false,476);
        addChildComponent(picker);
        picker.read=[this]{return read();};
        picker.render=[this](const Edit& s,DrawnContour& out) {
            Curve source;
            for (int i=0;i<10;++i) source[i]=fx.controls[Knot+i]->convertFrom0to1(s.levels[i])*.01;
            out.prepare(s.d,s.preview(fx),source);
            const auto actual=readLike(s);
            return actual.same(s.placedOn(actual));
        };
        picker.place=[this](const Edit& s) {
            adding=false;full();change(s);
            if (isShowing()) grabKeyboardFocus();
        };
        picker.pick=[this](bool isGrid,int id) {
            if (isGrid) setGrid(id);else preset(id);
            if (isShowing()) grabKeyboardFocus();
        };
        sync();
    }
    ~DuckGraph() override {finish();}
    void connectPresets(CurvePicker& presets) {
        presets.read=[this]{return readPreset();};
        presets.render=picker.render;
        presets.place=picker.place;
    }
    void closeMenu() {picker.setVisible(false);finish();adding=false;}
    void resized() override {
        // Grow the kick lane as well as the editable bass area.
        top=118+std::clamp(getHeight()-374,0,48);
        base=std::max(top+1,getHeight()-92);
        for (auto* b:{&prev,&next,&plus,&remove}) b->setTopLeftPosition(b->getX(),base+44);
        for (auto* f:{&when,&number}) f->setTopLeftPosition(f->getX(),base+44);
        picker.setBounds(3,51,getWidth()-6,std::max(0,getHeight()-54));
        mouse={-100,-100};over=handle=-1;
    }
    void full() {picker.setVisible(false);viewSpan=1.;viewStart=0.;over=handle=-1;sync();}
    void showTrace(const Trace* tr) {trace=tr;sync();}
    void visibilityChanged() override {if (!isVisible()) {picker.setVisible(false);finish();adding=false;over=handle=-1;}}
    void sync() {
        const auto revision=fx.drawingRevision.load();
        if (known!=revision) {
            picker.setVisible(false);
            finish(false);known=revision;history.clear();future.clear();adding=false;
            selected=3;over=handle=-1;
        }
        const DuckPreview p(fx);
        const int r=roundToInt(fx.value(DuckRate));
        if (r!=rate || (r==5 && period!=p.plan.period)) {picker.setVisible(false);rate=r;viewSpan=1.;viewStart=0.;}
        period=p.plan.period;
        picker.syncSelection();
        const int count=p.line.count-2;
        selected=count?std::clamp(selected,1,count):0;
        if (over>=p.line.count-1 || handle>=p.line.count-1) over=handle=-1;
        if (p.line.count==Drawing::limit) adding=false;
        auto enable=[](Component& b,bool on){b.setEnabled(on);b.setAlpha(on?1.f:.46f);};
        enable(prev,count>1);enable(next,count>1);enable(remove,count>0);
        enable(plus,p.line.count<Drawing::limit);enable(back,!history.empty());enable(forward,!future.empty());
        enable(number,count>0);enable(when,count>0);
        if (!when.isBeingEdited()) when.setText(count?ms(p.time(selected)):String("-"),dontSendNotification);
        if (!number.isBeingEdited()) number.setText(count?percent(p.level(selected)*100):String("-"),dontSendNotification);
        if (detail.getToggleState()!=(viewSpan<1))
            detail.setTooltip(viewSpan<1?String(u8"Zeigt wieder die ganze Kurve für die gewählte Rate."):
                                      String(u8"Vergrößert den gewählten Punkt. Mit dem Mausrad zoomst du am Zeiger."));
        detail.setButtonText(viewSpan<1?"Gesamtansicht":"Zoom +");
        detail.setToggleState(viewSpan<1,dontSendNotification);
        snap.setButtonText(String("Raster   ")+(grid?String(grid):String("Aus"))+String(u8"  ▾"));
        snap.setToggleState(grid>0,dontSendNotification);
        if (plus.getToggleState()!=adding)
            plus.setTooltip(adding?String(u8"Beendet das Einfügen. Die Kurve bleibt wie gezeichnet."):
                                   String(u8"Klicke danach in die Kurve, um einen Punkt zu setzen."));
        plus.setToggleState(adding,dontSendNotification);
        plus.setButtonText(adding?"Abbrechen":"+ Punkt");
        repaint();
    }
    bool keyPressed(const KeyPress& k) override {
        if (k.getKeyCode()==KeyPress::escapeKey && adding) {adding=false;sync();return true;}
        if (k.getKeyCode()==KeyPress::deleteKey || k.getKeyCode()==KeyPress::backspaceKey) {erase(selected);return true;}
        if (k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown()) {
            if (k.getKeyCode()=='Z') {travel(k.getModifiers().isShiftDown());return true;}
            if (k.getKeyCode()=='Y') {travel(true);return true;}
        }
        return false;
    }
    void mouseWheelMove(const MouseEvent& e,const MouseWheelDetails& w) override {
        if (mode!=Mode::none || !inPlot(e.position)) return;
        const double centre=unit((e.position.x-x0)/span);
        const auto nextSpan=std::clamp(viewSpan*std::exp(-2.*w.deltaY),.001,1.);
        viewStart=std::clamp(viewStart+centre*(viewSpan-nextSpan)-viewSpan*.3*w.deltaX,0.,1.-nextSpan);
        viewSpan=nextSpan;sync();hover(e.position);
    }
    void mouseMove(const MouseEvent& e) override {hover(e.position);}
    void mouseExit(const MouseEvent&) override {if (mode==Mode::none) hover({-100,-100});}
    void mouseDown(const MouseEvent& e) override {
        finish();hover(e.position);
        if (!inPlot(e.position)) return;
        if (isShowing()) grabKeyboardFocus();
        const bool twice=e.getNumberOfClicks()==2;
        if (e.mods.isPopupMenu()) {if (over>=0) erase(over);return;}
        if (!e.mods.isLeftButtonDown()) return;
        if (adding) {insert(e.position,e.mods.isShiftDown());return;}
        if (twice) {
            if (over>0) erase(over);
            else insert(e.position,e.mods.isShiftDown());
            return;
        }
        const DuckPreview p(fx);
        if (over>0) {
            selected=drag=over;
            mode=Mode::node;
        } else if (handle>=0) {
            drag=handle;mode=kind(p,drag);
        } else return;
        initial=read();sync();
    }
    void mouseDrag(const MouseEvent& e) override {
        if (mode==Mode::none || drag<0 || known!=fx.drawingRevision.load()) return;
        const DuckPreview p(fx);
        auto s=initial;
        const auto a=range(p);
        const bool fine=e.mods.isShiftDown();
        const double dx=e.getDistanceFromDragStartX()*(fine?.1:1.)*a.width/span;
        const double dy=-e.getDistanceFromDragStartY()*(fine?.1:1.)/(base-top);
        // Do not write unrelated host automation back while dragging.
        for (int j=0;j<10;++j) if (!changing[j]) s.levels[j]=fx.controls[Knot+j]->getValue();
        const auto originalTime=[&](int i){return p.axis.time(initial.d.point[i].key);};
        const int i=drag;
        if (mode==Mode::node) {
            if (dx!=0.) setTime(s,i,snapped(originalTime(i)+dx,p,fine),p);
            if (dy!=0.) setLevel(s,i,initial.level(i)+dy);
        } else if (mode==Mode::level) {
            if (i>0) setLevel(s,i,initial.level(i)+dy);
            if (i+2<s.d.count) setLevel(s,i+1,initial.level(i+1)+dy);
        } else if (mode==Mode::step) {
            const double move=snapped(originalTime(i)+dx,p,fine)-originalTime(i);
            const double t=std::clamp(move,.99*(originalTime(i-1)-originalTime(i)),
                .99*(originalTime(i+2)-originalTime(i+1)));
            s.d.point[i].key=p.axis.position(originalTime(i)+t);
            s.d.point[i+1].key=p.axis.position(originalTime(i+1)+t);
        } else {
            const double diff=initial.level(i+1)-initial.level(i);
            if (std::abs(diff)>.0001 && dy!=0.) {
                s.d.point[i].bend=std::clamp(initial.d.point[i].bend+2.*dy/diff,-.96,.96);
                if (s.d.point[i].profile) {
                    // Track the handle vertically, including the non-linear
                    // midpoint of the measured return.
                    const double u=(recovery(20.,1.,dna)-dna[0])/(1.-dna[0]);
                    const double b=initial.d.point[i].bend;
                    const double target=unit(u*(1.+b)/(1.+b*(2.*u-1.))+dy/diff);
                    s.d.point[i].bend=std::clamp((target-u)/(u-target*(2.*u-1.)),-.96,.96);
                    s.d.point[i].profile=DuckPoint::curved;
                }
            }
        }
        mouse=e.position;apply(s,true);
    }
    void mouseUp(const MouseEvent& e) override {finish();sync();hover(e.position);}
    void paint(Graphics& g) override;
private:
    void waves(Graphics& g,const DuckPreview& p,const Axis& a) const;
    void gridLines(Graphics& g,const DuckPreview& p,const Axis& a) const;
    void stroke(Graphics& g,const DuckPreview& p,const Axis& a) const;
    void cues(Graphics& g,const DuckPreview& p,const Axis& a) const;
};

inline void DuckGraph::waves(Graphics& g,const DuckPreview& p,const Axis& a) const {
    const bool ready=trace && trace->count>1 && trace->revision==fx.scope.resets.load();
    if (!ready) {
        const auto idle=Rectangle<float>(282,28).withCentre({(x0+x1)*.5f,float(kickMid())});
        g.setColour(Colour(0xff19191b));g.fillRoundedRectangle(idle,5);
        label(g,idle.toNearestInt(),String(u8"Kick und Bass erscheinen beim ersten Trigger"),15,milk,true,Justification::centred);
        return;
    }
    Graphics::ScopedSaveState save(g);
    g.reduceClipRegion(x0,51,span,base-51);
    float kpeak=.0001f,bpeak=.0001f;
    const auto dt=trace->stepMs;
    for (int i=0;i<trace->count && i*dt<p.plan.period;++i) {
        kpeak=std::max(kpeak,std::abs(trace->data[i].key));
        bpeak=std::max(bpeak,std::abs(trace->data[i].dry));
    }
    Path kick,input,output;
    bool first=true;
    const float mid=(top+base)*.5f;
    const auto add=[&](Path& path,float x,float y) {
        if (first) path.startNewSubPath(x,y);else path.lineTo(x,y);
    };
    for (int i=std::max(0,int(a.left/dt)-1);i<trace->count;++i) {
        const auto& d=trace->data[i];
        const float x=a.map(i*dt);
        add(kick,x,kickMid()-(kickMid()-58.f)*d.key/kpeak);
        const float z=.436f*(base-top)*d.dry/bpeak;
        add(input,x,mid-z);
        add(output,x,mid-z*float(p.gain(i*dt)));
        first=false;
        if (x>x1) break;
    }
    if (!first) {
        const auto draw=[&](Path& path,Colour c,float thickness,float centre) {
            g.setColour(c);g.strokePath(path,PathStrokeType(thickness,PathStrokeType::curved));
            path.lineTo(path.getCurrentPosition().x,centre);
            Path::Iterator it(path);
            if (it.next()) path.lineTo(it.x1,centre);
            path.closeSubPath();
            const float edge=centre==kickMid()?55.f:float(top);
            ColourGradient volume(c.withMultipliedAlpha(.70f),0,edge,c.withMultipliedAlpha(.7f),0,2*centre-edge,false);
            volume.addColour(.5,c.withMultipliedAlpha(.11f));
            g.setGradientFill(volume);g.fillPath(path);
        };
        draw(kick,orange,1.9f,float(kickMid()));
        draw(input,line.withAlpha(.30f),1.1f,mid);
        draw(output,mint.withAlpha(.74f),1.6f,mid);
    }
}

inline void DuckGraph::gridLines(Graphics& g,const DuckPreview& p,const Axis& a) const {
    fill(g,{float(x0),56.f,float(span),float(top-69)},4,Colour(0xff100f10),Colour(0xff241e1b));
    fill(g,{float(x0),float(top),float(span),float(base-top)},3,Colour(0xff081216),Colour(0xff111a1f));
    const auto horizontal=[&](int y,float opacity) {
        g.setColour(milk.withAlpha(opacity));g.drawHorizontalLine(y,x0,x1);
    };
    horizontal(kickMid(),.12f);
    label(g,{4,kickMid()-13,56,25},"KICK",14.5f,orange,true,Justification::centredRight);
    label(g,{4,top+27,56,25},"BASS",14.5f,mint,true,Justification::centredRight);
    for (int i=0;i<=4;++i) {
        const int y=base-i*(base-top)/4;
        horizontal(y,i==2?.18f:i%2?.055f:.12f);
        if (!(i%2) || base-top>=250)
            label(g,{3,y-10,57,20},String(i*25)+" %",14,line,false,Justification::centredRight);
    }
    const int count=grid?grid:16;
    for (int j=0;j<=count;++j) {
        const auto x=a.map(j*p.plan.period/count);
        if (x<x0 || x>x1) continue;
        const bool beat=j%(count/4)==0;
        g.setColour(line.withAlpha(beat?.28f:grid?.18f:.10f));
        g.drawVerticalLine(roundToInt(x),56,base);
        g.setColour(beat?line.withAlpha(.88f):line.withAlpha(.42f));
        g.drawVerticalLine(roundToInt(x),base+1,base+(beat?7:4));
    }
    const auto b=a.map(p.clock.b1);
    if (b>=x0 && b<=x1) {
        g.setColour(gold.withAlpha(.47f));g.drawVerticalLine(roundToInt(b),55,base);
    }
    if (viewSpan==1.) {
        const bool roll=roundToInt(fx.value(DuckRate))==2;
        for (int j=0;j<=4;++j) {
            const double time=j==1?p.clock.b1:p.plan.period*j*.25;
            const auto x=roundToInt(a.map(time));
            const bool squeeze=j==1 && (x<x0+105 || x>x0+span/2-109);
            String name;
            if (j==0) name="0 ms";
            else if (j==1 && !squeeze) name="B1    "+ms(time);
            else if (j==2 || j==3) name=(roll?String("B")+String(j)+"    ":String())+ms(time);
            else if (j==4) name=fx.controls[DuckRate]->getCurrentValueAsText()+"    "+ms(time);
            else name="B1";
            const int w=squeeze?35:155;
            const int left=j==0?x0:j==4?x1-w:std::clamp(x-w/2,x0+36,x1-w);
            label(g,{left,base+7,w,23},name,15,j==1?gold:j==4?milk:line,true,
                j==0?Justification::centredLeft:j==4?Justification::centredRight:Justification::centred);
        }
    } else {
        for (int j=0;j<=6;++j) {
            double t=a.left+a.width*j/6.;
            const int x=roundToInt(a.map(t));
            g.setColour(line.withAlpha(.16f));g.drawVerticalLine(x,top,base);
            label(g,{std::clamp(x-57,x0,x1-114),base+7,114,23},ms(t),14,line,true,
                  j==0?Justification::centredLeft:j==6?Justification::centredRight:Justification::centred);
        }
    }
}

inline void DuckGraph::stroke(Graphics& g,const DuckPreview& p,const Axis& a) const {
    // Include each knot even at subpixel spacing on long periods.
    Path gain,raw;
    auto sample=[&](double t,bool first=false) {
        const float x=a.map(t);
        const float y=a.y(p.gain(t));
        const float u=a.y(p.envelope.raw(t));
        if (first) {gain.startNewSubPath(x,y);raw.startNewSubPath(x,u);}
        else {gain.lineTo(x,y);raw.lineTo(x,u);}
    };
    sample(a.left,true);
    for (int i=0;i<p.line.count-1;++i) {
        const double t0=std::max(p.time(i),a.left);
        const double t1=std::min(p.time(i+1),a.left+a.width);
        if (t0>=t1) continue;
        int n=std::max(2,int(std::ceil((t1-t0)*span/a.width)));
        for (int j=1;j<=n;++j) sample(t0+(t1-t0)*j/n);
    }
    Path area(gain);
    area.lineTo(x1,base);area.lineTo(x0,base);area.closeSubPath();
    g.setGradientFill(ColourGradient(mint.withAlpha(.14f),0,top,mint.withAlpha(.02f),0,base,false));
    g.fillPath(area);
    const PathStrokeType curve(2.6f,PathStrokeType::curved,PathStrokeType::rounded);
    g.setColour(panel.withAlpha(.82f));g.strokePath(gain,PathStrokeType(5.f,PathStrokeType::curved));
    g.setColour(mint);g.strokePath(gain,curve);
    if (p.differs()) {
        Path dash;
        const float dashLengths[]{6,4};
        PathStrokeType(1.75f).createDashedStroke(dash,raw,dashLengths,2);
        g.setColour(gold.withAlpha(.92f));g.fillPath(dash);
    }
    for (int i=0;i<p.line.count-1;++i) {
        if (!hasHandle(p,a,i) || p.line.count==2) continue;
        const auto pt=a.mid(p,i);
        const auto type=kind(p,i);
        bool bright=handle==i || (drag==i && mode!=Mode::node);
        const auto c=bright?milk:gold.withAlpha(.96f);
        if (type==Mode::level || type==Mode::step) {
            const float dx=type==Mode::level?6.f:2.5f,dy=type==Mode::level?2.5f:6.f;
            g.setColour(panel);g.fillRoundedRectangle(pt.x-dx-1,pt.y-dy-1,2*dx+2,2*dy+2,2);
            g.setColour(c);g.fillRoundedRectangle(pt.x-dx,pt.y-dy,2*dx,2*dy,2);
        } else {
            g.setColour(panel);g.fillEllipse(pt.x-4,pt.y-4,8,8);
            g.setColour(c);g.drawEllipse(pt.x-3.6f,pt.y-3.6f,7.2f,7.2f,1.3f);
        }
    }
    for (int i=0;i<p.line.count;++i) {
        const auto pt=a.dot(p,i);
        if (pt.x<x0-.1f || pt.x>x1+.1f) continue;
        if (i==0 || i==p.line.count-1) {
            g.setColour(mint);g.fillRoundedRectangle(pt.x-3,pt.y-3,6,6,1);
            continue;
        }
        const auto dist=std::min(pt.getDistanceFrom(a.dot(p,i-1)),pt.getDistanceFrom(a.dot(p,i+1)));
        const float size=(i==selected || i==over)?6.1f:std::clamp(dist*.33f,3.55f,5.25f);
        const auto box=Rectangle<float>(pt.x-size,pt.y-size,size*2,size*2);
        if (i==selected || i==over) {
            g.setColour(gold.withAlpha(.18f));g.fillEllipse(box.expanded(5));
            g.setColour(i==over?milk:gold);g.drawEllipse(box.expanded(3.1f),1.25f);
        }
        g.setColour(panel);g.fillEllipse(box.expanded(1.35f));
        g.setGradientFill(ColourGradient(i==over?milk:Colour(0xffffebbd),0,box.getY(),i==over?milk:Colour(0xffffb44d),0,box.getBottom(),false));
        g.fillEllipse(box);
        if (i==selected) {g.setColour(panel);g.fillEllipse(pt.x-2,pt.y-2,4,4);}
    }
}
inline void DuckGraph::cues(Graphics& g,const DuckPreview& p,const Axis& a) const {
    g.setColour(line.withAlpha(.20f));g.drawHorizontalLine(base+33,21,1051);
    for (auto* field:{&number,&when})
        well(g,field->getBounds().toFloat(),gold,true,field->isMouseOver(true) || field->isBeingEdited());
    label(g,{55,base+44,118,32},selected?"Punkt  "+String(selected)+" / "+String(p.line.count-2):"Leer",15.5f,milk,true,Justification::centred);
    label(g,{231,base+44,49,32},"Zeit",15,line,true);
    label(g,{421,base+44,55,32},"Basis",15,gold,true);
    String out=adding?"Im Feld klicken":p.bypass?"Bypass  100 %":p.depth==0?String(u8"Depth 0 %  ·  100 %"):
        selected?"Pegel    "+percent(100*p.gain(p.time(selected))):String(u8"Doppelklick für Punkt");
    bool cursorReading=false;
    int index=mode==Mode::node?drag:over;
    const auto mid=mode!=Mode::none && mode!=Mode::node?drag:handle;
    Point<float> spot=mouse;
    String info;
    if (index>0 && index<p.line.count-1) {
        spot=a.dot(p,index);
        info=ms(p.time(index))+"   /   "+percent(100*p.level(index));
    } else if (mid>=0 && mid+1<p.line.count && p.line.count>2 && !adding) {
        spot=a.mid(p,mid);
        const auto k=mode==Mode::none?kind(p,mid):mode;
        info=k==Mode::level?"Pegel ziehen":k==Mode::step?"Stufe verschieben":"Kurve biegen";
    } else if (inPlot(mouse) && !adding && !grid && !picker.isVisible()) {
        const auto t=a.time(mouse.x);
        const float x=a.map(t);
        const float y=a.y(p.gain(t));
        g.setColour(line.withAlpha(.49f));g.drawVerticalLine(roundToInt(x),top-4,base+4);
        g.setColour(panel);g.fillEllipse(x-4.3f,y-4.3f,8.6f,8.6f);
        g.setColour(mint);g.drawEllipse(x-3.5f,y-3.5f,7,7,1.8f);
        cursorReading=true;
        const Rectangle<int> readout(609,base+46,202,28);
        g.setColour(Colour(0xff141f22));g.fillRoundedRectangle(readout.toFloat(),5);
        g.setColour(mint.withAlpha(.42f));g.drawRoundedRectangle(readout.toFloat().reduced(.5f),5,1);
        reading(g,readout,ms(t)+"  /  "+percent(p.gain(t)*100),15.6f,mint,Justification::centred);
    } else if (inPlot(mouse) && (adding || grid)) {
        const double t=snapped(a.time(spot.x),p);
        spot.x=a.map(t);
        if (spot.x<x0 || spot.x>x1) return;
        g.setColour(gold.withAlpha(.6f));g.drawVerticalLine(roundToInt(spot.x),top,base);
        g.setColour(gold);g.drawEllipse(spot.x-5,spot.y-5,10,10,1.5f);
        info=ms(t)+"   /   "+percent(100*a.level(spot.y));
    }
    if (!cursorReading) label(g,{616,base+44,208,32},out,15.5f,mint,true);
    if (info.isNotEmpty() && spot.x>=x0-1 && spot.x<=x1+1) {
        int x=0,y=0;
        double best=1.e9;
        for (int dy:{-52,22,-84,54}) for (int dx:{-100,18,-218}) {
            const int xx=std::clamp(roundToInt(spot.x)+dx,x0,x1-200);
            const int yy=roundToInt(spot.y)+dy;
            if (yy<top || yy>base-30) continue;
            const Rectangle<float> box(float(xx-6),float(yy-6),212.f,42.f);
            double cost=.1*std::abs(dx+100)+.45*std::abs(dy+15);
            for (int i=0;i<p.line.count;++i) if (box.contains(a.dot(p,i))) cost+=100;
            for (int i=xx;i<xx+200;i+=10)
                if (box.contains(float(i),a.y(p.envelope.raw(a.time(float(i)))))) cost+=3;
            if (cost<best) {best=cost;x=xx;y=yy;}
        }
        g.setColour(Colour(0xff102120));g.fillRoundedRectangle(x,y,200,30,6);
        g.setColour(gold.withAlpha(.66f));g.drawRoundedRectangle(float(x),float(y),200,30,6,1);
        label(g,{x,y,200,30},info,15,gold,true,Justification::centred);
    }
}
inline void DuckGraph::paint(Graphics& g) {
    const DuckPreview p(fx);
    const auto a=range(p);
    gridLines(g,p,a);waves(g,p,a);stroke(g,p,a);cues(g,p,a);
}
} // namespace fusion::ui
