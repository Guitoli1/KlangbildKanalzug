#include "LiveView.h"

using namespace vintage;

namespace
{
juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
// Großbuchstaben samt Umlauten (toUpperCase lässt sie je nach System stehen)
juce::String upper (const juce::String& s)
{
    return s.toUpperCase().replace (u8 ("\xc3\xa4"), u8 ("\xc3\x84")).replace (u8 ("\xc3\xb6"), u8 ("\xc3\x96")).replace (u8 ("\xc3\xbc"), u8 ("\xc3\x9c"));
}
juce::String boostText (float db) { return (db > 0 ? juce::String ("+") : db < 0 ? u8 ("\xe2\x80\x93") : juce::String()) + juce::String (std::abs (db), 0) + " dB"; }
}

LiveView::LiveView (KanalzugAudioProcessor& p, VintageLookAndFeel& l) : proc (p), lnf (l)
{
    auto setup = [this] (juce::TextButton& b, const juce::String& text, const juce::String& tip, std::function<void()> f)
    {
        b.setButtonText (text); b.setTooltip (tip); b.getProperties().set ("noLamp", true);
        b.setColour (juce::TextButton::buttonOnColourId, gold);
        b.setWantsKeyboardFocus (false);
        b.onClick = std::move (f);
        addAndMakeVisible (b);
    };
    setup (saveButton, "SPEICHERN", u8 ("Den jetzigen Klang in das gew\xc3\xa4hlte Feld legen"), [this] { endRename (true); proc.storeScene (selected); repaint(); });
    setup (renameButton, "UMBENENNEN", u8 ("Oder Doppelklick auf das Feld"), [this] { beginRename (selected); });
    setup (clearButton, "LEEREN", u8 ("Das gew\xc3\xa4hlte Feld leeren"), [this] { endRename (false); proc.clearScene (selected); repaint(); });
    setup (ampButton, "AMP / BOX", u8 ("Der gew\xc3\xa4hlten Szene einen anderen Amp oder eine andere Box geben"), [this] { ampMenu(); });
    setup (learnButton, "MIDI LERNEN", u8 ("Feld antippen, dann den Fu\xc3\x9fschalter treten"), [this] { setLearning (! learning); });
    setup (starterButton, u8 ("VIER VORSCHL\xc3\x84GE ANLEGEN"), u8 ("Clean, Crunch, Solo und Fl\xc3\xa4" "che aus deinem jetzigen Klang"), [this] { proc.makeStarterScenes(); proc.selectScene (0); repaint(); });
    setup (levelButton, u8 ("LAUTST\xc3\x84RKE ANGLEICHEN"), u8 ("Alle Szenen gleich laut machen. Spiel vorher ein paar Takte, dann wird mit deinem eigenen Spiel gemessen"), [this]
    {
        if (reportTime > 0 && proc.canUndoLeveling()) { proc.undoLeveling(); reportTime = 0; }
        else if (! proc.leveler.isRunning()) levelMenu();
        repaint();
    });
    setup (lessButton, u8 ("\xe2\x80\x93"), u8 ("Zuschlag der gew\xc3\xa4hlten Szene: leiser"), [this] { proc.setSceneBoost (selected, proc.getScene (selected).boost - 1.0f); repaint(); });
    setup (moreButton, "+", u8 ("Zuschlag der gew\xc3\xa4hlten Szene: lauter, z. B. f\xc3\xbcrs Solo"), [this] { proc.setSceneBoost (selected, proc.getScene (selected).boost + 1.0f); repaint(); });
    setup (setlistButton, "SETLISTE", u8 ("Mehrere Songs mit eigenen Szenen, in der Reihenfolge des Abends"), [this] { toggleSetlist(); });
    setup (songBack, {}, "Voriger Song", [this] { proc.stepSong (-1); repaint(); });
    setup (songNext, {}, u8 ("Nächster Song"), [this] { proc.stepSong (1); repaint(); });
    setlist.onChange = [this] { resized(); repaint(); };
    proc.onSongAdded = [safe = juce::Component::SafePointer<LiveView> (this)] { if (safe != nullptr) { safe->resized(); safe->repaint(); } };
    addChildComponent (setlist);
    addChildComponent (songCard);
    shownReport = proc.levelReport.version;
    setWantsKeyboardFocus (true);
}

