#pragma once
#include "Controls.h"
#include "PhaseReview.h"

namespace fusion::ui {
class PhaseStrip final : public Component, public SettableTooltipClient {
    struct Tile final : public TextButton {
        int serial=-1;
        Path wave;
        bool corrected=false;
        void bind(const PhaseTake* take,int order,bool picked) {
            setToggleState(picked,dontSendNotification);
            setEnabled(take!=nullptr);
            if (!take) {serial=-1;setTooltip({});return;}
            setButtonText(String(order));
            if (serial==take->raw.serial) return;
            serial=take->raw.serial;
            corrected=take->raw.first>=0;
            setTooltip(String(u8"Schlag zum Vergleichen festhalten. Türkis markiert eine Korrektur. Mit „Live“ zurück zur laufenden Anzeige."));
            const auto& hit=take->raw;
            float peak=.0001f;
            for (int i=0;i<hit.count;++i) peak=std::max(peak,std::abs(take->filtered[i].key));
            wave.clear();
            for (int j=0;j<=104;++j) {
                const int i=std::min(hit.count-1,j*(hit.count-1)/104);
                const float val=-10.3f*take->filtered[i].key/peak;
                if (!j) wave.startNewSubPath(25.f,val);
                else wave.lineTo(25.f+.5f*j,val);
            }
            repaint();
        }
        void paintButton(Graphics& g,bool over,bool pressed) override {
            const bool picked=getToggleState();
            const auto r=getLocalBounds().toFloat().reduced(1,2);
            const auto col=picked?orchid:line;
            g.setColour(col.withAlpha(picked?.16f:over && isEnabled()?.13f:.048f));
            g.fillRoundedRectangle(r,6);
            if (!isEnabled()) {
                label(g,getLocalBounds(),String(u8"—"),15,line.withAlpha(.42f),false,Justification::centred);return;
            }
            if (picked || over) {
                g.setColour(col.withAlpha(pressed?1.f:.65f));
                g.drawRoundedRectangle(r.reduced(.6f),6,1.15f);
            }
            const int mid=getHeight()/2;
            label(g,{3,mid-13,22,25},getButtonText(),16,picked?orchid:milk,true,Justification::centred);
            g.setColour(picked?orchid:over?milk:line.withAlpha(.82f));
            g.strokePath(wave,PathStrokeType(1.2f,PathStrokeType::curved),AffineTransform::translation(0,float(mid)));
            if (corrected) {
                g.setColour(mint);g.fillRoundedRectangle(25.f,mid+13.f,52.f,2.f,1.f);
            }
        }
    };
    std::array<Tile,Scope::capacity> tiles;
    PhaseReview& review;
    bool valid=false;
    static String gainText(double db) {
        if (std::abs(db)<.005) return "0,00 dB";
        return (db>0?String("+"):String())+String(db,2).replaceCharacter('.',',')+" dB";
    }
public:
    std::function<void(int)> onSelect;
    explicit PhaseStrip(PhaseReview& r) : review(r) {
        setComponentID("PhaseHistory");
        setName(String(u8"PHASE  ·  Subgewinn"));
        int i=0;
        for (auto& tile:tiles) {
            tile.setComponentID("PhaseKick"+String(i+1));
            tile.onClick=[this,i]{if (onSelect) onSelect(i);};
            // Select the tile on press, before the next trigger can move it.
            tile.setTriggeredOnMouseDown(true);
            addAndMakeVisible(tile);
            ++i;
        }
    }
    void refresh(bool show) {
        valid=show;
        for (int i=0;i<Scope::capacity;++i)
            tiles[i].bind(review.at(i),i+1+review.size()-Scope::capacity,review.selected==i);
        const auto* t=review.current();
        String help;
        if (!valid || !t) help=String(u8"Klicke auf einen der letzten acht Kicks oder warte auf einen neuen Schlag.");
        else if (t->reading==PhaseTake::Reading::shortWindow) help=String(u8"Für den Vergleich sind weniger als 8 ms im PHASE-Fenster vorhanden.");
        else if (t->reading==PhaseTake::Reading::noOverlap) help=String(u8"Kick und Bass überlappen sich zu wenig oder der Sub ist zu leise.");
        else if (t->reading==PhaseTake::Reading::floor) help=String(u8"Die Summe ist fast stumm. Ein dB-Vergleich wäre hier unzuverlässig.");
        else help=String(u8"Mono-Summe unter 100 Hz mit und ohne PHASE, von ")+ms(t->from)+" bis "+ms(t->to)+String(u8". DUCK und SPACE bleiben gleich. Minus bedeutet weniger Sub.");
        setTooltip(help);repaint();
    }
    void resized() override {
        for (int i=0;i<Scope::capacity;++i) tiles[i].setBounds(101+91*i,6,86,getHeight()-15);
    }
    void paint(Graphics& g) override {
        g.setColour(line.withAlpha(.17f));g.drawHorizontalLine(0,20,float(getWidth()-20));
        g.drawVerticalLine(849,9.f,float(getHeight()-13));
        label(g,{23,5,74,23},"Kicks",16,milk,true);
        label(g,{23,25,78,22},review.held?"Gehalten":"Live",14,review.held?orchid:line,false);
        const auto* t=review.current();
        const bool ok=valid && t && t->reading==PhaseTake::Reading::ok;
        const auto tone=!ok || std::abs(t->gainDb)<.005?milk:t->gainDb>0?mint:Colour(0xffff9187);
        label(g,{857,3,200,21},String(u8"Subgewinn  ·  PHASE"),14.7f,line,true,Justification::centred);
        reading(g,{857,22,200,27},ok?gainText(t->gainDb):String(u8"—"),21.5f,tone,Justification::centred);
    }
};
} // namespace fusion::ui
