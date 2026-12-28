#include "KanalzugEditor.h"
#include "ScaledEditor.h"
#include "../Modules/Duo/PluginEditor.h"
#include "../Modules/Box/PluginEditor.h"
#include "../Modules/Pedal/PluginEditor.h"

using namespace vintage;

namespace { juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); } }

KanalzugAudioProcessorEditor::KanalzugAudioProcessorEditor (KanalzugAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    for (int i = 0; i < numItems; ++i)
    {
        auto& t = tiles[(size_t) i];
        t.key.setButtonText (proc.itemTitle (i));
        t.key.setColour (juce::TextButton::buttonOnColourId, gold);
        t.key.getProperties().set ("noLamp", true);
        t.key.onClick = [this, i] { if (! suppressClick) selectModule (i); suppressClick = false; };
        if (i != KanalzugAudioProcessor::kal)
        {
            t.key.addMouseListener (this, false);
            t.key.setMouseCursor (juce::MouseCursor::DraggingHandCursor);
            t.key.setTooltip (u8 ("Klicken: bearbeiten \xc2\xb7 Ziehen: im Signalweg verschieben"));
        }
        t.key.addAndMakeVisible (t.meter);
        addAndMakeVisible (t.key);

        t.power.setButtonText ("x");
        t.power.getProperties().set ("lamp", (int) lampRed.getARGB());
        t.power.setColour (juce::ToggleButton::textColourId, logo);
        addAndMakeVisible (t.power);
        t.attachment = std::make_unique<ButtonAttachment> (proc.apvts, KanalzugAudioProcessor::onParamID (i), t.power);
        shownTypes[(size_t) i] = proc.itemVariant (i);
    }
    shownOrder = proc.getOrder();

    for (int t = 0; t < KanalzugAudioProcessor::numSlotTypes; ++t)
    {
        const juce::String s (KanalzugAudioProcessor::slotTypeTitles()[(size_t) t]);
        typeBox.addItem ((s.substring (0, 1) + s.substring (1).toLowerCase()).replace ("Nam p", "NAM-P"), t + 1);
    }
    typeBox.getProperties().set ("plate", true);
    addChildComponent (typeBox);

    outSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    outSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    outSlider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    outSlider.getProperties().set ("noScale", true);
    outSlider.setDoubleClickReturnValue (true, 0.0);
    addAndMakeVisible (outSlider);
    outAttachment = std::make_unique<SliderAttachment> (proc.apvts, "out", outSlider);

    tunerButton.setButtonText (u8 ("STIMMGER\xc3\x84T"));
    tunerButton.setClickingTogglesState (true);
    tunerButton.setColour (juce::TextButton::buttonOnColourId, gold);
    tunerButton.onClick = [this] { showTuner (tunerButton.getToggleState()); };
    addAndMakeVisible (tunerButton);
    tunerPanel = std::make_unique<tuner::Panel> (lnf, proc.tunerTap);
    tunerPanel->onClose = [this] { showTuner (false); };
    addChildComponent (*tunerPanel);

    for (auto* b : { &rackButton, &singleButton, &liveButton })
    {
        b->getProperties().set ("noLamp", true);
        b->setColour (juce::TextButton::buttonOnColourId, gold);
        addAndMakeVisible (*b);
    }
    rackButton.setButtonText ("RACK");
    rackButton.setTooltip (u8 ("Alle eingeschalteten Module untereinander zeigen"));
    singleButton.setButtonText ("EINZELN");
    singleButton.setTooltip (u8 ("Ein Modul gro\xc3\x9f zeigen"));
    liveButton.setButtonText ("LIVE");
    liveButton.setTooltip (u8 ("Szenen f\xc3\xbcr die B\xc3\xbchne: ganze Kl\xc3\xa4nge per Knopf, Automation oder Fu\xc3\x9fschalter umschalten"));
    liveButton.onClick = [this] { setLiveMode (true); proc.apvts.state.setProperty ("live", true, nullptr); };
    liveView.onTuner = [this] { showTuner (! tunerPanel->isVisible()); };
    addChildComponent (liveView);
    auto choose = [this] (bool rack)
    {
        setLiveMode (false);
        proc.apvts.state.setProperty ("live", false, nullptr);
        setRackMode (rack);
        proc.apvts.state.setProperty ("rack", rack, nullptr);
        kb::ScaledEditor::sharedSettings().setValue ("kanalzugRack", rack);   // Vorgabe für neue Kanalzüge
    };
    rackButton.onClick   = [choose] { choose (true); };
    singleButton.onClick = [choose] { choose (false); };
    rackView.onOpen = [this, choose] (int item) { selected = item; choose (false); };
    rackView.onFile = [this, choose] (int item, int line)
    {
        // Dateiname im Streifen angeklickt: Modul öffnen und gleich seine Karte zeigen
        selected = item; choose (false);
        if (auto* d = dynamic_cast<DuoAudioProcessorEditor*> (moduleEditor.get()))   d->chooseModel (line);
        if (auto* b = dynamic_cast<BoxAudioProcessorEditor*> (moduleEditor.get()))   b->chooseModel (line);
        if (auto* p = dynamic_cast<PedalAudioProcessorEditor*> (moduleEditor.get())) p->browse();
    };
    addChildComponent (rackView);

    liveView.onBrowse = [this] (int scene, int item) { browseForScene (scene, item); };
    boxSource.ampFile = [this] { return proc.ampInUse(); };
    ampSource.partnerFile = [this] { return browseItem == KanalzugAudioProcessor::duo ? juce::File (proc.loadedFile (browseItem, 1 - browseSlot)) : juce::File(); };
    boxSource.measureAmp = [this] (const juce::File& f) { proc.measureAmp (f); };
    collection.onLoad = [this] (const juce::File& f)
    {
        juce::String error;
        auto load = [&] (auto& m) { if (f == juce::File()) { m.clearModel (browseSlot); return true; } return m.loadModel (browseSlot, f, error); };
        auto* m = proc.getItemProcessor (browseItem);
        bool ok = false;
        if (auto* d = dynamic_cast<DuoAudioProcessor*> (m)) ok = load (*d);
        if (auto* b = dynamic_cast<BoxAudioProcessor*> (m)) ok = load (*b);
        if (auto* d = dynamic_cast<DuoAudioProcessor*> (m); d != nullptr && ok && ampSource.searchesPartner())
            d->apvts.getParameter ("phase_b")->setValueNotifyingHost (ampSource.flipFor (f) ? 1.0f : 0.0f);
        proc.noteLoadedFiles();
        return ok;
    };
    collection.onClose = [this] (bool accepted)
    {
        if (auto* d = dynamic_cast<DuoAudioProcessor*> (proc.getItemProcessor (browseItem)); d != nullptr && ! accepted)
            d->apvts.getParameter ("phase_b")->setValueNotifyingHost (phaseBefore);
        if (accepted && browseScene >= 0 && proc.getActiveScene() == browseScene) proc.storeScene (browseScene);
        browseScene = -1;
        liveView.repaint();
    };
    addChildComponent (collection);

    addAndMakeVisible (vuLeft);
    addAndMakeVisible (vuRight);
    addAndMakeVisible (moduleHolder);
    addAndMakeVisible (modulePresets);

    setSize (1280, 860);
    selected = juce::jlimit (0, numItems - 1, (int) proc.apvts.state.getProperty ("selected", 2));
    setRackMode ((bool) proc.apvts.state.getProperty ("rack", kb::ScaledEditor::sharedSettings().getBoolValue ("kanalzugRack", false)));
    seenTunerRequests = proc.tunerRequests.load();
    // Als eigenständige App ist die Bühnen-Ansicht der Normalfall
    if ((bool) proc.apvts.state.getProperty ("live", juce::JUCEApplicationBase::isStandaloneApp())) setLiveMode (true);
    startTimerHz (60);
}

