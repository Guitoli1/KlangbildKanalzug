#include "PluginEditor.h"

using namespace vintage;

namespace { juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); } }

//==============================================================================
LeslieAudioProcessorEditor::LeslieAudioProcessorEditor (LeslieAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    speedKnob = &addKnob ("speed", "GESCHWINDIGKEIT", true);
    driveKnob = &addKnob ("drive", u8 ("R\xc3\x96HRE"), true);
    speedKnob->slider.getProperties().set ("stepLabels", "STOPP|LANGSAM|SCHNELL");
    speedKnob->slider.setMouseDragSensitivity (120);
    rowKnobs = { &addKnob ("accel", "HOCHLAUFEN", false), &addKnob ("balance", "HORN / TROMMEL", false), &addKnob ("width", "MIKROFON-BREITE", false),
                 &addKnob ("slowrate", "LANGSAM", false), &addKnob ("fastrate", "SCHNELL", false), &addKnob ("mix", "MISCHUNG", false) };
    rowKnobs[0]->slider.getProperties().set ("stepLabels", u8 ("TR\xc3\x84GE|||||FLINK"));
    rowKnobs[1]->slider.getProperties().set ("stepLabels", "TROMMEL||MITTE||HORN");
    rowKnobs[3]->slider.getProperties().set ("stepLabels", "0,3|0,6|0,9|1,2|1,5");
    rowKnobs[4]->slider.getProperties().set ("stepLabels", "4|5|6|7|8 HZ");

    presetBox.getProperties().set ("plate", true);
    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    rotorWin.lnf = &lnf;
    rotorWin.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (rotorWin);
    rateLabel.setJustificationType (juce::Justification::centred);
    rateLabel.setFont (lnf.labelFont (14.0f, 0.15f));
    rateLabel.setColour (juce::Label::textColourId, ink);
    rateLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (rateLabel);

    setSize (1180, 650);
    startTimerHz (60);
}

LeslieAudioProcessorEditor::~LeslieAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

LeslieAudioProcessorEditor::Knob& LeslieAudioProcessorEditor::addKnob (const juce::String& paramID, const juce::String& name, bool big)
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

void LeslieAudioProcessorEditor::setupSwitch (juce::ToggleButton& b, const juce::String& paramID,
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
void LeslieAudioProcessorEditor::renderTextures()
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

void LeslieAudioProcessorEditor::drawEngraved (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r,
                                             juce::Font f, juce::Justification j)
{
    g.setFont (f);
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.drawFittedText (text, r.translated (0.0f, 1.0f).toNearestInt(), j, 2, 1.0f);
    g.setColour (ink);
    g.drawFittedText (text, r.toNearestInt(), j, 2, 1.0f);
}

void LeslieAudioProcessorEditor::timerCallback()
{
    rotorWin.hornPhase = proc.hornPhase.load();
    rotorWin.drumPhase = proc.drumPhase.load();
    rotorWin.repaint();
    const auto t8 = "HORN " + juce::String (proc.hornHz.load(), 1).replaceCharacter ('.', ',') + " Hz   " + u8 ("\xc2\xb7") + "   TROMMEL "
                  + juce::String (proc.drumHz.load(), 1).replaceCharacter ('.', ',') + " Hz";
    if (rateLabel.getText() != t8)
        rateLabel.setText (t8, juce::dontSendNotification);
    if (presetBox.getSelectedId() != proc.getCurrentProgram() + 1)
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
}

void LeslieAudioProcessorEditor::paint (juce::Graphics& g)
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
    g.drawText ("LESLIE", juce::Rectangle<float> (logoArea.getX() + sw + 14.0f, logoArea.getY() + 30.0f, 180.0f, 40.0f), juce::Justification::centredLeft);
    g.setColour (logo.withAlpha (0.55f));
    g.setFont (lnf.labelFont (12.0f, 0.3f));
    g.drawText (u8 ("ROTIERENDER LAUTSPRECHER \xc2\xb7 HORN & TROMMEL \xc2\xb7 R\xc3\x96HRENVERST\xc3\x84RKER"),
                juce::Rectangle<float> (44.0f, 90.0f, 640.0f, 16.0f), juce::Justification::centredLeft);
    const auto pa = presetArea.toFloat();
    g.setColour (logo.withAlpha (0.6f));
    g.setFont (lnf.labelFont (10.0f, 0.3f));
    g.drawText ("PROGRAMM", pa.withY (pa.getY() - 15.0f).withHeight (13.0f), juce::Justification::centredLeft);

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

    const auto wb = winBezel.toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (wb.translated (2.0f, 3.0f), 12.0f);
    g.setGradientFill (juce::ColourGradient (gold.brighter (0.25f), 0, wb.getY(), gold.darker (0.55f), 0, wb.getBottom(), false));
    g.fillRoundedRectangle (wb, 12.0f);
    for (auto pt : { wb.getTopLeft().translated (11, 11), wb.getTopRight().translated (-11, 11),
                     wb.getBottomLeft().translated (11, -11), wb.getBottomRight().translated (-11, -11) })
        VintageLookAndFeel::drawScrew (g, pt, 4.0f, pt.x * 0.013f);

    const auto dv = divider.toFloat();
    g.setColour (juce::Colours::white.withAlpha (0.5f));
    g.drawHorizontalLine ((int) dv.getY() + 1, dv.getX(), dv.getRight());
    g.setColour (ink.withAlpha (0.45f));
    g.drawHorizontalLine ((int) dv.getY(), dv.getX(), dv.getRight());

    for (auto& k : knobs)
    {
        const auto sb = k->slider.getBounds().toFloat();
        drawEngraved (g, k->name, { sb.getX() - 20.0f, sb.getBottom() - 4.0f, sb.getWidth() + 40.0f, k->big ? 24.0f : 18.0f },
                      lnf.labelFont (k->big ? 18.0f : 12.0f, k->big ? 0.2f : 0.12f), juce::Justification::centred);
    }

    const auto pl = pilotArea.toFloat();
    VintageLookAndFeel::drawJewel (g, juce::Rectangle<float> (28.0f, 28.0f).withCentre ({ pl.getX() + 16.0f, pl.getY() + 20.0f }), lampRed, true);
    drawEngraved (g, "BETRIEB", { pl.getX() + 36.0f, pl.getY() + 12.0f, 80.0f, 16.0f }, lnf.labelFont (12.0f, 0.14f), juce::Justification::centredLeft);
    drawEngraved (g, u8 ("TIPP: GESCHWINDIGKEIT PER"), { pl.getX(), pl.getY() + 52.0f, pl.getWidth(), 14.0f }, lnf.labelFont (10.0f, 0.12f), juce::Justification::centredLeft);
    drawEngraved (g, u8 ("AUTOMATION UMSCHALTEN"), { pl.getX(), pl.getY() + 68.0f, pl.getWidth(), 14.0f }, lnf.labelFont (10.0f, 0.12f), juce::Justification::centredLeft);

    const auto tag = tagArea.toFloat();
    g.setColour (ink.withAlpha (0.85f));
    g.fillRoundedRectangle (tag, 3.0f);
    g.setColour (gold);
    g.setFont (lnf.labelFont (11.0f, 0.2f));
    g.drawText ("MODELL KB-122", tag, juce::Justification::centred);
}

