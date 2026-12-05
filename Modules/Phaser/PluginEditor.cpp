#include "PluginEditor.h"
#include <complex>

using namespace vintage;

namespace { juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); } }

//==============================================================================
PhaserAudioProcessorEditor::PhaserAudioProcessorEditor (PhaserAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    speedKnob = &addKnob ("speed", "GESCHWINDIGKEIT", true);
    depthKnob = &addKnob ("depth", "TIEFE", true);
    stagesKnob = &addKnob ("stages", "STUFEN", false);
    manKnob   = &addKnob ("manual", "MITTE", false);
    fbKnob    = &addKnob ("feedback", "RESONANZ", false);
    mixKnob   = &addKnob ("mix", "MIX", false);
    divKnob   = &addKnob ("division", "NOTENWERT", false);
    outKnob   = &addKnob ("out", "AUSGANG", false);
    stagesKnob->slider.getProperties().set ("stepLabels", "4|6|8|12");
    divKnob->slider.getProperties().set ("stepLabels", "2T|1T|1/2|1/4|1/8|1/16");
    speedKnob->slider.getProperties().set ("stepLabels", "0,05|0,3|1|3|10 HZ");
    depthKnob->slider.getProperties().set ("stepLabels", "0|1|2|3|4|5|6|7|8|9|10");
    manKnob->slider.getProperties().set ("stepLabels", "TIEF||||HOCH");
    fbKnob->slider.getProperties().set ("stepLabels", u8 ("\xe2\x88\x92|||0|||+"));
    mixKnob->slider.getProperties().set ("stepLabels", "TROCKEN||||NASS");
    outKnob->slider.getProperties().set ("stepLabels", "-12|-6|0|+6|+12");
    stagesKnob->slider.setMouseDragSensitivity (120);
    divKnob->slider.setMouseDragSensitivity (140);

    setupSwitch (syncSwitch, "sync", "IM TAKT", "FREI", lampAmber);
    setupSwitch (stereoSwitch, "stereo", "STEREO", "MONO", lampRed);
    setupSwitch (vintageSwitch, "vintage", "VINTAGE", "MODERN", lampGreen);

    presetBox.getProperties().set ("plate", true);
    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    lamp.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (lamp);
    rateLabel.setJustificationType (juce::Justification::centred);
    rateLabel.setFont (lnf.labelFont (15.0f, 0.15f));
    rateLabel.setColour (juce::Label::textColourId, ink);
    rateLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (rateLabel);

    setSize (1240, 660);
    startTimerHz (60);
}

PhaserAudioProcessorEditor::~PhaserAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

PhaserAudioProcessorEditor::Knob& PhaserAudioProcessorEditor::addKnob (const juce::String& paramID, const juce::String& name, bool big)
{
    auto k = std::make_unique<Knob>();
    k->name = name;
    k->big = big;
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    k->slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    k->slider.setMouseDragSensitivity (big ? 320 : 220);
    addAndMakeVisible (k->slider);
    k->attachment = std::make_unique<SliderAttachment> (proc.apvts, paramID, k->slider);
    if (auto* rp = proc.apvts.getParameter (paramID))
        k->slider.setDoubleClickReturnValue (true, rp->convertFrom0to1 (rp->getDefaultValue()));
    knobs.push_back (std::move (k));
    return *knobs.back();
}

void PhaserAudioProcessorEditor::setupSwitch (juce::ToggleButton& b, const juce::String& paramID,
                                            const juce::String& onText, const juce::String& offText, juce::Colour lampColour)
{
    b.setButtonText ("x");
    b.getProperties().set ("onText", onText);
    b.getProperties().set ("offText", offText);
    b.getProperties().set ("lamp", (int) lampColour.getARGB());
    addAndMakeVisible (b);
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (proc.apvts, paramID, b));
}

