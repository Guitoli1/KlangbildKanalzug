#include "PluginEditor.h"

using namespace vintage;
using kb::u8;

SchwellAudioProcessorEditor::SchwellAudioProcessorEditor (SchwellAudioProcessor& p)
    : PanelEditor (p, "SCHWELL", u8 ("GEIGEN-EFFEKT UND FREEZE \xc2\xb7 BLENDET JEDEN ANSCHLAG EIN \xc2\xb7 H\xc3\x84LT AKKORDE ALS FL\xc3\x84" "CHE"), "KB-79"), proc (p)
{
    leftKnob  = &addKnob ("time", "SCHWELLZEIT", true, "10|||80||350||1S|||3S");
    rightKnob = &addKnob ("pad", u8 ("FL\xc3\x84" "CHE"), true, "0|1|2|3|4|5|6|7|8|9|10");
    sens    = &addKnob ("sens", "EMPFINDLICH", false, "WENIG||||VIEL");
    depth   = &addKnob ("depth", "TIEFE", false, "0||||MAX");
    fade    = &addKnob ("fade", u8 ("\xc3\x9c" "BERGANG"), false, "KURZ||||LANG");
    shimmer = &addKnob ("shimmer", "SCHIMMER", false, "0||||MAX");
    tone    = &addKnob ("tone", u8 ("TON FL\xc3\x84" "CHE"), false, "DUNKEL||||HELL");
    out     = &addKnob ("out", "AUSGANG", false, "-12|-6|0|+6|+12");
    addSwitch (freeze, "freeze", "FREEZE", "HALTEN", "AUS", juce::Colour (0xff7cc4ff));
    addSwitch (automatic, "auto", "JEDER ANSCHLAG", "AUTO-FREEZE", "VON HAND", lampAmber);
    start (view);
}

void SchwellAudioProcessorEditor::layout (juce::Rectangle<int> in, int y)
{
    placeSmallKnobs ({ sens, depth, fade, shimmer, tone, out }, in.getX() - 6, y, 108);
    const int x = in.getX() + 676, right = in.getRight();
    placeTitled (freeze, { x, y + 22, 170, 40 });
    placeTitled (automatic, { x + 194, y + 22, 180, 40 });
    placePilot ({ x, y + 86, right - x, 34 });
}

void SchwellAudioProcessorEditor::tick()
{
    const auto t = proc.holding.load() ? u8 ("FL\xc3\x84" "CHE STEHT") : u8 ("ANSCHLAG GRAU \xc2\xb7 LAUTST\xc3\x84RKE ORANGE \xc2\xb7 FL\xc3\x84" "CHE BLAU");
    if (caption.getText() != t) caption.setText (t, juce::dontSendNotification);
    view.repaint();
}

void SchwellAudioProcessorEditor::StripWindow::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff23201b), 0, b.getY(), juce::Colour (0xff121110), 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 4.0f);
    const auto a = b.reduced (10.0f, 10.0f);
    const int N = SchwellAudioProcessor::historySize, shown = 400, pos = proc.historyPos.load (std::memory_order_acquire);
    // Sekundenraster, das mitläuft
    for (int k = 0; k < 4; ++k)
    {
        g.setColour (cream.withAlpha (0.07f));
        g.drawVerticalLine ((int) (a.getRight() - a.getWidth() * (float) (k * 100 + 100) / (float) shown), a.getY(), a.getBottom());
    }
    auto h = [&a] (float v) { return a.getHeight() * juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (v + 1.0e-6f) + 54.0f) / 48.0f); };
    juce::Path in, out, pad, gain;
    in.startNewSubPath (a.getBottomLeft()); out.startNewSubPath (a.getBottomLeft()); pad.startNewSubPath (a.getBottomLeft());
    for (int i = 0; i < shown; ++i)
    {
        const auto& p = proc.history[(size_t) ((pos - shown + i + 2 * N) % N)];
        const float x = a.getX() + a.getWidth() * (float) i / (float) (shown - 1);
        in.lineTo (x, a.getBottom() - h (p.in));
        out.lineTo (x, a.getBottom() - h (p.in * p.gain));
        pad.lineTo (x, a.getBottom() - h (p.pad));
        const float gy = a.getY() + 4.0f + (a.getHeight() - 8.0f) * (1.0f - p.gain);
        if (i == 0) gain.startNewSubPath (x, gy); else gain.lineTo (x, gy);
    }
    for (auto* p : { &in, &out, &pad }) { p->lineTo (a.getBottomRight()); p->closeSubPath(); }
    g.setColour (cream.withAlpha (0.13f)); g.fillPath (in);
    g.setColour (juce::Colour (0xffe9a04a).withAlpha (0.38f)); g.fillPath (out);
    g.setColour (juce::Colour (0xff7cc4ff).withAlpha (0.10f)); g.fillPath (pad);
    g.setColour (juce::Colour (0xff7cc4ff).withAlpha (0.85f)); g.strokePath (pad, juce::PathStrokeType (1.4f));
    g.setColour (juce::Colour (0xffffb75e)); g.strokePath (gain, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (b.reduced (0.5f), 4.0f, 2.0f);
}
