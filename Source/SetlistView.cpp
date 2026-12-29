#include "SetlistView.h"

using namespace vintage;

namespace
{
juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
const juce::Colour playing (0xffe9a04a);
}

namespace live
{
SongCard::SongCard (VintageLookAndFeel& l) : lnf (l)
{
    for (auto* t : { &name, &note })
    {
        t->setFont (lnf.labelFontRegular (18.0f));
        t->setIndents (10, 7);
        t->setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff120e0b));
        t->setColour (juce::TextEditor::textColourId, cream);
        t->setColour (juce::TextEditor::outlineColourId, juce::Colours::black);
        t->setColour (juce::TextEditor::focusedOutlineColourId, gold);
        t->setColour (juce::CaretComponent::caretColourId, gold);
        t->onReturnKey = [this] { close (true); };
        t->onEscapeKey = [this] { close (false); };
        addAndMakeVisible (*t);
    }
    name.setInputRestrictions (60); note.setInputRestrictions (120);
    name.setTextToShowWhenEmpty ("Songtitel", cream.withAlpha (0.4f));
    note.setTextToShowWhenEmpty (u8 ("Notiz, zum Beispiel: Kapo 2 · Drop D · Einsatz nach 4"), cream.withAlpha (0.4f));
    setAlwaysOnTop (true);
    setVisible (false);
}

void SongCard::open (juce::Rectangle<int> where, const juce::String& t, const juce::String& n, const juce::String& o, std::function<void (juce::String, juce::String)> f)
{
    if (isVisible()) close (true);
    title = t; done = std::move (f);
    name.setText (n, juce::dontSendNotification); note.setText (o, juce::dontSendNotification);
    if (auto* p = getParentComponent()) setBounds (p->getLocalBounds());
    card = juce::Rectangle<int> (430, 146).withCentre (where.getCentre()).constrainedWithin (getLocalBounds().reduced (10));
    auto r = card.reduced (16, 14);
    r.removeFromTop (26);
    name.setBounds (r.removeFromTop (38)); r.removeFromTop (12);
    note.setBounds (r.removeFromTop (38));
    setVisible (true); toFront (false);
    if (isShowing()) name.grabKeyboardFocus();
    name.selectAll();
    repaint();
}

void SongCard::close (bool keep)
{
    if (! isVisible()) return;
    setVisible (false);
    if (keep && done) done (name.getText(), note.getText());
    done = nullptr;
}

void SongCard::mouseDown (const juce::MouseEvent& e) { if (! card.contains (e.getPosition())) close (true); }

void SongCard::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.35f));
    const auto r = card.toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r.translated (0.0f, 4.0f).expanded (3.0f), 10.0f);
    g.setColour (juce::Colour (0xff2a221c)); g.fillRoundedRectangle (r, 8.0f);
    g.setColour (gold); g.drawRoundedRectangle (r.reduced (0.75f), 8.0f, 1.5f);
    g.setFont (lnf.labelFont (14.0f, 0.14f));
    g.drawText (title, card.reduced (18, 12).withHeight (20), juce::Justification::centredLeft, true);
}

//==============================================================================
SetlistView::SetlistView (KanalzugAudioProcessor& p, VintageLookAndFeel& l, SongCard& c) : proc (p), lnf (l), card (c)
{
    auto setup = [this] (juce::TextButton& b, const juce::String& text, const juce::String& tip, std::function<void()> f)
    {
        b.setButtonText (text); b.setTooltip (tip); b.getProperties().set ("noLamp", true);
        b.setColour (juce::TextButton::buttonOnColourId, gold);
        b.setWantsKeyboardFocus (false);
        b.onClick = std::move (f);
        addAndMakeVisible (b);
    };
    setup (addButton, "+ SONG", u8 ("Neuer Song: leer, als Kopie oder aus einem deiner Kanalzug-Presets"), [this] { addMenu(); });
    setup (levelButton, "GLEICH LAUT", u8 ("Alle Songs mit allen Szenen gleich laut machen. Spiel vorher ein paar Takte, dann wird mit deinem eigenen Spiel gemessen. Zuschläge fürs Solo bleiben"), [this]
           { if (! proc.leveler.isRunning()) proc.levelScenes (true); changed(); });
    setup (moreButton, u8 ("…"), "Song umbenennen, kopieren, entfernen", [this] { songMenu (proc.currentSong()); });
    viewport.setViewedComponent (&rows, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (9);
    viewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, gold.withAlpha (0.6f));
    addAndMakeVisible (viewport);
}

