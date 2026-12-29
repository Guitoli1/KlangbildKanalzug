#include "Collection.h"

using namespace vintage;

namespace kb
{
namespace
{
juce::String u (const char* s) { return juce::String::fromUTF8 (s); }
const juce::Colour chosen { 0xffff9a5c }, hovered { 0xff8fc7e8 };

void panel (juce::Graphics& g, juce::Rectangle<float> b)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d1814), 0, b.getY(), juce::Colour (0xff100d0b), 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (b.reduced (1.0f), 6.0f, 2.0f);
}
}

Collection::Collection (VintageLookAndFeel& l) : lnf (l)
{
    setOpaque (true);
    setLookAndFeel (&lnf);
    setupButton (favBtn, "STERNE", [this] { RatingFilter::choose (lnf, favBtn, filter, [this] (RatingFilter f) { setFilter (f); }); });
    favBtn.setTooltip (u ("Nur zeigen, was du mit Sternen oder einer Notiz versehen hast"));
    setupButton (folderBtn, "ORDNER", [this] { chooseFolder(); });
    folderBtn.setTooltip (u ("Ordner mit deiner Sammlung wählen, Unterordner werden mitgelesen"));
    setupButton (fileBtn, "DATEI", [this] { chooseFile(); });
    fileBtn.setTooltip (u ("Eine einzelne Datei von irgendwo laden"));
    setupButton (prevBtn, "VORIGE", [this] { step (-1); });
    setupButton (nextBtn, u ("NÄCHSTE"), [this] { step (1); });
    setupButton (cancelBtn, "ABBRECHEN", [this] { close (false); });
    cancelBtn.setTooltip (u ("Zurück zu dem, was vorher geladen war"));
    setupButton (okBtn, u ("ÜBERNEHMEN"), [this] { close (true); });

    search.setTextToShowWhenEmpty (u ("Suchen …"), cream.withAlpha (0.45f));
    search.setFont (lnf.labelFontRegular (16.0f));
    search.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff1d1814));
    search.setColour (juce::TextEditor::textColourId, cream);
    search.setColour (juce::TextEditor::outlineColourId, juce::Colours::black);
    search.setColour (juce::TextEditor::focusedOutlineColourId, gold);
    search.setColour (juce::CaretComponent::caretColourId, gold);
    search.setIndents (8, 6);
    search.onTextChange = [this] { updateRows(); };
    search.onEscapeKey = [this] { search.clear(); updateRows(); };
    addAndMakeVisible (search);

    sortBox.onChange = [this] { updateRows(); list.scrollToEnsureRowIsOnscreen (0); };
    addAndMakeVisible (sortBox);
    targetBox.setTooltip ("Welcher Zielklang gesucht wird");
    targetBox.onChange = [this]
    {
        if (source == nullptr) return;
        source->setTarget (targetBox.getSelectedId() - 1);
        seenVersion = -1;
        refresh();
        list.scrollToEnsureRowIsOnscreen (0);
    };
    addChildComponent (targetBox);

    list.setRowHeight (40);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15110e));
    list.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, gold.withAlpha (0.7f));
    list.addMouseListener (this, true);
    addAndMakeVisible (list);
    addAndMakeVisible (map);
    addAndMakeVisible (curveView);
    addChildComponent (popup);
}

Collection::~Collection()
{
    stopTimer();
    list.removeMouseListener (this);
    setLookAndFeel (nullptr);
}

void Collection::setupButton (juce::TextButton& b, const juce::String& text, std::function<void()> f)
{
    b.setButtonText (text);
    b.getProperties().set ("noLamp", true);
    b.setColour (juce::TextButton::buttonOnColourId, gold);
    b.onClick = std::move (f);
    addAndMakeVisible (b);
}

