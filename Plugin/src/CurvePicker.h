#pragma once
#include "Controls.h"
#include "CurveStore.h"

namespace fusion::ui {
class CurvePicker final : public Component {
    const Plugin& fx;
    const bool presets;
    static constexpr int pad=44, savedLeft=436, presetLeft=94;
    int presetY=26;
    static constexpr int columns[]{230,322,441,533,641};
    String display(const CurveEdit& s,int id) const {
        return fx.controls[id]->getText(*s.params[id],40).replaceCharacter('.',',');
    }
    String timing(const CurveEdit& s) const {
        const auto mode=roundToInt(s.value(fx,DuckRate));
        return String(CurveRate::names[mode])+(mode==CurveRate::freeMode?" "+ms(s.value(fx,DuckMs)):String());
    }
    struct Choice final : TextButton {
        Path path,under,basis;
        String division;
        String stats[4];
        bool selected=false,pointed=false;
        std::function<void()> point;
        void mouseEnter(const MouseEvent& e) override {TextButton::mouseEnter(e);if (point) point();}
        void paintButton(Graphics& g,bool over,bool pressed) override {
            const bool hot=over||pointed;
            auto r=getLocalBounds().toFloat();
            if (hot) {g.setColour(pressed?Colour(0xff20413f):Colour(0xff304747));g.fillRoundedRectangle(r,6);}
            if (selected) {
                Path tick;tick.startNewSubPath(10,25);tick.lineTo(14,29);tick.lineTo(21,19);
                linePath(g,tick,mint,2.1f);
            }
            const int dx=getWidth()-344;
            if (division.isEmpty())
                label(g,{30,0,144+dx,getHeight()},getButtonText(),16.6f,selected?mint:milk,true);
            else {
                label(g,{30,3,200,23},getButtonText(),16.6f,selected?mint:milk,true);
                label(g,{30,25,200,21},division,14.4f,line);
                for (int i=0;i<4;++i)
                    label(g,{columns[i],0,columns[i+1]-columns[i],50},stats[i],15.5f,
                          stats[i]=="Aus"?line:selected?mint:milk,false,Justification::centred);
            }
            g.setOrigin(dx,0);
            g.setColour(line.withAlpha(.17f));g.drawHorizontalLine(39,180,327);
            if (!under.isEmpty()) {
                g.setGradientFill(ColourGradient(mint.withAlpha(.23f),180,9,mint.withAlpha(.02f),180,39,false));
                g.fillPath(under);
            }
            if (!basis.isEmpty()) linePath(g,basis,line.withAlpha(.42f),1.15f);
            linePath(g,path,hot||selected?mint:line,under.isEmpty()?1.1f:1.75f);
        }
        void thumbnail(const DrawnContour& envelope,double depth=1.,double fusion=1.,Timing clock={}) {
            path.clear();under.clear();path.startNewSubPath(180,11);
            const bool adjusted=depth<1. || fusion<1.;
            basis.clear();
            if (adjusted) basis.startNewSubPath(180,11);
            for (int j=0;j<envelope.count-1;++j) {
                auto a=envelope.knots[j].time,b=envelope.knots[j+1].time;
                int count=std::max(2,roundToInt(150*(b-a)/envelope.period));
                for (int n=1;n<=count;++n) {
                    const auto t=a+(b-a)*n/count;
                    const float x=float(180+147*t/envelope.period);
                    const double raw=envelope.raw(t);
                    if (adjusted) basis.lineTo(x,float(39.-28.*raw));
                    const auto gain=adjusted?1.-depth*(1.-envelope.gain(clock,envelope.reference,t,fusion)):raw;
                    path.lineTo(x,float(39.-28.*gain));
                }
            }
            under=path;under.lineTo(327,39);under.lineTo(180,39);under.closeSubPath();
        }
    };
    static constexpr int pageSize=4;
    static constexpr int steps[]{0,8,16,32,64};
    Rectangle<int> surface;
    std::array<Choice,5> rows;
    std::array<Choice,pageSize> mine;
    std::array<Chip,pageSize> erase,legacy;
    Chip prior,next,save,cancel,close,setDefault,clearDefault;
    StartupPreset startup;
    TextEditor input;
    CurveStore library;
    int index=0,page=0,pending=-1;
    CurveEdit shown;
    double bpm=0,bar=0,offset=0;
    bool removing=false;
    CurveEdit pendingEdit;
    String status;
    int start() const {return pageSize*page;}
    int total() const {return int(library.list.size());}
    int pages() const {return std::max(1,(total()+pageSize-1)/pageSize);}
    int visibleSaved() const {return std::clamp(total()-start(),0,pageSize);}
    int first() const {return presets?0:4;}
    int rowCount() const {return grid?5:first()+visibleSaved();}
    Choice& choice(int i) {return (grid||i<first())?rows[i]:mine[i-first()];}
    void point(int j) {
        index=j;
        for (int i=0;i<rowCount();++i) {
            auto& row=choice(i);
            row.pointed=i==j;row.repaint();
        }
    }
    void notify(String message) {status=message;repaint();}
    void focusMenu() {if (isShowing()) grabKeyboardFocus();}
    void updateDefault(bool clear) {
        if (!presets || pending>=0) return;
        const auto snapshot=read();
        const bool ok=clear?startup.clear():startup.save(fx,snapshot);
        startup.read(fx);
        showActions();
        focusMenu();
        notify(ok?(clear?String("Werkseinstellung wieder aktiv"):String("Standard gespeichert")):
            String(u8"Nicht geändert. Bitte Standard prüfen."));
    }
    void showActions() {
        const bool confirming=pending>=0;
        if (presets) {
            clearDefault.setVisible(startup.state!=StartupPreset::State::factory);
            clearDefault.setEnabled(!confirming);
            setDefault.setEnabled(!confirming && startup.state!=StartupPreset::State::invalid);
            for (auto* b:{&setDefault,&clearDefault}) b->setAlpha(b->isEnabled()?1.f:.46f);
        }
        input.setVisible(!grid && !confirming);
        save.setVisible(!grid);cancel.setVisible(!grid && confirming);
        save.setButtonText(!confirming?(presets?"Preset speichern":"Kurve speichern"):removing?String(u8"Entfernen"):String(u8"Ersetzen"));
        save.setTooltip(confirming?(removing?String(u8"Verschiebt den Eintrag ins Archiv."):String(u8"Ersetzt den gespeicherten Eintrag durch deine aktuelle Auswahl.")):
            presets?String(u8"Speichert die Kurve, alle Klangregler und die Triggerquelle. Bypass und gelernte Messwerte bleiben außen vor."):
                    String(u8"Speichert nur die Zeichnung. Beim Laden bleiben Rate, Depth, Fade und alle weiteren Regler stehen."));
        save.setToggleState(!removing,dontSendNotification);
        save.highlight=removing?amber:teal;
        for (auto* b:{&prior,&next}) b->setVisible(!grid && pages()>1);
        prior.setEnabled(page>0);next.setEnabled(page+1<pages());
        prior.setAlpha(prior.isEnabled()?1.f:.46f);next.setAlpha(next.isEnabled()?1.f:.46f);
        for (auto& row:mine) row.setEnabled(!confirming);
        for (auto& row:rows) row.setEnabled(!confirming);
        for (auto& b:erase) b.setEnabled(!confirming);
        for (auto& b:legacy) b.setEnabled(!confirming);
        repaint();
    }
    void resetAction() {pending=-1;removing=false;status={};showActions();focusMenu();}
    void drawList() {
        if (!grid) {
            shown=read();
            bpm=fx.scope.tempo.load();bar=fx.scope.bar.load();offset=fx.displayedOffset();
        }
        for (int i=0;i<pageSize;++i) {
            auto& row=mine[i];
            row.setVisible(!grid && i<visibleSaved());erase[i].setVisible(row.isVisible());
            legacy[i].setVisible(row.isVisible() && library.list[start()+i].timing.valid());
            if (!row.isVisible()) continue;
            const auto& item=library.list[start()+i];
            const auto& s=item.edit;
            row.setButtonText(item.name);
            if (!presets) row.setSize(legacy[i].isVisible()?394:495,50);
            if (presets) {
                row.division=timing(s)+String(u8"  ·  Depth ")+display(s,Depth);
                row.stats[0]=display(s,Fusion);
                const int mode=roundToInt(s.value(fx,PhaseMode));
                row.stats[1]=mode==2?"Guard "+display(s,GuardStrategy):mode?String("Manuell"):String("Aus");
                row.stats[2]=s.value(fx,SpaceOn)>.5f?display(s,SpaceMix):String("Aus");
                row.stats[3]=display(s,Trigger);
                row.setTooltip(String(u8"Lädt Kurve, Klangregler und Trigger. ")+row.division+String(u8"  ·  Fade ")+display(s,Attack)+String(u8"  ·  B1 ")+display(s,Offset));
            } else {
                row.setTooltip(String(u8"Lädt nur die Kurvenform. Alle Regler bleiben stehen."));
                if (legacy[i].isVisible()) {
                    auto info="Frühere Werte laden   /   "+item.timing.caption();
                    if (item.fade) info+="   /   Fade "+fx.controls[Attack]->getText(*item.fade,20)+"   /   B1 "+fx.controls[Offset]->getText(*item.offset,20);
                    if (item.depth) info+="   /   Depth "+fx.controls[Depth]->getText(*item.depth,20);
                    legacy[i].setTooltip(info.replaceCharacter('.',','));
                }
            }
            updatePreview(row,s);
        }
        showActions();
    }
    void updatePreview(Choice& row,const CurveEdit& edit) {
        DrawnContour envelope;
        row.selected=render(edit,envelope);
        row.setToggleState(row.selected,dontSendNotification);
        if (presets) row.thumbnail(envelope,.01*edit.value(fx,Depth),.01*edit.value(fx,Fusion),edit.preview(fx).duck);
        else row.thumbnail(envelope);
        row.repaint();
    }
    void turn(int by) {
        if (grid || pending>=0) return;
        page=std::clamp(page+by,0,pages()-1);
        drawList();point(visibleSaved()?first():-1);focusMenu();
    }
    void refresh(String name={}) {
        library.refresh();
        const int match=library.find(name);
        page=match<0?std::clamp(page,0,pages()-1):match/pageSize;
        drawList();point(match<0?-1:first()+match-start());
    }
    void confirm(int i,bool deletion) {
        if (i<0 || i>=total()) return;
        pending=i;removing=deletion;
        notify(String(u8"„")+library.list[i].name+(deletion?String(u8"“ aus der Liste entfernen?"):String(u8"“ ersetzen?")));
        if (!deletion && library.list[i].timing.valid())
            notify(String(u8"Als reine Kurve ersetzen? Die alte Datei bleibt im Archiv."));
        showActions();focusMenu();
    }
    void commit() {
        if (grid) return;
        if (pending<0) {
            const auto name=input.getText().trim();
            if (!CurveStore::validName(name)) {
                notify("Bitte einen Namen eingeben");if (isShowing()) input.grabKeyboardFocus();return;
            }
            pendingEdit=read();
            refresh(name);
            const int found=library.find(name);
            if (found>=0) {confirm(found,false);return;}
        }
        const auto* previous=pending<0?nullptr:&library.list[pending];
        const auto name=removing?previous->name:input.getText().trim();
        const bool deleted=removing;
        const bool done=deleted?library.archive(*previous):library.write(name,pendingEdit,previous);
        resetAction();
        if (done) input.clear();
        refresh(name);
        const String what=presets?"Preset":"Kurve";
        notify(done?what+(deleted?" ins Archiv verschoben":String(u8" gespeichert  ·  ")+name):
            String(u8"Änderung fehlgeschlagen. Ordner prüfen."));
    }
    void load(int i,bool withValues=false) {
        if (pending>=0 || i>=visibleSaved()) return;
        const auto& item=library.list[start()+i];
        if (!CurveStore::current(item)) {refresh();notify(String(u8"Liste aktualisiert. Bitte erneut wählen."));return;}
        const auto snapshot=(withValues?item.withValues(fx):item.edit).placedOn(read());
        setVisible(false);place(snapshot);
    }
public:
    bool grid=false;
    std::function<void(bool,int)> pick;
    std::function<CurveEdit()> read;
    std::function<void(const CurveEdit&)> place;
    std::function<bool(const CurveEdit&,DrawnContour&)> render;
    void setDirectory(const File& folder) {library.directory=folder;}
    void syncSelection() {
        if (!isVisible() || grid) return;
        // An open menu tracks automation and the current clock without file I/O.
        if (shown.same(read()) && bpm==fx.scope.tempo.load() && bar==fx.scope.bar.load() &&
            offset==fx.displayedOffset() && (presets || (lastAttack==fx.value(Attack) && lastPeriod==fx.preview().period))) return;
        lastAttack=fx.value(Attack);lastPeriod=fx.preview().period;
        drawList();
    }
    float lastAttack=-1;
    double lastPeriod=-1;
    explicit CurvePicker(const Plugin& processor,bool full=false)
        : fx(processor),presets(full),library(full?&processor:nullptr) {
        setComponentID(presets?"PresetPicker":"CurvePicker");setWantsKeyboardFocus(true);
        auto init=[this](Button& b,String id) {
            b.setComponentID(presets?id.replace("Curve","Preset").replace("CancelSave","CancelPresetSave"):id);b.setMouseCursor(MouseCursor::PointingHandCursor);
            b.setWantsKeyboardFocus(false);b.setMouseClickGrabsKeyboardFocus(false);
            addChildComponent(b);
        };
        for (int i=0;i<5;++i) {
            auto& row=rows[i];
            init(row,"CurveChoice"+String(i+1));
            row.point=[this,i]{point(i);};
            row.onClick=[this,i] {
                if (pending>=0) return;
                setVisible(false);
                if (pick) pick(grid,grid?steps[i]:i+1);
            };
        }
        auto button=[&](Chip& b,String id,String name,int x,int y,int w,int h,auto action) {
            init(b,id);b.setButtonText(name);b.dark=true;b.highlight=teal;b.onClick=action;
            b.setBounds(x,y+(presets?presetY:0),w,h);
        };
        for (int i=0;i<pageSize;++i) {
            auto& row=mine[i];
            init(row,"SavedCurve"+String(i+1));
            row.setBounds(presets?presetLeft:savedLeft,47+i*52+(presets?presetY:0),presets?837:495,50);
            row.point=[this,i]{point(first()+i);};
            row.onClick=[this,i]{load(i);};
            button(erase[i],"ArchiveCurve"+String(i+1),"",891+pad,56+i*52,32,32,[this,i]{confirm(start()+i,true);});
            erase[i].setTooltip(presets?"Preset ins Archiv verschieben":"Kurve ins Archiv verschieben");
            erase[i].setName(presets?"Preset entfernen":"Kurve entfernen");
            button(legacy[i],"LegacyCurve"+String(i+1),"Mit Werten",savedLeft+399,56+i*52,96,32,[this,i]{load(i,true);});
        }
        button(prior,"PriorCurves",String(u8"‹"),807+pad,11,30,30,[this]{turn(-1);});
        button(next,"NextCurves",String(u8"›"),893+pad,11,30,30,[this]{turn(1);});
        button(save,"SaveCurve","Speichern",814,265,153,35,[this]{commit();});
        button(cancel,"CancelSave","Abbrechen",689,265,117,35,[this]{resetAction();});
        prior.setName(String(u8"Zurück"));prior.setTooltip("Zeigt die vorige Seite der Liste.");
        next.setName("Weiter");next.setTooltip(String(u8"Zeigt die nächste Seite der Liste."));
        cancel.setTooltip(String(u8"Kehrt zur Liste zurück und lässt den Eintrag unverändert."));
        if (presets) {
            button(setDefault,"SetDefault","Als Standard festlegen",751,316,216,36,[this]{updateDefault(false);});
            setDefault.setTooltip(String(u8"Neue Instanzen starten mit der aktuellen Kurve, den Klangreglern und dem Trigger. Das funktioniert auch ohne Presetnamen."));
            setDefault.setVisible(true);
            button(clearDefault,"ClearDefault",String(u8"Standard zurücksetzen"),536,316,205,36,[this]{updateDefault(true);});
            clearDefault.setTooltip(String(u8"Neue Instanzen starten wieder mit der leeren Kurve und den Werkswerten. Diese Instanz und gespeicherte Presets bleiben unverändert."));
            button(close,"ClosePresets",String(u8"×"),995,6,36,32,[this]{setVisible(false);});
            close.setName("Presets");close.setTooltip(String(u8"Schließt die Liste und zeigt wieder den aktuellen Reiter."));close.setVisible(true);
        }
        input.setComponentID(presets?"PresetName":"CurveName");input.setBounds(savedLeft,266+(presets?presetY:0),369,33);input.setMultiLine(false);
        input.setInputRestrictions(CurveStore::maxName);input.setFont(face(17,true));
        input.setTextToShowWhenEmpty(presets?"Name des Presets":"Name der Kurve",line);
        input.setColour(TextEditor::textColourId,milk);input.setColour(TextEditor::backgroundColourId,panel);
        input.setColour(TextEditor::outlineColourId,line.withAlpha(.4f));input.setColour(TextEditor::focusedOutlineColourId,mint);
        input.setColour(TextEditor::highlightColourId,teal);input.setColour(CaretComponent::caretColourId,mint);
        input.setJustification(Justification::centredLeft);input.setIndents(9,4);
        input.onReturnKey=[this]{commit();};input.onEscapeKey=[this]{setVisible(false);};
        addChildComponent(input);
    }
    void resized() override {
        if (!presets) return;
        const int offset=std::clamp((getHeight()-363)/2,2,26);
        if (offset==presetY) return;
        for (auto* c:getChildren()) c->setTopLeftPosition(c->getX(),c->getY()+offset-presetY);
        presetY=offset;
    }
    template<class Prepare> void open(bool raster,int interval,Prepare prepare) {
        if (isVisible() && grid==raster) {setVisible(false);return;}
        grid=raster;pending=-1;removing=false;status={};input.clear();
        const String names[]{"Leere Kurve","Kurzer Duck","Weicher Anstieg","Doppelter Puls"};
        surface=grid?Rectangle<int>(489,6,358,274):Rectangle<int>(69,3,912,presets?360:308);
        if (presets) startup.read(fx);
        int initial=-1;
        if (!grid) refresh();else drawList();
        for (int i=0;i<5;++i) {
            auto& row=rows[i];
            row.setVisible(!presets && (grid || i<4));
            if (!row.isVisible()) {row.setButtonText({});continue;}
            row.setBounds(grid?496:121-pad,(grid?13:47)+52*i,344,50);
            row.setButtonText(grid?(i==0?String("Frei"):String(steps[i])+" Schritte"):names[i]);
            const String forms[]{String(u8"Starte mit einer geraden Linie. Setze eigene Punkte per Doppelklick."),
                String(u8"Senkt den Bass kurz ab und bringt ihn früh zurück."),
                String(u8"Lässt den Bass über einen längeren Abschnitt zurückkommen."),
                String(u8"Senkt den Bass zweimal innerhalb einer Periode ab.")};
            row.setTooltip(grid?(i?String(u8"Teilt die ganze Kurve in ")+String(steps[i])+String(u8" Schritte. Umschalt erlaubt freies Ziehen."):
                                  String(u8"Setze Punkte ohne Einrasten frei in der Zeit.")):forms[i]);
            row.path.clear();row.under.clear();
            if (grid) {
                row.selected=steps[i]==interval;
                if (i==0) {
                    row.path.startNewSubPath(180,30);row.path.cubicTo(227,35,265,14,327,20);
                } else for (int n=0;n<=steps[i];++n) {
                    float x=180.f+147.f*n/steps[i];
                    row.path.startNewSubPath(x,n%(steps[i]/4)?22.f:13.f);row.path.lineTo(x,38);
                }
            } else {
                DrawnContour envelope;
                row.selected=prepare(i+1,envelope);row.thumbnail(envelope);
            }
            if (row.selected) initial=i;
        }
        if (!grid) for (int i=0;i<visibleSaved();++i) if (mine[i].selected) initial=i+first();
        point(initial);setVisible(true);toFront(false);focusMenu();repaint();
    }
    void mouseDown(const MouseEvent& e) override {
        if (!surface.translated(0,presets?presetY:0).contains(e.getPosition())) setVisible(false);
    }
    void mouseWheelMove(const MouseEvent&,const MouseWheelDetails& w) override {
        if (!grid && pages()>1 && w.deltaY!=0) turn(w.deltaY<0?1:-1);
    }
    bool keyPressed(const KeyPress& k) override {
        const auto key=k.getKeyCode();
        if (key==KeyPress::escapeKey) {if (pending>=0) resetAction();else setVisible(false);}
        else if (pending>=0) return true;
        else if (key==KeyPress::returnKey || key==KeyPress::spaceKey) {if (index>=0) choice(index).onClick();}
        else if (key==KeyPress::downKey || key==KeyPress::upKey) {
            if (!rowCount()) return true;
            const int d=key==KeyPress::upKey?-1:1;
            point(index<0?(d==1?0:rowCount()-1):(index+rowCount()+d)%rowCount());
        } else if (key==KeyPress::leftKey || key==KeyPress::rightKey) turn(key==KeyPress::leftKey?-1:1);
        else if (key==KeyPress::deleteKey || key==KeyPress::backspaceKey || k.getModifiers().isCommandDown()) return true;
        else return false;
        return true;
    }
    void paint(Graphics& g) override {
        auto r=surface.toFloat();
        g.setColour(presets?panel:Colour(0x70060c10));g.fillRoundedRectangle(getLocalBounds().toFloat(),10.f);
        if (presets) g.setOrigin(0,presetY);
        for (int i=1;i<=7;++i) {
            g.setColour(Colours::black.withAlpha(.085f));g.fillRoundedRectangle(r.expanded(float(i)).translated(0,3),11.f);
        }
        fill(g,r,10,Colour(0xff222e32),Colour(0xff11191d));
        g.setColour(line.withAlpha(.34f));g.drawRoundedRectangle(r.reduced(.5f),10,1);
        g.setColour(line.withAlpha(.13f));
        if (grid) {
            for (int i=1;i<5;++i) g.drawHorizontalLine(12+52*i,r.getX()+16,r.getRight()-16);
            return;
        }
        g.drawHorizontalLine(44,129-pad,922+pad);g.drawHorizontalLine(256,129-pad,922+pad);
        if (!presets) {
            g.drawVerticalLine(471-pad,14,298);
            label(g,{139-pad,9,260,32},"Vorlagen",18,milk,true);
        }
        g.setColour(line.withAlpha(.13f));
        for (int i=1;i<4;++i) {
            if (!presets) g.drawHorizontalLine(46+52*i,130-pad,453-pad);
            if (i<visibleSaved()) g.drawHorizontalLine(46+52*i,presets?99:493-pad,921+pad);
        }
        label(g,{presets?presetLeft+13:494-pad,9,220,32},String(presets?"Meine Presets":"Meine Kurven")+
              (total()?"   /   "+String(total()):String()),18,mint,true);
        if (presets && total()) {
            const String labels[]{"FUSION","PHASE","SPACE","Trigger"};
            for (int i=0;i<4;++i)
                label(g,{presetLeft+columns[i],9,columns[i+1]-columns[i],32},labels[i],14.5f,line,true,Justification::centred);
        }
        if (pages()>1) reading(g,{837+pad,9,56,32},String(page+1)+"/"+String(pages()),13.5f,line,Justification::centred);
        if (!total() && !presets) {
            Path swoop;swoop.startNewSubPath(648,144);swoop.cubicTo(692,144,689,108,752,108);
            linePath(g,swoop,mint.withAlpha(.84f),2.6f);
            for (auto pt:{Point<float>(648,144),Point<float>(752,108)}) {
                g.setColour(gold);g.fillEllipse(pt.x-4,pt.y-4,8,8);
            }
            label(g,{480,153,440,29},"Hier landen deine eigenen Kurven",18,milk,true,Justification::centred);
            label(g,{480,180,440,24},"Unten einen Namen eingeben und speichern",15,line,false,Justification::centred);
        }
        if (!total() && presets) {
            label(g,{90,99,870,34},"Dein erstes Preset",22,milk,true,Justification::centred);
            label(g,{90,139,870,27},String(u8"Kurve, DUCK, PHASE, SPACE, FUSION und Trigger zusammen speichern."),17,line,false,Justification::centred);
            label(g,{90,166,870,27},String(u8"Unten einen Namen eingeben und auf „Preset speichern“ klicken."),16,line,false,Justification::centred);
        }
        if (presets) {
            g.setColour(line.withAlpha(.13f));
            g.drawHorizontalLine(308,129-pad,922+pad);
            label(g,{presetLeft,316,140,36},"Neue Instanzen",16,milk,true);
            const auto personal=startup.state==StartupPreset::State::personal;
            const auto invalid=startup.state==StartupPreset::State::invalid;
            const auto caption=personal?String(u8"Eigener Standard  ·  ")+timing(startup.edit())+String(u8"  ·  ")+display(startup.edit(),Trigger):
                invalid?String(u8"Datei fehlerhaft  ·  Leere Kurve"):String(u8"Werkseinstellung  ·  Leere Kurve");
            label(g,{227,316,302,36},caption,15.2f,personal?mint:invalid?gold:line,true);
        }
        String info=status;
        if (info.isEmpty()) info=library.skipped?String(u8"Übersprungene Dateien  ")+String(library.skipped):
            presets?String(u8"Kurve und alle Klangregler inkl. Trigger"):String(u8"Nur die Form  ·  Regler bleiben unverändert");
        label(g,{138-pad,263,pending<0?323:578,38},info,15.2f,pending>=0?gold:status.isEmpty()?line:mint,true);
    }
};
} // namespace fusion::ui
