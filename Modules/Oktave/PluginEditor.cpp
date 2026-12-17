#include "PluginEditor.h"

using namespace vintage;

namespace { juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); } }

//==============================================================================
OktaveAudioProcessorEditor::OktaveAudioProcessorEditor (OktaveAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    d1Knob   = &addKnob ("down1", "OKTAVE TIEF", true);
    u1Knob   = &addKnob ("up1", "OKTAVE HOCH", true);
    d2Knob   = &addKnob ("down2", "2 OKTAVEN TIEF", false);
    fiKnob   = &addKnob ("fifth", "QUINTE", false);
    dryKnob  = &addKnob ("dry", "DIREKT", false);
    toneKnob = &addKnob ("tone", "TON", false);
    outKnob  = &addKnob ("out", "AUSGANG", false);
    for (auto* k : { d1Knob, u1Knob })
        k->slider.getProperties().set ("stepLabels", "0|1|2|3|4|5|6|7|8|9|10");
    for (auto* k : { d2Knob, fiKnob, dryKnob })
        k->slider.getProperties().set ("stepLabels", "0||||MAX");
    toneKnob->slider.getProperties().set ("stepLabels", "DUNKEL||||HELL");
    outKnob->slider.getProperties().set ("stepLabels", "-12|-6|0|+6|+12");

    setupSwitch (modeSwitch, "analog", "ANALOG", "POLY", lampAmber);
    setupSwitch (fourthSwitch, "fourth", "QUARTE", "QUINTE", lampGreen);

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

    setSize (1180, 660);
    startTimerHz (60);
}

OktaveAudioProcessorEditor::~OktaveAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

OktaveAudioProcessorEditor::Knob& OktaveAudioProcessorEditor::addKnob (const juce::String& paramID, const juce::String& name, bool big)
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

