#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "TunerView.h"

// Eingebautes Stimmgerät für Kanalzug und Bass:
// Tap   – läuft im Audio-Thread: füttert die Tonhöhenerkennung (nur wenn offen) und schaltet auf Wunsch stumm.
// Panel – Oberfläche, die sich über den Modulbereich legt.
namespace tuner
{
struct Tap
{
    Input input;
    std::atomic<bool> open { false }, mute { true };
    std::atomic<float> refA { 440.0f };

    void prepare (double sr)
    {
        input.prepare (sr);
        gain.reset (sr, 0.02);
        gain.setCurrentAndTargetValue (open.load() && mute.load() ? 0.0f : 1.0f);
    }
    void feed (const float* L, const float* R, int n)   // R darf nullptr sein (Mono)
    {
        if (! open.load()) return;
        for (int i = 0; i < n; ++i)
            input.push (R != nullptr ? 0.5f * (L[i] + R[i]) : L[i]);
    }
    void applyMute (float* L, float* R, int n)
    {
        gain.setTargetValue (open.load() && mute.load() ? 0.0f : 1.0f);
        if (! gain.isSmoothing() && gain.getCurrentValue() >= 1.0f) return;
        for (int i = 0; i < n; ++i)
        {
            const float g = gain.getNextValue();
            L[i] *= g;
            if (R != nullptr) R[i] *= g;
        }
    }
    void save (juce::XmlElement& e) const { e.setAttribute ("tunerMute", mute.load() ? 1 : 0); e.setAttribute ("tunerRefA", (double) refA.load()); }
    void load (const juce::XmlElement& e)
    {
        mute.store (e.getIntAttribute ("tunerMute", 1) != 0);
        refA.store ((float) juce::jlimit (430.0, 450.0, e.getDoubleAttribute ("tunerRefA", 440.0)));
    }

private:
    juce::SmoothedValue<float> gain;
};

class Panel : public juce::Component, private juce::Timer
{
public:
    Panel (VintageLookAndFeel& l, Tap& t) : lnf (l), tap (t), view (l)
    {
        addAndMakeVisible (view);
        view.setInterceptsMouseClicks (false, false);

        muteSwitch.setButtonText ("x");
        muteSwitch.getProperties().set ("onText", "STUMM");
        muteSwitch.getProperties().set ("offText", "DURCH");
        muteSwitch.getProperties().set ("lamp", (int) vintage::lampRed.getARGB());
        muteSwitch.setToggleState (tap.mute.load(), juce::dontSendNotification);
        muteSwitch.onClick = [this] { tap.mute.store (muteSwitch.getToggleState()); };
        addAndMakeVisible (muteSwitch);

        refKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        refKnob.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        refKnob.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        refKnob.setRange (430.0, 450.0, 0.5);
        refKnob.setDoubleClickReturnValue (true, 440.0);
        refKnob.getProperties().set ("stepLabels", "430|435|440|445|450");
        refKnob.setValue (tap.refA.load(), juce::dontSendNotification);
        refKnob.onValueChange = [this] { tap.refA.store ((float) refKnob.getValue()); };
        addAndMakeVisible (refKnob);

        closeButton.setButtonText ("SCHLIESSEN");
        closeButton.onClick = [this] { if (onClose) onClose(); };
        addAndMakeVisible (closeButton);
    }

    std::function<void()> onClose;

    void visibilityChanged() override
    {
        tap.open.store (isVisible());
        if (isVisible()) startTimerHz (30); else stopTimer();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace vintage;
        const auto b = getLocalBounds().toFloat();
        g.setGradientFill (juce::ColourGradient (cream.brighter (0.06f), 0, b.getY(), creamDark, 0, b.getBottom(), false));
        g.fillRoundedRectangle (b, 6.0f);
        g.setColour (ink);
        g.setFont (lnf.labelFont (22.0f, 0.35f));
        g.drawText (juce::String (juce::CharPointer_UTF8 ("STIMMGER\xc3\x84T")), b.withHeight (56.0f).reduced (28.0f, 0.0f), juce::Justification::centredLeft);
        g.setFont (lnf.labelFontRegular (12.0f));
        g.setColour (ink.withAlpha (0.7f));
        g.drawText ("misst das Eingangssignal vor allen Modulen", b.withHeight (56.0f).reduced (28.0f, 0.0f).withTrimmedLeft (210), juce::Justification::centredLeft);

        const auto lb = bezel.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.fillRoundedRectangle (lb.translated (2.0f, 3.0f), 12.0f);
        g.setGradientFill (juce::ColourGradient (gold.brighter (0.25f), 0, lb.getY(), gold.darker (0.55f), 0, lb.getBottom(), false));
        g.fillRoundedRectangle (lb, 12.0f);
        for (auto pt : { lb.getTopLeft().translated (11, 11), lb.getTopRight().translated (-11, 11),
                         lb.getBottomLeft().translated (11, -11), lb.getBottomRight().translated (-11, -11) })
            VintageLookAndFeel::drawScrew (g, pt, 4.0f, pt.x * 0.013f);

        g.setColour (ink);
        g.setFont (lnf.labelFont (12.0f, 0.14f));
        const auto kb = refKnob.getBounds().toFloat();
        g.drawText ("KAMMERTON A (HZ)", kb.withY (kb.getBottom() - 2.0f).withHeight (18.0f).expanded (30.0f, 0.0f), juce::Justification::centred);
        g.drawText ("AUSGANG BEIM STIMMEN", muteLabel.toFloat(), juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (24, 0).withTrimmedTop (56).withTrimmedBottom (20);
        closeButton.setBounds (getWidth() - 24 - 200, 12, 200, 32);
        auto side = r.removeFromRight (juce::jmin (260, r.getWidth() / 4));
        const float aspect = 560.0f / 330.0f;
        auto area = r.reduced (10);
        int bw = area.getWidth(), bh = (int) ((float) bw / aspect);
        if (bh > area.getHeight()) { bh = area.getHeight(); bw = (int) ((float) bh * aspect); }
        bezel = juce::Rectangle<int> (bw, bh).withCentre (area.getCentre());
        view.setBounds (bezel.reduced (18));
        const int cx = side.getCentreX();
        muteLabel = { side.getX() + 30, side.getY() + 30, side.getWidth() - 30, 16 };
        muteSwitch.setBounds (side.getX() + 30, side.getY() + 50, 150, 40);
        refKnob.setBounds (cx - 70, side.getY() + 140, 140, 130);
    }

private:
    void timerCallback() override
    {
        view.update (tap.input, tap.refA.load(), 1.0f / 30.0f);
        if (muteSwitch.getToggleState() != tap.mute.load())
            muteSwitch.setToggleState (tap.mute.load(), juce::dontSendNotification);
    }

    VintageLookAndFeel& lnf;
    Tap& tap;
    View view;
    juce::ToggleButton muteSwitch;
    juce::Slider refKnob;
    juce::TextButton closeButton;
    juce::Rectangle<int> bezel, muteLabel;
};
} // namespace tuner