void SetlistView::changed() { refresh(); rows.repaint(); if (onChange) onChange(); }

void SetlistView::refresh()
{
    int ready = 0;
    for (int d : { -1, 1 }) if (proc.isSongReady (proc.currentSong() + d)) ready += d + 2;
    if (ready != seenReady) { seenReady = ready; rows.repaint(); }
    if (proc.setlistVersion != seenVersion)
    {
        seenVersion = proc.setlistVersion;
        const int need = proc.numSongs() * rowHeight;
        rows.setSize (juce::jmax (10, viewport.getWidth() - (need > viewport.getHeight() ? viewport.getScrollBarThickness() + 2 : 0)), juce::jmax (viewport.getHeight(), need));
        showCurrent();
        repaint(); rows.repaint();
    }
    const bool busy = proc.leveler.isRunning();
    addButton.setEnabled (! busy); levelButton.setEnabled (! busy); moreButton.setEnabled (! busy);
    levelButton.setButtonText (busy && proc.leveler.currentSong() >= 0 ? "MISST " + juce::String (juce::roundToInt (100.0f * proc.leveler.progress())) + " %" : juce::String ("GLEICH LAUT"));
}

void SetlistView::showCurrent()
{
    const int y = proc.currentSong() * rowHeight, h = viewport.getMaximumVisibleHeight();
    auto pos = viewport.getViewPosition();
    // den nächsten Song möglichst mit zeigen
    if (y < pos.y) pos.y = y;
    else if (y + 2 * rowHeight > pos.y + h) pos.y = juce::jmin (y, y + 2 * rowHeight - h);
    viewport.setViewPosition (pos);
}

void SetlistView::resized()
{
    auto r = getLocalBounds().reduced (12, 10);
    r.removeFromTop (28);
    auto foot = r.removeFromBottom (34);
    moreButton.setBounds (foot.removeFromRight (42)); foot.removeFromRight (8);
    addButton.setBounds (foot.removeFromLeft ((foot.getWidth() - 8) * 45 / 100)); foot.removeFromLeft (8);
    levelButton.setBounds (foot);
    r.removeFromBottom (10);
    viewport.setBounds (r);
    seenVersion = -1;
    refresh();
}

void SetlistView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff1d1814)); g.fillRoundedRectangle (r, 9.0f);
    g.setColour (gold.withAlpha (0.45f)); g.drawRoundedRectangle (r.reduced (0.7f), 9.0f, 1.3f);
    const auto head = getLocalBounds().reduced (16, 10).withHeight (22);
    g.setColour (gold); g.setFont (lnf.labelFont (16.0f, 0.16f));
    g.drawText ("SETLISTE", head, juce::Justification::centredLeft);
    g.setColour (logo.withAlpha (0.55f)); g.setFont (lnf.labelFont (12.5f, 0.1f));
    g.drawText (juce::String (proc.numSongs()) + (proc.numSongs() == 1 ? " SONG" : " SONGS"), head, juce::Justification::centredRight);
    g.setColour (juce::Colour (0xff100c0a)); g.fillRoundedRectangle (viewport.getBounds().toFloat().expanded (2.0f), 5.0f);
}

