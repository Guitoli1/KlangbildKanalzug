#include "Tidy.h"

using namespace vintage;

namespace kb
{
namespace
{
juce::String u (const char* s) { return juce::String::fromUTF8 (s); }
const juce::Colour keepColour { 0xff9ddc62 }, extraColour { 0xffe9904a }, chosen { 0xffff9a5c };
}

std::vector<std::vector<int>> findGroups (const std::vector<TidyItem>& items, float limit, const std::function<float (int, int)>& distance)
{
    const int n = (int) items.size();
    // Wer bleibt am ehesten? Favoriten, keine Kopien, weiter oben im Ordnerbaum, dann der Name
    std::vector<int> order ((size_t) n), byBright ((size_t) n), place ((size_t) n);
    for (int i = 0; i < n; ++i) order[(size_t) i] = byBright[(size_t) i] = i;
    auto isCopy = [] (const juce::String& s) { return s.containsIgnoreCase ("kopie") || s.containsIgnoreCase (" copy") || s.trimEnd().endsWith (" 2") || s.contains ("(1)") || s.contains ("(2)"); };
    auto depth = [] (const juce::File& f) { return juce::StringArray::fromTokens (f.getFullPathName(), "/\\", {}).size(); };
    std::sort (order.begin(), order.end(), [&] (int a, int b)
    {
        const auto& x = items[(size_t) a]; const auto& y = items[(size_t) b];
        if (x.favourite != y.favourite) return x.favourite;
        if (const bool ca = isCopy (x.name), cb = isCopy (y.name); ca != cb) return cb;
        if (const int da = depth (x.file), db = depth (y.file); da != db) return da < db;
        const int c = x.name.compareNatural (y.name);
        return c != 0 ? c < 0 : x.file.getFullPathName() < y.file.getFullPathName();
    });
    std::sort (byBright.begin(), byBright.end(), [&] (int a, int b) { return items[(size_t) a].bright < items[(size_t) b].bright; });
    for (int i = 0; i < n; ++i) place[(size_t) byBright[(size_t) i]] = i;

    std::vector<bool> used ((size_t) n, false);
    std::vector<std::vector<int>> groups;
    for (int lead : order)
    {
        if (used[(size_t) lead]) continue;
        std::vector<int> g { lead };
        used[(size_t) lead] = true;
        for (int dir : { -1, 1 })
            for (int p = place[(size_t) lead] + dir; p >= 0 && p < n; p += dir)
            {
                const int k = byBright[(size_t) p];
                if (std::abs (items[(size_t) k].bright - items[(size_t) lead].bright) > 4.0f * limit) break;
                if (! used[(size_t) k] && distance (lead, k) <= limit) { used[(size_t) k] = true; g.push_back (k); }
            }
        if (g.size() > 1) groups.push_back (std::move (g));
    }
    return groups;
}

//==============================================================================
Tidy::Tidy (VintageLookAndFeel& l) : lnf (l)
{
    setOpaque (true);
    setLookAndFeel (&lnf);
    strictBox.addItem ("Nur Gleiches", 1);
    strictBox.addItem ("Fast Gleiches", 2);
    strictBox.addItem (u ("Großzügig"), 3);
    strictBox.setSelectedId (1, juce::dontSendNotification);
    strictBox.onChange = [this] { rebuild(); };
    addAndMakeVisible (strictBox);
    setupButton (hiddenBtn, "", [this] { showingHidden = ! showingHidden; rebuild(); });
    setupButton (hideBtn, "", [this] { if (showingHidden) showAll(); else hideExtras(); });
    setupButton (closeBtn, "FERTIG", [this] { close(); });
    list.setRowHeight (34);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15110e));
    list.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, gold.withAlpha (0.7f));
    addAndMakeVisible (list);
    addAndMakeVisible (curves);
}
Tidy::~Tidy() { setLookAndFeel (nullptr); }

void Tidy::setupButton (juce::TextButton& b, const juce::String& text, std::function<void()> f)
{
    b.setButtonText (text);
    b.getProperties().set ("noLamp", true);
    b.setColour (juce::TextButton::buttonOnColourId, gold);
    b.onClick = std::move (f);
    addAndMakeVisible (b);
}