void Collection::show (CollectionSource& s, const juce::String& t, const juce::File& now)
{
    source = &s; title = t; original = current = now; message = {};
    hover = -1; seenVersion = -1;
    s.open();
    search.setText ({}, juce::dontSendNotification);
    favBtn.setToggleState (false, juce::dontSendNotification);
    sortBox.clear (juce::dontSendNotification);
    sortBox.addItemList (s.sortNames(), 1);
    sortBox.addItem ("Beste zuerst", sortBox.getNumItems() + 1);
    s.ratings().reload();
    sortBox.setSelectedId (s.defaultSort() + 1, juce::dontSendNotification);
    targetBox.clear (juce::dontSendNotification);
    targetBox.addItemList (s.targetNames(), 1);
    targetBox.setSelectedId (s.getTarget() + 1, juce::dontSendNotification);
    s.sortChosen (s.defaultSort());
    targetBox.setVisible (targetBox.getNumItems() > 0 && s.targetVisible());
    resized();
    setVisible (true);
    toFront (false);
    refresh();
    if (const int r = rowOf (current); r >= 0) list.scrollToEnsureRowIsOnscreen (r);
    startTimerHz (15);
}

void Collection::close (bool accept, bool restore)
{
    if (source == nullptr) return;
    if (! accept && restore && current != original && onLoad) onLoad (original);
    source = nullptr;
    stopTimer();
    setVisible (false);
    if (onClose) onClose (accept);
}

void Collection::setSort (int mode) { sortBox.setSelectedId (mode + 1, juce::sendNotificationSync); }

//==============================================================================
void Collection::refresh()
{
    if (source == nullptr) return;
    if (const int v = source->version(); v != seenVersion)
    {
        seenVersion = v;
        all = source->items();
        updateRows();
    }
    if (const auto s = source->state ((int) rows.size()); s != stateText) { stateText = s; repaint(); }
}

int Collection::rowOf (const juce::File& f) const
{
    if (f != juce::File())
        for (size_t i = 0; i < rows.size(); ++i) if (rows[i].file == f) return (int) i;
    return -1;
}

void Collection::updateRows()
{
    if (source == nullptr) return;
    const auto words = juce::StringArray::fromTokens (search.getText().trim(), true);
    rows.clear();
    for (auto& e : all)
    {
        const auto& rating = source->ratings().get (e.file);
        if (! filter.passes (rating)) continue;
        const auto hay = e.name + " " + e.kind + " " + e.info + " " + rating.note;
        bool ok = true;
        for (auto& w : words) ok = ok && hay.containsIgnoreCase (w.unquoted());
        if (ok) rows.push_back (e);
    }
    std::sort (rows.begin(), rows.end(), [] (const CollectionItem& a, const CollectionItem& b)
               { const int c = a.name.compareNatural (b.name); return c != 0 ? c < 0 : a.file.getFullPathName() < b.file.getFullPathName(); });
    const int mode = sortBox.getSelectedId() - 1;
    const bool stars = mode == sortByStars();
    source->sortChosen (stars ? 0 : mode);
    if (stars) std::stable_sort (rows.begin(), rows.end(), [this] (const CollectionItem& a, const CollectionItem& b) { return source->ratings().stars (a.file) > source->ratings().stars (b.file); });
    if (const bool v = targetBox.getNumItems() > 0 && source->targetVisible(); v != targetBox.isVisible()) { targetBox.setVisible (v); resized(); }
    if (mode > 0 && ! stars)
    {
        source->prepareSort (rows, mode, current);
        std::stable_sort (rows.begin(), rows.end(), [] (const CollectionItem& a, const CollectionItem& b)
                          { return (a.measured ? a.key : 1.0e9f) < (b.measured ? b.key : 1.0e9f); });
    }
    hover = -1;
    stateText = source->state ((int) rows.size());
    list.updateContent();
    list.repaint();
    map.fit();
    curveView.repaint();
    repaint();
}

void Collection::pick (const juce::File& f)
{
    if (source == nullptr || ! onLoad) return;
    message = onLoad (f) ? juce::String() : "Nicht lesbar: " + f.getFileName();
    if (message.isEmpty()) current = f;
    list.repaint(); map.repaint(); curveView.repaint(); repaint();
}
void Collection::pickRow (int r) { if (juce::isPositiveAndBelow (r, (int) rows.size())) pick (rows[(size_t) r].file); }

void Collection::step (int delta)
{
    if (rows.empty()) return;
    const int cur = rowOf (current);
    const int next = cur < 0 ? (delta > 0 ? 0 : (int) rows.size() - 1) : juce::jlimit (0, (int) rows.size() - 1, cur + delta);
    pickRow (next);
    list.scrollToEnsureRowIsOnscreen (next);
}