void LeslieAudioProcessorEditor::resized()
{
    presetArea = { 44, 128, 300, 32 };
    presetBox.setBounds (presetArea);
    faceplate = { 24, 178, getWidth() - 48, getHeight() - 202 };
    const auto in = faceplate.reduced (34, 22);

    speedKnob->slider.setBounds (in.getX() + 20, in.getY() + 6, 220, 200);
    driveKnob->slider.setBounds (in.getRight() - 240, in.getY() + 6, 220, 200);
    winBezel = juce::Rectangle<int> (460, 204).withCentre ({ in.getCentreX(), in.getY() + 106 });
    rotorWin.setBounds (winBezel.reduced (16).withTrimmedBottom (26));
    rateLabel.setBounds (winBezel.getX() + 16, winBezel.getBottom() - 38, winBezel.getWidth() - 32, 22);

    divider = { in.getX() + 10, in.getY() + 234, in.getWidth() - 20, 2 };

    const int ry = in.getY() + 256;
    constexpr int kw = 108, kh = 108, rowW = 760;
    for (int i = 0; i < 6; ++i)
        rowKnobs[(size_t) i]->slider.setBounds (in.getX() + i * (rowW / 6) + (rowW / 6 - kw) / 2, ry, kw, kh);

    const int sx = in.getX() + rowW + 40;
    pilotArea = { sx, ry + 4, in.getRight() - sx, 90 };
    tagArea = juce::Rectangle<int> (130, 24).withPosition (in.getRight() - 130, ry + 96);
    renderTextures();
}

