#include "PluginEditor.h"

using namespace vintage;

namespace { juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); } }

//==============================================================================
AnalogAudioProcessorEditor::AnalogAudioProcessorEditor (AnalogAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    speedKnob = &addKnob ("time", "ZEIT", true);
    depthKnob = &addKnob ("feedback", "WIEDERHOLUNGEN", true);
    modeKnob  = &addKnob ("tone", "TON", false);
    manKnob   = &addKnob ("mod", "MODULATION", false);
    fbKnob    = &addKnob ("rate", "MOD.-TEMPO", false);
    mixKnob   = &addKnob ("mix", "MIX", false);
    divKnob   = &addKnob ("division", "NOTENWERT", false);
    outKnob   = &addKnob ("out", "AUSGANG", false);
    modeKnob->slider.getProperties().set ("stepLabels", "DUNKEL||||HELL");
    divKnob->slider.getProperties().set ("stepLabels", "1/2|1/4.|1/4|1/8.|1/4T|1/8|1/16");
    speedKnob->slider.getProperties().set ("stepLabels", "20|90|250|500|900 MS");
    depthKnob->slider.getProperties().set ("stepLabels", "0|1|2|3|4|5|6|7|8|9|10|!");
    manKnob->slider.getProperties().set ("stepLabels", "0||||MAX");
    fbKnob->slider.getProperties().set ("stepLabels", "LANGSAM||||SCHNELL");
    mixKnob->slider.getProperties().set ("stepLabels", "TROCKEN||||NASS");
    outKnob->slider.getProperties().set ("stepLabels", "-12|-6|0|+6|+12");
    modeKnob->slider.setMouseDragSensitivity (120);
    divKnob->slider.setMouseDragSensitivity (140);

    setupSwitch (syncSwitch, "sync", "IM TAKT", "FREI", lampAmber);
    setupSwitch (stereoSwitch, "pingpong", "PING-PONG", "MONO", lampRed);
    setupSwitch (bbdSwitch, "bbd", "WARM", "KLAR", lampGreen);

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

AnalogAudioProcessorEditor::~AnalogAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

AnalogAudioProcessorEditor::Knob& AnalogAudioProcessorEditor::addKnob (const juce::String& paramID, const juce::String& name, bool big)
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

void AnalogAudioProcessorEditor::setupSwitch (juce::ToggleButton& b, const juce::String& paramID,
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
void AnalogAudioProcessorEditor::renderTextures()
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

void AnalogAudioProcessorEditor::drawEngraved (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r,
                                             juce::Font f, juce::Justification j)
{
    g.setFont (f);
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.drawFittedText (text, r.translated (0.0f, 1.0f).toNearestInt(), j, 2, 1.0f);
    g.setColour (ink);
    g.drawFittedText (text, r.toNearestInt(), j, 2, 1.0f);
}

void AnalogAudioProcessorEditor::timerCallback()
{
    auto& a = proc.apvts;
    lamp.lfo = juce::jlimit (0.0f, 1.0f, proc.echoLevel.load() * 6.0f);
    lamp.delayMs = proc.delayMsView.load();
    lamp.depthMs = a.getRawParameterValue ("mod")->load() * 0.03f;
    lamp.mode = 0;
    lamp.maxMs = (float) AnalogAudioProcessor::maxDelayMs;
    lamp.bbd = a.getRawParameterValue ("bbd")->load() > 0.5f;
    lamp.t += 1.0 / 60.0 * juce::jlimit (0.3, 3.0, 330.0 / juce::jmax (20.0, (double) lamp.delayMs));
    lamp.repaint();

    const bool sync = a.getRawParameterValue ("sync")->load() > 0.5f;
    // Regler, die gerade nichts bewirken, treten zurück
    speedKnob->slider.setAlpha (sync ? 0.45f : 1.0f);
    divKnob->slider.setAlpha (sync ? 1.0f : 0.45f);
    fbKnob->slider.setAlpha (a.getRawParameterValue ("mod")->load() < 0.5f ? 0.45f : 1.0f);

    const float fb = a.getRawParameterValue ("feedback")->load();
    const auto t8 = juce::String (juce::roundToInt (lamp.delayMs)) + " ms   " + u8 ("\xc2\xb7") + "   "
                  + (fb >= 100.0f ? u8 ("OSZILLIERT!") : juce::String (juce::roundToInt (fb)) + u8 (" % R\xc3\x9c" "CKF\xc3\x9cHRUNG"))
                  + (proc.tooLong.load() ? u8 ("  \xc2\xb7  HALBIERT") : juce::String());
    if (rateLabel.getText() != t8)
        rateLabel.setText (t8, juce::dontSendNotification);

    if (presetBox.getSelectedId() != proc.getCurrentProgram() + 1)
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
}

void AnalogAudioProcessorEditor::paint (juce::Graphics& g)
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
    g.drawText ("ANALOG", juce::Rectangle<float> (logoArea.getX() + sw + 14.0f, logoArea.getY() + 30.0f, 140.0f, 40.0f), juce::Justification::centredLeft);
    g.setColour (logo.withAlpha (0.55f));
    g.setFont (lnf.labelFont (12.0f, 0.3f));
    g.drawText (u8 ("EIMERKETTEN-DELAY \xc2\xb7 20 \xe2\x80\x93 900 MS \xc2\xb7 IM TAKT \xc2\xb7 PING-PONG"),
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
    drawEngraved (g, "ZEIT", switchLabels[0].toFloat(), lnf.labelFont (12.0f, 0.14f), juce::Justification::centredLeft);
    drawEngraved (g, "WIEDERHOLUNGEN", switchLabels[1].toFloat(), lnf.labelFont (12.0f, 0.14f), juce::Justification::centredLeft);
    drawEngraved (g, "CHARAKTER", switchLabels[2].toFloat(), lnf.labelFont (12.0f, 0.14f), juce::Justification::centredLeft);

    const auto pl = pilotArea.toFloat();
    VintageLookAndFeel::drawJewel (g, juce::Rectangle<float> (28.0f, 28.0f).withCentre ({ pl.getX() + 16.0f, pl.getCentreY() }), lampRed, true);
    drawEngraved (g, "BETRIEB", { pl.getX() + 36.0f, pl.getCentreY() - 8.0f, 80.0f, 16.0f }, lnf.labelFont (12.0f, 0.14f), juce::Justification::centredLeft);
    const auto tag = juce::Rectangle<float> (120.0f, 24.0f).withCentre ({ pl.getRight() - 60.0f, pl.getCentreY() });
    g.setColour (ink.withAlpha (0.85f));
    g.fillRoundedRectangle (tag, 3.0f);
    g.setColour (gold);
    g.setFont (lnf.labelFont (11.0f, 0.2f));
    g.drawText ("MODELL KB-77", tag, juce::Justification::centred);
}

void AnalogAudioProcessorEditor::resized()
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

    // untere Reihe: Modus, Mitte, Rückkopplung, Mix, Notenwert, Ausgang | Schalter
    const int ry = in.getY() + 262;
    constexpr int kw = 104, kh = 108;
    Knob* row[] = { modeKnob, manKnob, fbKnob, mixKnob, divKnob, outKnob };
    const int cell = 112;
    for (int i = 0; i < 6; ++i)
        row[i]->slider.setBounds (in.getX() + i * cell + (cell - kw) / 2, ry, kw, kh);

    const int sx = in.getX() + 6 * cell + 30;
    switchLabels[0] = { sx, ry, 160, 16 };
    syncSwitch.setBounds (sx, ry + 18, 150, 40);
    switchLabels[1] = { sx + 170, ry, 160, 16 };
    stereoSwitch.setBounds (sx + 170, ry + 18, 150, 40);
    switchLabels[2] = { sx, ry + 64, 160, 16 };
    bbdSwitch.setBounds (sx, ry + 82, 170, 40);
    pilotArea = { sx + 170, ry + 80, in.getRight() - sx - 170, 34 };
    renderTextures();
}

//==============================================================================
void AnalogAudioProcessorEditor::BbdWindow::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d3a2a), 0, b.getY(), juce::Colour (0xff0d1f15), 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 4.0f);   // grüne Platine

    // Leiterbahnen
    g.setColour (juce::Colour (0xffb08a3c).withAlpha (0.35f));
    for (int k = 0; k < 6; ++k)
    {
        const float y = b.getY() + 14.0f + (float) k * (b.getHeight() - 28.0f) / 5.0f;
        g.drawLine (b.getX() + 6.0f, y, b.getX() + 40.0f, y, 2.0f);
        g.drawLine (b.getRight() - 40.0f, y, b.getRight() - 6.0f, y, 2.0f);
    }

    // Chip
    const auto chip = b.reduced (44.0f, 16.0f);
    for (int k = 0; k < 8; ++k)   // Beinchen
    {
        const float x = chip.getX() + 14.0f + (float) k * (chip.getWidth() - 28.0f) / 7.0f;
        g.setColour (juce::Colour (0xffc9c4b8));
        g.fillRect (x - 3.0f, chip.getY() - 6.0f, 6.0f, 7.0f);
        g.fillRect (x - 3.0f, chip.getBottom() - 1.0f, 6.0f, 7.0f);
    }
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2b2b2b), 0, chip.getY(), juce::Colour (0xff121212), 0, chip.getBottom(), false));
    g.fillRoundedRectangle (chip, 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillEllipse (chip.getX() + 6.0f, chip.getCentreY() - 5.0f, 10.0f, 10.0f);   // Kerbe
    g.setColour (juce::Colour (0xffb9b2a2));
    g.setFont (juce::FontOptions (11.0f).withStyle ("Bold"));
    g.drawText (u8 (bbd ? "KB 3005  \xc2\xb7  4096 STUFEN" : "DIGITAL  \xc2\xb7  KLAR"), chip.withHeight (18.0f).translated (0.0f, 6.0f), juce::Justification::centred);

    // Eimerkette: 32 Eimer, Füllstand = Signal, das durch die Kette wandert
    const int buckets = 32;
    const auto row = chip.reduced (18.0f, 0.0f).withTrimmedTop (30.0f).withTrimmedBottom (14.0f);
    const float bw = row.getWidth() / (float) buckets;
    const float used = juce::jlimit (0.08f, 1.0f, delayMs / maxMs);       // wie viel der Kette gerade genutzt wird
    for (int k = 0; k < buckets; ++k)
    {
        const float pos = (float) k / (float) buckets;
        const auto cell = juce::Rectangle<float> (row.getX() + (float) k * bw + 1.0f, row.getY(), bw - 2.0f, row.getHeight());
        const bool active = pos <= used;
        g.setColour (juce::Colour (0xff3a3a3a));
        g.fillRoundedRectangle (cell, 1.5f);
        if (! active) continue;
        const float fill = 0.5f + 0.45f * std::sin ((float) (t * 6.0) - pos * 14.0f) * (0.4f + 0.6f * std::abs (lfo));
        auto f = cell.withTrimmedTop (cell.getHeight() * (1.0f - fill));
        const juce::Colour col = mode == 3 ? juce::Colour (0xff8cc4ec) : juce::Colour (0xffe7b45a);
        g.setColour (col.withAlpha (0.85f));
        g.fillRoundedRectangle (f, 1.5f);
    }
    // LFO-Zeiger: wie weit die Verzögerung gerade schwingt
    const float mid = row.getX() + row.getWidth() * used;
    g.setColour (juce::Colours::white.withAlpha (0.65f));
    g.drawVerticalLine ((int) mid, row.getY() - 6.0f, row.getBottom() + 4.0f);

    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (b.reduced (0.5f), 4.0f, 2.0f);
}