void Collection::setHover (int r)
{
    if (r == hover) return;
    hover = r;
    map.repaint(); curveView.repaint();
}

void Collection::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size()) || source == nullptr) return;
    if (e.mods.isPopupMenu()) { rowMenu (row); return; }
    if (e.x < 30)
    {
        rate (row);
        return;
    }
    pickRow (row);
}

void Collection::rowMenu (int row)
{
    juce::PopupMenu m; m.setLookAndFeel (&lnf);
    m.addItem (1, u ("Sterne und Notiz …"));
    m.addItem (2, "Im Finder zeigen");
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer<Collection> (this), f = rows[(size_t) row].file] (int r)
    {
        if (safe == nullptr || safe->source == nullptr) return;
        if (r == 1) if (const int now = safe->rowOf (f); now >= 0) safe->rate (now);
        if (r == 2) f.revealToUser();
    });
}

void Collection::rate (int row)
{
    const auto f = rows[(size_t) row].file;
    const auto at = list.getRowPosition (row, true).translated (list.getX(), list.getY());
    popup.open (source->ratings(), f, rows[(size_t) row].name, { at.getX() + 34, at.getY() - 20 }, [this] { if (source == nullptr) return; if (filter.isOn() || sortBox.getSelectedId() - 1 == sortByStars()) updateRows(); else { list.repaint(); map.repaint(); } });
}

void Collection::setFilter (RatingFilter f)
{
    filter = f;
    favBtn.setButtonText (f.text());
    favBtn.setToggleState (f.isOn(), juce::dontSendNotification);
    updateRows();
}

void Collection::chooseFolder()
{
    auto start = source->getRoot();
    if (! start.isDirectory()) start = current != juce::File() ? current.getParentDirectory() : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    chooser = std::make_unique<juce::FileChooser> (u ("Ordner mit deiner Sammlung wählen"), start);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [safe = juce::Component::SafePointer<Collection> (this)] (const juce::FileChooser& fc)
                          { if (safe != nullptr && safe->source != nullptr && fc.getResult().isDirectory()) { safe->source->setRoot (fc.getResult()); safe->refresh(); } });
}

void Collection::chooseFile()
{
    const auto start = current != juce::File() ? current.getParentDirectory() : source->getRoot().isDirectory() ? source->getRoot()
                                                                              : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    chooser = std::make_unique<juce::FileChooser> (u ("Datei laden"), start, source->filePattern());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<Collection> (this)] (const juce::FileChooser& fc)
                          { if (safe != nullptr && fc.getResult().existsAsFile()) safe->pick (fc.getResult()); });
}

// Zeile unter der Maus auf Karte und Kurve zeigen
void Collection::mouseMove (const juce::MouseEvent& e)
{
    if (e.eventComponent == this || ! list.isParentOf (e.eventComponent)) return;
    const auto p = e.getEventRelativeTo (&list).getPosition();
    const int r = list.getRowContainingPosition (p.x, p.y);
    setHover (juce::isPositiveAndBelow (r, (int) rows.size()) ? r : -1);
}
void Collection::mouseExit (const juce::MouseEvent& e) { if (e.eventComponent != this) setHover (-1); }