//==============================================================================
void SetlistView::Rows::paint (juce::Graphics& g)
{
    auto& proc = owner.proc; auto& lnf = owner.lnf;
    const int now = proc.currentSong(), w = getWidth();
    auto row = [&] (int i, int y, bool lifted)
    {
        const auto& s = proc.songInfo (i);
        const juce::Rectangle<float> r (2.0f, (float) y + 2.0f, (float) w - 4.0f, (float) rowHeight - 4.0f);
        const bool on = i == now;
        if (on)          { g.setGradientFill (juce::ColourGradient (playing.brighter (0.1f), 0, r.getY(), playing.darker (0.25f), 0, r.getBottom(), false)); g.fillRoundedRectangle (r, 6.0f); }
        else if (lifted) { g.setColour (juce::Colour (0xff4a3d31)); g.fillRoundedRectangle (r, 6.0f); g.setColour (gold); g.drawRoundedRectangle (r.reduced (0.7f), 6.0f, 1.4f); }
        else             { g.setColour (juce::Colour (0xff2a231e).withMultipliedAlpha (i % 2 == 0 ? 1.0f : 0.75f)); g.fillRoundedRectangle (r, 6.0f); }
        const auto text = on ? juce::Colour (0xff1b1410) : logo;
        auto in = r.reduced (10.0f, 4.0f);
        g.setColour (on ? text : gold); g.setFont (lnf.labelFont (19.0f, 0.0f));
        g.drawText (juce::String (i + 1), in.removeFromLeft (28.0f), juce::Justification::centredLeft);
        // belegte Szenen als Punkte
        auto dots = in.removeFromRight (42.0f);
        for (int k = 0; k < numScenes; ++k)
        {
            const auto d = juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ dots.getX() + 12.0f + (float) (k % 4) * 9.0f, dots.getCentreY() + (k < 4 ? -5.0f : 5.0f) });
            const bool used = on ? proc.getScene (k).used : s.scenes[(size_t) k].used;
            g.setColour (on ? text.withAlpha (used ? 0.85f : 0.2f) : sceneColour (k).withAlpha (used ? 0.95f : 0.15f)); g.fillEllipse (d);
        }
        const bool next = i == now + 1;
        auto title = s.note.isNotEmpty() || next ? in.removeFromTop (24.0f) : in;
        g.setColour (text); g.setFont (lnf.labelFontRegular (18.0f));
        g.drawText (s.name, title, juce::Justification::centredLeft, true);
        if (s.note.isEmpty() && ! next) return;
        g.setFont (lnf.labelFontRegular (13.0f));
        g.setColour (text.withMultipliedAlpha (0.65f));
        juce::String sub = s.note;
        if (next) sub = juce::String (proc.isSongReady (i) ? "danach, bereit" : u8 ("danach, lädt …")) + (s.note.isNotEmpty() ? u8 (" · ") + s.note : juce::String());
        g.drawText (sub, in, juce::Justification::centredLeft, true);
    };
    // Beim Ziehen rücken die anderen Songs schon an ihren neuen Platz
    int y = 0;
    for (int i = 0, place = 0; i < proc.numSongs(); ++i)
    {
        if (i == dragged) continue;
        if (dragged >= 0 && place == target) { y += rowHeight; ++place; }
        row (i, y, false);
        y += rowHeight; ++place;
    }
    if (dragged >= 0) row (dragged, juce::jlimit (0, juce::jmax (0, (proc.numSongs() - 1) * rowHeight), dragY - grab), true);
}

void SetlistView::Rows::mouseDown (const juce::MouseEvent& e)
{
    const int i = rowAt (e.y);
    if (i >= owner.proc.numSongs()) return;
    if (e.mods.isPopupMenu()) { owner.songMenu (i); return; }
    grab = e.y - i * rowHeight;
}

void SetlistView::Rows::mouseDrag (const juce::MouseEvent& e)
{
    const int i = rowAt (e.getMouseDownY()), n = owner.proc.numSongs();
    if (e.mods.isPopupMenu() || i >= n || n < 2 || owner.proc.leveler.isRunning()) return;
    if (dragged < 0 && std::abs (e.getDistanceFromDragStartY()) < 8) return;
    dragged = i; dragY = e.y;
    target = juce::jlimit (0, n - 1, (dragY - grab + rowHeight / 2) / rowHeight);
    // am Rand weiterrollen
    const auto v = owner.viewport.getViewArea();
    if (e.y < v.getY() + 20) owner.viewport.setViewPosition (0, juce::jmax (0, v.getY() - 8));
    if (e.y > v.getBottom() - 20) owner.viewport.setViewPosition (0, v.getY() + 8);
    beginDragAutoRepeat (30);
    repaint();
}