void OktaveAudioProcessorEditor::setupSwitch (juce::ToggleButton& b, const juce::String& paramID,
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
void OktaveAudioProcessorEditor::renderTextures()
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

void OktaveAudioProcessorEditor::drawEngraved (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r,
                                             juce::Font f, juce::Justification j)
{
    g.setFont (f);
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.drawFittedText (text, r.translated (0.0f, 1.0f).toNearestInt(), j, 2, 1.0f);
    g.setColour (ink);
    g.drawFittedText (text, r.toNearestInt(), j, 2, 1.0f);
}

void OktaveAudioProcessorEditor::timerCallback()
{
    auto& a = proc.apvts;
    const char* ids[5] = { "down2", "down1", "dry", "fifth", "up1" };
    for (int k = 0; k < 5; ++k)
    {
        lamp.level[(size_t) k] = proc.voiceLevel[(size_t) k].load();
        lamp.on[(size_t) k] = a.getRawParameterValue (ids[k])->load() * 0.01f;
    }
    lamp.analog = a.getRawParameterValue ("analog")->load() > 0.5f;
    lamp.fourth = a.getRawParameterValue ("fourth")->load() > 0.5f;
    lamp.repaint();

    const auto t8 = lamp.analog ? u8 ("ANALOG \xc2\xb7 EINZELT\xc3\x96NE \xc2\xb7 QUINTE BLEIBT POLY")
                                : u8 ("POLY \xc2\xb7 AUCH AKKORDE");
    if (rateLabel.getText() != t8)
        rateLabel.setText (t8, juce::dontSendNotification);
    const auto fiName = lamp.fourth ? juce::String ("QUARTE") : juce::String ("QUINTE");
    if (fiKnob->name != fiName) { fiKnob->name = fiName; repaint(); }

    if (presetBox.getSelectedId() != proc.getCurrentProgram() + 1)
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
}

void OktaveAudioProcessorEditor::paint (juce::Graphics& g)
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
    g.drawText ("OKTAVE", juce::Rectangle<float> (logoArea.getX() + sw + 14.0f, logoArea.getY() + 30.0f, 160.0f, 40.0f), juce::Justification::centredLeft);
    g.setColour (logo.withAlpha (0.55f));
    g.setFont (lnf.labelFont (12.0f, 0.3f));
    g.drawText (u8 ("OKTAVER & HARMONIZER \xc2\xb7 \xe2\x88\x92" "24 BIS +12 HALBT\xc3\x96NE \xc2\xb7 ANALOG ODER POLY"),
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
    drawEngraved (g, "MODUS", switchLabels[0].toFloat(), lnf.labelFont (12.0f, 0.14f), juce::Justification::centredLeft);
    drawEngraved (g, "INTERVALL", switchLabels[1].toFloat(), lnf.labelFont (12.0f, 0.14f), juce::Justification::centredLeft);

    const auto pl = pilotArea.toFloat();
    VintageLookAndFeel::drawJewel (g, juce::Rectangle<float> (28.0f, 28.0f).withCentre ({ pl.getX() + 16.0f, pl.getCentreY() }), lampRed, true);
    drawEngraved (g, "BETRIEB", { pl.getX() + 36.0f, pl.getCentreY() - 8.0f, 80.0f, 16.0f }, lnf.labelFont (12.0f, 0.14f), juce::Justification::centredLeft);
    const auto tag = juce::Rectangle<float> (120.0f, 24.0f).withCentre ({ pl.getRight() - 60.0f, pl.getCentreY() });
    g.setColour (ink.withAlpha (0.85f));
    g.fillRoundedRectangle (tag, 3.0f);
    g.setColour (gold);
    g.setFont (lnf.labelFont (11.0f, 0.2f));
    g.drawText ("MODELL KB-88", tag, juce::Justification::centred);
}

void OktaveAudioProcessorEditor::resized()
{
    presetArea = { 44, 128, 300, 32 };
    presetBox.setBounds (presetArea);
    faceplate = { 24, 178, getWidth() - 48, getHeight() - 202 };
    const auto in = faceplate.reduced (34, 22);

    d1Knob->slider.setBounds (in.getX() + 20, in.getY() + 10, 230, 210);
    u1Knob->slider.setBounds (in.getRight() - 250, in.getY() + 10, 230, 210);
    lampBezel = juce::Rectangle<int> (420, 196).withCentre ({ in.getCentreX(), in.getY() + 108 });
    lamp.setBounds (lampBezel.reduced (16).withTrimmedBottom (26));
    rateLabel.setBounds (lampBezel.getX() + 16, lampBezel.getBottom() - 38, lampBezel.getWidth() - 32, 22);

    divider = { in.getX() + 10, in.getY() + 246, in.getWidth() - 20, 2 };

    const int ry = in.getY() + 262;
    constexpr int kw = 104, kh = 108;
    Knob* row[] = { d2Knob, fiKnob, dryKnob, toneKnob, outKnob };
    const int cell = 116;
    for (int i = 0; i < 5; ++i)
        row[i]->slider.setBounds (in.getX() + i * cell + (cell - kw) / 2, ry, kw, kh);

    const int sx = in.getX() + 5 * cell + 40;
    switchLabels[0] = { sx, ry, 160, 16 };
    modeSwitch.setBounds (sx, ry + 18, 150, 40);
    switchLabels[1] = { sx + 180, ry, 160, 16 };
    fourthSwitch.setBounds (sx + 180, ry + 18, 150, 40);
    pilotArea = { sx, ry + 80, in.getRight() - sx, 34 };
    renderTextures();
}

//==============================================================================
void OktaveAudioProcessorEditor::VoiceWindow::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff23201b), 0, b.getY(), juce::Colour (0xff121110), 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 4.0f);

    const juce::String names[5] = { u8 ("\xe2\x88\x92" "2 OKT"), u8 ("\xe2\x88\x92" "1 OKT"), "DIREKT", fourth ? "QUARTE" : "QUINTE", "+1 OKT" };
    const juce::Colour cols[5] = { juce::Colour (0xffd9733a), juce::Colour (0xffe7a04a), juce::Colour (0xfff1e3c0), juce::Colour (0xff9fd08a), juce::Colour (0xff8cc4ec) };
    const auto area = b.reduced (14.0f, 10.0f);
    const float cw = area.getWidth() / 5.0f;
    for (int k = 0; k < 5; ++k)
    {
        const auto col = area.withX (area.getX() + (float) k * cw).withWidth (cw).reduced (8.0f, 0.0f);
        const auto tube = col.withTrimmedBottom (18.0f);
        // Röhrenglas
        g.setColour (juce::Colour (0xff2e2a24));
        g.fillRoundedRectangle (tube, 5.0f);
        // Säule: Pegel (dB) bei eingeschalteter Stimme
        const float db = juce::Decibels::gainToDecibels (level[(size_t) k] + 1.0e-6f);
        const float h = on[(size_t) k] <= 0.001f ? 0.0f : juce::jlimit (0.0f, 1.0f, (db + 46.0f) / 36.0f);
        const float glow = juce::jlimit (0.0f, 1.0f, on[(size_t) k] * 1.5f);
        if (h > 0.0f)
        {
            auto bar = tube.reduced (5.0f).withTrimmedTop (tube.reduced (5.0f).getHeight() * (1.0f - h));
            g.setGradientFill (juce::ColourGradient (cols[k].withAlpha (0.95f), 0, bar.getY(), cols[k].darker (0.8f).withAlpha (0.8f), 0, bar.getBottom(), false));
            g.fillRoundedRectangle (bar, 3.0f);
            g.setColour (cols[k].withAlpha (0.25f * glow));
            g.fillRoundedRectangle (bar.expanded (3.0f), 5.0f);
        }
        // Regler-Stellung als Marke
        const float my = tube.getBottom() - 5.0f - (tube.getHeight() - 10.0f) * on[(size_t) k];
        g.setColour (juce::Colours::white.withAlpha (on[(size_t) k] > 0.001f ? 0.6f : 0.15f));
        g.drawHorizontalLine ((int) my, tube.getX() + 2.0f, tube.getRight() - 2.0f);
        g.setColour (cols[k].withAlpha (on[(size_t) k] > 0.001f ? 0.95f : 0.35f));
        g.setFont (juce::FontOptions (11.0f).withStyle ("Bold"));
        g.drawText (names[k], col.withTop (tube.getBottom() + 2.0f).withHeight (16.0f).expanded (6.0f, 0.0f), juce::Justification::centred);
        // „ANALOG“-Kennzeichnung über den Flip-Flop-Stimmen
        if (analog && (k == 0 || k == 1 || k == 4))
        {
            g.setColour (juce::Colour (0xffe7b45a).withAlpha (0.8f));
            g.fillEllipse (tube.getCentreX() - 3.0f, tube.getY() + 4.0f, 6.0f, 6.0f);
        }
    }
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (b.reduced (0.5f), 4.0f, 2.0f);
}
