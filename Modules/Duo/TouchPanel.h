#pragma once

// Kleine Frontplatte im Kopf: der Anschlag steuert A/B. Umschlagpunkt und Übergang zieht man direkt im Sichtfenster

#include "PluginProcessor.h"
#include "HeaderPlate.h"

//==============================================================================
class TouchPanel : public HeaderPlate, public juce::SettableTooltipClient, private juce::Timer
{
public:
    TouchPanel (DuoAudioProcessor& p, VintageLookAndFeel& l) : HeaderPlate (l, "ANSCHLAG"), proc (p),
        thr (*p.apvts.getParameter ("touch_thr"), [this] (float v) { threshold = v; repaint(); }),
        wid (*p.apvts.getParameter ("touch_width"), [this] (float v) { width = v; repaint(); }),
        rel (*p.apvts.getParameter ("touch_rel"), [this] (float) { repaint(); })
    {
        onSwitch.setButtonText ("x");
        onSwitch.getProperties().set ("onText", juce::String ("AN")); onSwitch.getProperties().set ("offText", juce::String ("AUS"));
        onSwitch.getProperties().set ("lamp", (int) vintage::lampAmber.getARGB());
        onSwitch.setTooltip (u ("Leise Töne kommen aus Kanal A, feste aus Kanal B"));
        addAndMakeVisible (onSwitch);
        attach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "touch", onSwitch);
        learnBtn.setButtonText ("LERNEN");
        learnBtn.getProperties().set ("noLamp", true); learnBtn.setColour (juce::TextButton::buttonOnColourId, vintage::gold);
        learnBtn.setTooltip (u ("Spiel ein paar Töne leise und dann ein paar fest. Umschlagpunkt, Pegel und Phase stellen sich danach von selbst ein"));
        learnBtn.onClick = [this] { if (proc.learner.wants()) proc.learner.stop(); else { message = {}; proc.startLearning(); } };
        addAndMakeVisible (learnBtn);
        setTooltip (u ("Ziehen: Umschlagpunkt. An den Rändern des Verlaufs ziehen: Übergang. Rückweg: unten rechts ziehen. Doppelklick stellt zurück"));
        thr.sendInitialUpdate(); wid.sendInitialUpdate();
        startTimerHz (40);
    }
    ~TouchPanel() override { if (proc.learner.wants()) proc.learner.stop(); }
    void resized() override
    {
        const int w = getWidth();
        onSwitch.setBounds (w - 112, 3, 106, 35);
        learnBtn.setBounds (w - 112 - 90, 8, 84, 26);
        window = { 12, 38, w - 24, 58 };
        foot = { 14, 98, w - 28, getHeight() - 98 - 8 };
        relArea = foot.removeFromRight (128);
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = zone (e.getPosition());
        setMouseCursor (h == none ? juce::MouseCursor::NormalCursor : juce::MouseCursor::LeftRightResizeCursor);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        grabbed = zone (e.getPosition());
        startValue = proc.apvts.getParameter ("touch_rel")->getValue();
        if (auto* a = attachment()) a->beginGesture();
        if (grabbed == centre) { grabOffset = threshold - dbAt ((float) e.x); if (std::abs (grabOffset) > 0.5f * width + 2.0f) grabOffset = 0; }
        mouseDrag (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const float db = dbAt ((float) e.x);
        if (grabbed == centre) thr.setValueAsPartOfGesture (juce::jlimit (-60.0f, 0.0f, db + grabOffset));
        if (grabbed == edge) wid.setValueAsPartOfGesture (juce::jlimit (2.0f, 30.0f, 2.0f * std::abs (db - threshold)));
        if (grabbed == back) { auto* p = proc.apvts.getParameter ("touch_rel"); rel.setValueAsPartOfGesture (p->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, startValue + (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / 220.0f))); }
    }
    void mouseUp (const juce::MouseEvent&) override { if (auto* a = attachment()) a->endGesture(); grabbed = none; }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int h = zone (e.getPosition());
        for (auto* id : h == back ? std::initializer_list<const char*> { "touch_rel" } : h != none ? std::initializer_list<const char*> { "touch_thr", "touch_width" } : std::initializer_list<const char*> {})
        {
            auto* p = proc.apvts.getParameter (id);
            p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture();
        }
    }
    juce::String getMessage() const { return message; }              // für Tests