void SetlistView::Rows::mouseUp (const juce::MouseEvent& e)
{
    if (dragged >= 0)
    {
        const int from = dragged, to = target;
        dragged = target = -1;
        owner.proc.moveSong (from, to);
        owner.changed();
        return;
    }
    const int i = rowAt (e.y);
    if (e.mods.isPopupMenu() || i >= owner.proc.numSongs() || e.getNumberOfClicks() > 1) return;
    owner.proc.selectSong (i);
    owner.changed();
}

void SetlistView::Rows::mouseDoubleClick (const juce::MouseEvent& e) { if (const int i = rowAt (e.y); i < owner.proc.numSongs()) owner.editSong (i); }

//==============================================================================
void SetlistView::editSong (int i)
{
    if (! juce::isPositiveAndBelow (i, proc.numSongs())) return;
    const auto& s = proc.songInfo (i);
    const auto at = getBounds();
    card.open (at.withHeight (200).withY (at.getY() + juce::jlimit (0, at.getHeight() - 200, 40 + i * rowHeight - viewport.getViewPositionY())), "SONG " + juce::String (i + 1), s.name, s.note,
               [this, i] (juce::String n, juce::String o) { proc.setSongText (i, n, o); changed(); });
}

void SetlistView::addPreset (const juce::File& f)
{
    int last = -1;
    for (auto& s : KanalzugAudioProcessor::songsFromPreset (f)) last = proc.addSong (std::move (s));
    if (last >= 0) proc.selectSong (last);
    changed();
}

void SetlistView::addMenu()
{
    juce::PopupMenu m, p; m.setLookAndFeel (&lnf); p.setLookAndFeel (&lnf);
    auto files = kb::PresetBar::rootFolder().getChildFile (kb::PresetBar::deviceFromPluginName (proc.getName())).findChildFiles (juce::File::findFiles, false, "*.kbpreset");
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileNameWithoutExtension().compareNatural (b.getFileNameWithoutExtension()) < 0; });
    for (int i = 0; i < files.size(); ++i) p.addItem (100 + i, files[i].getFileNameWithoutExtension());
    m.addItem (1, "Leerer Song");
    m.addItem (2, u8 ("Kopie vom laufenden Song"));
    m.addSubMenu ("Aus einem Preset", p, ! files.isEmpty());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (addButton), [safe = juce::Component::SafePointer<SetlistView> (this), files] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& proc = safe->proc;
        if (r == 1)
        {
            const int i = proc.addSong ({}, proc.currentSong() + 1);
            if (i >= 0) { proc.selectSong (i); safe->changed(); safe->editSong (i); }
        }
        if (r == 2) { proc.copySong (proc.currentSong()); proc.selectSong (proc.currentSong() + 1); safe->changed(); safe->editSong (proc.currentSong()); }
        if (r >= 100) safe->addPreset (files[r - 100]);
    });
}

void SetlistView::songMenu (int i)
{
    if (! juce::isPositiveAndBelow (i, proc.numSongs())) return;
    juce::PopupMenu m; m.setLookAndFeel (&lnf);
    m.addSectionHeader (proc.songInfo (i).name);
    m.addItem (1, u8 ("Name und Notiz …"));
    m.addItem (2, "Kopieren");
    m.addItem (3, "Nach oben", i > 0); m.addItem (4, "Nach unten", i < proc.numSongs() - 1);
    m.addSeparator();
    m.addItem (5, "Aus der Setliste nehmen", proc.numSongs() > 1);
    m.addItem (6, u8 ("Setliste auflösen (Szenen bleiben)"));
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer<SetlistView> (this), i] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& proc = safe->proc;
        if (r == 1) { safe->editSong (i); return; }
        if (r == 2) proc.copySong (i);
        if (r == 3) proc.moveSong (i, i - 1);
        if (r == 4) proc.moveSong (i, i + 1);
        if (r == 5) proc.removeSong (i);
        if (r == 6) proc.endSetlist();
        safe->changed();
    });
}
} // namespace live