KanalzugAudioProcessorEditor::~KanalzugAudioProcessorEditor()
{
    stopTimer();
    tunerPanel.reset();
    typeAttachment.reset();
    moduleEditor.reset();
    setLookAndFeel (nullptr);
}

void KanalzugAudioProcessorEditor::browseForScene (int scene, int item)
{
    browseScene = scene; browseItem = item; browseWait = 90;         // höchstens 1,5 s auf den Szenenwechsel warten
    if (proc.getActiveScene() != scene || proc.isSceneModified()) proc.selectScene (scene);
}

void KanalzugAudioProcessorEditor::openCollection()
{
    browseSlot = proc.audibleSlot (browseItem);
    const auto path = proc.loadedFile (browseItem, browseSlot);
    if (auto* d = dynamic_cast<DuoAudioProcessor*> (proc.getItemProcessor (browseItem))) phaseBefore = d->apvts.getParameter ("phase_b")->getValue();
    ampSource.partnerName = browseSlot == 0 ? "B" : "A";
    const auto name = juce::String (browseItem == KanalzugAudioProcessor::duo ? "AMP" : "BOX") + u8 (" F\xc3\x9c" "R SZENE ") + juce::String (browseScene + 1);
    collection.setBounds (contentArea());
    collection.show (browseItem == KanalzugAudioProcessor::duo ? (kb::CollectionSource&) ampSource : (kb::CollectionSource&) boxSource, name, path);
}