LiveView::~LiveView() { stopTimer(); proc.onSongAdded = nullptr; }

void LiveView::toggleSetlist()
{
    endRename (true);
    auto& state = proc.apvts.state;
    const bool open = proc.numSongs() > 0 && (bool) state.getProperty ("setlist", true);
    if (proc.numSongs() == 0) { proc.startSetlist(); state.setProperty ("setlist", true, nullptr); }
    else state.setProperty ("setlist", ! open, nullptr);
    resized(); repaint();
    if (proc.numSongs() == 1 && setlist.isVisible() && proc.songInfo (0).name == "Song 1") setlist.editSong (0);
}

void LiveView::levelMenu()
{
    if (proc.numSongs() < 2) { proc.levelScenes(); return; }
    juce::PopupMenu m; m.setLookAndFeel (&lnf);
    m.addItem (1, "Szenen von diesem Song"); m.addItem (2, "Alle Songs der Setliste");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (levelButton), [safe = juce::Component::SafePointer<LiveView> (this)] (int r)
    { if (safe != nullptr && r > 0) { safe->proc.levelScenes (r == 2); safe->repaint(); } });
}

void LiveView::setActive (bool on)
{
    setVisible (on);
    if (on)
    {
        if (proc.getActiveScene() >= 0) selected = proc.getActiveScene();
        startTimerHz (30);
        if (juce::JUCEApplicationBase::isStandaloneApp() && isShowing()) grabKeyboardFocus();
    }
    else { stopTimer(); setLearning (false); endRename (true); }
}

void LiveView::setLearning (bool on)
{
    learning = on;
    proc.learnAction.store (-1);
    learnButton.setToggleState (on, juce::dontSendNotification);
    learnButton.setButtonText (on ? "FERTIG" : "MIDI LERNEN");
    repaint();
}

void LiveView::ampMenu()
{
    endRename (true);
    juce::PopupMenu m; m.setLookAndFeel (&lnf);
    m.addSectionHeader ("SZENE " + juce::String (selected + 1));
    m.addItem (1, u8 ("Amp aus der Karte w\xc3\xa4hlen \xe2\x80\xa6"));
    m.addItem (2, u8 ("Box aus der Karte w\xc3\xa4hlen \xe2\x80\xa6"));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (ampButton), [safe = juce::Component::SafePointer<LiveView> (this), i = selected] (int r)
    {
        if (safe != nullptr && r > 0 && safe->onBrowse) safe->onBrowse (i, r == 1 ? KanalzugAudioProcessor::duo : KanalzugAudioProcessor::box);
    });
}

void LiveView::press (int i)
{
    endRename (true);
    selected = i;
    if (learning) proc.learnAction.store (i);
    else if (proc.getScene (i).used) proc.selectScene (i);
    else proc.storeScene (i);                       // leeres Feld: jetzigen Klang hineinlegen
    repaint();
}