private:
    enum Zone { none = 0, centre, edge, back };
    static juce::String u (const char* s) { return juce::String::fromUTF8 (s); }
    static constexpr float lowest = -60.0f;
    juce::Rectangle<float> scale() const { return window.toFloat().reduced (10.0f, 0.0f).withTrimmedTop (8.0f).withHeight (24.0f); }
    float xFor (float db) const { const auto s = scale(); return s.getX() + s.getWidth() * juce::jlimit (0.0f, 1.0f, (db - lowest) / -lowest); }
    float dbAt (float x) const { const auto s = scale(); return lowest - lowest * juce::jlimit (0.0f, 1.0f, (x - s.getX()) / s.getWidth()); }
    int zone (juce::Point<int> p) const
    {
        if (relArea.contains (p)) return back;
        if (! window.contains (p)) return none;
        const float x = (float) p.x, a = xFor (threshold - 0.5f * width), b = xFor (threshold + 0.5f * width);
        if (b - a > 24.0f && (std::abs (x - a) < 7.0f || std::abs (x - b) < 7.0f)) return edge;
        if (x > b && x - b < 8.0f) return edge;
        if (x < a && a - x < 8.0f) return edge;
        return centre;
    }
    juce::ParameterAttachment* attachment() { return grabbed == centre ? &thr : grabbed == edge ? &wid : grabbed == back ? &rel : nullptr; }

    void timerCallback() override
    {
        if (const int v = proc.modelVersion.load(); v != models) { models = v; bothLoaded = proc.getSlotInfo (0).loaded && proc.getSlotInfo (1).loaded; repaint(); }
        const auto s = proc.learner.get();
        if (s == touch::Learner::finished) { message = proc.finishLearning(); messageTicks = 400; }
        else if (s != lastState || s == touch::Learner::listening) repaint();
        lastState = s;
        learnBtn.setToggleState (proc.learner.wants(), juce::dontSendNotification);
        learnBtn.setButtonText (proc.learner.wants() ? "FERTIG" : "LERNEN");
        if (messageTicks > 0 && --messageTicks == 0) { message = {}; repaint(); }

        // Die letzten Anschläge als Punkte: jede neue Spitze der Hüllkurve
        const float now = proc.touchLevel.load();
        if (now > last + 3.0f && now > lowest) rising = juce::jmax (rising, now);
        else if (rising > lowest && now <= rising) { dots[nextDot] = { rising, 1.0f }; nextDot = (nextDot + 1) % dots.size(); rising = -100.0f; }
        if (rising > lowest) rising = juce::jmax (rising, now);
        last = now;
        bool moving = std::abs (now - shown) > 0.2f && juce::jmax (now, shown) > lowest;
        shown = now;
        for (auto& d : dots) if (d.age > 0) { d.age = juce::jmax (0.0f, d.age - 0.004f); moving = true; }
        if (moving) repaint (window);
    }
    void paintPlate (juce::Graphics& g) override
    {
        using namespace vintage;
        const bool on = proc.isTouchOn();
        const auto w = window.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.4f)); g.fillRoundedRectangle (w.expanded (1.5f), 5.0f);
        g.setColour (juce::Colour (0xff12100e)); g.fillRoundedRectangle (w, 4.0f);
        const auto s = scale();
        const float a = xFor (threshold - 0.5f * width), b = xFor (threshold + 0.5f * width), dim = on ? 1.0f : 0.4f;
        // Verlauf von A (rot) nach B (grün), wie die Lampen der Kanäle
        const auto ca = lampRed.withMultipliedSaturation (0.75f), cb = lampGreen.withMultipliedSaturation (0.8f);
        juce::ColourGradient grad (ca.withAlpha (0.55f * dim), s.getX(), 0, cb.withAlpha (0.55f * dim), s.getRight(), 0, false);
        const auto part = [&] (float x) { return (double) juce::jlimit (0.001f, 0.999f, (x - s.getX()) / s.getWidth()); };
        grad.addColour (part (a), ca.withAlpha (0.55f * dim)); if (part (b) > part (a)) grad.addColour (part (b), cb.withAlpha (0.55f * dim));
        g.setGradientFill (grad); g.fillRoundedRectangle (s, 3.0f);
        g.setColour (cream.withAlpha (0.75f * dim));
        g.drawVerticalLine ((int) a, s.getY(), s.getBottom()); g.drawVerticalLine ((int) b, s.getY(), s.getBottom());
        const float c = xFor (threshold);
        g.setColour (cream.withAlpha (dim)); g.fillRect (c - 1.0f, s.getY() - 3.0f, 2.0f, s.getHeight() + 6.0f);
        juce::Path tri; tri.addTriangle (c - 5.0f, s.getY() - 6.0f, c + 5.0f, s.getY() - 6.0f, c, s.getY() + 1.0f); g.fillPath (tri);
        // Skala
        g.setFont (lnf.labelFontRegular (11.0f)); g.setColour (cream.withAlpha (0.45f));
        for (int db = -60; db <= 0; db += 10)
        {
            const float x = xFor ((float) db);
            g.drawVerticalLine ((int) x, s.getBottom() + 2.0f, s.getBottom() + 5.0f);
            g.drawText (juce::String (db), juce::Rectangle<float> (30.0f, 12.0f).withCentre ({ x, s.getBottom() + 12.0f }), juce::Justification::centred);
        }
        // Anschläge
        for (auto& d : dots)
            if (d.age > 0) { g.setColour (juce::Colours::white.withAlpha (0.8f * d.age)); g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ xFor (d.db), s.getBottom() - 5.0f })); }
        if (shown > lowest) { const float x = xFor (shown); g.setColour (gold.brighter (0.4f)); g.fillRoundedRectangle (x - 1.5f, s.getY() - 1.0f, 3.0f, s.getHeight() + 2.0f, 1.5f); }
        g.setFont (lnf.labelFont (13.0f, 0.05f));
        g.setColour (cream.withAlpha (0.9f * dim));
        if (a - s.getX() > 56.0f) g.drawText ("A leise", s.withRight (a).withTrimmedBottom (6.0f).reduced (7.0f, 0.0f), juce::Justification::centredLeft);
        if (s.getRight() - b > 48.0f) g.drawText ("B fest", s.withLeft (b).withTrimmedBottom (6.0f).reduced (7.0f, 0.0f), juce::Justification::centredRight);

        // Fußzeile
        const auto st = proc.learner.get();
        juce::String t = message;
        if (st == touch::Learner::waiting) t = u ("Spiel ein paar Töne leise, dann ein paar fest");
        else if (st == touch::Learner::listening) t = u ("Hört zu: ") + juce::String (juce::roundToInt (proc.learner.seconds())) + u (" s. Eine Pause beendet das Lernen");
        else if (t.isEmpty() && on && ! bothLoaded) t = u ("Lade in A und B je einen Amp");
        else if (t.isEmpty()) t = "Umschlag " + juce::String (juce::roundToInt (threshold)) + u (" dB, Übergang ") + juce::String (juce::roundToInt (width)) + " dB";
        g.setColour (ink); g.setFont (lnf.labelFontRegular (13.5f));
        const bool wide = message.isNotEmpty() || proc.learner.wants();
        g.drawFittedText (t, wide ? foot.withRight (relArea.getRight()) : foot, juce::Justification::centredLeft, 1, 0.75f);
        if (! wide)
        {
            const auto r = relArea.toFloat().reduced (0.0f, 2.0f);
            g.setColour (juce::Colour (0xff221b16)); g.fillRoundedRectangle (r, 4.0f);
            g.setColour (gold.withAlpha (0.35f)); g.fillRoundedRectangle (r.withWidth (juce::jmax (8.0f, r.getWidth() * proc.apvts.getParameter ("touch_rel")->getValue())), 4.0f);
            g.setColour (cream); g.setFont (lnf.labelFont (12.0f, 0.08f));
            g.drawText (u ("RÜCKWEG ") + proc.apvts.getParameter ("touch_rel")->getCurrentValueAsText(), r, juce::Justification::centred);
        }
    }

    DuoAudioProcessor& proc;
    juce::ParameterAttachment thr, wid, rel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attach;
    juce::ToggleButton onSwitch;
    juce::TextButton learnBtn;
    juce::Rectangle<int> window, foot, relArea;
    float threshold = -18, width = 10, grabOffset = 0, startValue = 0, shown = -100, last = -100, rising = -100;
    int grabbed = none, messageTicks = 0, models = -1;
    bool bothLoaded = false;
    touch::Learner::State lastState = touch::Learner::idle;
    juce::String message;
    struct Dot { float db = -100, age = 0; };
    std::array<Dot, 10> dots;
    size_t nextDot = 0;
};