void KanalzugAudioProcessorEditor::showTuner (bool on)
{
    tunerButton.setToggleState (on, juce::dontSendNotification);
    tunerPanel->setVisible (on);
    if (on) tunerPanel->toFront (false);
}

void KanalzugAudioProcessorEditor::setLiveMode (bool on)
{
    if (on == liveMode) return;
    if (! on) { collection.close (false); browseWait = 0; }
    if (tunerPanel->isVisible()) showTuner (false);
    liveMode = on;
    liveButton.setToggleState (on, juce::dontSendNotification);
    if (on)
    {
        rackButton.setToggleState (false, juce::dontSendNotification);
        singleButton.setToggleState (false, juce::dontSendNotification);
        moduleEditor.reset();
        typeAttachment.reset();
        typeBox.setVisible (false);
        modulePresets.setVisible (false); moduleHolder.setVisible (false); rackView.setVisible (false);
        for (auto& t : tiles) t.key.setToggleState (false, juce::dontSendNotification);
    }
    liveView.setActive (on);
    tunerPanel->setBounds (contentArea());
    repaint();
}

void KanalzugAudioProcessorEditor::setRackMode (bool rack)
{
    if (tunerPanel->isVisible()) showTuner (false);
    rackMode = rack;
    rackButton.setToggleState (rack, juce::dontSendNotification);
    singleButton.setToggleState (! rack, juce::dontSendNotification);
    modulePresets.setVisible (! rack);
    moduleHolder.setVisible (! rack);
    rackView.setVisible (rack);
    tunerPanel->setBounds (contentArea());
    if (rack)
    {
        moduleEditor.reset();
        typeAttachment.reset();
        typeBox.setVisible (false);
        for (auto& t : tiles)
            t.key.setToggleState (false, juce::dontSendNotification);
        rackView.clearReveal();
        rackView.sync();
        repaint();
    }
    else
        selectModule (selected);
}

void KanalzugAudioProcessorEditor::updateLevels (float dt)
{
    levels.update (rackModel, proc.inputPeak, proc.itemPeak.data(), dt);
    for (int i = 0; i < numItems; ++i)
        tiles[(size_t) i].meter.set (levels.outDb[(size_t) i], levels.reduction[(size_t) i], proc.isItemOn (i));
}

void KanalzugAudioProcessorEditor::selectModule (int index)
{
    if (tunerPanel != nullptr && tunerPanel->isVisible()) showTuner (false);
    if (liveMode)
    {
        // Kachel in der Bühnen-Ansicht angeklickt: Modul in der zuletzt benutzten Ansicht zeigen
        setLiveMode (false);
        proc.apvts.state.setProperty ("live", false, nullptr);
        selected = index;
        setRackMode (rackMode);
        if (! rackMode) return;
    }
    if (index == selected && ! rackMode && moduleEditor != nullptr && shownTypes[(size_t) index] == proc.itemVariant (index))
        return;
    selected = index;
    shownTypes[(size_t) index] = proc.itemVariant (index);
    proc.apvts.state.setProperty ("selected", index, nullptr);
    for (int i = 0; i < numItems; ++i)
        tiles[(size_t) i].key.setToggleState (i == index, juce::dontSendNotification);

    moduleEditor.reset();
    if (rackMode)
        rackView.reveal (index);
    else
    {
        auto* module = proc.getItemProcessor (index);
        moduleEditor.reset (module->createEditorIfNeeded());
        const auto t = proc.itemTitle (index);
        modulePresets.setTarget (module, kb::PresetBar::deviceFromTitle (t));
        modulePresets.setTitleText ("MODUL " + t);
        if (moduleEditor != nullptr)
            moduleHolder.addAndMakeVisible (*moduleEditor);
    }

    // Pedaltyp nur bei den Steckplätzen wählbar
    typeAttachment.reset();
    const bool slot = KanalzugAudioProcessor::isSlot (index);
    typeBox.setVisible (slot);
    if (slot)
        typeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
            proc.apvts, KanalzugAudioProcessor::typeParamID (index), typeBox);

    layoutModuleEditor();
    repaint();
}