void Tidy::open()
{
    showingHidden = false; current = -1; message = {};
    if (hidden != nullptr) hidden->reload();
    items = getItems ? getItems() : std::vector<TidyItem>();
    rebuild();
    setVisible (true);
    toFront (false);
}
void Tidy::close() { setVisible (false); if (onChanged) onChanged(); }
void Tidy::setStrictness (int s) { strictBox.setSelectedId (s + 1, juce::sendNotificationSync); }

int Tidy::numExtras() const
{
    int n = 0;
    for (auto& r : rows) n += r.keep ? 0 : 1;
    return n;
}

void Tidy::rebuild()
{
    rows.clear(); groups.clear(); dists.clear();
    if (hidden == nullptr) return;
    if (showingHidden)
    {
        for (int i = 0; i < (int) items.size(); ++i)
            if (hidden->has (items[(size_t) i].file)) { rows.push_back ({ 0, i, false }); dists.push_back (-1.0f); }
        std::sort (rows.begin(), rows.end(), [this] (const Row& a, const Row& b) { return items[(size_t) a.item].name.compareNatural (items[(size_t) b.item].name) < 0; });
    }
    else if (getDistance)
    {
        // nur Sichtbares vergleichen; Ausgeblendetes ist schon erledigt
        std::vector<TidyItem> open; std::vector<int> index;
        for (int i = 0; i < (int) items.size(); ++i)
            if (! hidden->has (items[(size_t) i].file)) { open.push_back (items[(size_t) i]); index.push_back (i); }
        const auto d = getDistance();
        groups = findGroups (open, limitFor (strictBox.getSelectedId() - 1), [&] (int a, int b) { return d (index[(size_t) a], index[(size_t) b]); });
        for (auto& g : groups) for (int& i : g) i = index[(size_t) i];
        std::stable_sort (groups.begin(), groups.end(), [] (auto& a, auto& b) { return a.size() > b.size(); });
        for (int k = 0; k < (int) groups.size(); ++k)
        {
            auto& g = groups[(size_t) k];
            std::sort (g.begin() + 1, g.end(), [&] (int a, int b) { return d (g[0], a) < d (g[0], b); });
            for (size_t j = 0; j < g.size(); ++j) { rows.push_back ({ k, g[j], j == 0 }); dists.push_back (j == 0 ? 0.0f : d (g[0], g[j])); }
        }
    }
    current = rows.empty() ? -1 : juce::jlimit (0, (int) rows.size() - 1, current);
    hiddenBtn.setToggleState (showingHidden, juce::dontSendNotification);
    hiddenBtn.setButtonText (showingHidden ? u ("ZURÜCK") : "AUSGEBLENDETE (" + juce::String (hidden->count()) + ")");
    hideBtn.setButtonText (showingHidden ? "ALLE WIEDER EINBLENDEN" : juce::String (numExtras()) + " AUSBLENDEN");
    hideBtn.setEnabled (! rows.empty());
    strictBox.setEnabled (! showingHidden);
    list.updateContent(); list.repaint(); curves.repaint(); repaint();
}

void Tidy::hideExtras()
{
    std::vector<juce::File> f;
    for (auto& r : rows) if (! r.keep) f.push_back (items[(size_t) r.item].file);
    if (hidden == nullptr || f.empty()) return;
    hidden->set (f, true);
    message = juce::String (f.size()) + u (" ausgeblendet. Die Dateien bleiben liegen, alte Projekte klingen wie bisher.");
    if (onChanged) onChanged();
    rebuild();
}

void Tidy::showAll()
{
    std::vector<juce::File> f;
    for (auto& r : rows) f.push_back (items[(size_t) r.item].file);
    if (hidden == nullptr || f.empty()) return;
    hidden->set (f, false);
    message = juce::String (f.size()) + " wieder eingeblendet";
    showingHidden = false;
    if (onChanged) onChanged();
    rebuild();
}