//==============================================================================
void PhaserAudioProcessorEditor::renderTextures()
{
    tolexImage = juce::Image (juce::Image::RGB, juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), false);
    {
        juce::Image::BitmapData data (tolexImage, juce::Image::BitmapData::writeOnly);
        juce::Random rnd (11);
        for (int y = 0; y < tolexImage.getHeight(); ++y)
            for (int x = 0; x < tolexImage.getWidth(); ++x)
            {
                const int weave = ((x + y) % 4 == 0 || (x - y + 4096) % 4 == 0) ? -5 : 0;
                const int n = rnd.nextInt (13) - 6 + weave;
                data.setPixelColour (x, y, juce::Colour ((juce::uint8) juce::jlimit (0, 255, 34 + n),
                                                         (juce::uint8) juce::jlimit (0, 255, 28 + n),
                                                         (juce::uint8) juce::jlimit (0, 255, 24 + n)));
            }
    }
    if (faceplate.isEmpty())
        return;
    faceplateImage = juce::Image (juce::Image::ARGB, faceplate.getWidth(), faceplate.getHeight(), true);
    juce::Graphics g (faceplateImage);
    const auto r = faceplateImage.getBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (cream.brighter (0.06f), 0, 0, creamDark, 0, r.getHeight(), false));
    g.fillRoundedRectangle (r, 6.0f);
    juce::Random rnd (5);
    for (int y = 0; y < faceplate.getHeight(); ++y)
    {
        g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colour (0xff6b5534)).withAlpha (0.015f + rnd.nextFloat() * 0.035f));
        g.drawHorizontalLine (y, 0.0f, r.getWidth());
    }
    g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, r.getCentreX(), r.getCentreY(),
                                             juce::Colour (0x30694a1c), 0, 0, true));
    g.fillRoundedRectangle (r, 6.0f);
}

void PhaserAudioProcessorEditor::drawEngraved (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r,
                                             juce::Font f, juce::Justification j)
{
    g.setFont (f);
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.drawFittedText (text, r.translated (0.0f, 1.0f).toNearestInt(), j, 2, 1.0f);
    g.setColour (ink);
    g.drawFittedText (text, r.toNearestInt(), j, 2, 1.0f);
}

void PhaserAudioProcessorEditor::timerCallback()
{
    auto& a = proc.apvts;
    lamp.fc = proc.centreHzView.load();
    lamp.lfo = proc.lfoView.load();
    lamp.fb = a.getRawParameterValue ("feedback")->load() * 0.01f;
    lamp.mix = a.getRawParameterValue ("mix")->load() * 0.01f;
    lamp.stages = phaser::stageCounts[(size_t) juce::jlimit (0, 3, (int) a.getRawParameterValue ("stages")->load())];
    lamp.sr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
    lamp.repaint();

    const bool sync = a.getRawParameterValue ("sync")->load() > 0.5f;
    // Regler, die gerade nichts bewirken, treten zurück
    speedKnob->slider.setAlpha (sync ? 0.45f : 1.0f);
    divKnob->slider.setAlpha (sync ? 1.0f : 0.45f);

    const auto t8 = juce::String (proc.currentRateHz.load(), 2).replaceCharacter ('.', ',') + " Hz   " + u8 ("\xc2\xb7") + "   "
                  + (lamp.fc >= 1000.0f ? juce::String (lamp.fc / 1000.0f, 2).replaceCharacter ('.', ',') + " kHz" : juce::String (juce::roundToInt (lamp.fc)) + " Hz");
    if (rateLabel.getText() != t8)
        rateLabel.setText (t8, juce::dontSendNotification);

    if (presetBox.getSelectedId() != proc.getCurrentProgram() + 1)
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
}

void PhaserAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.drawImageAt (tolexImage, 0, 0);

    const auto scriptF = lnf.scriptFont (64.0f);
    const auto logoArea = juce::Rectangle<float> (40.0f, 8.0f, 400.0f, 84.0f);
    g.setFont (scriptF);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawText ("Klangbild", logoArea.translated (2.0f, 3.0f), juce::Justification::centredLeft);
    g.setColour (logo);
    g.drawText ("Klangbild", logoArea, juce::Justification::centredLeft);
    const float sw = (float) juce::GlyphArrangement::getStringWidthInt (scriptF, "Klangbild");
    g.setColour (gold);
    g.setFont (lnf.labelFont (26.0f, 0.35f));
    g.drawText ("PHASER", juce::Rectangle<float> (logoArea.getX() + sw + 14.0f, logoArea.getY() + 30.0f, 140.0f, 40.0f), juce::Justification::centredLeft);
    g.setColour (logo.withAlpha (0.55f));
    g.setFont (lnf.labelFont (12.0f, 0.3f));
    g.drawText (u8 ("PEDAL-PHASER \xc2\xb7 4 \xc2\xb7 6 \xc2\xb7 8 \xc2\xb7 12 STUFEN \xc2\xb7 RESONANZ"),
                juce::Rectangle<float> (44.0f, 90.0f, 600.0f, 16.0f), juce::Justification::centredLeft);
    const auto pa = presetArea.toFloat();
    g.setColour (logo.withAlpha (0.6f));
    g.setFont (lnf.labelFont (10.0f, 0.3f));
    g.drawText ("PROGRAMM", pa.withY (pa.getY() - 15.0f).withHeight (13.0f), juce::Justification::centredLeft);

    // Frontplatte
    const auto fp = faceplate.toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (fp.expanded (4.0f).translated (0, 2.0f), 9.0f);
    g.setGradientFill (juce::ColourGradient (gold.brighter (0.3f), 0, fp.getY(), gold.darker (0.6f), 0, fp.getBottom(), false));
    g.fillRoundedRectangle (fp.expanded (3.0f), 8.0f);
    g.drawImageAt (faceplateImage, faceplate.getX(), faceplate.getY());
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawRoundedRectangle (fp, 6.0f, 1.0f);
    for (auto [x, y, a] : { std::tuple { fp.getX() + 12.0f, fp.getY() + 12.0f, 0.4f }, std::tuple { fp.getRight() - 12.0f, fp.getY() + 12.0f, 1.3f },
                            std::tuple { fp.getX() + 12.0f, fp.getBottom() - 12.0f, 2.2f }, std::tuple { fp.getRight() - 12.0f, fp.getBottom() - 12.0f, 0.9f } })
        VintageLookAndFeel::drawScrew (g, { x, y }, 5.0f, a);

    // Rahmen um das Lampenfenster
    const auto lb = lampBezel.toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (lb.translated (2.0f, 3.0f), 12.0f);
    g.setGradientFill (juce::ColourGradient (gold.brighter (0.25f), 0, lb.getY(), gold.darker (0.55f), 0, lb.getBottom(), false));
    g.fillRoundedRectangle (lb, 12.0f);
    for (auto pt : { lb.getTopLeft().translated (11, 11), lb.getTopRight().translated (-11, 11),
                     lb.getBottomLeft().translated (11, -11), lb.getBottomRight().translated (-11, -11) })
        VintageLookAndFeel::drawScrew (g, pt, 4.0f, pt.x * 0.013f);

    // Trennlinie
    const auto dv = divider.toFloat();
    g.setColour (juce::Colours::white.withAlpha (0.5f));
    g.drawHorizontalLine ((int) dv.getY() + 1, dv.getX(), dv.getRight());
    g.setColour (ink.withAlpha (0.45f));
    g.drawHorizontalLine ((int) dv.getY(), dv.getX(), dv.getRight());

    for (auto& k : knobs)
    {
        const auto sb = k->slider.getBounds().toFloat();
        drawEngraved (g, k->name, { sb.getX() - 20.0f, sb.getBottom() - 4.0f, sb.getWidth() + 40.0f, k->big ? 24.0f : 18.0f },
                      lnf.labelFont (k->big ? 18.0f : 13.0f, k->big ? 0.2f : 0.14f), juce::Justification::centred);
    }
    drawEngraved (g, "TEMPO", switchLabels[0].toFloat(), lnf.labelFont (12.0f, 0.14f), juce::Justification::centredLeft);
    drawEngraved (g, "STEREO-BILD", switchLabels[1].toFloat(), lnf.labelFont (12.0f, 0.14f), juce::Justification::centredLeft);
    drawEngraved (g, "CHARAKTER", switchLabels[2].toFloat(), lnf.labelFont (12.0f, 0.14f), juce::Justification::centredLeft);

    const auto pl = pilotArea.toFloat();
    VintageLookAndFeel::drawJewel (g, juce::Rectangle<float> (28.0f, 28.0f).withCentre ({ pl.getX() + 16.0f, pl.getCentreY() }), lampRed, true);
    drawEngraved (g, "BETRIEB", { pl.getX() + 36.0f, pl.getCentreY() - 8.0f, 80.0f, 16.0f }, lnf.labelFont (12.0f, 0.14f), juce::Justification::centredLeft);
    const auto tag = juce::Rectangle<float> (120.0f, 24.0f).withCentre ({ pl.getRight() - 60.0f, pl.getCentreY() });
    g.setColour (ink.withAlpha (0.85f));
    g.fillRoundedRectangle (tag, 3.0f);
    g.setColour (gold);
    g.setFont (lnf.labelFont (11.0f, 0.2f));
    g.drawText ("MODELL KB-74", tag, juce::Justification::centred);
}

