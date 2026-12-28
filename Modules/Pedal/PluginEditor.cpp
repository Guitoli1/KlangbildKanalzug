#include "PluginEditor.h"

using namespace vintage;
using kb::u8;

PedalAudioProcessorEditor::PedalAudioProcessorEditor (PedalAudioProcessor& p)
    : PanelEditor (p, "NAM PEDAL", u8 ("VERZERRER, BOOSTER UND PREAMPS ALS NAM-PROFIL \xc2\xb7 VOR DEM AMP"), "KB-84"), proc (p)
{
    leftKnob  = &addKnob ("in", "EINGANG", true, "-20|||-10||0||+10|||+20");
    rightKnob = &addKnob ("out", "AUSGANG", true, "-20|||-10||0||+10|||+20");
    bass = &addKnob ("bass", "TIEFEN", false, "-12|-6|0|+6|+12");
    tone = &addKnob ("tone", u8 ("H\xc3\x96HEN"), false, "-12|-6|0|+6|+12");
    mix  = &addKnob ("mix", "MIX", false, "0||||100");
    addSwitch (match, "match", u8 ("LAUTST\xc3\x84RKE"), "GLEICH", "ORIGINAL", lampAmber);
    for (auto* b : { &loadBtn, &clearBtn })
    {
        b->getProperties().set ("noLamp", true);
        b->setColour (juce::TextButton::buttonOnColourId, gold);
        addAndMakeVisible (*b);
    }
    loadBtn.setButtonText (u8 ("LADEN \xe2\x80\xa6"));
    loadBtn.onClick = [this] { browse(); };
    clearBtn.setButtonText ("LEEREN");
    clearBtn.onClick = [this] { proc.clearModel(); };
    collection.onLoad = [this] (const juce::File& f)
    {
        if (f == juce::File()) { proc.clearModel(); return true; }
        juce::String e;
        return proc.loadModel (f, e);
    };
    refresh();
    start (view);
    view.setInterceptsMouseClicks (true, false);
    addChildComponent (collection);
}

void PedalAudioProcessorEditor::browse()
{
    collection.show (source, "PEDAL LADEN", info.loaded ? info.file : juce::File());
}

void PedalAudioProcessorEditor::layout (juce::Rectangle<int> in, int y)
{
    placeSmallKnobs ({ bass, tone, mix }, in.getX() - 6, y, 128);
    const int x = in.getX() + 440, right = in.getRight();
    loadBtn.setBounds (x, y + 22, 150, 40);
    clearBtn.setBounds (x + 160, y + 22, 100, 40);
    placeTitled (match, { x + 300, y + 22, 180, 40 });
    placePilot ({ x, y + 86, right - x, 34 });
}

void PedalAudioProcessorEditor::resized()
{
    PanelEditor::resized();
    collection.setBounds (getLocalBounds());
}

void PedalAudioProcessorEditor::refresh()
{
    seen = proc.modelVersion.load();
    info = proc.getInfo();
    measured = false;
    if (info.loaded)
    {
        kompass::Cache::Item it;
        measured = kompass::Cache::get().find (info.file, it) && ! it.broken;
        if (measured) m = it.m; else probe.start (info.file);        // für die Kurve im Fenster einmal vermessen
    }
    view.repaint();
}

void PedalAudioProcessorEditor::tick()
{
    if (proc.modelVersion.load() != seen) refresh();
    if (info.loaded && ! measured && ++wait % 30 == 0)
    {
        kompass::Cache::Item it;
        if (kompass::Cache::get().find (info.file, it) && ! it.broken) { m = it.m; measured = true; view.repaint(); }
    }
    juce::String t;
    if (info.error.isNotEmpty()) t = info.error;
    else if (! info.loaded) t = u8 ("KLICK \xc3\x96" "FFNET DIE KARTE \xc2\xb7 ODER .NAM-DATEI HIERHER ZIEHEN");
    else
    {
        t = measured ? "ZERRE " + juce::String (juce::roundToInt (m.gain)) + u8 (" VON 100 \xc2\xb7 ") : juce::String();
        t << (proc.value ("match") > 0.5f ? u8 ("LAUTST\xc3\x84RKE ANGEGLICHEN: ") + (info.matchDb > 0 ? "+" : "") + juce::String (info.matchDb, 1).replaceCharacter ('.', ',') + " dB"
                                         : u8 ("LAUTST\xc3\x84RKE WIE ABGENOMMEN"));
    }
    if (caption.getText() != t) caption.setText (t, juce::dontSendNotification);
}

bool PedalAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (f.endsWithIgnoreCase (".nam")) return true;
    return false;
}

void PedalAudioProcessorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    juce::String e;
    for (auto& f : files) if (f.endsWithIgnoreCase (".nam")) { proc.loadModel (juce::File (f), e); return; }
}

void PedalAudioProcessorEditor::Window::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff23201b), 0, b.getY(), juce::Colour (0xff121110), 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 4.0f);
    auto a = b.reduced (12.0f, 10.0f);
    const auto& i = owner.info;
    const auto head = a.removeFromTop (34.0f);
    g.setColour (i.loaded ? logo : logo.withAlpha (0.45f));
    g.setFont (owner.lnf.labelFont (24.0f, 0.03f));
    g.drawFittedText (i.loaded ? i.name : juce::String ("KEIN PEDAL GELADEN"), head.toNearestInt(), juce::Justification::centred, 1, 0.6f);
    if (owner.measured)
    {
        for (double f : { 100.0, 1000.0, 10000.0 })
        {
            g.setColour (cream.withAlpha (0.08f));
            g.drawVerticalLine ((int) (a.getX() + a.getWidth() * (float) (std::log (f / 60.0) / std::log (200.0))), a.getY(), a.getBottom());
        }
        auto path = [&a] (const irtools::Curve& c)
        {
            juce::Path p; bool first = true;
            for (int k = 0; k < irtools::numPoints; ++k)
            {
                const double f = irtools::pointFreq (k);
                if (f < 60 || f > 12000) continue;
                const float x = a.getX() + a.getWidth() * (float) (std::log (f / 60.0) / std::log (200.0)), y = a.getY() + a.getHeight() * (16.0f - juce::jlimit (-28.0f, 16.0f, c[(size_t) k])) / 44.0f;
                if (std::exchange (first, false)) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            return p;
        };
        const float dash[] = { 2.0f, 4.0f };
        juce::Path q; juce::PathStrokeType (1.4f).createDashedStroke (q, path (owner.m.soft), dash, 2);
        g.setColour (kompass::gainColour (owner.m.gain).withAlpha (0.7f)); g.fillPath (q);
        g.setColour (kompass::gainColour (owner.m.gain)); g.strokePath (path (owner.m.loud), juce::PathStrokeType (2.2f, juce::PathStrokeType::curved));
    }
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (b.reduced (0.5f), 4.0f, 2.0f);
}