void Tidy::trash (juce::File f)
{
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::WarningIcon)
                                      .withTitle ("In den Papierkorb legen?")
                                      .withMessage (f.getFileName() + u ("\n\nLogic-Projekte und Presets, die diese Datei benutzen, finden sie danach nicht mehr. Ausblenden ist die sichere Wahl."))
                                      .withButton ("In den Papierkorb").withButton ("Abbrechen").withAssociatedComponent (this),
        [safe = juce::Component::SafePointer<Tidy> (this), f] (int r)
        {
            if (safe == nullptr || r != 1) return;
            auto& t = *safe;
            if (f.moveToTrash())
            {
                t.hidden->set ({ f }, false);
                t.message = "Im Papierkorb: " + f.getFileName();
                if (t.onChanged) t.onChanged();
                t.items = t.getItems();                              // ohne die verschwundene Datei
            }
            else t.message = "Ging nicht: " + f.getFileName();
            t.rebuild();
        });
}

void Tidy::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    current = row;
    auto& r = rows[(size_t) row];
    const auto file = items[(size_t) r.item].file;
    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m; m.setLookAndFeel (&lnf);
        m.addItem (1, "Im Finder zeigen");
        m.addItem (2, u ("In den Papierkorb legen …"));
        m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer<Tidy> (this), file] (int k)
        {
            if (safe == nullptr) return;
            if (k == 1) file.revealToUser();
            if (k == 2) safe->trash (file);
        });
    }
    else if (e.x < 92)
    {
        if (showingHidden) { hidden->set ({ file }, false); if (onChanged) onChanged(); rebuild(); return; }
        // BLEIBT ↔ WEG, aber mindestens einer je Gruppe bleibt
        int kept = 0;
        for (auto& q : rows) if (q.group == r.group && q.keep) ++kept;
        if (! r.keep || kept > 1) r.keep = ! r.keep; else message = "Einer je Gruppe muss bleiben";
        hideBtn.setButtonText (juce::String (numExtras()) + " AUSBLENDEN");
        hideBtn.setEnabled (numExtras() > 0);
    }
    else if (onAudition) onAudition (file);
    list.repaint(); curves.repaint(); repaint();
}

void Tidy::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    const auto& r = rows[(size_t) row];
    const auto& e = items[(size_t) r.item];
    if (! showingHidden && r.group % 2 == 1) g.fillAll (cream.withAlpha (0.045f));
    if (row == current) g.fillAll (chosen.withAlpha (0.20f));
    if (! showingHidden && row > 0 && rows[(size_t) row - 1].group != r.group) { g.setColour (gold.withAlpha (0.5f)); g.drawHorizontalLine (0, 0.0f, (float) w); }

    const auto tag = juce::Rectangle<float> (10.0f, 7.0f, 74.0f, (float) h - 14.0f);
    const auto c = showingHidden ? gold : r.keep ? keepColour : extraColour;
    g.setColour (c.withAlpha (r.keep ? 0.9f : 0.18f)); g.fillRoundedRectangle (tag, 4.0f);
    g.setColour (c); g.drawRoundedRectangle (tag, 4.0f, 1.0f);
    g.setColour (r.keep ? juce::Colour (0xff17130f) : c); g.setFont (lnf.labelFont (11.0f, 0.08f));
    g.drawText (showingHidden ? "ZEIGEN" : r.keep ? "BLEIBT" : "WEG", tag, juce::Justification::centred);

    g.setColour (cream.withAlpha (r.keep || showingHidden ? 1.0f : 0.65f));
    g.setFont (lnf.labelFontRegular (15.0f));
    const int right = 128, tw = w - 96 - right;
    g.drawText (e.name, 96, 0, tw * 62 / 100, h, juce::Justification::centredLeft, true);
    g.setColour (cream.withAlpha (0.45f)); g.setFont (lnf.labelFontRegular (12.0f));
    g.drawText (e.info, 96 + tw * 62 / 100 + 8, 0, tw * 38 / 100 - 8, h, juce::Justification::centredLeft, true);
    const float d = dists[(size_t) row];
    if (! showingHidden && ! r.keep && d >= 0.0f)
        g.drawText (d < 0.05f ? u ("klingt identisch") : d < 0.25f ? u ("nicht zu unterscheiden") : "Abstand " + juce::String (d, 1).replaceCharacter ('.', ',') + " dB", w - right, 0, right - 10, h, juce::Justification::centredRight, true);
}