void PhaserAudioProcessorEditor::resized()
{
    presetArea = { 44, 128, 300, 32 };
    presetBox.setBounds (presetArea);
    faceplate = { 24, 178, getWidth() - 48, getHeight() - 202 };
    const auto in = faceplate.reduced (34, 22);

    speedKnob->slider.setBounds (in.getX() + 20, in.getY() + 10, 230, 210);
    depthKnob->slider.setBounds (in.getRight() - 250, in.getY() + 10, 230, 210);
    lampBezel = juce::Rectangle<int> (420, 196).withCentre ({ in.getCentreX(), in.getY() + 108 });
    lamp.setBounds (lampBezel.reduced (16).withTrimmedBottom (26));
    rateLabel.setBounds (lampBezel.getX() + 16, lampBezel.getBottom() - 38, lampBezel.getWidth() - 32, 22);

    divider = { in.getX() + 10, in.getY() + 246, in.getWidth() - 20, 2 };

    // untere Reihe: Stufen, Mitte, Resonanz, Mix, Notenwert, Ausgang | Schalter
    const int ry = in.getY() + 262;
    constexpr int kw = 104, kh = 108;
    Knob* row[] = { stagesKnob, manKnob, fbKnob, mixKnob, divKnob, outKnob };
    const int cell = 112;
    for (int i = 0; i < 6; ++i)
        row[i]->slider.setBounds (in.getX() + i * cell + (cell - kw) / 2, ry, kw, kh);

    const int sx = in.getX() + 6 * cell + 30;
    switchLabels[0] = { sx, ry, 160, 16 };
    syncSwitch.setBounds (sx, ry + 18, 150, 40);
    switchLabels[1] = { sx + 170, ry, 160, 16 };
    stereoSwitch.setBounds (sx + 170, ry + 18, 150, 40);
    switchLabels[2] = { sx, ry + 64, 160, 16 };
    vintageSwitch.setBounds (sx, ry + 82, 170, 40);
    pilotArea = { sx + 170, ry + 80, in.getRight() - sx - 170, 34 };
    renderTextures();
}

//==============================================================================
void PhaserAudioProcessorEditor::PhaseWindow::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff141a1f), 0, b.getY(), juce::Colour (0xff0a0d10), 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 4.0f);
    const auto p = b.reduced (10.0f, 8.0f);
    const juce::Colour grid (0x22e8dcc0);
    auto xOf = [&] (double f) { return p.getX() + p.getWidth() * (float) (std::log (f / 40.0) / std::log (400.0)); };
    g.setColour (grid);
    for (double f : { 100.0, 1000.0, 10000.0 })
        g.drawVerticalLine ((int) xOf (f), p.getY(), p.getBottom());
    g.setColour (juce::Colour (0x66e8dcc0));
    g.setFont (juce::FontOptions (10.0f).withStyle ("Bold"));
    for (auto [f, t] : { std::pair { 100.0, "100" }, { 1000.0, "1k" }, { 10000.0, "10k" } })
        g.drawText (t, juce::Rectangle<float> (xOf (f) + 3.0f, p.getY(), 30.0f, 12.0f), juce::Justification::centredLeft);

    // Frequenzgang: trocken + Allpass-Kette (mit Resonanz) – die Kerben wandern mit dem LFO
    const double a = phaser::apCoef (fc, sr);
    juce::Path path, fill;
    for (float x = p.getX(); x <= p.getRight(); x += 1.5f)
    {
        const double f = 40.0 * std::pow (400.0, (x - p.getX()) / p.getWidth());
        const std::complex<double> z = std::polar (1.0, -juce::MathConstants<double>::twoPi * f / sr);
        const std::complex<double> ap = (a + z) / (1.0 + a * z);
        std::complex<double> chainH = std::pow (ap, stages);
        chainH = chainH / (1.0 - 0.9 * (double) fb * chainH);
        const double mag = std::abs ((1.0 - (double) mix) + (double) mix * chainH);
        const float dbv = (float) juce::jlimit (-30.0, 12.0, 20.0 * std::log10 (mag + 1e-6));
        const float y = p.getY() + p.getHeight() * (0.25f - dbv / 40.0f);
        if (x <= p.getX()) { path.startNewSubPath (x, y); fill.startNewSubPath (x, p.getBottom()); }
        else path.lineTo (x, y);
        fill.lineTo (x, y);
    }
    fill.lineTo (p.getRight(), p.getBottom());
    fill.closeSubPath();
    g.setColour (juce::Colour (0xffe7b45a).withAlpha (0.18f));
    g.fillPath (fill);
    g.setColour (juce::Colour (0xffe7b45a));
    g.strokePath (path, juce::PathStrokeType (2.0f));

    // LFO-Punkt
    const float lx = xOf (juce::jlimit (40.0, 16000.0, (double) fc));
    g.setColour (juce::Colours::white.withAlpha (0.6f));
    g.drawVerticalLine ((int) lx, p.getY() + 14.0f, p.getBottom());
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (b.reduced (0.5f), 4.0f, 2.0f);
}