void LiveView::mouseDown (const juce::MouseEvent& e)
{
    if (juce::JUCEApplicationBase::isStandaloneApp()) grabKeyboardFocus();
    for (int i = 0; i < live::numScenes; ++i)
        if (pads[(size_t) i].contains (e.getPosition()))
        {
            if (e.mods.isPopupMenu())
            {
                selected = i; repaint();
                juce::PopupMenu m; m.setLookAndFeel (&lnf);
                const bool used = proc.getScene (i).used;
                m.addItem (1, "Jetzigen Klang hier speichern"); m.addItem (2, "Umbenennen", used); m.addItem (3, "Leeren", used);
                m.addItem (6, u8 ("Amp aus der Karte w\xc3\xa4hlen \xe2\x80\xa6"), used); m.addItem (7, u8 ("Box aus der Karte w\xc3\xa4hlen \xe2\x80\xa6"), used);
                if (proc.numSongs() > 0) m.addItem (8, "Mit dieser Szene beginnt der Song", used, proc.getSong (proc.currentSong()).firstScene() == i);
                m.addItem (5, u8 ("Amp und Box dieser Szene in alle Szenen \xc3\xbc" "bernehmen"), used);
                m.addItem (4, u8 ("MIDI-Zuordnung l\xc3\xb6schen"), proc.bindings[(size_t) i].load() != 0);
                m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer<LiveView> (this), i] (int r)
                {
                    if (safe == nullptr) return;
                    if (r == 1) safe->proc.storeScene (i);
                    if (r == 2) safe->beginRename (i);
                    if (r == 3) safe->proc.clearScene (i);
                    if ((r == 6 || r == 7) && safe->onBrowse) safe->onBrowse (i, r == 6 ? KanalzugAudioProcessor::duo : KanalzugAudioProcessor::box);
                    if (r == 5) safe->proc.rigToAllScenes (i);
                    if (r == 8) safe->proc.setSongStart (i);
                    if (r == 4) safe->proc.bindings[(size_t) i].store (0);
                    safe->repaint();
                });
            }
            else if (e.getNumberOfClicks() == 1) press (i);
            return;
        }
    for (int i = 0; i < (int) cells.size(); ++i)
        if (cells[(size_t) i].contains (e.getPosition()))
        {
            const int action = live::numScenes + i;
            if (learning) proc.learnAction.store (action);
            else if (action == live::tunerToggle && onTuner) onTuner();
            else if (action == live::nextSong || action == live::previousSong) proc.stepSong (action == live::nextSong ? 1 : -1);
            else if (action == live::next || action == live::previous)
            {
                const int a = proc.getActiveScene(), dir = action == live::next ? 1 : -1;
                for (int k = 1; k <= live::numScenes; ++k)
                {
                    const int t = ((a < 0 ? (dir > 0 ? -1 : 0) : a) + dir * k + 2 * live::numScenes) % live::numScenes;
                    if (proc.getScene (t).used) { selected = t; proc.selectScene (t); break; }
                }
            }
            repaint();
        }
}

void LiveView::mouseDoubleClick (const juce::MouseEvent& e)
{
    for (int i = 0; i < live::numScenes; ++i)
        if (pads[(size_t) i].contains (e.getPosition()) && ! learning) beginRename (i);
}

bool LiveView::keyPressed (const juce::KeyPress& k)
{
    const auto c = k.getTextCharacter();
    if (c >= '1' && c <= '8') { if (proc.getScene (c - '1').used) press (c - '1'); return true; }
    if (k == juce::KeyPress::rightKey || k == juce::KeyPress::leftKey)
    {
        const int a = juce::jmax (0, proc.getActiveScene()), dir = k == juce::KeyPress::rightKey ? 1 : live::numScenes - 1;
        for (int t = 1; t <= live::numScenes; ++t)
            if (const int i = (a + dir * t) % live::numScenes; proc.getScene (i).used) { press (i); break; }
        return true;
    }
    // Umblätter-Pedale schicken Bild auf/ab oder die Pfeiltasten
    if (k == juce::KeyPress::pageDownKey || k == juce::KeyPress::downKey) { proc.stepSong (1); repaint(); return true; }
    if (k == juce::KeyPress::pageUpKey || k == juce::KeyPress::upKey) { proc.stepSong (-1); repaint(); return true; }
    if ((c == 't' || c == 'T') && onTuner) { onTuner(); return true; }
    return false;
}

void LiveView::beginRename (int i)
{
    if (! proc.getScene (i).used) return;
    selected = i; renaming = i;
    nameEditor = std::make_unique<juce::TextEditor>();
    nameEditor->setFont (lnf.labelFont (30.0f, 0.02f));
    nameEditor->setJustification (juce::Justification::centred);
    nameEditor->setInputRestrictions (18);
    nameEditor->setText (proc.getScene (i).name, false);
    nameEditor->onReturnKey = [this] { endRename (true); };
    nameEditor->onEscapeKey = [this] { endRename (false); };
    addAndMakeVisible (*nameEditor);
    nameEditor->setBounds (pads[(size_t) i].withSizeKeepingCentre (pads[(size_t) i].getWidth() - 30, 48).translated (0, -8));
    nameEditor->selectAll();
    if (isShowing()) nameEditor->grabKeyboardFocus();
    repaint();
}

