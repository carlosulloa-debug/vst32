#include "PluginEditor.h"

using namespace juce;
using V = VelvetProcessor;

namespace
{
    int ci (double v, int maxIdx) { return jlimit (0, maxIdx, (int) std::lround (v)); }
}

VelvetEditor::VelvetEditor (VelvetProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&laf);
    setSize (800, 500);

    auto pct = [] (double v) { return String (roundToInt (v * 100.0)) + "%"; };
    auto one = [] (double v) { return String (v, 1); };

    addKnob (0, "lowFreq",   "LOW FREQ",  [] (double v) { return String (V::lowFreqs[(size_t) ci (v, 3)]) + " Hz"; });
    addKnob (1, "lowBoost",  "BOOST",     one);
    addKnob (2, "lowAtten",  "ATTEN",     one);
    addKnob (3, "hiFreq",    "HIGH FREQ", [] (double v) { return String (V::hiFreqs[(size_t) ci (v, 6)] / 1000) + " kHz"; });
    addKnob (4, "hiBoost",   "BOOST",     one);
    addKnob (5, "hiBW",      "BANDWIDTH", one);
    addKnob (6, "hiAttFreq", "ATTEN SEL", [] (double v) { return String (V::hiAttFreqs[(size_t) ci (v, 2)] / 1000) + " kHz"; });
    addKnob (7, "hiAtten",   "ATTEN",     one);
    addKnob (8, "drive",     "DRIVE",     pct);
    addKnob (9, "presence",  "PRESENCE",  pct);
    addKnob (10, "mix",      "MIX",       pct);
    addKnob (11, "output",   "OUTPUT",    [] (double v) { return String (v, 1) + " dB"; });

    startTimerHz (30);
}

VelvetEditor::~VelvetEditor()
{
    setLookAndFeel (nullptr);
}

void VelvetEditor::addKnob (int i, const String& id, const String& name, std::function<String (double)> fmt)
{
    auto& k = knobs[(size_t) i];

    k.slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (Slider::TextBoxBelow, true, 80, 16);
    k.slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    k.slider.setColour (Slider::textBoxTextColourId, vel::text);
    k.slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    k.slider.setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);

    k.att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.slider);
    k.slider.textFromValueFunction = std::move (fmt);
    k.slider.updateText();

    k.label.setText (name, dontSendNotification);
    k.label.setJustificationType (Justification::centred);
    k.label.setColour (Label::textColourId, vel::text);
    k.label.setInterceptsMouseClicks (false, false);

    addAndMakeVisible (k.slider);
    addAndMakeVisible (k.label);
}

void VelvetEditor::resized()
{
    for (int i = 0; i < 12; ++i)
    {
        const int row = i < 8 ? 0 : 1;
        const int col = i < 8 ? i : i - 4;
        const int x   = 24 + col * 94;
        const int y0  = row == 0 ? 232 : 366;

        knobs[(size_t) i].label.setBounds (x, y0, 94, 14);
        knobs[(size_t) i].slider.setBounds (x, y0 + 14, 94, 92);
    }
}

void VelvetEditor::timerCallback()
{
    const float p = proc.inPeak.load();
    level = jmax (jmin (p, 1.f), level * 0.88f);
    repaint (eqCard.toNearestInt());
    repaint (satCard.toNearestInt());
}

// ------------------------------------------------------------------ dibujo

void VelvetEditor::drawInset (Graphics& g, Rectangle<float> r, float radius) const
{
    g.setColour (vel::well);
    g.fillRoundedRectangle (r, radius);

    g.setGradientFill (ColourGradient (vel::shadowDark, r.getX(), r.getY(),
                                       vel::shadowLight, r.getRight(), r.getBottom(), false));
    g.drawRoundedRectangle (r.reduced (1.f), radius, 2.f);
}