//==============================================================================
void Collection::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size()) || source == nullptr) return;
    const auto& e = rows[(size_t) row];
    const bool on = e.file == current;
    if (on) { g.setColour (chosen.withAlpha (0.22f)); g.fillRect (0, 0, w, h); }
    g.setColour (cream.withAlpha (0.08f));
    g.drawHorizontalLine (h - 1, 0.0f, (float) w);

    const auto& rating = source->ratings().get (e.file);
    paintRating (g, lnf, { 16.0f, (float) h * 0.5f }, rating);

    const juce::Rectangle<float> mini ((float) w - 80.0f, 5.0f, 72.0f, (float) h - 11.0f);
    if (e.measured)
    {
        juce::Path p; bool first = true;
        for (int i = 0; i < irtools::numPoints; i += 2)
        {
            const double f = irtools::pointFreq (i);
            if (f < 60 || f > 12000) continue;
            const float x = mini.getX() + mini.getWidth() * (float) (std::log (f / 60.0) / std::log (200.0));
            const float y = mini.getY() + mini.getHeight() * (14.0f - juce::jlimit (-26.0f, 14.0f, e.curve[(size_t) i])) / 40.0f;
            if (std::exchange (first, false)) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (on ? chosen : cream.withAlpha (0.75f));
        g.strokePath (p, juce::PathStrokeType (1.4f));
    }

    const int tx = 32, tw = w - 80 - tx - 8;
    g.setColour (cream);
    g.setFont (lnf.labelFontRegular (15.0f));
    g.drawText (e.name, tx, 2, tw, 20, juce::Justification::centredLeft, true);
    const auto small = lnf.labelFontRegular (12.0f);
    g.setFont (small);
    int x = tx;
    auto sub = e.broken ? u ("nicht lesbar") : ! e.measured ? u ("wird noch gemessen …") : e.info;
    if (e.measured && e.kind.isNotEmpty())
    {
        g.setColour (e.colour);
        if (e.square) g.fillRect ((float) tx, 24.0f, 8.0f, 8.0f); else g.fillEllipse ((float) tx, 24.0f, 8.0f, 8.0f);
        g.drawText (e.kind, tx + 13, 20, tw - 13, 16, juce::Justification::centredLeft, true);
        x += 13 + juce::GlyphArrangement::getStringWidthInt (small, e.kind) + 6;
        if (sub.isNotEmpty()) sub = u ("· ") + sub;
    }
    if (rating.note.isNotEmpty()) sub = (x > tx ? u ("· ") : juce::String()) + rating.note;
    g.setColour (rating.note.isNotEmpty() ? gold : cream.withAlpha (0.5f));
    g.drawText (sub, x, 20, juce::jmax (0, tx + tw - x), 16, juce::Justification::centredLeft, true);
}

void Collection::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff33291f), 0, 0, juce::Colour (0xff1c1612), 0, b.getBottom(), false));
    g.fillRect (b);
    g.setGradientFill (juce::ColourGradient (gold.brighter (0.2f), 0, 0, gold.darker (0.7f), 0, b.getBottom(), false));
    g.drawRoundedRectangle (b.reduced (6.0f), 8.0f, 2.0f);
    g.setColour (gold);
    g.setFont (lnf.labelFont (18.0f, 0.16f));
    g.drawFittedText (title, 26, 16, juce::jmax (100, search.getX() - 36), 36, juce::Justification::centredLeft, 1, 0.7f);

    const auto foot = juce::Rectangle<int> (nextBtn.getRight() + 16, okBtn.getY(), cancelBtn.getX() - nextBtn.getRight() - 32, okBtn.getHeight());
    g.setColour (message.isNotEmpty() ? juce::Colour (0xffff8a6a) : cream.withAlpha (0.6f));
    g.setFont (lnf.labelFontRegular (13.5f));
    g.drawFittedText (message.isNotEmpty() ? message : stateText + u ("  ·  Anklicken lädt sofort, einfach dazu spielen"), foot, juce::Justification::centredLeft, 1, 0.8f);
}

void Collection::resized()
{
    const int W = getWidth(), H = getHeight(), m = 24;
    int x = W - m;
    auto right = [&x] (juce::Component& c, int w) { x -= w; c.setBounds (x, 18, w, 32); x -= 8; };
    right (fileBtn, 74); right (folderBtn, 88); right (favBtn, 104);
    if (targetBox.isVisible()) right (targetBox, 172);
    right (sortBox, 184);
    const int searchW = juce::jmin (220, x - 300);
    search.setBounds (x - searchW, 18, searchW, 32);

    const int bottom = H - m - 32;
    prevBtn.setBounds (m, bottom, 104, 32); nextBtn.setBounds (m + 112, bottom, 104, 32);
    okBtn.setBounds (W - m - 140, bottom, 140, 32); cancelBtn.setBounds (W - m - 140 - 8 - 124, bottom, 124, 32);

    const auto body = juce::Rectangle<int>::leftTopRightBottom (m, 62, W - m, bottom - 12);
    const int listW = juce::jlimit (300, 430, W * 34 / 100);
    list.setBounds (body.withWidth (listW));
    auto r = body.withTrimmedLeft (listW + 10);
    curveView.setBounds (r.removeFromBottom (juce::jlimit (110, 190, r.getHeight() * 32 / 100)));
    r.removeFromBottom (8);
    map.setBounds (r);
}