void LiveView::endRename (bool keep)
{
    if (nameEditor == nullptr) return;
    if (keep && renaming >= 0) proc.renameScene (renaming, nameEditor->getText());
    renaming = -1;
    // erst nach dem Rückruf löschen, aus dem heraus dies aufgerufen sein kann
    juce::MessageManager::callAsync ([e = std::shared_ptr<juce::TextEditor> (nameEditor.release())] {});
    repaint();
}

void LiveView::timerCallback()
{
    const int a = proc.getActiveScene(), learn = proc.learnAction.load(), count = proc.midiCount.load();
    const bool mod = proc.isSceneModified();
    bool dirty = a != shownActive || mod != modified || learn != shownLearn;
    if (a != shownActive && a >= 0) selected = a;
    if (count != shownCount) { shownCount = count; shownMidi = proc.lastMidi.load(); flash = 10; dirty = true; }
    if (flash > 0) { --flash; dirty = true; }
    if (learning && ++blink % 8 == 0) dirty = true;
    shownActive = a; modified = mod; shownLearn = learn;
    bool any = false; for (int i = 0; i < live::numScenes; ++i) any |= proc.getScene (i).used;
    if (starterButton.isVisible() == any) { starterButton.setVisible (! any); dirty = true; }
    const bool used = proc.getScene (selected).used;
    renameButton.setEnabled (used); clearButton.setEnabled (used); ampButton.setEnabled (used);
    lessButton.setEnabled (used); moreButton.setEnabled (used);
    for (auto* b : { &levelButton, &lessButton, &moreButton })
        if (b->isVisible() != any) { b->setVisible (any); dirty = true; }

    if (proc.setlistVersion != shownSetlist) { shownSetlist = proc.setlistVersion; resized(); dirty = true; }
    if (setlist.isVisible()) setlist.refresh();
    songBack.setEnabled (proc.currentSong() > 0); songNext.setEnabled (proc.currentSong() + 1 < proc.numSongs());

    // Stand des Angleichens
    const bool running = proc.leveler.isRunning();
    if (const int s = running ? proc.leveler.currentScene() + 100 * proc.leveler.currentSong() : -200; s != shownLevelScene) { shownLevelScene = s; dirty = true; }
    if (proc.levelReport.version != shownReport)
    {
        shownReport = proc.levelReport.version; reportTime = 30 * 20;
        const auto& r = proc.levelReport;
        auto db1 = [] (double v) { return juce::String (std::abs (v), 1).replaceCharacter ('.', ',') + " dB"; };
        report = r.songs > 1 ? juce::String (r.songs) + " SONGS ANGEGLICHEN" : juce::String (r.scenes) + (r.scenes == 1 ? " SZENE" : " SZENEN") + " ANGEGLICHEN";
        if (r.lowered > 0.05)     report << u8 (" \xc2\xb7 ALLE \xe2\x80\x93") << db1 (r.lowered);
        if (r.tooQuiet >= 0)      report << u8 (" \xc2\xb7 ") << (r.songs > 1 ? "SONG " + juce::String (r.tooQuietSong + 1) + " " : juce::String()) << "SZENE " << (r.tooQuiet + 1) << " BLEIBT LEISER";
        else if (r.lowered < 0.05) report << u8 (" \xc2\xb7 BIS ") << db1 (r.biggest);
        if (r.scenes == 0) report = u8 ("KEIN TON GEMESSEN \xc2\xb7 AMP GELADEN?");
        dirty = true;
    }
    if (reportTime > 0 && (--reportTime == 0 || ! proc.canUndoLeveling())) { reportTime = 0; dirty = true; }
    levelButton.setButtonText (running ? u8 ("MISST \xe2\x80\xa6") : reportTime > 0 ? u8 ("R\xc3\x9c" "CKG\xc3\x84NGIG") : u8 ("LAUTST\xc3\x84RKE ANGLEICHEN"));
    levelButton.setEnabled (! running);
    if (dirty) repaint();
}