void KanalzugAudioProcessorEditor::layoutModuleEditor()
{
    moduleHolder.setBounds (moduleArea);
    if (moduleEditor == nullptr || moduleArea.isEmpty())
        return;
    const int w = moduleEditor->getWidth(), h = moduleEditor->getHeight();
    // Moduloberfläche in ihrer Originalgröße zeigen, bei Bedarf passend verkleinert
    const float s = juce::jmin (1.0f, (float) moduleArea.getWidth() / (float) w, (float) moduleArea.getHeight() / (float) h);
    const float x = ((float) moduleArea.getWidth() - (float) w * s) * 0.5f;
    const float y = ((float) moduleArea.getHeight() - (float) h * s) * 0.5f;
    moduleEditor->setTopLeftPosition (0, 0);
    moduleEditor->setTransform (juce::AffineTransform::scale (s).translated (x, y));
}

void KanalzugAudioProcessorEditor::timerCallback()
{
    if (! dragging && proc.getOrder() != shownOrder)
    {
        shownOrder = proc.getOrder();
        layoutTiles (shownOrder);
        repaint();
    }

    // Pedaltyp (Menü, Automation) oder Amp der Szene gewechselt: Beschriftung und ggf. Oberfläche erneuern
    for (int i = 0; i < numItems; ++i)
        if (proc.itemVariant (i) != shownTypes[(size_t) i])
        {
            tiles[(size_t) i].key.setButtonText (proc.itemTitle (i));
            if (i == selected && ! rackMode && ! liveMode)
                selectModule (i);
            else
            {
                shownTypes[(size_t) i] = proc.itemVariant (i);
                if (i == selected) moduleEditor.reset();       // zeigt sonst noch das vorige Gerät
            }
        }

    constexpr float dt = 1.0f / 60.0f;
    updateLevels (dt);
    if (rackMode && ! liveMode)
    {
        rackView.sync();
        rackView.update (levels);
    }
    if (const int r = proc.tunerRequests.load(); r != seenTunerRequests)
    {
        // Fußschalter „Stimmgerät“
        if ((r - seenTunerRequests) % 2 != 0) showTuner (! tunerPanel->isVisible());
        seenTunerRequests = r;
    }
    if (browseWait > 0)
    {
        --browseWait;
        if (proc.getActiveScene() == browseScene && ! proc.isSceneSwitching()) { browseWait = 0; openCollection(); }
        else if (browseWait == 0) browseScene = -1;
    }
    else if (collection.isOpen() && browseScene >= 0 && proc.getActiveScene() != browseScene)
        collection.close (false, false);                             // per Fußschalter in eine andere Szene gewechselt
    vuLeft.update (proc.vuL.load(), proc.meterL.exchange (0.0f), dt);
    vuRight.update (proc.vuR.load(), proc.meterR.exchange (0.0f), dt);

    for (int i = 0; i < numItems; ++i)
    {
        auto& key = tiles[(size_t) i].key;
        const float alpha = proc.isItemOn (i) ? 1.0f : 0.55f;   // ausgeschaltete Module etwas blasser
        if (std::abs (key.getAlpha() - alpha) > 0.01f && i != dragItem)
            key.setAlpha (alpha);
    }
}

juce::Rectangle<int> KanalzugAudioProcessorEditor::tileBounds (int position) const
{
    const int tilesX = 24, tilesW = getWidth() - 48, gap = 12;
    const int tw = (tilesW - gap * (numItems - 1)) / numItems;
    return { tilesX + position * (tw + gap), 112, tw, 38 };
}

void KanalzugAudioProcessorEditor::layoutTiles (const Order& order, int skipItem)
{
    // Kacheln in der aktuellen Signal-Reihenfolge anordnen
    for (int pos = 0; pos < numItems; ++pos)
    {
        const int item = order[(size_t) pos];
        if (item == skipItem)
            continue;
        auto& t = tiles[(size_t) item];
        const auto b = tileBounds (pos);
        t.key.setBounds (b);
        t.meter.setBounds (7, b.getHeight() - 11, b.getWidth() - 14, 9);
        t.power.setBounds (b.getCentreX() - 46, 152, 92, 32);
    }
}

int KanalzugAudioProcessorEditor::itemForComponent (juce::Component* c) const
{
    for (int i = 0; i < numItems; ++i)
        if (&tiles[(size_t) i].key == c)
            return i;
    return -1;
}

void KanalzugAudioProcessorEditor::mouseDown (const juce::MouseEvent& e)
{
    dragItem = itemForComponent (e.eventComponent);
    dragging = false;
    suppressClick = false;
    if (dragItem >= 0)
        dragGrabX = e.getEventRelativeTo (this).x - tiles[(size_t) dragItem].key.getX();
}

void KanalzugAudioProcessorEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (dragItem < 0 || dragItem == KanalzugAudioProcessor::kal)
        return;
    if (! dragging)
    {
        if (e.getDistanceFromDragStart() < 6)
            return;
        dragging = true;
        suppressClick = true;
        tiles[(size_t) dragItem].key.toFront (false);
        tiles[(size_t) dragItem].power.toFront (false);
    }

    const auto pos = e.getEventRelativeTo (this).getPosition();
    auto& t = tiles[(size_t) dragItem];
    const int x = juce::jlimit (tileBounds (1).getX(), tileBounds (numItems - 1).getX(), pos.x - dragGrabX);
    t.key.setTopLeftPosition (x, tileBounds (0).getY() - 6);
    t.power.setTopLeftPosition (x + t.key.getWidth() / 2 - 46, 152 - 6);
    t.key.setAlpha (0.9f);

    // Einfügestelle nach der Mitte der gezogenen Kachel
    const int step = tileBounds (1).getX() - tileBounds (0).getX();
    const int target = juce::jlimit (1, numItems - 1, (x + t.key.getWidth() / 2 - tileBounds (0).getX()) / step);
    Order o {};
    int k = 0;
    for (int item : shownOrder)
        if (item != dragItem) o[(size_t) k++] = item;
    for (int i = numItems - 1; i > target; --i) o[(size_t) i] = o[(size_t) i - 1];
    o[(size_t) target] = dragItem;
    if (o != dragOrder)
    {
        dragOrder = o;
        layoutTiles (dragOrder, dragItem);
        repaint();
    }
}

void KanalzugAudioProcessorEditor::mouseUp (const juce::MouseEvent&)
{
    if (dragging)
    {
        proc.setOrder (dragOrder);
        shownOrder = proc.getOrder();
        dragging = false;
        layoutTiles (shownOrder);
        repaint();
    }
    dragItem = -1;
}

void KanalzugAudioProcessorEditor::renderTolex()
{
    tolexImage = juce::Image (juce::Image::RGB, juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), false);
    juce::Image::BitmapData data (tolexImage, juce::Image::BitmapData::writeOnly);
    juce::Random rnd (7);
    for (int y = 0; y < tolexImage.getHeight(); ++y)
        for (int x = 0; x < tolexImage.getWidth(); ++x)
        {
            const int weave = ((x + y) % 4 == 0 || (x - y + 4096) % 4 == 0) ? -5 : 0;
            const int n = rnd.nextInt (13) - 6 + weave;
            data.setPixelColour (x, y, juce::Colour ((juce::uint8) juce::jlimit (0, 255, 30 + n),
                                                     (juce::uint8) juce::jlimit (0, 255, 25 + n),
                                                     (juce::uint8) juce::jlimit (0, 255, 21 + n)));
        }
}

void KanalzugAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.drawImageAt (tolexImage, 0, 0);

    // Logo
    const auto scriptF = lnf.scriptFont (48.0f);
    const auto logoArea = juce::Rectangle<float> (30.0f, 4.0f, 320.0f, 64.0f);
    g.setFont (scriptF);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawText ("Klangbild", logoArea.translated (2.0f, 3.0f), juce::Justification::centredLeft);
    g.setColour (logo);
    g.drawText ("Klangbild", logoArea, juce::Justification::centredLeft);
    const float sw = (float) juce::GlyphArrangement::getStringWidthInt (scriptF, "Klangbild");
    g.setColour (gold);
    g.setFont (lnf.labelFont (22.0f, 0.35f));
    g.drawText ("KANALZUG", juce::Rectangle<float> (logoArea.getX() + sw + 12.0f, 24.0f, 220.0f, 32.0f), juce::Justification::centredLeft);
    g.setColour (logo.withAlpha (0.45f));
    g.setFont (lnf.labelFontRegular (12.0f));
    g.drawText (liveMode ? u8 ("Feld antippen: Klang umschalten \xc2\xb7 Doppelklick: umbenennen \xc2\xb7 Tasten 1 bis 8 in der App")
              : rackMode ? u8 ("Name im Streifen anklicken: Modul gro\xc3\x9f \xc3\xb6" "ffnen \xc2\xb7 Kachel ziehen: verschieben")
                         : u8 ("Klicken: bearbeiten \xc2\xb7 Ziehen: im Signalweg verschieben \xc2\xb7 Schalter darunter: an/aus"),
                juce::Rectangle<float> (34.0f, 62.0f, 600.0f, 16.0f), juce::Justification::centredLeft);

    // Pfeile im Signalweg
    g.setColour (gold.withAlpha (0.7f));
    const auto& order = dragging ? dragOrder : shownOrder;
    for (int i = 0; i + 1 < numItems; ++i)
    {
        const auto a = tileBounds (i).toFloat(), b = tileBounds (i + 1).toFloat();
        const float y = a.getCentreY(), x0 = a.getRight() + 2.0f, x1 = b.getX() - 2.0f;
        g.drawLine (x0, y, x1 - 4.0f, y, 1.6f);
        juce::Path head;
        head.addTriangle (x1, y, x1 - 5.0f, y - 4.0f, x1 - 5.0f, y + 4.0f);
        g.fillPath (head);
    }
    juce::ignoreUnused (order);

    // Pedal-Steckplätze mit einem goldenen Strich markieren
    for (int i = KanalzugAudioProcessor::numFixed; i < numItems; ++i)
    {
        const auto b = tiles[(size_t) i].key.getBounds().toFloat();
        g.setColour (gold.withAlpha (0.8f));
        g.fillRoundedRectangle (b.getX() + 10.0f, b.getY() - 6.0f, b.getWidth() - 20.0f, 3.0f, 1.5f);
    }
    if (dragging)
    {
        const auto b = tileBounds (juce::jmax (1, (int) std::distance (dragOrder.begin(), std::find (dragOrder.begin(), dragOrder.end(), dragItem))));
        g.setColour (gold.withAlpha (0.35f));
        g.drawRoundedRectangle (b.toFloat().expanded (3.0f), 6.0f, 1.5f);
    }

    // Beschriftung Pedaltyp
    if (typeBox.isVisible())
    {
        g.setColour (gold.withAlpha (0.85f));
        g.setFont (lnf.labelFont (11.0f, 0.2f));
        g.drawText ("PEDALTYP", typeLabel.toFloat(), juce::Justification::centredLeft);
    }

    // Ausgang
    const auto ob = outSlider.getBounds().toFloat();
    g.setColour (logo.withAlpha (0.7f));
    g.setFont (lnf.labelFont (11.0f, 0.2f));
    g.drawText ("AUSGANG", ob.withY (ob.getBottom() - 4.0f).withHeight (14.0f).expanded (10.0f, 0.0f), juce::Justification::centred);

    // Rahmen um den Modulbereich
    const auto area = contentArea();
    const auto ma = area.toFloat().expanded (6.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (ma.translated (0, 2.0f), 10.0f);
    g.setGradientFill (juce::ColourGradient (gold.brighter (0.2f), 0, ma.getY(), gold.darker (0.7f), 0, ma.getBottom(), false));
    g.drawRoundedRectangle (ma, 10.0f, 2.0f);
    g.setColour (juce::Colour (0xff0f0c0a));
    g.fillRoundedRectangle (area.toFloat(), 6.0f);
}

void KanalzugAudioProcessorEditor::resized()
{
    const int W = getWidth();
    vuRight.setBounds (W - 24 - 150, 8, 150, 96);
    vuLeft.setBounds (W - 24 - 150 - 10 - 150, 8, 150, 96);
    outSlider.setBounds (W - 24 - 320 - 86, 14, 78, 74);

    header = { 0, 0, W, 190 };
    typeLabel = { W - 24 - 320 - 86 - 200, 26, 180, 14 };
    typeBox.setBounds (W - 24 - 320 - 86 - 200, 44, 180, 30);
    tunerButton.setBounds (524, 44, 112, 30);
    rackButton.setBounds (318, 44, 60, 30);
    singleButton.setBounds (380, 44, 72, 30);
    liveButton.setBounds (454, 44, 56, 30);
    layoutTiles (shownOrder);

    modulePresets.setBounds (16, 194, W - 32, kb::PresetBar::height);
    moduleArea = juce::Rectangle<int> (16, 194 + kb::PresetBar::height + 10, W - 32, getHeight() - 194 - kb::PresetBar::height - 10 - 14);
    rackArea = { 16, 200, W - 32, getHeight() - 200 - 14 };   // im Rack entfällt die Preset-Zeile des Moduls
    rackView.setBounds (rackArea);
    liveView.setBounds (rackArea);
    collection.setBounds (rackArea);
    renderTolex();
    layoutModuleEditor();
    tunerPanel->setBounds (contentArea());
}