//==============================================================================
void Collection::Map::fit()
{
    std::vector<float> x;
    for (auto& e : owner.rows) if (e.measured) x.push_back (e.x);
    if (! x.empty())
    {
        std::sort (x.begin(), x.end());
        minX = x[(size_t) ((double) (x.size() - 1) * 0.02)]; maxX = x[(size_t) ((double) (x.size() - 1) * 0.98)];
        const float pad = juce::jmax (1.0f, (maxX - minX) * 0.08f);
        minX -= pad; maxX += pad;
    }
    repaint();
}

juce::Point<float> Collection::Map::position (const CollectionItem& e) const
{
    const auto r = plot();
    return { r.getX() + r.getWidth() * juce::jlimit (0.0f, 1.0f, (e.x - minX) / (maxX - minX)), r.getBottom() - r.getHeight() * (0.02f + 0.96f * juce::jlimit (0.0f, 1.0f, e.y)) };
}

int Collection::Map::dotAt (juce::Point<float> p) const
{
    float best = 14.0f; int hit = -1;
    for (size_t i = 0; i < owner.rows.size(); ++i)
        if (owner.rows[i].measured)
            if (const float d = p.getDistanceFrom (position (owner.rows[i])); d < best) { best = d; hit = (int) i; }
    return hit;
}