void LiveView::resized()
{
    auto a = getLocalBounds().reduced (14, 12);
    const bool songs = proc.numSongs() > 0, open = songs && (bool) proc.apvts.state.getProperty ("setlist", true);
    header = a.removeFromTop (songs ? 62 : 38);
    a.removeFromTop (10);
    {
        auto h = header;
        setlistButton.setButtonText (songs ? "SETLISTE" : "SETLISTE ANLEGEN");
        setlistButton.setToggleState (open, juce::dontSendNotification);
        setlistButton.setBounds (h.removeFromRight (songs ? 118 : 170).withSizeKeepingCentre (songs ? 118 : 170, 36));
        h.removeFromRight (10);
        songNext.setVisible (songs); songBack.setVisible (songs);
        if (songs) { songNext.setBounds (h.removeFromRight (56)); songBack.setBounds (h.removeFromLeft (56)); }
        header = h.reduced (songs ? 12 : 4, 0);
    }
    auto foot = a.removeFromBottom (92);
    a.removeFromBottom (12);
    setlist.setVisible (open);
    if (open) { setlist.setBounds (a.removeFromRight (336)); a.removeFromRight (12); setlist.refresh(); }
    constexpr int gap = 12;
    const int w = (a.getWidth() - 3 * gap) / 4, h = (a.getHeight() - gap) / 2;
    for (int i = 0; i < live::numScenes; ++i)
        pads[(size_t) i] = { a.getX() + (i % 4) * (w + gap), a.getY() + (i / 4) * (h + gap), w, h };

    auto row = foot.removeFromTop (34);
    for (auto* b : { &saveButton, &renameButton, &clearButton, &ampButton, &learnButton })
    {
        b->setBounds (row.removeFromLeft (100)); row.removeFromLeft (8);
    }
    row.removeFromLeft (10);
    starterButton.setBounds (row.withWidth (230));
    levelButton.setBounds (row.removeFromLeft (196)); row.removeFromLeft (10);
    lessButton.setBounds (row.removeFromLeft (34)); boostArea = row.removeFromLeft (92);
    moreButton.setBounds (row.removeFromLeft (34)); row.removeFromLeft (10);
    monitor = row;
    foot.removeFromTop (10);
    const int count = (int) cells.size(), cw = (foot.getWidth() - (count - 1) * gap) / count;
    for (int i = 0; i < count; ++i) cells[(size_t) i] = { foot.getX() + i * (cw + gap), foot.getY(), cw, foot.getHeight() };
}

void LiveView::paintPad (juce::Graphics& g, int i)
{
    const auto r = pads[(size_t) i].toFloat();
    const auto& s = proc.getScene (i);
    const bool active = proc.getActiveScene() == i, wait = learning && proc.learnAction.load() == i;
    const auto c = live::sceneColour (i);
    if (active)
    {
        g.setColour (c.withAlpha (0.20f)); g.fillRoundedRectangle (r.expanded (5.0f), 12.0f);
        g.setGradientFill (juce::ColourGradient (c.brighter (0.15f), 0, r.getY(), c.darker (0.25f), 0, r.getBottom(), false));
    }
    else if (s.used) g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a322b), 0, r.getY(), juce::Colour (0xff221c18), 0, r.getBottom(), false));
    else             g.setColour (juce::Colour (0xff171310));
    g.fillRoundedRectangle (r, 9.0f);
    g.setColour (wait ? gold.withAlpha (blink % 16 < 8 ? 1.0f : 0.3f) : (i == selected ? logo.withAlpha (0.75f) : c.withAlpha (s.used ? 0.55f : 0.15f)));
    g.drawRoundedRectangle (r.reduced (1.0f), 9.0f, wait || i == selected ? 2.5f : 1.5f);

    const auto text = active ? juce::Colour (0xff1b1410) : (s.used ? logo : logo.withAlpha (0.35f));
    auto in = r.reduced (14.0f, 10.0f);
    auto top = in.removeFromTop (30.0f);
    g.setColour (active ? text : c.withAlpha (s.used ? 1.0f : 0.4f));
    g.setFont (lnf.labelFont (28.0f, 0.0f));
    g.drawText (juce::String (i + 1), top, juce::Justification::centredLeft);
    g.setColour (text.withMultipliedAlpha (0.75f));
    g.setFont (lnf.labelFont (14.0f, 0.12f));
    const int b = proc.bindings[(size_t) i].load();
    juce::String tag = b != 0 ? live::Binding::text (b) : juce::String();
    if (s.used && s.boost != 0) tag = boostText (s.boost) + (tag.isEmpty() ? juce::String() : u8 (" \xc2\xb7 ") + tag);
    g.drawText (tag, top, juce::Justification::centredRight);

    auto bottom = in.removeFromBottom (42.0f);
    if (const auto amp = proc.sceneAmps (i); amp.isNotEmpty())
    {
        g.setColour (active ? text : gold.withAlpha (0.9f));
        g.setFont (lnf.labelFont (18.0f, 0.03f));
        g.drawText (amp, in.removeFromBottom (24.0f), juce::Justification::centred, true);
    }
    if (renaming != i)
    {
        g.setColour (text);
        g.setFont (lnf.labelFont (s.used ? 40.0f : 20.0f, 0.03f));
        g.drawFittedText (wait ? "JETZT TRETEN" : (s.used ? upper (s.name) : juce::String ("LEER")), in.toNearestInt(), juce::Justification::centred, 1, 0.5f);
    }
    g.setColour (text.withMultipliedAlpha (0.9f));
    g.setFont (lnf.labelFontRegular (15.5f));
    const auto line = s.used ? proc.sceneModules (i).joinIntoString (u8 (" \xc2\xb7 ")) : u8 ("Antippen: jetzigen Klang hier ablegen");
    g.drawFittedText (line, bottom.toNearestInt(), juce::Justification::centredBottom, 2, 0.85f);
    if (active && modified)
    {
        g.setColour (juce::Colour (0xff1b1410)); g.setFont (lnf.labelFont (12.0f, 0.12f));
        g.drawText (u8 ("GE\xc3\x84NDERT"), top.translated (34.0f, 2.0f), juce::Justification::centredLeft);
    }
}