//==============================================================================
void LeslieAudioProcessorEditor::RotorWindow::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    // dunkles Kabinett, Holzrahmen innen
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a1e14), 0, b.getY(), juce::Colour (0xff120c08), 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 4.0f);
    g.setColour (juce::Colour (0xff6b4a2c).withAlpha (0.35f));
    for (float y = b.getY() + 6.0f; y < b.getBottom(); y += 7.0f)
        g.drawHorizontalLine ((int) y, b.getX() + 2.0f, b.getRight() - 2.0f);

    const float tau = juce::MathConstants<float>::twoPi;
    auto label = [&] (const juce::String& t, juce::Point<float> c)
    {
        g.setColour (juce::Colour (0xffd9c48f).withAlpha (0.85f));
        g.setFont (lnf != nullptr ? lnf->labelFont (10.0f, 0.2f) : juce::Font (juce::FontOptions (10.0f)));
        g.drawText (t, juce::Rectangle<float> (90.0f, 12.0f).withCentre (c), juce::Justification::centred);
    };

    // Trommel (links): runder Rotor mit Schallöffnung
    {
        const auto c = juce::Point<float> (b.getX() + b.getWidth() * 0.28f, b.getCentreY() - 6.0f);
        const float r = juce::jmin (b.getHeight() * 0.36f, b.getWidth() * 0.2f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillEllipse (juce::Rectangle<float> (2 * r + 10, 2 * r + 10).withCentre (c.translated (2, 3)));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff8a6a48), c.x - r, c.y - r, juce::Colour (0xff3e2a18), c.x + r, c.y + r, false));
        g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (c));
        const float a = drumPhase * tau;
        juce::Path scoop;
        scoop.addPieSegment (juce::Rectangle<float> (2 * r, 2 * r).withCentre (c), a - 0.9f, a + 0.9f, 0.35f);
        g.setColour (juce::Colour (0xff1a120b));
        g.fillPath (scoop);
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.drawEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (c), 1.2f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd4d7db), c.x - 6, c.y - 6, juce::Colour (0xff5a5d61), c.x + 6, c.y + 6, false));
        g.fillEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre (c));
        label ("TROMMEL", { c.x, b.getBottom() - 10.0f });
    }

    // Horn (rechts): Doppelhorn, ein Trichter offen, einer Attrappe
    {
        const auto c = juce::Point<float> (b.getX() + b.getWidth() * 0.68f, b.getCentreY() - 6.0f);
        const float len = juce::jmin (b.getHeight() * 0.42f, b.getWidth() * 0.24f);
        const float a = hornPhase * tau;
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawEllipse (juce::Rectangle<float> (2 * len, 2 * len).withCentre (c), 1.0f);
        for (int side = 0; side < 2; ++side)
        {
            const float ang = a + (side == 0 ? 0.0f : juce::MathConstants<float>::pi);
            const float ca = std::cos (ang), sa = std::sin (ang);
            const auto tip = c + juce::Point<float> (ca, sa) * len;
            const auto nrm = juce::Point<float> (-sa, ca);
            juce::Path horn;
            horn.startNewSubPath (c + nrm * 5.0f);
            horn.lineTo (tip + nrm * 18.0f);
            horn.lineTo (tip - nrm * 18.0f);
            horn.lineTo (c - nrm * 5.0f);
            horn.closeSubPath();
            g.setGradientFill (juce::ColourGradient (juce::Colour (side == 0 ? 0xff2b2b2e : 0xff3a3a3e), c.x, c.y,
                                                     juce::Colour (side == 0 ? 0xff55565b : 0xff4a4b50), tip.x, tip.y, false));
            g.fillPath (horn);
            g.setColour (juce::Colours::white.withAlpha (0.2f));
            g.strokePath (horn, juce::PathStrokeType (1.0f));
            if (side == 0)  // Mündung des echten Horns
            {
                g.setColour (juce::Colour (0xff0b0b0c));
                g.drawLine ({ tip + nrm * 16.0f, tip - nrm * 16.0f }, 4.0f);
            }
        }
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd4d7db), c.x - 8, c.y - 8, juce::Colour (0xff5a5d61), c.x + 8, c.y + 8, false));
        g.fillEllipse (juce::Rectangle<float> (20.0f, 20.0f).withCentre (c));
        label ("HORN", { c.x, b.getBottom() - 10.0f });
    }

    // zwei Mikrofone an den Seiten
    for (float side : { 0.0f, 1.0f })
    {
        const float x = side < 0.5f ? b.getX() + 12.0f : b.getRight() - 12.0f;
        g.setColour (juce::Colour (0xff9a9188));
        g.fillRoundedRectangle (x - 5.0f, b.getCentreY() - 16.0f, 10.0f, 26.0f, 5.0f);
        g.setColour (juce::Colour (0xff3a3632));
        for (int k = 0; k < 4; ++k)
            g.drawHorizontalLine ((int) (b.getCentreY() - 12.0f + (float) k * 4.0f), x - 4.0f, x + 4.0f);
    }

    juce::Path refl;
    refl.addTriangle (b.getX(), b.getY(), b.getX() + b.getWidth() * 0.4f, b.getY(), b.getX(), b.getY() + b.getHeight() * 0.7f);
    g.setColour (juce::Colours::white.withAlpha (0.04f));
    g.fillPath (refl);
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (b.reduced (0.5f), 4.0f, 2.0f);
}
