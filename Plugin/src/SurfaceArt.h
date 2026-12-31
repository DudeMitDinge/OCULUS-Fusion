#pragma once
#include "HeroSand.h"
#include <FusionArt.h>

namespace fusion::ui {
using namespace juce;
namespace sand = cf::ui::colour;
const Colour ink(0xff17191b),muted(0xff655c56),amber(0xff9f4b24),teal(0xff006861),
    violet(0xff654688),blue(0xff275a8a),panel(0xff111a1e),milk(0xfffaf7ef),
    line(0xffb3c5ca),gold(0xffffd18a),mint(0xff6cedd6),orange(0xffffac6c),
    orchid(0xffceafff),sky(0xff95ccff);
inline Colour lightFor(Colour accent) {
    return accent==violet?orchid:accent==blue?sky:accent==amber?orange:mint;
}
inline Font face(float h,bool bold=false) {
    static const auto regular=Typeface::createSystemTypefaceFor(FusionArt::OCULUSTextRegular_ttf,FusionArt::OCULUSTextRegular_ttfSize);
    static const auto strong=Typeface::createSystemTypefaceFor(FusionArt::OCULUSDisplayBold_ttf,FusionArt::OCULUSDisplayBold_ttfSize);
    return Font(FontOptions(bold?strong:regular).withHeight(h*1.065f).withKerningFactor(bold?-.006f:.002f));
}
inline Font digits(float h) {
    static const auto data=Typeface::createSystemTypefaceFor(FusionArt::JetBrainsMonoRegular_ttf,FusionArt::JetBrainsMonoRegular_ttfSize);
    return Font(FontOptions(data).withHeight(h).withKerningFactor(-.025f));
}
inline void label(Graphics& g,Rectangle<int> r,const String& s,float h,Colour c,
                  bool strong=false, Justification j=Justification::centredLeft) {
    g.setColour(c);g.setFont(face(h,strong));g.drawFittedText(s,r,j,1,.91f);
}
inline void reading(Graphics& g,Rectangle<int> r,const String& s,float h,Colour c,
                    Justification j=Justification::centredRight) {
    g.setColour(c);g.setFont(digits(h));g.drawFittedText(s,r,j,1,.92f);
}
inline void fill(Graphics& g,Rectangle<float> box,float radius,Colour a,Colour b) {
    g.setGradientFill(ColourGradient(a,0,box.getY(),b,0,box.getBottom(),false));
    g.fillRoundedRectangle(box,radius);
}
inline void linePath(Graphics& g,const Path& p,Colour c,float thickness=1.5f) {
    g.setColour(c);g.strokePath(p,PathStrokeType(thickness,PathStrokeType::curved,PathStrokeType::rounded));
}
inline void ringLight(Graphics& g,Point<float> o,float r,Colour c,bool on) {
    auto rect=Rectangle<float>(r*2,r*2).withCentre(o);
    g.setColour(milk.withAlpha(.5f));g.fillEllipse(rect.expanded(1).translated(0,.7f));
    g.setColour(Colour(0xff23272a));g.fillEllipse(rect.expanded(1));
    g.setGradientFill(ColourGradient(on?c.brighter(.22f):Colour(0xff565452),o.x,o.y-r,
                        on?c.darker(.14f):Colour(0xff97928d),o.x,o.y+r,false));
    g.fillEllipse(rect.reduced(.45f));
    g.setColour(milk.withAlpha(on?.86f:.24f));g.fillEllipse(o.x-.48f*r,o.y-.68f*r,.9f*r,.53f*r);
}
inline void focusMark(Graphics& g,Rectangle<float> a,Colour c) {
    g.setColour(c);g.drawRoundedRectangle(a.reduced(2),5,1.5f);
}

// The three engravings are fixed tab symbols, separate from the metering.
inline Path engraving(int which) {
    Path p;
    constexpr double turn=6.28318530718;
    if (which==0) {
        for (int j=0;j<8;++j) {
            float t=j/7.f;
            p.startNewSubPath(1,3+13*t);
            p.cubicTo(15+4*t,3+13*t,11+10*t,42-14*t,31+24*t,42-14*t);
            p.cubicTo(53+18*t,42-14*t,48+11*t,3+16*t,76+12*t,3+16*t);
            p.cubicTo(91+7*t,3+16*t,97,11+16*t,114,11+16*t);
        }
    } else if (which==1) {
        for (int j=0;j<11;++j) {
            const double v=j/10.;
            for (int n=0;n<=76;++n) {
                const double t=n/76.;
                const auto y=float(22+std::sin((1.36*t+.28*v-.2)*turn)*(14+4*std::sin(turn*.5*t)));
                if (n==0) p.startNewSubPath(1,y); else p.lineTo(1+113.f*float(t),y);
            }
        }
    } else {
        for (int j=0;j<19;++j) {
            auto t=j/18.f;
            const auto rx=6.f+14.f*std::sin(t*3.14159265f);
            const auto ry=20.f-14.f*std::sin(t*3.14159265f);
            p.addEllipse(8+99*t-rx,22-ry,2*rx,2*ry);
        }
    }
    return p;
}
inline void moduleSelector(Graphics& g,Rectangle<int> bounds,const String& title,
                           int module,Colour tint,bool active,bool processing,bool over,bool pressed) {
    // The line selects the view. The lamp follows the audio path independently.
    const float y=.5f*bounds.getHeight()+(pressed?1.f:0.f);
    static const std::array<Path,3> patterns{engraving(0),engraving(1),engraving(2)};
    if (over) {
        g.setColour(tint.withAlpha(.06f));
        g.fillRoundedRectangle(bounds.toFloat().reduced(3,8),7);
    }
    {
        Graphics::ScopedSaveState keep(g);
        g.addTransform(AffineTransform::scale(.48f,.53f).translated(11.f,y-11.65f));
        linePath(g,patterns[module],tint.withAlpha(active?.94f:over?.76f:.54f),1.42f);
    }
    label(g,{77,pressed?1:0,80,bounds.getHeight()},title,21.5f,active?tint:ink,true);
    const auto lamp=Rectangle<float>(9.f,9.f).withCentre({bounds.getWidth()-18.f,y});
    if (processing) ringLight(g,lamp.getCentre(),4.3f,lightFor(tint),true);
    else {
        g.setColour(muted.withAlpha(.65f));g.drawEllipse(lamp.reduced(.8f),1.35f);
    }
    if (active) {
        g.setColour(tint);
        g.fillRoundedRectangle(10.f,bounds.getHeight()-5.f,bounds.getWidth()-20.f,3.f,1.5f);
    }
}

enum class Symbol {none,power,curve,tracks,sum,forms,grid,undo,redo,plus,remove,back,next,zoom,
                   freeze,expand,collapse,play,stop,pulse};
inline void icon(Graphics& g,Symbol type,float x,float y,float height,Colour c) {
    if (type==Symbol::none) return;
    Graphics::ScopedSaveState keep(g);g.addTransform(AffineTransform::scale(height/18).translated(x,y));
    Path p;
    auto seg=[&](float a,float b,float d,float e){p.startNewSubPath(a,b);p.lineTo(d,e);};
    auto ar=[&](float a,float b,float d,float e,float f,float h) {seg(a,b,d,e);p.lineTo(f,h);};
    switch(type) {
        case Symbol::power:p.addCentredArc(9,9.5f,6.6f,6.6f,0,.68f,5.60f,true);seg(9,1,9,9);break;
        case Symbol::curve:case Symbol::forms:
            p.startNewSubPath(1,3);p.lineTo(3,14);p.lineTo(6,14);p.cubicTo(12,14,9,3,17,3);
            if(type==Symbol::curve) {p.addEllipse(4.5f,12.5f,3,3);p.addEllipse(14,1.5f,3,3);} break;
        case Symbol::tracks:
            for (int i=0;i<5;++i) {
                const float v=std::array<float,5>{2,6,3,7,3}[i];seg(2+3.45f*i,9-v,2+3.45f*i,9+v);
            } break;
        case Symbol::sum:ar(15,3,4,3,10,9);p.lineTo(4,15);p.lineTo(15,15);break;
        case Symbol::grid:p.addRoundedRectangle(2,2,14,14,2);seg(9,2,9,16);seg(2,9,16,9);break;
        case Symbol::undo:case Symbol::redo:
            if(type==Symbol::redo)g.addTransform(AffineTransform::scale(-1,1).translated(18,0));
            ar(7,3,2,8,7,13);p.startNewSubPath(2,8);p.lineTo(10,8);p.quadraticTo(16,8,16,15);break;
        case Symbol::plus: seg(2,9,16,9);seg(9,2,9,16);break;
        case Symbol::remove:seg(2,4,16,4);seg(7,1.5f,11,1.5f);ar(4,6,5,16,13,16);p.lineTo(14,6);seg(9,7,9,13);break;
        case Symbol::back: ar(11,3,5,9,11,15);break;
        case Symbol::next: ar(7,3,13,9,7,15);break;
        case Symbol::zoom:p.addEllipse(1.5f,1.5f,11,11);seg(11.25f,11.25f,16.5f,16.5f);seg(4.5f,7,9.5f,7);seg(7,4.5f,7,9.5f);break;
        case Symbol::freeze:seg(6,3,6,15);seg(12,3,12,15);break;
        case Symbol::expand:ar(3,6,9,12,15,6);break;
        case Symbol::collapse:ar(3,12,9,6,15,12);break;
        case Symbol::play:ar(4,2,15,9,4,16);p.closeSubPath();g.setColour(c);g.fillPath(p);return;
        case Symbol::stop:g.setColour(c);g.fillRoundedRectangle(3,3,12,12,1.5f);return;
        case Symbol::pulse:ar(1,10,4,10,7,2);p.lineTo(10,16);p.lineTo(13,8);p.lineTo(17,8);break;
        default:break;
    }
    linePath(g,p,c,type==Symbol::freeze?2.75f:1.75f);
}

inline void keycap(Graphics& g,Rectangle<int> bounds,String id,String name,Colour accent,
                   bool dark,bool active,bool over,bool pressed) {
    Symbol sym=Symbol::none;
    const bool menu=id=="DuckForms" || id=="DuckGrid" || id=="Presets";
    if (id=="Bypass") sym=Symbol::power;
    if (id=="Spuren") sym=Symbol::tracks;
    if (id=="Summe") sym=Symbol::sum;
    if (id=="Kurve") sym=Symbol::curve;
    if (id=="DuckForms") {sym=Symbol::forms;name="Formen";}
    if (id=="DuckGrid") {sym=Symbol::grid;name=name.upToLastOccurrenceOf(" ",false,false).trim();}
    if (id=="DuckUndo") {sym=Symbol::undo;name="";}
    if (id=="DuckRedo") {sym=Symbol::redo;name="";}
    if (id=="DuckDelete" || id.startsWith("ArchiveCurve") || id.startsWith("ArchivePreset")) sym=Symbol::remove;
    if (id=="DuckAdd" && !active) {sym=Symbol::plus;name="Punkt";}
    if (id=="NextPoint" || id=="PrevPoint") {sym=id=="NextPoint"?Symbol::next:Symbol::back;name="";}
    if ((id=="DuckZoom" || id=="B1 Zoom") && !active) {sym=Symbol::zoom;name="Zoom";}
    if (id=="Halten") sym=name=="Live"?Symbol::play:Symbol::freeze;
    if (id=="Expert") {sym=active?Symbol::expand:Symbol::collapse;name="Regler";}
    if (id=="Transport") sym=name=="Stopp"?Symbol::stop:Symbol::play;
    const bool trigger=id=="Audio" || id=="MIDI" || id=="Host 1/4";
    const auto r=bounds.toFloat().reduced(.65f,1.1f);
    const auto hot=lightFor(accent);
    const float rad=6.2f;
    Colour text=dark?milk:ink;
    if (dark && !active && !over && !pressed &&
        (id.startsWith("Duck") || id.endsWith("Point") || id=="Halten" || id=="B1 Zoom")) {
        text=(menu || id=="DuckZoom" || id=="B1 Zoom")?milk:line;
    } else if (dark) {
        auto body=active?hot:Colour(over?0xff34434b:0xff232f35);
        if (pressed) body=body.darker(.14f);
        fill(g,r,rad,body.brighter(active?.06f:.025f),body.darker(active?.08f:.13f));
        text=active?panel:milk;
        if (id=="DuckDelete" && over) text=Colour(0xffffb0a6);
        g.setColour((active?milk:line).withAlpha(over?.47f:active?.21f:.17f));
        g.drawRoundedRectangle(r.reduced(.5f),rad,.85f);
    } else if (!over && !pressed && !active && (id=="Bypass" || id=="Presets")) {
        text=ink;
    } else {
        const auto tone=trigger?Colour(0xff24282a):accent;
        const auto base=active?tone:over?sand::paper:sand::ivory;
        auto top=active?base.brighter(.11f):over?sand::paper:Colour(0xfffffdf7);
        auto bottom=active?base.darker(.09f):over?sand::ivory:Colour(0xffeae3db);
        if (pressed) {top=base.darker(.09f);bottom=base;}
        g.setColour(sand::shadow.withAlpha(.22f));g.fillRoundedRectangle(r.translated(0,1.05f),rad);
        fill(g,r,rad,top,bottom);
        g.setColour((over?accent:sand::shadow).withAlpha(over?.50f:.19f));
        g.drawRoundedRectangle(r,rad,.9f);
        text=active?milk:ink;
    }
    const auto font=face(dark?15.6f:16.5f,true);
    const float size=name.isEmpty()?17.f:14.5f;
    const float inset=(sym!=Symbol::none && name.isNotEmpty()?size+6:0);
    const float end=menu?15.f:0.f;
    float centre=r.getCentreY()+(pressed?.8f:0.f);
    float x=r.getCentreX()-.5f*std::min(r.getWidth()-9.f,
        GlyphArrangement::getStringWidth(font,name)+inset+end);
    if (sym!=Symbol::none) icon(g,sym,name.isEmpty()?r.getCentreX()-size*.5f:x,centre-size*.5f,size,text);
    if (menu) icon(g,Symbol::expand,r.getRight()-18,centre-5,10,text);
    g.setColour(text);g.setFont(font);
    g.drawFittedText(name,bounds.translated(roundToInt((inset-end)*.5f),pressed?1:0)
        .withSizeKeepingCentre(std::max(1,bounds.getWidth()-int(inset+end)-8),bounds.getHeight()),Justification::centred,1,.92f);
}
inline void well(Graphics& g,Rectangle<float> r,Colour glow,bool dark,bool hot=false) {
    g.setColour((dark?milk:sand::paper).withAlpha(dark?.09f:.9f));
    g.fillRoundedRectangle(r.translated(0,1),5);
    fill(g,r,5,Colour(dark?0xff0a1216:0xffe7e0d7),Colour(dark?0xff172128:0xfffbf7f1));
    g.setColour((hot?glow:dark?line:sand::shadow).withAlpha(hot?.84f:.26f));
    g.drawRoundedRectangle(r.reduced(.5f),5,hot?1.35f:.9f);
}
inline void screen(Graphics& g,Rectangle<float> r,Colour tone) {
    g.setColour(sand::paper.withAlpha(.78f));g.fillRoundedRectangle(r.translated(0,1.4f),13);
    const Colour base(0xff0b1115);
    fill(g,r,13,Colour(0xff3d4141),Colour(0xff232727));
    const auto inner=r.reduced(2.5f);
    fill(g,inner,11,Colour(0xff192328),base);
    ColourGradient wash(tone.withAlpha(.07f),r.getX()+130,r.getY()+38,
                        tone.withAlpha(0.f),r.getRight()*.80f,r.getBottom(),true);
    g.setGradientFill(wash);g.fillRoundedRectangle(inner,11);
    g.setColour(Colours::black.withAlpha(.68f));g.drawRoundedRectangle(inner,11,1.2f);
    g.setColour(Colours::white.withAlpha(.10f));g.drawHorizontalLine(int(r.getY())+51,r.getX()+16,r.getRight()-16);
}
inline void sliderArt(Graphics& g,float w,float y,float p,Colour c,bool over,bool bipolar) {
    const auto rail=Rectangle<float>(9,y-3,w-18,6);
    const float x=8+(w-16)*p;
    const float origin=bipolar?w/2:8;
    for (int i=0;i<=20;++i) {
        const auto u=roundToInt(8+(w-16)*i/20.f);
        g.setColour((i%5==0?muted:sand::shadow).withAlpha(i%5==0?.62f:.32f));
        g.drawVerticalLine(u,y-7-(i%5==0?3.f:0.f),y-5.5f);
    }
    g.setColour(sand::paper);g.fillRoundedRectangle(rail.translated(0,1.2f),3);
    fill(g,rail,3,Colour(0xff91877e),Colour(0xffd0c6ba));
    if (std::abs(x-origin)>0)
        fill(g,{std::min(origin,x),y-2.6f,std::abs(x-origin),5.2f},2.5f,c.darker(.12f),c.brighter(.18f));
    if (bipolar) {g.setColour(c);g.drawVerticalLine(roundToInt(origin),y-10,y+6);}
    const auto body=Rectangle<float>(16,18).withCentre({x,y});
    for (int i=1;i<=3;++i) {
        g.setColour(sand::shadow.withAlpha(.10f));g.fillRoundedRectangle(body.expanded(.65f*i).translated(0,1.6f),5);
    }
    g.setColour(ink);g.fillRoundedRectangle(body,4);
    fill(g,body.reduced(.9f),3.7f,Colour(0xff656969),Colour(0xff191b1d));
    fill(g,body.reduced(2.3f),2.6f,Colour(0xff27292b),Colour(0xff474948));
    g.setColour(over?milk:lightFor(c));g.fillRoundedRectangle(x-1.1f,y-5.4f,2.2f,10.8f,1);
}
} // namespace fusion::ui