void LiveView::paintOverChildren (juce::Graphics& g)
{
    if (! songNext.isVisible() || songCard.isVisible()) return;
    for (auto* b : { &songBack, &songNext })
    {
        const auto c = b->getBounds().toFloat().getCentre().translated (0.0f, -2.0f);
        const float d = b == &songNext ? 1.0f : -1.0f;
        juce::Path p; p.addTriangle (c.x - 7.0f * d, c.y - 11.0f, c.x - 7.0f * d, c.y + 11.0f, c.x + 9.0f * d, c.y);
        g.setColour (logo.withAlpha (b->isEnabled() ? 0.9f : 0.2f)); g.fillPath (p);
    }
}

void LiveView::paintHeader (juce::Graphics& g)
{
    const auto h = header.toFloat();
    if (proc.numSongs() == 0)
    {
        g.setColour (logo.withAlpha (0.5f)); g.setFont (lnf.labelFontRegular (15.0f));
        g.drawText (u8 ("Für den ganzen Abend: Jeder Song bekommt seine eigenen acht Szenen, der nächste kommt per Fußschalter"), h, juce::Justification::centredLeft, true);
        return;
    }
    const int i = proc.currentSong();
    const auto& s = proc.songInfo (i);
    auto left = h;
    // rechts klein der nächste Song
    if (i + 1 < proc.numSongs())
    {
        auto r = left.removeFromRight (juce::jmin (260.0f, h.getWidth() * 0.27f));
        g.setColour (logo.withAlpha (0.5f)); g.setFont (lnf.labelFont (12.0f, 0.14f));
        g.drawText ("DANACH", r.removeFromTop (26.0f).withTrimmedTop (6.0f), juce::Justification::centredRight);
        g.setColour (logo.withAlpha (0.85f)); g.setFont (lnf.labelFontRegular (20.0f));
        g.drawText (proc.songInfo (i + 1).name, r.withTrimmedBottom (6.0f), juce::Justification::centredRight, true);
        left.removeFromRight (16.0f);
    }
    auto num = left.removeFromLeft (76.0f);
    g.setColour (gold); g.setFont (lnf.labelFont (42.0f, 0.0f));
    g.drawText (juce::String (i + 1), num.withTrimmedRight (10.0f), juce::Justification::centredLeft);
    const float used = (float) juce::GlyphArrangement::getStringWidthInt (lnf.labelFont (42.0f, 0.0f), juce::String (i + 1));
    g.setColour (gold.withAlpha (0.55f)); g.setFont (lnf.labelFont (15.0f, 0.0f));
    g.drawText ("/ " + juce::String (proc.numSongs()), juce::Rectangle<float> (num.getX() + used + 6.0f, num.getY() + 26.0f, 40.0f, 20.0f), juce::Justification::centredLeft);
    auto title = s.note.isNotEmpty() ? left.removeFromTop (40.0f) : left;
    g.setColour (logo); g.setFont (lnf.labelFont (34.0f, 0.02f));
    g.drawFittedText (upper (s.name), title.toNearestInt(), juce::Justification::centredLeft, 1, 0.6f);
    if (s.note.isNotEmpty())
    {
        g.setColour (juce::Colour (0xffe9a04a)); g.setFont (lnf.labelFontRegular (17.0f));
        g.drawText (s.note, left, juce::Justification::centredLeft, true);
    }
}

