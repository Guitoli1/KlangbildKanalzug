#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "TunerDsp.h"
#include "VintageUI.h"

// Anzeige des Stimmgeräts: Zeigerinstrument ±50 Cent, großer Notenname, Lampen ♭ / ✓ / ♯.
// Wird von Klangbild Stimmer, Kanalzug und Bass benutzt. update() aus einem Timer der Oberfläche aufrufen.
namespace tuner
{
class View : public juce::Component
{
public:
    explicit View (VintageLookAndFeel& l) : lnf (l) {}

    void update (const Input& in, float refA, float dt)
    {
        const auto r = det.detect (in);
        ref = refA;
        level = r.levelDb;
        if (r.freq > 0 && r.clarity > 0.6f)
        {
            const auto n = noteFor (r.freq, refA);
            if (n.midi != note.midi) shownCents = n.cents;     // neuer Ton: Zeiger springt
            note = n;
            freq = r.freq;
            hold = 1.5f;
        }
        else
            hold = juce::jmax (0.0f, hold - dt);
        const float target = hold > 0 ? note.cents : 0.0f;
        shownCents += (target - shownCents) * juce::jmin (1.0f, dt * 12.0f);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace vintage;
        const auto b = getLocalBounds().toFloat();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff3e7c8), b.getCentreX(), b.getY(), juce::Colour (0xffd9c79f), b.getCentreX(), b.getBottom(), false));
        g.fillRoundedRectangle (b, 6.0f);   // beleuchtete Skala wie ein altes Messinstrument

        const bool active = hold > 0;
        const float alpha = active ? 1.0f : 0.35f;

        // Skala: Bogen von −50 bis +50 Cent
        // Drehpunkt weit unterhalb: flacher Bogen im oberen Drittel, darunter Platz für den Notennamen
        const juce::Point<float> pivot (b.getCentreX(), b.getY() + b.getHeight() * 2.3f);
        const float radius = b.getHeight() * 2.16f;
        const float maxAngle = juce::jmin (0.5f, std::asin (juce::jmin (0.99f, 0.44f * b.getWidth() / radius)));
        auto angleFor = [maxAngle] (float cents) { return juce::jlimit (-50.0f, 50.0f, cents) / 50.0f * maxAngle; };
        for (int c = -50; c <= 50; c += 5)
        {
            const float a = angleFor ((float) c);
            const bool major = c % 10 == 0;
            const float r1 = radius - (major ? 22.0f : 14.0f), r2 = radius - 4.0f;
            const auto p1 = pivot.getPointOnCircumference (r1, a), p2 = pivot.getPointOnCircumference (r2, a);
            g.setColour (std::abs (c) <= 5 ? juce::Colour (0xff3e8b2e) : ink);
            g.drawLine ({ p1, p2 }, major ? 2.2f : 1.2f);
            if (major && c != 0)
            {
                g.setFont (lnf.labelFont (11.0f, 0.05f));
                const auto pt = pivot.getPointOnCircumference (r1 - 12.0f, a);
                g.drawText (juce::String (c > 0 ? "+" : "") + juce::String (c), juce::Rectangle<float> (40.0f, 14.0f).withCentre (pt), juce::Justification::centred);
            }
        }
        // grüner Bereich in der Mitte
        {
            juce::Path arc;
            arc.addCentredArc (pivot.x, pivot.y, radius - 2.0f, radius - 2.0f, 0.0f, angleFor (-3.0f), angleFor (3.0f), true);
            g.setColour (juce::Colour (0xff4caf50).withAlpha (0.6f));
            g.strokePath (arc, juce::PathStrokeType (6.0f));
        }

        // Notenname
        const auto nameArea = b.withTrimmedTop (b.getHeight() * 0.38f).withTrimmedBottom (b.getHeight() * 0.2f);
        g.setColour (ink.withAlpha (alpha));
        g.setFont (lnf.labelFont (nameArea.getHeight() * 0.95f, 0.0f));
        const juce::String nm = note.midi >= 0 ? note.name : juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93"));
        g.drawText (nm, nameArea, juce::Justification::centred);
        if (note.midi >= 0)
        {
            g.setFont (lnf.labelFont (nameArea.getHeight() * 0.3f, 0.0f));
            const float w = (float) juce::GlyphArrangement::getStringWidthInt (lnf.labelFont (nameArea.getHeight() * 0.95f, 0.0f), note.name);
            g.drawText (juce::String (note.octave), juce::Rectangle<float> (nameArea.getCentreX() + w * 0.5f + 4.0f, nameArea.getBottom() - nameArea.getHeight() * 0.42f, 40.0f, nameArea.getHeight() * 0.35f), juce::Justification::centredLeft);
        }

        // Lampen ♭  ✓  ♯
        const float ly = b.getBottom() - b.getHeight() * 0.1f, lr = juce::jmin (9.0f, b.getHeight() * 0.035f);
        const bool inTune = active && std::abs (note.cents) < 2.5f;
        auto lamp = [&] (float x, juce::Colour c, bool on, const char* label)
        {
            g.setColour (on ? c : c.darker (0.85f).withAlpha (0.6f));
            g.fillEllipse (juce::Rectangle<float> (lr * 2, lr * 2).withCentre ({ x, ly }));
            if (on)
            {
                g.setColour (c.withAlpha (0.35f));
                g.fillEllipse (juce::Rectangle<float> (lr * 4, lr * 4).withCentre ({ x, ly }));
            }
            g.setColour (ink.withAlpha (0.8f));
            g.setFont (lnf.labelFont (12.0f, 0.1f));
            g.drawText (juce::String (juce::CharPointer_UTF8 (label)), juce::Rectangle<float> (80.0f, 14.0f).withCentre ({ x, ly - lr * 2.0f - 12.0f }), juce::Justification::centred);
        };
        lamp (b.getX() + b.getWidth() * 0.18f, vintage::lampRed, active && note.cents < -2.5f, "ZU TIEF");
        lamp (b.getCentreX(), vintage::lampGreen, inTune, "STIMMT");
        lamp (b.getX() + b.getWidth() * 0.82f, vintage::lampRed, active && note.cents > 2.5f, "ZU HOCH");

        // Zeiger
        {
            const float a = angleFor (active ? shownCents : 0.0f);
            const auto tip = pivot.getPointOnCircumference (radius - 6.0f, a);
            const auto base = pivot.getPointOnCircumference (radius - b.getHeight() * 0.24f, a);
            g.setColour (juce::Colours::black.withAlpha (0.25f));
            g.drawLine ({ base.translated (2.0f, 2.0f), tip.translated (2.0f, 2.0f) }, 3.0f);
            g.setColour (juce::Colour (0xffb3261e).withAlpha (active ? 1.0f : 0.45f));
            g.drawLine ({ base, tip }, 3.0f);
        }

        // Frequenz und Cent
        g.setColour (inkLight.withAlpha (alpha));
        g.setFont (lnf.labelFont (12.0f, 0.12f));
        const juce::String info = active ? juce::String (freq, 1).replaceCharacter ('.', ',') + " Hz   " + (note.cents >= 0 ? "+" : "") + juce::String (note.cents, 1).replaceCharacter ('.', ',') + " CENT"
                                         : juce::String ("SAITE ANSCHLAGEN");
        g.drawText (info, b.reduced (12.0f, 8.0f).withHeight (14.0f), juce::Justification::topLeft);
        g.drawText ("A = " + juce::String (ref, 1).replaceCharacter ('.', ',') + " Hz", b.reduced (10.0f, 6.0f).withHeight (14.0f), juce::Justification::topRight);

        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.5f);
    }

    bool isInTune() const { return hold > 0 && std::abs (note.cents) < 2.5f; }

private:
    VintageLookAndFeel& lnf;
    Detector det;
    Note note;
    float freq = 0, ref = 440, level = -100, hold = 0, shownCents = 0;
};
}