void Tidy::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff33291f), 0, 0, juce::Colour (0xff1c1612), 0, b.getBottom(), false));
    g.fillRect (b);
    g.setGradientFill (juce::ColourGradient (gold.brighter (0.2f), 0, 0, gold.darker (0.7f), 0, b.getBottom(), false));
    g.drawRoundedRectangle (b.reduced (5.0f), 8.0f, 2.0f);
    g.setColour (gold); g.setFont (lnf.labelFont (18.0f, 0.16f));
    g.drawText (showingHidden ? "AUSGEBLENDET" : u ("SAMMLUNG AUFRÄUMEN"), 26, 16, 360, 34, juce::Justification::centredLeft);

    juce::String t = message;
    if (t.isEmpty())
        t = showingHidden ? juce::String (rows.size()) + " ausgeblendet"
          : rows.empty() ? "Nichts Doppeltes gefunden, " + juce::String (items.size()) + " " + word + " verglichen"
          : juce::String (groups.size()) + (groups.size() == 1 ? " Gruppe, " : " Gruppen, ") + juce::String (numExtras()) + u (" überzählig  ·  Schild anklicken: behalten oder weg  ·  Namen anklicken: anhören");
    g.setColour (cream.withAlpha (0.65f)); g.setFont (lnf.labelFontRegular (13.5f));
    g.drawFittedText (t, 26, getHeight() - 52, hideBtn.getX() - 40, 32, juce::Justification::centredLeft, 2, 0.8f);
}

void Tidy::resized()
{
    const int W = getWidth(), H = getHeight(), m = 22;
    int x = W - m;
    hiddenBtn.setBounds (x - 190, 18, 190, 32); x -= 198;
    strictBox.setBounds (x - 170, 18, 170, 32);
    closeBtn.setBounds (W - m - 110, H - m - 32, 110, 32);
    hideBtn.setBounds (W - m - 118 - 210, H - m - 32, 210, 32);
    auto body = juce::Rectangle<int>::leftTopRightBottom (m, 62, W - m, H - m - 42);
    curves.setBounds (body.removeFromBottom (juce::jlimit (110, 180, body.getHeight() * 28 / 100)));
    body.removeFromBottom (8);
    list.setBounds (body);
}

void Tidy::Curves::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d1814), 0, 0, juce::Colour (0xff100d0b), 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (juce::Colours::black); g.drawRoundedRectangle (b.reduced (1.0f), 6.0f, 2.0f);
    const auto r = b.reduced (12.0f, 8.0f).withTrimmedBottom (13.0f);
    const double lo = 60.0, hi = 12000.0;
    auto xFor = [&] (double f) { return r.getX() + r.getWidth() * (float) (std::log (f / lo) / std::log (hi / lo)); };
    g.setFont (owner.lnf.labelFontRegular (11.0f));
    for (auto [f, t] : { std::pair { 100.0, "100" }, { 200.0, "200" }, { 500.0, "500" }, { 1000.0, "1k" }, { 2000.0, "2k" }, { 5000.0, "5k" }, { 10000.0, "10k" } })
    {
        g.setColour (cream.withAlpha (0.08f)); g.drawVerticalLine ((int) xFor (f), r.getY(), r.getBottom());
        g.setColour (cream.withAlpha (0.45f)); g.drawText (t, juce::Rectangle<float> (40, 12).withCentre ({ xFor (f), r.getBottom() + 7.0f }), juce::Justification::centred);
    }
    if (owner.current < 0) return;
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (r.toNearestInt());
    const auto& now = owner.rows[(size_t) owner.current];
    auto draw = [&] (const auto& q, juce::Colour c, float width)
    {
        juce::Path p; bool first = true;
        const auto& curve = owner.items[(size_t) q.item].curve;
        for (int i = 0; i < irtools::numPoints; ++i)
        {
            const double f = irtools::pointFreq (i);
            if (f < lo * 0.95 || f > hi * 1.05) continue;
            const float y = r.getY() + r.getHeight() * (20.0f - curve[(size_t) i]) / 50.0f;
            if (std::exchange (first, false)) p.startNewSubPath (xFor (f), y); else p.lineTo (xFor (f), y);
        }
        g.setColour (c); g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved));
    };
    if (! owner.showingHidden)
        for (auto& q : owner.rows) if (q.group == now.group && q.item != now.item) draw (q, (q.keep ? keepColour : cream).withAlpha (0.55f), 1.4f);
    draw (now, chosen, 2.4f);
}
} // namespace kb
