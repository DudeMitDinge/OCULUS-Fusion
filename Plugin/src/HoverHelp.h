#pragma once
#include "Controls.h"
#include "Profile.h"

namespace fusion::ui {
// Kept outside the host state and the preset libraries. Only the editor
// thread reads on open and writes on an explicit change.
struct ViewPreference {
    File file;
    bool initial,enabled,saved=true;
    ViewPreference(const char* name,bool fallback)
        : file(profileDirectory().getChildFile(name)),
          initial(fallback),enabled(fallback) {}
    bool load() {
        // Keep the last choice in this process if the directory was read-only.
        if (saved) {
            const auto v=file.getSize()<=16?file.loadFileAsString().trim():String();
            enabled=v=="1" || (initial && v!="0");
        }
        return enabled;
    }
    void store(bool on) {
        enabled=on;
        saved=file.getParentDirectory().createDirectory().wasOk() && file.replaceWithText(on?"1":"0");
    }
    void toggle() {store(!enabled);}
};
inline ViewPreference& helpPreference() {
    static ViewPreference preference=[] {
        ViewPreference value("Tooltips.txt",true);
        value.load();
        return value;
    }();
    return preference;
}
inline ViewPreference& focusPreference() {
    static ViewPreference preference("Focus.txt",false);
    return preference;
}
// A child of this editor only. JUCE's default TooltipWindow queries the
// innermost child (often the value label) and listens across the host.
class HoverHelp final : public Component {
    Component& surface;
    Component::SafePointer<Component> target;
    Point<int> cursor,rest;
    double since=0;
    String heading,body;
    Colour accent;
    TextLayout layout;

    static bool isCanvas(const Component& c) {
        return c.getComponentID()=="DuckGraph" || c.getComponentID()=="Scope";
    }
    Component* controlAt(Point<int> pos) const {
        auto* c=surface.getComponentAt(pos);
        if (!c || !c->isEnabled() || dynamic_cast<TextEditor*>(c) || c->findParentComponentOfClass<TextEditor>()) return nullptr;
        if (auto* l=dynamic_cast<Label*>(c); l && l->isBeingEdited()) return nullptr;
        if (auto* f=dynamic_cast<Field*>(c->getParentComponent())) return f;
        return dynamic_cast<TooltipClient*>(c)?c:nullptr;
    }
    void move(const MouseEvent& e) {
        if (!helpPreference().enabled || !e.source.canHover() || e.mods.isAnyMouseButtonDown()) {dismiss();return;}
        cursor=e.getEventRelativeTo(&surface).getPosition();
        auto* c=controlAt(cursor);
        if (!c) {dismiss();return;}
        const auto distance=cursor.getDistanceFrom(rest);
        if (c!=target.getComponent() || (!isVisible() && distance>6)
            || (isVisible() && (getBounds().contains(cursor) || (isCanvas(*c) && distance>10)))) {
            dismiss();target=c;rest=cursor;since=Time::getMillisecondCounterHiRes();
        }
    }
    Rectangle<int> getBoundsFor(Component& c) const {
        auto bounds=surface.getLocalArea(&c,c.getLocalBounds());
        return bounds;
    }
    void show(Component& c,String tip) {
        body=std::move(tip);
        heading=c.getName();
        accent=heading.startsWith("PHASE")?orchid:mint;
        if (auto* f=dynamic_cast<Field*>(&c)) {
            heading=f->helpTitle();accent=f->helpColour();
        } else if (auto* button=dynamic_cast<Button*>(&c)) {
            if (auto* chip=dynamic_cast<Chip*>(button)) accent=lightFor(chip->highlight);
            if (heading.isEmpty()) heading=button->getButtonText().removeCharacters(String(u8"▾")).trim();
        }
        if (heading.isEmpty()) heading="Fusion";
        AttributedString copy;
        copy.setLineSpacing(2.f);
        copy.append(body,face(16.5f),milk);
        layout.createLayoutWithBalancedLineLengths(copy,322.f);
        const auto w=std::clamp(int(std::ceil(layout.getWidth()))+42,235,366);
        const auto h=int(std::ceil(layout.getHeight()))+59;
        const auto anchor=getBoundsFor(c);
        const auto space=surface.getLocalBounds().reduced(8);
        int x=anchor.getCentreX()-w/2;
        int y=anchor.getY()-h-4;
        if (y<space.getY()) y=anchor.getBottom()+4;
        // Keep the entire plot and its existing ms / level readout visible.
        if (isCanvas(c)) {x=cursor.x-w/2;y=anchor.getY()+103-h;}
        setBounds(Rectangle<int>(x,y,w,h).constrainedWithin(space));
        setVisible(true);repaint();
    }
public:
    static constexpr double delayMs=460;
    explicit HoverHelp(Component& parent) : surface(parent) {
        setComponentID("HoverHelp");setAccessible(false);
        setInterceptsMouseClicks(false,false);setAlwaysOnTop(true);
        surface.addChildComponent(*this);
        surface.addMouseListener(this,true);
    }
    ~HoverHelp() override {surface.removeMouseListener(this);}
    void dismiss() {target=nullptr;setVisible(false);}
    void mouseEnter(const MouseEvent& e) override {move(e);}
    void mouseMove(const MouseEvent& e) override {move(e);}
    void mouseExit(const MouseEvent& e) override {
        const auto p=e.getEventRelativeTo(&surface).getPosition();
        if (target!=nullptr && surface.getComponentAt(p)!=e.eventComponent && controlAt(p)==target.getComponent()) return;
        dismiss();
    }
    void mouseDown(const MouseEvent&) override {dismiss();}
    void mouseDrag(const MouseEvent&) override {dismiss();}
    void mouseWheelMove(const MouseEvent&,const MouseWheelDetails&) override {dismiss();}
    // Called by the existing UI refresh. No separate window, thread or focus.
    void refresh(double now) {
        auto* c=target.getComponent();
        if (!helpPreference().enabled && c) {dismiss();return;}
        if (!c) {if (isVisible()) dismiss();return;}
        if (c!=controlAt(cursor) || c->isCurrentlyBlockedByAnotherModalComponent()) {dismiss();return;}
        if (now-since<delayMs) return;
        const auto tip=dynamic_cast<TooltipClient&>(*c).getTooltip();
        if (tip.isEmpty()) {dismiss();return;}
        if (!isVisible() || tip!=body) show(*c,tip);
    }
    void paint(Graphics& g) override {
        auto r=getLocalBounds().toFloat().reduced(5);
        for (int i=4;i>0;--i) {
            g.setColour(Colours::black.withAlpha(.058f));
            g.fillRoundedRectangle(r.expanded(float(i)).translated(0,1),9.f+i);
        }
        fill(g,r,9,Colour(0xff223036),panel);
        g.setColour(accent.withAlpha(.55f));g.drawRoundedRectangle(r,9,1);
        g.setColour(accent);g.fillRoundedRectangle(20,19,3,14,1.5f);
        g.setFont(face(17.f,true));
        g.drawText(heading,31,13,getWidth()-50,24,Justification::centredLeft,true);
        layout.draw(g,{20.f,41.f,float(getWidth()-40),float(getHeight()-52)});
    }
};
} // namespace fusion::ui
