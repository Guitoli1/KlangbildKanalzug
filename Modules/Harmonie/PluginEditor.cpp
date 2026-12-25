#include "PluginEditor.h"

using namespace vintage;
using kb::u8;

namespace
{
const juce::Colour c1 { 0xffe9a04a }, c2 { 0xff8cc4ec }, cPlay { 0xfff4e6c4 };
juce::String noteName (int midi)
{
    static const char* n[12] = { "C", "Cis", "D", "Es", "E", "F", "Fis", "G", "As", "A", "B", "H" };
    return n[((midi % 12) + 12) % 12];
}
}

HarmonieAudioProcessorEditor::HarmonieAudioProcessorEditor (HarmonieAudioProcessor& p)
    : PanelEditor (p, "HARMONIE", u8 ("ZWEITE UND DRITTE GITARRE \xc2\xb7 SPIELT IN DER TONART MIT \xc2\xb7 F\xc3\x9cR EINZELT\xc3\x96NE"), "KB-83"), proc (p)
{
    const juce::String tens ("0|1|2|3|4|5|6|7|8|9|10");
    leftKnob  = &addKnob ("level1", "STIMME 1", true, tens);
    rightKnob = &addKnob ("level2", "STIMME 2", true, tens);
    dry     = &addKnob ("dry", "DIREKT", false, "0||||MAX");
    tone    = &addKnob ("tone", "TON", false, "DUNKEL||||HELL");
    natural = &addKnob ("natural", u8 ("NAT\xc3\x9cRLICH"), false, "0||||MAX");
    width   = &addKnob ("width", "BREITE", false, "MONO||||WEIT");
    out     = &addKnob ("out", "AUSGANG", false, "-12|-6|0|+6|+12");
    addChoice (int1, "int1", "INTERVALL STIMME 1");
    addChoice (int2, "int2", "INTERVALL STIMME 2");
    addChoice (keyBox, "key", "TONART");
    addChoice (scaleBox, "scale", "TONLEITER");
    addSwitch (solo, "solo", "BEI AKKORDEN", "STUMM", "SPIELT MIT", lampGreen);
    start (view);
}

void HarmonieAudioProcessorEditor::layout (juce::Rectangle<int> in, int y)
{
    placeSmallKnobs ({ dry, tone, natural, width, out }, in.getX() - 6, y, 104);
    const int x = in.getX() + 534, w = 168, right = in.getRight();
    placeTitled (int1, { x, y + 18, w, 32 });
    placeTitled (int2, { x + w + 14, y + 18, w, 32 });
    placeTitled (keyBox, { x, y + 76, w, 32 });
    placeTitled (scaleBox, { x + w + 14, y + 76, w, 32 });
    placeTitled (solo, { x + 2 * w + 34, y + 18, right - (x + 2 * w + 34) + 10, 40 });
    placePilot ({ x, y + 118, right - x, 30 });
}

void HarmonieAudioProcessorEditor::tick()
{
    const float m = proc.shownMidi.load();
    view.key = (int) proc.value ("key"); view.scale = (int) proc.value ("scale");
    view.on1 = proc.value ("level1") * 0.01f; view.on2 = proc.value ("level2") * 0.01f;
    if (m > 0)
    {
        view.held = juce::roundToInt (m);
        view.h1 = view.held + juce::roundToInt (proc.shownShift1.load());
        view.h2 = view.held + juce::roundToInt (proc.shownShift2.load());
        view.glow = 1.0f;
    }
    else view.glow *= 0.90f;
    const bool chord = proc.shownGate.load() < 0.5f;
    const auto t = chord ? u8 ("AKKORD \xc2\xb7 ZUSATZSTIMMEN RUHEN")
                         : (view.scale == 5 ? juce::String ("FESTER ABSTAND") : keyBox.getText().toUpperCase() + u8 (" \xc2\xb7 ") + scaleBox.getText().toUpperCase());
    if (caption.getText() != t) caption.setText (t, juce::dontSendNotification);
    view.repaint();
}

