#include "Display.h"
#include "HoverHelp.h"
#include "Brand.h"
#include <FusionArt.h>

namespace fusion::ui {
class Surface final : public Component, private Timer {
    Plugin& fx;
    Display display;
    Image coin;
    Path mark;
    std::array<Field,13> fields;
    std::array<Chip,3> trigger,phase,align,strategies;
    Page current=Page::duck;
    std::array<Chip,3> sections;
    Chip space,bypass,lock,sustain,expert,presets,tips,focus,sourceInfo;
    double helpChanged=-5000;
    std::array<Chip,6> rates;
    std::array<Chip,3> windows,spaceClocks;
    std::array<Chip,5> divisions;
    Label duckMs,phaseMs;
    bool expanded=false,focused=false;
    int hits=-1;
    double last=0;
    HoverHelp help {*this};
    int lastPhase=-1;
    void timerCallback() override {
        const bool duck=!focused && current==Page::duck,phasePage=!focused && current==Page::phase,spacePage=!focused && current==Page::space;
        const int source=roundToInt(fx.value(Trigger)),ph=roundToInt(fx.value(PhaseMode));
        const bool details=expanded && !focused;
        expert.setVisible(!focused);
        sourceInfo.setVisible(!focused);
        sourceInfo.setToggleState(expanded,dontSendNotification);
        sourceInfo.setButtonText(trigger[source].getButtonText());
        sourceInfo.status=String(fx.scope.tempo.load(),1).replaceCharacter('.',',')+" BPM";
        expert.highlight=focus.highlight=current==Page::duck?teal:current==Page::phase?violet:blue;
        const int strategy=roundToInt(fx.value(GuardStrategy)),dr=roundToInt(fx.value(DuckRate)),win=roundToInt(fx.value(PhaseWindow));
        const bool sp=fx.value(SpaceOn)>.5,free=fx.value(PhaseTiming)==2,guard=ph==2;
        const bool off=fx.value(Bypass)>.5;
        if (ph!=lastPhase) {
            lastPhase=ph;
            const auto pitchHint=guard?String(u8"Hier sucht Guard den Grundton. "):
                ph?String(u8"Hier gilt der eingestellte Winkel. "):String(u8"Bandmitte für Manuell und Guard. ");
            fields[6].explain(pitchHint+String(u8"Note oder Hz eingeben, etwa A-1, A#0 oder 55 Hz. Pfeile wechseln den Halbton. ct zeigt die Abweichung in Cent. A3 = 440 Hz."));
            const auto bandHint=guard?String(u8"Guard sucht im angezeigten Bereich zwischen 24 und 210 Hz. "):
                ph?String(u8"Die Noten markieren die Filtergrenzen bei −3 dB. "):
                String(u8"Der Bereich zeigt die Grenzen für Guard. PHASE ist aus. ");
            fields[7].explain(bandHint+String(u8"HT zählt Halbtöne je Seite. A0 ±3 HT ergibt F#0 bis C1. Hz setzt die Gesamtbreite. Beide Werte bleiben erhalten."));
            fields[8].explain(guard?String(u8"Je höher der Wert, desto eher greift Guard bei einer Auslöschung ein. Bei 0 % bleibt die Phase unverändert."):
                ph?String(u8"Legt fest, wie viel vom Winkel wirkt. Bei 90° und 50 % dreht PHASE in der Bandmitte um bis zu 45°."):
                String(u8"PHASE ist aus. Unter Manuell dosierst du den Winkel, unter Guard die Empfindlichkeit."));
        }
        auto tab=[this,off](int i,bool on,String info){
            auto& t=sections[i];
            if (t.processing==(on && !off) && t.status==(off?String("Bypass"):info) &&
                t.getToggleState()==(static_cast<int>(current)==i)) return;
            t.processing=on && !off;
            t.status=off?"Bypass":info;
            t.setName(t.getButtonText()+"   "+t.status);
            t.setToggleState(static_cast<int>(current)==i,dontSendNotification);
            t.repaint();
        };
        tab(0,fx.value(Depth)>0,fx.value(Depth)==0?"Aus":"Depth "+String(fx.value(Depth),1).replaceCharacter('.',',')+" %");
        tab(1,ph && fx.value(PhaseMix)>0 && (guard || fx.value(Angle)!=0),
            !ph?String("Aus"):fx.value(PhaseMix)==0?String::fromUTF8("Stärke 0 %"):guard?
                String::fromUTF8("Guard  ·  ")+fx.controls[GuardStrategy]->getCurrentValueAsText():
                String("Manuell   ")+String(fx.value(Angle),1).replaceCharacter('.',',')+String::fromUTF8("°"));
        tab(2,sp && fx.value(SpaceMix)>0,!sp?String("Aus"):String::fromUTF8("Stärke ")+String(fx.value(SpaceMix),1).replaceCharacter('.',',')+" %");
        for (int i=0;i<3;++i) {
            trigger[i].setVisible(details);
            trigger[i].setToggleState(i==source,dontSendNotification);
            phase[i].setVisible(phasePage);
            phase[i].setToggleState(i==ph,dontSendNotification);
            strategies[i].setVisible(phasePage && guard);
            strategies[i].setToggleState(i==strategy,dontSendNotification);
            align[i].setVisible(details && duck);
            align[i].setToggleState(i==roundToInt(fx.value(Align)),dontSendNotification);
            spaceClocks[i].setVisible(details && spacePage);
            spaceClocks[i].setToggleState(i==roundToInt(fx.value(SpaceTiming)),dontSendNotification);
            windows[i].setVisible(details && phasePage && !free);
            windows[i].setToggleState(i==win,dontSendNotification);
        }
        for (int i=0;i<6;++i) {
            rates[i].setVisible(duck);rates[i].setToggleState(i==dr,dontSendNotification);
        }
        for (int i=0;i<5;++i) {
            divisions[i].setVisible(details && phasePage && !free && win==1);
            divisions[i].setToggleState(i==roundToInt(fx.value(PhaseSync)),dontSendNotification);
        }
        for (int i=0;i<int(fields.size());++i) {
            const bool visible=i==0?!focused:i==1?duck:i==2?details:
                i<=4?duck && details:i==5?phasePage && ph==1:
                i<=7?phasePage && details:i==8?phasePage:
                spacePage && (i==9 || i==12 || details);
            fields[i].setVisible(visible);
            fields[i].sync();
        }
        // The entire period is already labelled on the graph. Use that space
        // in the control strip for the numeric duration only in Free mode.
        if (duck && rates[0].getX()!=(dr==5?344:400)) {
            const int x=dr==5?344:400,w=dr==5?287:360;
            for (int i=0;i<6;++i) rates[i].setBounds(x+i*w/6,682,(i+1)*w/6-i*w/6,34);
        }
        duckMs.setVisible(duck && dr==5);
        phaseMs.setVisible(details && phasePage && !free && win==2);
        if (!duckMs.isBeingEdited()) duckMs.setText(ms(fx.value(DuckMs)),dontSendNotification);
        if (!phaseMs.isBeingEdited()) phaseMs.setText(ms(fx.value(PhaseMs)),dontSendNotification);
        lock.setVisible(phasePage && guard && details);
        sustain.setVisible(phasePage && guard && details);
        space.setVisible(spacePage);
        sustain.setToggleState(fx.value(PhaseHold)>.5,dontSendNotification);
        const bool armed=fx.value(PhaseLock)>.5;
        lock.setToggleState(armed,dontSendNotification);
        const int word=fx.memory.display.load(), learned=PhaseMemory::hits(word);
        String msg="Learn & Lock";
        if (armed) msg=learned==4 ? String(word<40000 ? "Lock   Guard   " : "Lock   Frei   ")+
                               String(std::abs(PhaseMemory::tone(word))*.1,1)+" Hz"
                           : "Phase lernen   "+String(learned)+" / 4";
        lock.setButtonText(msg);
        space.setToggleState(sp,dontSendNotification);
        space.setButtonText(sp?"An":"Aus");
        bypass.setToggleState(fx.value(Bypass)>.5,dontSendNotification);
        fields[2].setAlpha(source==0 ? 1.f : .53f);
        for (int i=5;i<=8;++i) fields[i].setAlpha(ph ? 1.f : .68f);
        for (int i=9;i<=12;++i) fields[i].setAlpha(sp ? 1.f : .68f);
        int n=fx.scope.hits.load();
        if (hits!=n) {hits=n;last=Time::getMillisecondCounterHiRes();}
        const auto triggerAge=Time::getMillisecondCounterHiRes()-last;
        sourceInfo.processing=hits>0 && triggerAge<650 && !off;
        sourceInfo.highlight=teal.interpolatedWith(mint,float(std::exp(-.009*triggerAge)));
        display.sync();
        presets.setToggleState(display.presetsVisible(),dontSendNotification);
        tips.setToggleState(helpPreference().enabled,dontSendNotification);
        const int pace=display.spectrumVisible()?30:24;
        if (getTimerInterval()!=1000/pace) startTimerHz(pace);
        help.refresh(Time::getMillisecondCounterHiRes());
        repaint(0,0,getWidth(),74);
        if (!focused) repaint(0,display.getBottom(),getWidth(),getHeight()-display.getBottom());
    }
public:
    void layoutScope() {
        help.dismiss();
        display.setBounds(24,74,1072,focused?646:expanded?374:586);
        timerCallback();
        repaint();
    }
    void showFocus(bool on) {
        focused=on;
        focus.setToggleState(on,dontSendNotification);
        String tip=on?String(u8"Regler wieder einblenden. Die vorherige Ansicht bleibt erhalten."):
                      String(u8"Scope vergrößern und die Regler ausblenden. Zurück mit derselben Taste oder Esc.");
        tip+=focusPreference().saved?String(u8" Neue Fenster merken sich die Auswahl."):
                                     String(u8" Speichern fehlgeschlagen. Die Wahl gilt nur für diese Sitzung.");
        focus.setTooltip(tip);
        layoutScope();
    }
    void toggleFocus() {
        // Two editors may currently show different views. Save this window's
        // new value, never invert a shared flag or save again on close.
        const bool next=!focused;
        focusPreference().store(next);
        showFocus(next);
        if (focused && focus.isShowing()) focus.grabKeyboardFocus();
    }
    bool keyPressed(const KeyPress& key) override {
        if (!focused || key!=KeyPress::escapeKey) return false;
        toggleFocus();
        return true;
    }
    explicit Surface(Plugin& processor) : fx(processor),display(processor) {
        setOpaque(true);
        coin=ImageFileFormat::loadFrom(FusionArt::oculuscoin_png,FusionArt::oculuscoin_pngSize)
            .rescaled(144,144,Graphics::highResamplingQuality);
        mark=brand::lettering();
        mark.applyTransform(mark.getTransformToScaleToFit({71,26,91,20},false));
        display.onTiming=[this]{timerCallback();};
        addAndMakeVisible(display);
        auto chip=[this](Chip& button,String name,int x,int y,int width,Colour accent,
                         String tip, std::function<void()> action) {
            button.setComponentID(name);
            button.setButtonText(name);button.setTooltip(tip);
            button.highlight=accent; button.onClick=std::move(action);
            button.setBounds(x,y,width,34);
            button.setMouseCursor(MouseCursor::PointingHandCursor);
            addAndMakeVisible(button);
        };
        StringArray titles{"DUCK","PHASE","SPACE"};
        const String pages[]{String(u8"Zeichne, wann der Bass der Kick Platz macht und wie er zurückkommt."),
                             String(u8"Prüfe, ob sich Kick und Bass im Tiefbass auslöschen, und richte die Phase aus."),
                             String(u8"Senke gezielt die Frequenzen im Bass ab, auf denen auch die Kick Druck macht.")};
        const Colour colours[]{teal,violet,blue};
        for (int i=0;i<3;++i) {
            auto& button=sections[i];
            chip(button,titles[i],263+181*i,4,172,colours[i],
                pages[i]+String(u8" Der Reiter wechselt nur die Ansicht."),[this,i] {
                    help.dismiss();
                    current=static_cast<Page>(i);
                    display.open(current);
                    timerCallback();repaint();
                });
            button.setSize(172,62);button.section=true;
        }
        chip(focus,"Focus",821,19,38,teal,{},
            [this]{toggleFocus();});
        focus.setName("Scope-Fokus");
        chip(presets,"Presets",867,19,92,teal,
             String(u8"Kurve, Trigger und Klangregler speichern, laden oder als Standard für neue Instanzen festlegen."),
             [this]{display.togglePresets();timerCallback();});
        chip(tips,"Tooltips",959,19,34,teal,String(u8"Schaltet die kurzen Erklärungen für alle Fusion-Fenster ein oder aus."),[this] {
            help.dismiss();
            helpPreference().toggle();
            helpChanged=Time::getMillisecondCounterHiRes();timerCallback();
        });
        tips.setName("Tooltips");tips.setButtonText("?");
        tips.setClickingTogglesState(false);
        StringArray triggerNames{"Audio","MIDI","Host 1/4"};
        const String triggerTips[]{String(u8"Die Kick am Sidechain startet die Kurve. Die Empfindlichkeit stellst du unter Regler ein."),
            String(u8"Jede neue MIDI-Note startet die Kurve. Guard und SPACE brauchen zusätzlich die Kick am Sidechain."),
            String(u8"Bei laufender Wiedergabe startet die Kurve auf jedem Viertelschlag, auch ohne Kick.")};
        StringArray phaseNames{"Aus","Manuell","Guard"};
        StringArray timeNames{"Fix","Learn 16","Auto"};
        const String timeTips[]{String(u8"Nutzt dein Raster und den B1-Versatz. Fix löscht den gelernten Zeitversatz."),
            String(u8"Misst den Beginn der ersten Bassnote nach der Kick. Nach 16 stabilen Treffern bleibt der Zeitversatz fest."),
            String(u8"Passt den B1-Versatz laufend an die letzten 16 erkannten Bassanfänge an. Dein eigener Versatz kommt dazu.")};
        const String phaseTips[]{String(u8"Lässt die Phase des Basses so, wie du sie eingestellt hast."),
            String(u8"Dreht die Bassphase im Zeitfenster um deinen Winkel. Hör Kick und Bass dafür zusammen ab."),
            String(u8"Prüft bei jedem Anschlag, ob Kick und Bass sich im Tiefbass auslöschen. Passt die Phase nur bei klarer Gegenphase an.")};
        for (int i=0;i<3;++i) {
            chip(trigger[i],triggerNames[i],118+69*i,616,i==2?92:69,ink,triggerTips[i],
                [this,i]{setValue(fx.controls[Trigger],i*.5f);timerCallback();});
            chip(align[i],timeNames[i],44+100*i,564,100,teal,timeTips[i],
                [this,i]{setValue(fx.controls[Align],i*.5f);timerCallback();});
            chip(phase[i],phaseNames[i],345+62*i,682,62,violet,phaseTips[i],
                [this,i]{setValue(fx.controls[PhaseMode],i*.5f);timerCallback();});
            for (auto* b:{&trigger[i],&align[i],&phase[i]}) b->segment(i,3);
            trigger[i].quiet=phase[i].quiet=true;
        }
        chip(sustain,"Dauerton",225,535,119,violet,
             String(u8"Erlaubt bei gehaltenem Bass eine Korrektur über das Fenster hinaus. Für einzelne Bassnoten ausgeschaltet lassen."),
             [this]{setValue(fx.controls[PhaseHold],1.f-fx.value(PhaseHold));timerCallback();});
        chip(lock,"Learn & Lock",44,535,174,violet,
             String(u8"Lernt Tonhöhe und Phasenlage aus vier ähnlichen Anschlägen. Guard prüft jede neue Note. Erneut klicken löscht den Lernwert."),
             [this]{setValue(fx.controls[PhaseLock],1.f-fx.value(PhaseLock));timerCallback();});
        chip(space,"Space",454,682,85,blue,String(u8"Schaltet die gezielte Absenkung gemeinsamer Frequenzen ein oder aus. SPACE braucht die Kick am Sidechain."),
             [this]{setValue(fx.controls[SpaceOn],1.f-fx.value(SpaceOn));timerCallback();});
        space.setName("SPACE");
        lock.setName("Learn & Lock");
        phase[0].setName(String(u8"PHASE  ·  Aus"));
        chip(bypass,"Bypass",1001,19,95,amber,String(u8"Lässt den Bass unbearbeitet durch. Klicke erneut, um alle drei Bereiche wieder wie eingestellt zu hören."),
             [this]{setValue(fx.controls[Bypass],1.f-fx.value(Bypass));timerCallback();});
        auto choices=[&](auto& buttons,int id,String prefix,int x,int y,int width,Colour accent,const StringArray& hints){
            const int n=int(buttons.size());
            for (int i=0;i<n;++i) {
                const auto norm=float(i)/(n-1);
                const auto text=fx.controls[id]->getText(norm,32);
                const auto hint=hints.size()==1?hints[0].replace("%note%",text):hints[i];
                chip(buttons[i],text,x+i*width/n,y,(i+1)*width/n-i*width/n,accent,hint,
                     [this,id,norm]{setValue(fx.controls[id],norm);if (id==DuckRate) display.rateSelected();timerCallback();});
                buttons[i].setComponentID(prefix+text);
                buttons[i].segment(i,n);
                buttons[i].quiet=id==DuckRate || id==GuardStrategy;
                buttons[i].setName((id==PhaseWindow?String("Fenster "):id==PhaseSync?String("Fenster bis "):
                    id==SpaceTiming?String("SPACE ab "):prefix)+text);
            }
        };
        choices(strategies,GuardStrategy,"Guard ",544,682,222,violet,{
            String(u8"Entscheidet bei jedem Anschlag neu. Gut für schnelle Rolls mit wechselnden Noten."),
            String(u8"Misst den Grundton getrennt von den Höhen. Hilft bei verzerrtem Bass und hellem Anschlag."),
            String(u8"Nutzt ab dem dritten ähnlichen Anschlag auch frühere Messungen. Die aktuelle Note muss die Gegenphase bestätigen.")});
        choices(rates,DuckRate,"Rate ",400,682,360,teal,{
            String(u8"Passt die ganze DUCK-Kurve in eine Sechzehntelnote. Der Trigger bestimmt, wann sie startet."),
            String(u8"Passt die ganze DUCK-Kurve in eine Achtelnote. Der Trigger bleibt unverändert."),
            String(u8"Verteilt die Kurve über einen Viertelschlag. Bei einem Roll siehst du die Kick und die drei Bassnoten."),
            String(u8"Streckt die Kurve auf zwei Viertelschläge. Ein früherer Trigger startet sie von vorn."),
            String(u8"Verteilt die Kurve über einen ganzen Takt. Ein neuer Trigger startet sie wieder von vorn."),
            String(u8"Legt die Länge der DUCK-Kurve in Millisekunden fest. Sie bleibt auch bei Tempowechseln gleich.")});
        choices(spaceClocks,SpaceTiming,"Space ",44,564,300,blue,{
            String(u8"SPACE hört ab der ersten Sechzehntel nach dem Trigger auf Überlappungen. Der B1-Versatz zählt mit."),
            String(u8"SPACE beginnt auf dem Offbeat, eine Achtelnote nach dem Trigger. Der B1-Versatz bleibt außen vor."),
            String(u8"SPACE sucht sofort ab dem Trigger nach gemeinsamen Frequenzen. Gut für durchgehenden Bass.")});
        choices(windows,PhaseWindow,"Window ",748,490,320,violet,{
            String(u8"Erlaubt bis zu 60 ms beim Roll und 120 ms beim Offbeat. Vor der nächsten Note endet das Fenster früher."),
            String(u8"Die Dauer folgt dem Songtempo. Wähle unten den Notenwert für das PHASE-Fenster."),
            String(u8"Stellt die Dauer in Millisekunden ein. Im Roll endet das Fenster spätestens vor der zweiten Bassnote.")});
        choices(divisions,PhaseSync,"Division ",748,562,320,violet,{
            String(u8"Erlaubt die Korrektur für höchstens %note% ab dem gewählten Bassbeginn. Das Fenster endet vor der nächsten Note.")});
        auto entry=[this](Label& field,int id,int x,int y,int width,Colour colour) {
            editable(field);
            field.setComponentID(fx.controls[id]->paramID);
            field.setName(id==DuckMs?String(u8"DUCK  ·  Länge"):String(u8"PHASE  ·  Dauer"));
            field.setTooltip(id==DuckMs?String(u8"Länge der ganzen Kurve ab dem Trigger. Klicke hier und gib 10 bis 8.000 ms ein."):
                String(u8"So lange darf PHASE ab dem Bassbeginn eingreifen. Das angezeigte Ende hat Vorrang."));
            field.setFont(digits(17.f));
            field.setJustificationType(Justification::centred);
            field.setColour(Label::backgroundColourId,Colours::transparentBlack);
            field.setColour(Label::textColourId,colour);
            field.setBounds(x,y,width,30);
            field.onTextChange=[this,id,&field]{
                auto* param=fx.controls[id];
                if (numeric(field.getText()))
                    setValue(param,param->getValueForText(field.getText()));
                timerCallback();
            };
            addChildComponent(field);
        };
        entry(duckMs,DuckMs,639,684,120,teal);
        entry(phaseMs,PhaseMs,943,562,125,violet);
        chip(sourceInfo,"TriggerMenu",32,672,132,teal,
             String(u8"Die Lampe zeigt eingehende Trigger. Klicke hier für Audio, MIDI oder den Viertelpuls des Hosts."),
             [this]{expert.onClick();});
        sourceInfo.setSize(132,54);
        sourceInfo.setName("Trigger");
        chip(expert,"Expert",956,682,134,teal,String(u8"Öffnet die zusätzlichen Regler für diesen Reiter. Erneut klicken für das große Scope."),
             [this]{
                expanded=!expanded;
                expert.setToggleState(expanded,dontSendNotification);
                layoutScope();
             });
        expert.setName("Regler");expert.setButtonText("Regler");
        auto field=[this](int i,int id,String caption,String tip) {
            auto& box=fields[i];
            box.bind(fx,id,caption,i==0?amber:i<=4?teal:i<=8?violet:blue,tip);
            constexpr int bounds[][3]={{190,672,143},{792,672,137},{44,466,300},
                {392,466,303},{392,539,303},{557,672,186},{392,461,303},{392,522,303},
                {792,672,137},{792,672,137},{392,466,303},{392,539,303},{585,672,168}};
            box.setBounds(bounds[i][0],bounds[i][1],bounds[i][2],54);
            addAndMakeVisible(box);
        };
        field(0,Fusion,"Fusion",String(u8"Dreh nach links, um die erste Bassnote nach der Kick leiser zu machen. Ganz rechts gilt die Kurve ohne zusätzliche Absenkung."));
        field(1,Depth,"Depth",String(u8"Bestimmt, wie stark die ganze Kurve den Bass absenkt. Bei 0 % ist DUCK aus, bei 100 % wirkt die Kurve voll."));
        field(2,Threshold,"Key-Schwelle",String(u8"Nur beim Audio-Trigger. Senke die Schwelle, wenn leise Kicks fehlen. Hebe sie an, wenn zu viel auslöst."));
        field(3,Attack,"Fade",String(u8"Bestimmt, wie schnell der Bass nach dem Trigger leiser wird. Mehr Millisekunden machen den Einstieg weicher."));
        field(4,Offset,"B1-Versatz",String(u8"B1 ist die erste Bassnote nach der Kick. Minus öffnet die Kurve früher, Plus später. PHASE im Roll und SPACE bei 1/16 folgen mit."));
        field(5,Angle,"Winkel",String(u8"Dreht die Phase des Bassbands in beide Richtungen. Vergleiche mit 0°, während Kick und Bass zusammen laufen."));
        field(6,Centre,"Mitte",{});
        field(7,Width,"Breite",{});
        field(8,PhaseMix,String(u8"Stärke"),{});
        field(9,SpaceMix,String(u8"Stärke"),String(u8"Je höher der Wert, desto stärker senkt SPACE die Frequenzen ab, die Kick und Bass gemeinsam betonen."));
        field(10,Low,"Untergrenze",String(u8"Tiefste Frequenz, bei der SPACE die Überlappung misst. Höher einstellen, um den tiefsten Sub zu schonen."));
        field(11,High,"Obergrenze",String(u8"Höchste Frequenz, bei der SPACE die Überlappung misst. Höher einstellen, um mehr vom oberen Bass einzubeziehen."));
        field(12,Release,"Release",String(u8"Wie schnell der Bass nach der Kick wieder frei wird. Die blaue Linie läuft zum Ablesen etwas länger aus. Das ändert den Klang nicht."));
        showFocus(focusPreference().load());
        startTimerHz(24);
    }
    void paint(Graphics& g) override {
        const auto tone=current==Page::duck?teal:current==Page::phase?violet:blue;
        fill(g,getLocalBounds().toFloat(),0,Colour(0xfffaf7f0),Colour(0xffe6dcd0));
        const auto light=ColourGradient(Colour(0xfffffef8),310,-50,Colour(0x00fffef8),760,275,true);
        g.setGradientFill(light);g.fillRect(getLocalBounds());
        g.setImageResamplingQuality(Graphics::highResamplingQuality);
        g.setOpacity(1.f);g.drawImage(coin,Rectangle<float>{17,9,53,53});
        g.setColour(ink);g.fillPath(mark);
        g.setColour(sand::edge);g.drawVerticalLine(173,24,48);
        label(g,{185,11,77,49},"Fusion",27,ink,true);
        if (focused) return;
        const auto p=fx.preview();
        auto title=[&](int x,int y,int width,String s,Colour c=ink){
            label(g,{x,y,width,27},s,17,c,true);
        };
        auto divider=[&](int x,int top,int bottom) {
            g.setColour(sand::edge.withAlpha(.66f));g.drawVerticalLine(x,top,bottom);
        };
        for (auto* field:{&duckMs,&phaseMs}) if (field->isVisible())
            well(g,field->getBounds().toFloat(),tone,false,field->isMouseOver(true) || field->isBeingEdited());
        divider(174,680,718);divider(335,680,718);divider(776,680,718);divider(938,680,718);
        if (current==Page::duck) {
            if (!duckMs.isVisible()) title(355,685,45,"Rate");
        } else if (current==Page::phase) {
            if (!p.phase) title(553,685,202,String(u8"Phase unverändert"),muted);
            if (p.phase==2) divider(537,686,713);
        } else title(360,685,94,"Absenkung");
        if (!expanded) return;
        {
            divider(367,468,594);divider(720,468,594);
            g.setColour(sand::edge.withAlpha(.65f));g.drawHorizontalLine(609,28,1092);
            if (current==Page::duck) {
                title(44,535,274,"B1-Timing");
                title(748,468,317,"B1-Versatz mit Lernwert");
                reading(g,{748,501,306,30},ms(fx.displayedOffset()),20,teal,Justification::centredLeft);
                label(g,{748,549,319,35},"Versatz der ersten Bassnote nach der Kick.",15.7f,muted);
            } else if (current==Page::phase) {
                drawPhaseRange(g,fx);
                if (p.phase!=2) label(g,{44,541,302,31},"Learn & Lock und Dauerton gibt es in Guard.",15,muted);
                title(748,462,310,"Korrekturfenster");
                if (p.timing==2) {
                    title(748,499,310,ms(p.length())+String(u8"  ·  Free"),violet);
                    label(g,{748,546,320,26},"Start und Ende im Scope einstellen.",16,muted);
                } else if (p.window==2) title(748,563,176,"Dauer");
                else if (p.window==1) title(748,533,310,"Notenwert");
                else {
                    title(748,536,310,ms(p.length()),violet);
                    label(g,{748,565,310,24},p.timing?String(u8"Bis zum nächsten Viertel"):"Endet vor B2",15.6f,muted);
                }
            } else {
                title(44,535,304,"Beginn");
                title(748,468,320,"Frequenzbereich");
                reading(g,{748,501,317,30},String(fx.value(Low),1).replaceCharacter('.',',')+String(u8" – ")+
                   String(fx.value(High),1).replaceCharacter('.',',')+" Hz",19,blue,Justification::centredLeft);
                label(g,{748,549,320,35},String(u8"Die Griffe im Spektrum setzen beide Grenzen."),15.7f,muted);
            }
        }
        g.setColour(sand::edge.withAlpha(.52f));g.drawHorizontalLine(656,24,1096);
        const bool recent=sourceInfo.processing;
        label(g,{44,619,70,28},"Trigger",15.5f,ink,true);
        String state;
        const auto& learning=fx.alignment.display;
        if (Time::getMillisecondCounterHiRes()-helpChanged<2300) {
            state=helpPreference().enabled?"Tooltips an":"Tooltips aus";
            if (!helpPreference().saved) state+=String(u8"  ·  nur für diese Sitzung");
        } else if (bypass.getToggleState()) state="Bypass";
        else if (learning.mode.load())
            state=learning.valid.load() ? String(learning.mode.load()==1?"B1 Lock   ":"B1 Auto   ")+String(learning.offset.load()*.001,2)+" ms"
                                        : "B1 messen   "+String(learning.count.load())+" / 16";
        else if (display.isFrozen()) state=current==Page::phase?String(u8"Standbild  ·  Mit Live zurück zur laufenden Anzeige"):String(u8"Standbild  ·  Halten löst das Bild");
        else if (current==Page::phase && p.sustain) state=String(u8"Dauerton auch außerhalb des Fensters");
        else if (!recent) state="Warte auf Trigger";
        else {
            const float reduction=fx.scope.reduction.load(std::memory_order_relaxed);
            label(g,{515,619,45,28},"DUCK",14,muted,true);
            for (int j=0;j<16;++j) {
                g.setColour(float(j+.5f)/16<reduction?teal:muted.withAlpha(.22f));
                g.fillRoundedRectangle(562.f+5*j,628.f,3.f,10.f,1.f);
            }
        }
        label(g,{380,619,405,28},state,15,muted,true,Justification::centred);
        reading(g,{819,619,249,28},String(fx.getLatencySamples())+" Samples PDC   /   v" JucePlugin_VersionString,14.4f,muted);

    }
};

class Editor final : public AudioProcessorEditor {
    Surface surface;
public:
    explicit Editor(Plugin& processor) : AudioProcessorEditor(processor),surface(processor) {
        setResizable(true,true);
        addAndMakeVisible(surface);
        if (auto* c=getConstrainer()) c->setFixedAspectRatio(1120./740.);
        setResizeLimits(896,592,1792,1184);
        surface.setSize(1120,740);
        setSize(1120,740);
        resized();
    }
    void resized() override {
        surface.setTransform(AffineTransform::scale(getWidth()/1120.f,float(getHeight())/std::max(1,surface.getHeight())));
    }
};
} // namespace fusion::ui
juce::AudioProcessorEditor* fusion::Plugin::createEditor() {return new fusion::ui::Editor(*this);}