void Collection::Map::mouseMove (const juce::MouseEvent& e)
{
    const int d = dotAt (e.position);
    setMouseCursor (d >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    owner.setHover (d);
}

void Collection::Map::mouseDown (const juce::MouseEvent& e)
{
    const int d = dotAt (e.position);
    if (d < 0) return;
    if (e.mods.isPopupMenu()) { owner.rowMenu (d); return; }
    owner.pickRow (d);
    owner.list.scrollToEnsureRowIsOnscreen (d);
}

void Collection::Map::paint (juce::Graphics& g)
{
    panel (g, getLocalBounds().toFloat());
    if (owner.source == nullptr) return;
    const auto r = plot();
    auto& lnf = owner.lnf;
    owner.source->paintZones (g, r, lnf);
    g.setFont (lnf.labelFont (12.0f, 0.08f));
    g.setColour (cream.withAlpha (0.6f));
    const auto foot = juce::Rectangle<float> (r.getX(), r.getBottom() + 2.0f, r.getWidth(), 15.0f);
    g.drawText ("dunkel", foot, juce::Justification::centredLeft);
    g.drawText ("hell", foot, juce::Justification::centredRight);
    g.drawText (owner.source->mapHint(), foot, juce::Justification::centred);
    if (owner.all.empty())
    {
        g.setFont (lnf.labelFontRegular (16.0f));
        g.drawFittedText (owner.source->emptyText(), r.reduced (40.0f, 10.0f).toNearestInt(), juce::Justification::centred, 3);
        return;
    }

    for (int pass = 0; pass < 2; ++pass)                             // die besonders passenden zuletzt, damit sie oben liegen
        for (auto& e : owner.rows)
        {
            if (! e.measured || e.strong != (pass == 1)) continue;
            const bool fav = owner.source->ratings().stars (e.file) >= 4;
            const auto pos = position (e);
            const float d = e.strong ? 10.0f : fav ? 9.0f : 7.0f;
            g.setColour (e.colour.withMultipliedAlpha (fav || e.strong ? 1.0f : 0.75f));
            const auto dot = juce::Rectangle<float> (d, d).withCentre (pos);
            if (e.square) g.fillRect (dot); else g.fillEllipse (dot);
            if (fav) { g.setColour (logo); g.drawEllipse (juce::Rectangle<float> (d + 4.0f, d + 4.0f).withCentre (pos), 1.3f); }
        }
    auto label = [&] (const CollectionItem& e, juce::Colour c, float ring)
    {
        const auto p = position (e);
        g.setColour (c);
        g.drawEllipse (juce::Rectangle<float> (ring, ring).withCentre (p), 2.2f);
        const auto f = lnf.labelFont (14.0f, 0.0f);
        g.setFont (f);
        const float w = juce::jmin (r.getWidth() * 0.6f, (float) juce::GlyphArrangement::getStringWidthInt (f, e.name) + 14.0f);
        auto box = juce::Rectangle<float> (w, 20.0f).withPosition (p.x + ring * 0.6f + 3.0f, p.y - 10.0f);
        if (box.getRight() > r.getRight()) box.setX (p.x - ring * 0.6f - 3.0f - w);
        g.setColour (juce::Colour (0xe0110e0c)); g.fillRoundedRectangle (box, 4.0f);
        g.setColour (c); g.drawText (e.name, box.reduced (6.0f, 0.0f), juce::Justification::centredLeft, true);
    };
    const int now = owner.rowOf (owner.current);
    if (now >= 0 && owner.rows[(size_t) now].measured) label (owner.rows[(size_t) now], chosen, 17.0f);
    if (owner.hover >= 0 && owner.hover != now && owner.hover < (int) owner.rows.size() && owner.rows[(size_t) owner.hover].measured) label (owner.rows[(size_t) owner.hover], hovered, 13.0f);
}

void Collection::CurveView::paint (juce::Graphics& g)
{
    panel (g, getLocalBounds().toFloat());
    if (owner.source == nullptr) return;
    auto& lnf = owner.lnf;
    const auto r = getLocalBounds().toFloat().reduced (12.0f, 8.0f).withTrimmedBottom (13.0f);
    const double lo = 60.0, hi = 12000.0;
    auto xFor = [&] (double f) { return r.getX() + r.getWidth() * (float) (std::log (f / lo) / std::log (hi / lo)); };
    auto yFor = [&] (float db) { return r.getY() + r.getHeight() * (20.0f - db) / 50.0f; };
    g.setFont (lnf.labelFontRegular (11.0f));
    for (auto [f, t] : { std::pair { 100.0, "100" }, { 200.0, "200" }, { 500.0, "500" }, { 1000.0, "1k" }, { 2000.0, "2k" }, { 5000.0, "5k" }, { 10000.0, "10k" } })
    {
        g.setColour (cream.withAlpha (0.08f)); g.drawVerticalLine ((int) xFor (f), r.getY(), r.getBottom());
        g.setColour (cream.withAlpha (0.45f)); g.drawText (t, juce::Rectangle<float> (40, 12).withCentre ({ xFor (f), r.getBottom() + 7.0f }), juce::Justification::centred);
    }
    g.setColour (cream.withAlpha (0.12f)); g.drawHorizontalLine ((int) yFor (0.0f), r.getX(), r.getRight());

    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (r.toNearestInt());
    auto path = [&] (const irtools::Curve& c)
    {
        juce::Path p; bool first = true;
        for (int i = 0; i < irtools::numPoints; ++i)
        {
            const double f = irtools::pointFreq (i);
            if (f < lo * 0.95 || f > hi * 1.05) continue;
            if (std::exchange (first, false)) p.startNewSubPath (xFor (f), yFor (c[(size_t) i])); else p.lineTo (xFor (f), yFor (c[(size_t) i]));
        }
        return p;
    };
    const float dash[] = { 5.0f, 4.0f };
    if (const auto* t = owner.source->targetCurve())
    {
        juce::Path q; juce::PathStrokeType (1.6f).createDashedStroke (q, path (*t), dash, 2);
        g.setColour (gold); g.fillPath (q);
    }
    if (const int now = owner.rowOf (owner.current); now >= 0 && owner.rows[(size_t) now].measured)
    {
        g.setColour (chosen);
        g.strokePath (path (owner.source->shownCurve (owner.rows[(size_t) now])), juce::PathStrokeType (2.4f, juce::PathStrokeType::curved));
    }
    if (owner.hover >= 0 && owner.hover < (int) owner.rows.size() && owner.rows[(size_t) owner.hover].measured)
    {
        g.setColour (hovered);
        g.strokePath (path (owner.source->shownCurve (owner.rows[(size_t) owner.hover])), juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
    }
    g.setColour (cream.withAlpha (0.6f)); g.setFont (lnf.labelFont (11.5f, 0.12f));
    g.drawText (owner.source->curveTitle(), r.reduced (4.0f, 0.0f).withTop (r.getBottom() - 16.0f), juce::Justification::centred);
}
} // namespace kb