void HarmonieAudioProcessorEditor::NoteWindow::readout (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, int midi, juce::Colour c, float b)
{
    g.setColour (c.withAlpha (0.55f));
    g.setFont (lnf.labelFont (11.0f, 0.18f));
    g.drawText (title, r.removeFromTop (14.0f), juce::Justification::centred);
    g.setColour (c.withAlpha (juce::jlimit (0.12f, 1.0f, b)));
    g.setFont (lnf.labelFont (38.0f, 0.02f));
    g.drawText (midi >= 0 && b > 0.12f ? noteName (midi) : u8 ("\xe2\x80\x93"), r, juce::Justification::centred);
}

void HarmonieAudioProcessorEditor::NoteWindow::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff23201b), 0, b.getY(), juce::Colour (0xff121110), 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 4.0f);
    auto a = b.reduced (12.0f, 8.0f);
    auto top = a.removeFromTop (62.0f);
    const float w = top.getWidth() / 3.0f;
    readout (g, top.removeFromLeft (w), "STIMME 1", on1 > 0.001f ? h1 : -1, c1, glow);
    readout (g, top.removeFromLeft (w), "DU SPIELST", held, cPlay, glow);
    readout (g, top, "STIMME 2", on2 > 0.001f ? h2 : -1, c2, glow);

    // Klaviatur E1 … E6: gespielter Ton und Stimmen leuchten, Töne der Tonleiter tragen einen Punkt
    a.removeFromTop (6.0f);
    const int first = 28, last = 88;
    auto white = [] (int m) { const int p = m % 12; return p == 0 || p == 2 || p == 4 || p == 5 || p == 7 || p == 9 || p == 11; };
    int whites = 0; for (int m = first; m <= last; ++m) whites += white (m);
    const float kw = a.getWidth() / (float) whites;
    auto lit = [this] (int m) -> juce::Colour
    {
        if (glow < 0.12f) return {};
        if (m == held) return cPlay.withAlpha (glow);
        if (m == h1 && on1 > 0.001f) return c1.withAlpha (glow);
        if (m == h2 && on2 > 0.001f) return c2.withAlpha (glow);
        return {};
    };
    auto inScale = [this] (int m) { return scale < harmonie::fest && harmonie::Harmonizer::degreeOf (scale, (((m - key) % 12) + 12) % 12) >= 0; };
    for (int pass = 0; pass < 2; ++pass)
    {
        int wi = 0;
        for (int m = first; m <= last; ++m)
        {
            const bool wh = white (m);
            juce::Rectangle<float> k;
            if (wh) { k = { a.getX() + (float) wi * kw, a.getY(), kw - 1.0f, a.getHeight() }; ++wi; }
            else      k = { a.getX() + (float) wi * kw - kw * 0.32f, a.getY(), kw * 0.62f, a.getHeight() * 0.60f };
            if (wh != (pass == 0)) continue;
            g.setColour (wh ? juce::Colour (0xff6d6452) : juce::Colour (0xff1b1814));
            g.fillRoundedRectangle (k, 1.5f);
            const auto c = lit (m);
            if (! c.isTransparent())
            {
                g.setColour (c); g.fillRoundedRectangle (k, 1.5f);
                g.setColour (c.withMultipliedAlpha (0.25f)); g.fillRoundedRectangle (k.expanded (3.0f, 2.0f), 3.0f);
            }
            if (inScale (m))
            {
                const bool root = ((m - key) % 12 + 12) % 12 == 0;
                const float d = root ? 5.0f : 3.4f;
                g.setColour (root ? juce::Colour (0xffd4502e) : (wh ? juce::Colour (0xff2a251d) : juce::Colour (0xffb8a57c)));
                g.fillEllipse (juce::Rectangle<float> (d, d).withCentre ({ k.getCentreX(), k.getBottom() - 6.0f }));
            }
        }
    }
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (b.reduced (0.5f), 4.0f, 2.0f);
}
