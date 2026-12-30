#pragma once

// Frontplatte im Kopf: Regler „Leben“ und ein Lautsprecher, dem man beim Arbeiten zusieht

#include "PluginProcessor.h"
#include "HeaderPlate.h"

class SpeakerPanel : public HeaderPlate, private juce::Timer
{
public:
    SpeakerPanel (BoxAudioProcessor& p, VintageLookAndFeel& l) : HeaderPlate (l, "LEBENDIGE BOX"), proc (p)
    {
        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        knob.onValueChange = [this] { repaint(); };
        knob.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        knob.setTooltip (u ("Der Lautsprecher gibt bei festen Anschlägen nach und zerrt leicht, wie in einer echten Box. Ganz links klingt die reine Impulsantwort"));
        knob.setDoubleClickReturnValue (true, 0.0);
        addAndMakeVisible (knob);
        attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "life", knob);
        startTimerHz (40);
    }
    void resized() override
    {
        knob.setBounds (10, 26, 126, getHeight() - 26 - 26);
        cone = juce::Rectangle<float> (88.0f, 88.0f).withCentre ({ 192.0f, 0.5f * (float) getHeight() + 4.0f });
    }
private:
    static juce::String u (const char* s) { return juce::String::fromUTF8 (s); }
    void timerCallback() override
    {
        const float top = juce::jmin (2.4f, proc.speakerCone.exchange (0.0f)), was = out, wasWork = work;
        out = top > out ? top : out * 0.80f;
        work = proc.speakerWork.load();
        held = work > held ? work : juce::jmax (work, held - 0.04f);
        const bool on = knob.getValue() > 0.05;
        if (on != wasOn || std::abs (out - was) > 0.004f || std::abs (work - wasWork) > 0.02f || std::abs (held - shownHeld) > 0.05f) { wasOn = on; shownHeld = held; repaint(); }
    }
    void paintPlate (juce::Graphics& g) override
    {
        using namespace vintage;
        const auto c = cone.getCentre(); const float r = cone.getWidth() * 0.5f;
        const auto disc = [&] (float radius) { return juce::Rectangle<float> (2 * radius, 2 * radius).withCentre (c); };
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillEllipse (disc (r + 1.0f).translated (1.0f, 2.0f));
        // Korb mit Schrauben, Sicke, Membran, Staubkappe: Beim Ausschwingen wächst die Kappe, die Membran wird heller
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6e675f), c.x - r, c.y - r, juce::Colour (0xff24211e), c.x + r, c.y + r, false)); g.fillEllipse (disc (r));
        for (int k = 0; k < 8; ++k) VintageLookAndFeel::drawScrew (g, c.getPointOnCircumference (r * 0.91f, (float) k * juce::MathConstants<float>::pi / 4.0f + 0.39f), 2.6f, (float) k * 0.7f);
        const float push = juce::jmin (1.0f, out / 2.0f);
        g.setColour (juce::Colour (0xff0e0c0b)); g.fillEllipse (disc (r * 0.82f));
        for (int k = 0; k < 3; ++k) { g.setColour (juce::Colour (0xff2c2724).brighter (0.12f * (float) k)); g.drawEllipse (disc (r * (0.795f - 0.04f * (float) k)), 1.4f); }
        const float cr = r * 0.68f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a423a).brighter (0.45f * push), c.x - cr * 0.4f, c.y - cr * 0.5f, juce::Colour (0xff191512).brighter (0.18f * push), c.x + cr * 0.7f, c.y + cr * 0.8f, true)); g.fillEllipse (disc (cr));
        for (int k = 1; k < 5; ++k) { g.setColour (juce::Colours::black.withAlpha (0.28f)); g.drawEllipse (disc (cr * (0.98f - 0.11f * (float) k) + push * (float) k * 0.6f), 0.8f); }
        const float dr = r * (0.25f + 0.085f * push);
        g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillEllipse (disc (dr + 1.5f).translated (0.6f + 1.4f * push, 1.0f + 2.4f * push));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff7d7266).brighter (0.5f * push), c.x - dr * 0.5f, c.y - dr * 0.6f, juce::Colour (0xff27211c), c.x + dr, c.y + dr, true)); g.fillEllipse (disc (dr));

        engrave (g, "LEBEN  " + knob.getTextFromValue (knob.getValue()).toUpperCase(), juce::Rectangle<float> (10.0f, (float) getHeight() - 29.0f, 126.0f, 18.0f), lnf.labelFont (13.0f, 0.1f), juce::Justification::centred);

        // Anzeige: wie weit gibt er nach
        const bool on = knob.getValue() > 0.05;
        auto t = juce::Rectangle<float> (cone.getRight() + 10.0f, cone.getY() + 6.0f, (float) getWidth() - cone.getRight() - 20.0f, 76.0f);
        engrave (g, "GIBT NACH", t.removeFromTop (18.0f), lnf.labelFont (12.0f, 0.1f), juce::Justification::centredLeft);
        t.removeFromTop (3.0f);
        auto bar = t.removeFromTop (12.0f); const int segments = 9; const float w = bar.getWidth() / (float) segments;
        for (int k = 0; k < segments; ++k)
        {
            const auto b = juce::Rectangle<float> (bar.getX() + (float) k * w, bar.getY(), w - 2.0f, bar.getHeight());
            const auto col = k < 4 ? lampGreen : k < 7 ? lampAmber : lampRed;
            g.setColour (juce::Colours::black.withAlpha (0.7f)); g.fillRoundedRectangle (b, 2.0f);
            const bool lit = on && work > (float) k * 0.75f + 0.12f, peak = on && ! lit && held > (float) k * 0.75f + 0.12f && held <= (float) (k + 1) * 0.75f + 0.12f;
            g.setColour (col.withAlpha (lit ? 0.95f : peak ? 0.6f : 0.13f)); g.fillRoundedRectangle (b.reduced (1.0f), 1.5f);
        }
        t.removeFromTop (5.0f);
        engrave (g, ! on ? juce::String ("Reine IR") : juce::String (juce::roundToInt (held * 10.0f) * 0.1f, 1).replaceCharacter ('.', ',') + " dB", t.removeFromTop (20.0f), lnf.labelFontRegular (15.0f), juce::Justification::centredLeft);
    }
    BoxAudioProcessor& proc;
    juce::Slider knob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
    juce::Rectangle<float> cone;
    float out = 0, work = 0, held = 0, shownHeld = 0;
    bool wasOn = false;
};