void VelvetEditor::drawEQCurve (Graphics& g, Rectangle<float> r) const
{
    const double sr = jmax (8000.0, proc.getSampleRate() > 0 ? proc.getSampleRate() : 44100.0);
    const float range = 16.f;

    auto xOf = [&] (float f) { return r.getX() + r.getWidth() * std::log (f / 20.f) / std::log (1000.f); };
    auto yOf = [&] (float db) { return r.getCentreY() - (db / range) * (r.getHeight() * 0.5f); };

    // rejilla
    g.setColour (Colour (0x18000000));
    for (float f : { 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f })
        g.drawVerticalLine ((int) xOf (f), r.getY(), r.getBottom());
    for (float db : { -12.f, -6.f, 6.f, 12.f })
        g.drawHorizontalLine ((int) yOf (db), r.getX(), r.getRight());
    g.setColour (Colour (0x33000000));
    g.drawHorizontalLine ((int) yOf (0.f), r.getX(), r.getRight());

    g.setColour (vel::text.withAlpha (0.8f));
    g.setFont (Font (FontOptions (10.f)));
    g.drawText ("100", Rectangle<float> (xOf (100.f) - 16, r.getBottom() - 12, 32, 12), Justification::centred);
    g.drawText ("1k",  Rectangle<float> (xOf (1000.f) - 16, r.getBottom() - 12, 32, 12), Justification::centred);
    g.drawText ("10k", Rectangle<float> (xOf (10000.f) - 16, r.getBottom() - 12, 32, 12), Justification::centred);

    // curva (respuesta real de los filtros con los valores actuales)
    const auto c = V::makeEQ (sr, proc.readEQ());
    Path curve;
    const int N = 240;
    for (int i = 0; i <= N; ++i)
    {
        const float f = 20.f * std::pow (1000.f, (float) i / (float) N);
        double mag = 1.0;
        for (auto& k : c)
            mag *= k->getMagnitudeForFrequency ((double) f, sr);

        const float db = jlimit (-range, range, Decibels::gainToDecibels ((float) mag));
        const float x = xOf (f), y = yOf (db);
        if (i == 0) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
    }

    Path fill (curve);
    fill.lineTo (r.getRight(), yOf (0.f));
    fill.lineTo (r.getX(), yOf (0.f));
    fill.closeSubPath();
    g.setColour (vel::warm.withAlpha (0.14f));
    g.fillPath (fill);

    g.setColour (vel::accent);
    g.strokePath (curve, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
}

void VelvetEditor::drawSatCurve (Graphics& g, Rectangle<float> r) const
{
    const float side = jmin (r.getWidth(), r.getHeight() - 14.f);
    auto sq = Rectangle<float> (side, side).withCentre (r.getCentre().translated (0.f, -6.f));

    Shaper sh;
    sh.set (proc.apvts.getRawParameterValue ("drive")->load());

    auto px = [&] (float x) { return sq.getX() + x * sq.getWidth(); };
    auto py = [&] (float y) { return sq.getBottom() - jlimit (0.f, 1.f, y) * sq.getHeight(); };

    // marco + diagonal (lo que sería sin saturación)
    g.setColour (Colour (0x22000000));
    g.drawRect (sq, 1.f);
    const float dashes[] = { 3.f, 3.f };
    g.drawDashedLine (Line<float> (px (0), py (0), px (1), py (1)), dashes, 2, 1.f);

    // curva de transferencia: entrada -> salida
    Path curve;
    for (int i = 0; i <= 100; ++i)
    {
        const float x = (float) i / 100.f;
        const float y = sh (x);
        if (i == 0) curve.startNewSubPath (px (x), py (y)); else curve.lineTo (px (x), py (y));
    }
    g.setColour (vel::accent);
    g.strokePath (curve, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));

    // punto vivo: dónde está tocando la señal ahora mismo
    const float lx = px (level), ly = py (sh (level));
    g.setColour (vel::warm.withAlpha (0.35f));
    g.drawVerticalLine ((int) lx, ly, sq.getBottom());
    g.setColour (vel::warm);
    g.fillEllipse (lx - 4.f, ly - 4.f, 8.f, 8.f);

    g.setColour (vel::text.withAlpha (0.8f));
    g.setFont (Font (FontOptions (10.f)));
    g.drawText ("IN", Rectangle<float> (sq.getX(), r.getBottom() - 12, sq.getWidth(), 12), Justification::centred);
    g.drawText ("OUT", Rectangle<float> (r.getX() - 4.f, sq.getY() - 2.f, 30.f, 12), Justification::left);
}

void VelvetEditor::paint (Graphics& g)
{
    g.fillAll (vel::bg);

    drawInset (g, eqCard);
    drawInset (g, satCard);
    drawEQCurve (g, eqCard.reduced (12.f));
    drawSatCurve (g, satCard.reduced (14.f));

    auto caption = [&] (const String& t, int col0, int cols, int y)
    {
        g.setColour (vel::text.withAlpha (0.65f));
        g.setFont (Font (FontOptions (10.f)));
        g.drawText (t, 24 + col0 * 94, y, cols * 94, 14, Justification::centred);
    };

    caption ("LOW",         0, 3, 212);
    caption ("HIGH BOOST",  3, 3, 212);
    caption ("HIGH ATTEN",  6, 2, 212);
    caption ("SATURATION",  4, 4, 346);

    // marca
    g.setColour (vel::text.withAlpha (0.55f));
    g.setFont (Font (FontOptions (34.f)));
    g.drawText ("velvet", 24, 384, 300, 40, Justification::left);
    g.setFont (Font (FontOptions (11.f)));
    g.drawText ("analog tone eq  /  pultec style", 26, 424, 300, 16, Justification::left);
}
