#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// OCULUS Q1 • Hero Sand. All colours are sRGB ARGB. Change these roles,
// not DSP parameters, to retune the light theme. No bitmap of the mockup.
namespace cf::ui::colour
{
    using juce::Colour;

    // Porcelain, graphite and the warm shadow tones of the OCULUS hero.
    inline const Colour ink        { 0xff111113 };
    inline const Colour text       { 0xff19181a };
    inline const Colour textDim    { 0xff494440 };
    inline const Colour textDisabled { 0xff847971 };
    inline const Colour muted      { 0xff635c57 };
    inline const Colour ivory      { 0xfff7f3ed };
    inline const Colour paper      { 0xfffffcf7 };
    inline const Colour porcelain  { 0xffeee6dd };
    inline const Colour well       { 0xffdfd2c4 };
    inline const Colour edge       { 0xffb8a99a };
    inline const Colour shadow     { 0xff523c2c };
    inline const Colour gold       { 0xffac7614 };
    inline const Colour goldHot    { 0xffc48a17 };
    inline const Colour crimson    { 0xffb5484d };
    inline const Colour activeBlue { 0xff287fa5 };
    inline const Colour chromeMid  { 0xff494844 };
    inline const Colour chromeBlack { 0xff060607 };
    inline const Colour masterCurve { 0xff504f4d };
    inline const Colour eqScaleText { 0xff835000 };
    inline const Colour analyzerText { 0xff3d3836 };
    inline const Colour freqText   { 0xff282420 };
    inline const Colour freqTextLit = ink, freqReadout = ink, meterLabel = textDim;
    inline const Colour meterTop    { 0xffffe66b };
    inline const Colour meterMiddle { 0xffb7d752 };
    inline const Colour meterBottom { 0xff3a903f };
    inline const Colour peak       { 0xffd02e24 };
    inline const Colour collision  { 0xffe3192d };
    inline const Colour collisionContrast { 0xff004bad };
    inline const Colour grab        { 0xff9b41af };
    inline const Colour grabHeld    { 0xff5076ac };
    inline constexpr float selectionBoost = 0.60f;

    inline const Colour sandTop    { 0xffcdb7a9 };
    inline const Colour sandBase   { 0xffe1cbbe };
    inline const Colour sandFloor  { 0xffcdb8a9 };
    inline const Colour pearlLeft  { 0xfff6e8df };
    inline const Colour pearlRight { 0xfff8e8d9 };
    inline const Colour grid       { 0xff654736 };
    inline const Colour spectrumLine { 0xff92725c };
    inline const Colour spectrumPre  { 0xffaa907a };
    inline const Colour spectrumFill { 0xffac9079 };
    inline constexpr float gridMajor = 0.178f, gridMinor = 0.070f;
    inline constexpr float fillOpacity = 0.33f, floorOpacity = 0.13f;

    // Paint only when the editor's static background cache is invalidated.
    inline void paintCanvas (juce::Graphics& g, float w, float h, bool learning)
    {
        juce::Graphics::ScopedSaveState keep (g);
        g.addTransform (juce::AffineTransform::scale (w / 1000.0f, h / 600.0f));
        juce::ColourGradient base (sandTop, 0, 0, sandFloor, 0, 600, false);
        base.addColour (0.32, sandBase);
        base.addColour (0.72, sandBase);
        g.setGradientFill (base);
        g.fillRect (0, 0, 1000, 600);
        const auto light = [&] (float x, float y, float radius, Colour c)
        {
            juce::ColourGradient spot (c.withAlpha (0.87f), x, y, c.withAlpha (0.0f), x + radius, y, true);
            spot.addColour (0.42, c.withAlpha (0.57f));
            spot.addColour (0.80, c.withAlpha (0.10f));
            g.setGradientFill (spot);
            g.fillRect (0, 0, 1000, 600);
        };
        light (267, 201, 328, pearlLeft);
        light (804, 224, 285, pearlRight);
        if (learning)
            g.fillAll (shadow.withAlpha (0.19f));
    }

    // Index is the persistent parameter slot, never the band's current
    // left-to-right rank. A band retains its colour when crossing a neighbour.
    inline Colour band (int index)
    {
        static const Colour hues[] {
            Colour (0xff65c982), Colour (0xff51b6ef), Colour (0xfff366cb), Colour (0xffef4541),
            Colour (0xffae5cf4), Colour (0xffd4ee57), Colour (0xff29bdd1), Colour (0xff31dfa0)
        };
        const int n = juce::jlimit (0, 23, index);
        return hues[n % 8].interpolatedWith (muted, 0.18f * (float) (n / 8));
    }
    inline Colour bandFill (int index) { return band (index).interpolatedWith (ivory, 0.04f); }

    inline Colour channelCurve (int group)
    {
        switch (group)
        {
            case 1: return Colour (0xff345572);
            case 2: return Colour (0xffbc3937);
            case 3: return Colour (0xff2a8045);
            case 4: return Colour (0xff147997);
            default: return masterCurve;
        }
    }
    inline Colour channelBadge (int group) { return channelCurve (group); }
}