void LiveView::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff0f0c0a));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
    paintHeader (g);
    for (int i = 0; i < live::numScenes; ++i) paintPad (g, i);

    static const char* const names[] = { "N\xc3\x84" "CHSTE SZENE", "VORIGE SZENE", "STIMMGER\xc3\x84T", "WAH-PEDAL", "N\xc3\x84" "CHSTER SONG", "VORIGER SONG" };
    for (int i = 0; i < (int) cells.size(); ++i)
    {
        const auto r = cells[(size_t) i].toFloat();
        const int action = live::numScenes + i;
        const bool wait = learning && proc.learnAction.load() == action;
        g.setColour (juce::Colour (0xff2a231e)); g.fillRoundedRectangle (r, 7.0f);
        g.setColour (wait ? gold.withAlpha (blink % 16 < 8 ? 1.0f : 0.3f) : gold.withAlpha (0.35f)); g.drawRoundedRectangle (r.reduced (0.7f), 7.0f, wait ? 2.5f : 1.2f);
        g.setColour (logo.withAlpha (0.9f)); g.setFont (lnf.labelFont (15.0f, 0.12f));
        g.drawText (wait ? (action == live::wahPedal ? u8 ("PEDAL BEWEGEN") : juce::String ("JETZT TRETEN")) : u8 (names[i]), r.reduced (14.0f, 0), juce::Justification::centredLeft);
        g.setColour (gold.withAlpha (0.8f)); g.setFont (lnf.labelFont (13.0f, 0.1f));
        g.drawText (live::Binding::text (proc.bindings[(size_t) action].load()), r.reduced (14.0f, 0), juce::Justification::centredRight);
    }
    if (moreButton.isVisible())
    {
        const auto& s = proc.getScene (selected);
        auto r = boostArea.toFloat();
        g.setColour (logo.withAlpha (0.55f)); g.setFont (lnf.labelFont (10.5f, 0.12f));
        g.drawText ("ZUSCHLAG", r.removeFromTop (14.0f), juce::Justification::centred);
        g.setColour (s.boost != 0 ? gold : logo.withAlpha (0.8f)); g.setFont (lnf.labelFont (16.0f, 0.05f));
        g.drawText (s.used ? boostText (s.boost) : juce::String(), r, juce::Justification::centred);
    }
    // MIDI-Anzeige
    const auto m = monitor.toFloat();
    VintageLookAndFeel::drawJewel (g, juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ m.getRight() - 12.0f, m.getCentreY() }), lampGreen, flash > 0);
    g.setColour (logo.withAlpha (0.55f)); g.setFont (lnf.labelFont (12.0f, 0.1f));
    const int ls = proc.leveler.isRunning() ? proc.leveler.currentScene() : -1, lo = proc.leveler.currentSong();
    const auto t = ls >= 0 ? (lo >= 0 ? "SONG " + juce::String (lo + 1) + " " : juce::String()) + "SZENE " + juce::String (ls + 1) + (proc.leveler.usedOwnPlaying() ? " MIT DEINEM SPIEL" : " MIT TESTGITARRE")
                 : reportTime > 0 ? report
                 : learning ? u8 ("FELD ANTIPPEN, DANN FUSSSCHALTER TRETEN")
                 : shownCount > 0 ? "MIDI " + live::Binding::text (shownMidi) : juce::String ("NOCH KEIN MIDI EMPFANGEN");
    g.drawText (t, m.withTrimmedRight (30.0f), juce::Justification::centredRight);
}
