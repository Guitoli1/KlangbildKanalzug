#include "PluginEditor.h"

using namespace vintage;
using kb::u8;

AkustikAudioProcessorEditor::AkustikAudioProcessorEditor (AkustikAudioProcessor& p)
    : PanelEditor (p, "AKUSTIK", u8 ("HOLZKORPUS F\xc3\x9cR PIEZO UND E-GITARRE \xc2\xb7 F\xc3\x9cNF FORMEN \xc2\xb7 NIMMT DAS QUAKEN HERAUS"), "KB-45"), proc (p)
{
    const juce::String tens ("0|1|2|3|4|5|6|7|8|9|10");
    leftKnob  = &addKnob ("body", "KORPUS", true, tens);
    rightKnob = &addKnob ("tame", u8 ("ENTSCH\xc3\x84RFEN"), true, tens);
    bass    = &addKnob ("bass", "BASS", false, "-12|-6|0|+6|+12");
    air     = &addKnob ("air", "LUFT", false, "-12|-6|0|+6|+12");
    room    = &addKnob ("room", "RAUM", false, "0||||MAX");
    width   = &addKnob ("width", "BREITE", false, "MONO||||WEIT");
    out     = &addKnob ("out", "AUSGANG", false, "-12|-6|0|+6|+12");
    notchHz = &addKnob ("notchHz", "KERBE HZ", false, "60||180||600");
    addChoice (shapeBox, "shape", "KORPUSFORM");
    addSwitch (source, "electric", "QUELLE", "E-GITARRE", "PIEZO", lampAmber);
    addSwitch (notch, "notch", u8 ("R\xc3\x9c" "CKKOPPLUNG"), "KERBE EIN", "AUS", lampRed);
    start (view);
}

void AkustikAudioProcessorEditor::layout (juce::Rectangle<int> in, int y)
{
    placeSmallKnobs ({ bass, air, room, width, out }, in.getX() - 6, y, 104);
    const int x = in.getX() + 540, right = in.getRight();
    placeTitled (shapeBox, { x, y + 22, 200, 34 });
    placeTitled (source, { x + 4, y + 84, 170, 40 });
    placeTitled (notch, { x + 226, y + 22, 160, 40 });
    placeSmallKnobs ({ notchHz }, right - 118, y, 104);
    placePilot ({ x + 226, y + 126, right - (x + 226), 28 });
}

void AkustikAudioProcessorEditor::tick()
{
    view.update();
    const bool el = proc.value ("electric") > 0.5f;
    const auto t = (el ? u8 ("E-GITARRE \xe2\x86\x92 ") : u8 ("PIEZO \xe2\x86\x92 ")) + shapeBox.getText().toUpperCase();
    if (caption.getText() != t) caption.setText (t, juce::dontSendNotification);
}

void AkustikAudioProcessorEditor::CurveWindow::update()
{
    constexpr double sr = 48000;
    const int s = (int) proc.value ("shape");
    if (s != shape) { shape = s; body.prepare (sr); body.setShape (s); }
    tone.set (sr, proc.value ("electric") > 0.5f, proc.value ("bass"), proc.value ("air"), proc.value ("notch") > 0.5f, proc.value ("notchHz"));
    for (size_t k = 0; k < 3; ++k) cut[k] += (proc.shownCut[k].load() - cut[k]) * 0.5f;
    const float k = proc.value ("body") * 0.01f;
    curve.resize (300);
    for (size_t i = 0; i < curve.size(); ++i)
    {
        const double f = 50.0 * std::pow (14000.0 / 50.0, (double) i / (double) (curve.size() - 1));
        std::complex<double> h = 1.0;
        for (auto& b : tone.pre) h *= b.response (sr, f);
        h *= tone.dryHp.response (sr, f);
        h *= (1.0 - 0.62 * k) + (double) (k * AkustikAudioProcessor::bodyGain) * body.response (f);
        h *= tone.low.response (sr, f) * tone.high.response (sr, f) * tone.notch.response (sr, f);
        curve[i] = (float) (20.0 * std::log10 (std::abs (h) + 1.0e-6));
    }
    repaint();
}

void AkustikAudioProcessorEditor::CurveWindow::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff23201b), 0, b.getY(), juce::Colour (0xff121110), 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 4.0f);
    const auto a = b.reduced (12.0f, 8.0f).withTrimmedBottom (16.0f);
    auto y = [&a] (float db) { return a.getY() + a.getHeight() * juce::jlimit (0.0f, 1.0f, (12.0f - db) / 36.0f); };
    g.setFont (lnf.labelFont (10.0f, 0.08f));
    for (auto [hz, txt] : { std::pair { 100.0, "100" }, { 200.0, "200" }, { 500.0, "500" }, { 1000.0, "1K" }, { 2000.0, "2K" }, { 5000.0, "5K" }, { 10000.0, "10K" } })
    {
        const float x = a.getX() + a.getWidth() * xFor (hz);
        g.setColour (cream.withAlpha (0.10f)); g.drawVerticalLine ((int) x, a.getY(), a.getBottom());
        g.setColour (cream.withAlpha (0.55f)); g.drawText (txt, juce::Rectangle<float> (x - 20, a.getBottom() + 2, 40, 13), juce::Justification::centred);
    }
    for (float db : { 0.0f, -12.0f }) { g.setColour (cream.withAlpha (db > -1.0f ? 0.20f : 0.08f)); g.drawHorizontalLine ((int) y (db), a.getX(), a.getRight()); }

    // Absenkung des Quakens hängt von oben herein
    for (int k = 0; k < 3; ++k)
    {
        const float c = cut[(size_t) k]; if (c < 0.2f) continue;
        const float x0 = a.getX() + a.getWidth() * xFor (akustik::Tamer::freq (k) / 1.33), x1 = a.getX() + a.getWidth() * xFor (akustik::Tamer::freq (k) * 1.33);
        const juce::Rectangle<float> r (x0 + 1.0f, a.getY(), x1 - x0 - 2.0f, a.getHeight() * c / 36.0f * 1.6f);
        g.setColour (lampRed.withAlpha (0.45f)); g.fillRoundedRectangle (r, 2.0f);
        g.setColour (lampRed.withAlpha (0.9f)); g.fillRect (r.withTop (r.getBottom() - 1.5f));
    }
    if (curve.empty()) return;
    juce::Path p;
    for (size_t i = 0; i < curve.size(); ++i)
    {
        const float x = a.getX() + a.getWidth() * (float) i / (float) (curve.size() - 1), yy = y (curve[i]);
        if (i == 0) p.startNewSubPath (x, yy); else p.lineTo (x, yy);
    }
    auto fill = p; fill.lineTo (a.getRight(), a.getBottom()); fill.lineTo (a.getX(), a.getBottom()); fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0x66e9a04a), 0, a.getY(), juce::Colour (0x10e9a04a), 0, a.getBottom(), false));
    g.fillPath (fill);
    g.setColour (juce::Colour (0xffe9a04a)); g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
    g.setColour (cream.withAlpha (0.6f));
    if (cut[0] + cut[1] + cut[2] > 0.6f) g.drawText (u8 ("QUAKEN \xe2\x88\x92") + juce::String (juce::jmax (cut[0], cut[1], cut[2]), 1) + " dB", a.withHeight (12.0f), juce::Justification::centredLeft);
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (b.reduced (0.5f), 4.0f, 2.0f);
}
