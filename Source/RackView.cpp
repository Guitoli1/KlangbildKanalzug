#include "RackView.h"

#include "../Modules/Duo/PluginProcessor.h"
#include "../Modules/Box/PluginProcessor.h"
#include "../Modules/EQ/PluginProcessor.h"

using namespace vintage;
using KP = KanalzugAudioProcessor;

namespace
{
juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
const juce::Colour reductionBlue { 0xff7db8e8 };

struct Control { const char* id; const char* label; const char* on = "AN"; const char* off = "AUS"; };

// Die wichtigsten Bedienelemente je Modul – Art (Drehregler, Schalter, Menü) ergibt sich aus dem Parameter
const std::vector<Control>& controlsFor (int item, int slotType)
{
    static const std::vector<Control> fixed[KP::numFixed] = {
        /* kal   */ { { "mode", "MODUS" }, { "iface", "MAX. EINGANG" }, { "ref", "REFERENZ" }, { "target", "ZIEL-SPITZE" }, { "trim", "FEINABGLEICH" } },
        /* drive */ { { "mode", "CHARAKTER" }, { "drive", "DRIVE" }, { "tone", "TON" }, { "level", "PEGEL" } },
        /* duo   */ { { "in", "EINGANG" }, { "gate", "NOISE GATE" }, { "level_a", "PEGEL A" }, { "blend", "A / B" }, { "level_b", "PEGEL B" }, { "out", "AUSGANG" } },
        /* box   */ { { "level_a", "PEGEL A" }, { "blend", "A / B" }, { "level_b", "PEGEL B" }, { "lowcut", "LOW CUT" }, { "highcut", "HIGH CUT" }, { "out", "AUSGANG" } },
        /* opto  */ { { "pr", "PEAK REDUCTION" }, { "gain", "GAIN" }, { "emphasis", "EMPHASIS" }, { "mix", "MIX" }, { "limit", "ARBEITSWEISE", "LIMIT", "COMPRESS" }, { "tube", "R\xc3\x96HRE" } },
        /* eq    */ { { "b2_gain", "" }, { "b3_gain", "" }, { "b4_gain", "" }, { "b5_gain", "" }, { "b6_gain", "" }, { "b7_gain", "" }, { "output", "AUSGANG" } },
        /* raum  */ { { "d_on", "DOUBLER" }, { "d_mix", "MIX" }, { "e_on", "ECHO" }, { "e_time", "ZEIT" }, { "e_fb", "FEEDBACK" }, { "e_mix", "MIX" },
                      { "s_on", "FEDERHALL" }, { "s_decay", "L\xc3\x84NGE" }, { "s_mix", "MIX" } },
        /* gate  */ { { "thr", "SCHWELLE" }, { "range", "TIEFE" }, { "hold", "HALTEN" }, { "release", "RELEASE" } },
    };
    static const std::vector<Control> slot[KP::numSlotTypes] = {
        /* wah     */ { { "mode", "MODUS" }, { "type", "TYP" }, { "pedal", "PEDAL" }, { "resonance", "RESONANZ" }, { "intensity", "INTENSIT\xc3\x84T" }, { "tempo", "TEMPO" }, { "out", "AUSGANG" } },
        /* fuzz    */ { { "type", "TYP" }, { "fuzz", "FUZZ" }, { "volume", "LAUTST\xc3\x84RKE" }, { "bias", "BIAS" }, { "tone", "TON" }, { "boost", "BOOST" }, { "fuzzOn", "FUZZ" }, { "boostOn", "BOOSTER" } },
        /* sustain */ { { "mode", "CHARAKTER" }, { "sustain", "SUSTAIN" }, { "level", "PEGEL" }, { "attack", "ATTACK" }, { "release", "RELEASE" }, { "tone", "H\xc3\x96HEN" }, { "blend", "BLEND" } },
        /* chorus  */ { { "mode", "MODUS" }, { "speed", "TEMPO" }, { "depth", "TIEFE" }, { "feedback", "R\xc3\x9c" "CKKOPPL." }, { "mix", "MIX" }, { "out", "AUSGANG" }, { "sync", "TEMPO", "TAKT", "FREI" }, { "division", "NOTENWERT" } },
        /* vibe    */ { { "mode", "MODUS" }, { "speed", "TEMPO" }, { "depth", "TIEFE" }, { "shape", "FORM" }, { "out", "AUSGANG" }, { "sync", "TEMPO", "TAKT", "FREI" }, { "division", "NOTENWERT" } },
        /* leslie  */ { { "speed", "GESCHWINDIGKEIT" }, { "drive", "R\xc3\x96HRE" }, { "accel", "HOCHLAUFEN" }, { "balance", "HORN/TROMMEL" }, { "width", "BREITE" }, { "mix", "MISCHUNG" } },
        /* phaser  */ { { "stages", "STUFEN" }, { "speed", "TEMPO" }, { "depth", "TIEFE" }, { "manual", "MITTE" }, { "feedback", "RESONANZ" }, { "mix", "MIX" }, { "sync", "TEMPO", "TAKT", "FREI" }, { "division", "NOTENWERT" } },
        /* analog  */ { { "time", "ZEIT" }, { "feedback", "WIEDERHOL." }, { "tone", "TON" }, { "mod", "MODULATION" }, { "mix", "MIX" }, { "sync", "ZEIT", "TAKT", "FREI" }, { "division", "NOTENWERT" } },
        /* oktave  */ { { "down2", "2 OKT. TIEF" }, { "down1", "OKTAVE TIEF" }, { "dry", "DIREKT" }, { "fifth", "QUINTE/QUARTE" }, { "up1", "OKTAVE HOCH" }, { "tone", "TON" },
                        { "analog", "MODUS", "ANALOG", "POLY" }, { "fourth", "INTERVALL", "QUARTE", "QUINTE" } },
    };
    return KP::isSlot (item) ? slot[(size_t) juce::jlimit (0, KP::numSlotTypes - 1, slotType)] : fixed[(size_t) item];
}

juce::RangedAudioParameter* findParam (juce::AudioProcessor& p, const juce::String& id)
{
    for (auto* q : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (q))
            if (r->paramID == id)
                return r;
    return nullptr;
}
bool isOn (const juce::RangedAudioParameter* p) { return p != nullptr && p->getValue() > 0.5f; }

juce::Colour levelColour (float frac) { return frac > 0.95f ? lampRed : (frac > 0.8f ? lampAmber : lampGreen); }
float levelFraction (float db) { return juce::jlimit (0.0f, 1.0f, (db + 54.0f) / 54.0f); }
constexpr float reductionRange = 18.0f;
}

//==============================================================================
void TileMeter::set (float db, float reductionDb, bool active)
{
    const int w = juce::jmax (1, getWidth());
    const int l = active ? juce::roundToInt (levelFraction (db) * (float) w) : 0;
    const int r = active && reductionDb >= 0.0f ? juce::roundToInt (juce::jlimit (0.0f, 1.0f, reductionDb / reductionRange) * (float) w) : (reductionDb >= 0.0f ? 0 : -1);
    if (l == lit && r == red && active == on)
        return;
    lit = l; red = r; on = active;
    repaint();
}

void TileMeter::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const auto bar = b.withTop (b.getBottom() - 4.0f);
    g.setColour (juce::Colours::black.withAlpha (0.75f));
    g.fillRect (bar);
    const float w = bar.getWidth();
    for (auto [from, to] : { std::pair { 0.0f, 0.8f }, { 0.8f, 0.95f }, { 0.95f, 1.0f } })
    {
        const float x0 = from * w, x1 = juce::jmin (to * w, (float) lit);
        if (x1 <= x0) break;
        g.setColour (levelColour (to - 0.001f));
        g.fillRect (bar.getX() + x0, bar.getY() + 0.5f, x1 - x0, bar.getHeight() - 1.0f);
    }
    if (red >= 0)   // Pegelreduktion wächst von rechts
    {
        const auto rb = b.withHeight (3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRect (rb);
        g.setColour (reductionBlue);
        g.fillRect (rb.withTrimmedLeft (w - (float) red));
    }
}

//==============================================================================
class RackView::Strip : public juce::Component
{
public:
    Strip (KP& p, VintageLookAndFeel& l, int itemIndex, std::function<void (int)> open)
        : proc (p), lnf (l), item (itemIndex), type (p.slotType (itemIndex)), module (*p.getItemProcessor (itemIndex))
    {
        nameKey.setButtonText (proc.itemTitle (item));
        nameKey.getProperties().set ("noLamp", true);
        nameKey.setColour (juce::TextButton::buttonOnColourId, gold);
        nameKey.setTooltip (u8 ("Modul gro\xc3\x9f \xc3\xb6" "ffnen"));
        nameKey.onClick = [open, itemIndex] { open (itemIndex); };
        addAndMakeVisible (nameKey);

        power.setButtonText ("x");
        power.getProperties().set ("lamp", (int) lampRed.getARGB());
        power.setColour (juce::ToggleButton::textColourId, logo);
        addAndMakeVisible (power);
        if (auto* onParam = proc.apvts.getParameter (KP::onParamID (item)))
            powerAttachment = std::make_unique<juce::ButtonParameterAttachment> (*onParam, power);

        if (module.getNumPrograms() > 1)
        {
            for (int i = 0; i < module.getNumPrograms(); ++i)
                programs.addItem (module.getProgramName (i), i + 1);
            programs.setSelectedId (module.getCurrentProgram() + 1, juce::dontSendNotification);
            programs.onChange = [this] { module.setCurrentProgram (programs.getSelectedId() - 1); };
            programs.setTooltip ("Programm");
            addAndMakeVisible (programs);
        }

        for (const auto& c : controlsFor (item, type))
            addControl (c);
        syncParam  = findParam (module, item == KP::raum ? "e_sync" : "sync");
        innerOn    = findParam (module, "on");
        eq         = dynamic_cast<KlangbildAudioProcessor*> (&module);
        refreshTexts();
        refreshStates (true);
    }

    int getItem() const { return item; }
    int getType() const { return type; }

    void setHighlighted (bool b) { if (b != highlighted) { highlighted = b; repaint(); } }
    void setWheelEnabled (bool b) { for (auto& c : controls) if (c->slider != nullptr) c->slider->setScrollWheelEnabled (b); }

    void update (float inDb, float outDb, float reductionDb)
    {
        const int w = juce::jmax (1, meterBar (0).getWidth());
        const std::array<int, 3> now { juce::roundToInt (levelFraction (inDb) * (float) w), juce::roundToInt (levelFraction (outDb) * (float) w),
                                       reductionDb < 0.0f ? -1 : juce::roundToInt (juce::jmin (reductionRange, reductionDb) * 10.0f) };
        if (now != meterState)
        {
            meterState = now;
            repaint (meterArea);
        }
        refreshStates (false);
        if (++slowTick >= 15) { slowTick = 0; refreshTexts(); }
    }

    void resized() override
    {
        const int H = getHeight(), W = getWidth();
        const bool low = H < 92;
        const int ky = low ? 6 : 12;
        nameKey.setBounds (12, ky, 96, low ? 28 : 34);
        power.setBounds (114, ky + (low ? 0 : 2), 78, low ? 27 : 30);
        lowerLeft = { 12, nameKey.getBottom() + (low ? 5 : 11), plateW - 20, low ? 24 : 26 };
        programs.setBounds (lowerLeft);
        meterArea = { W - meterW - 14, 8, meterW, H - 16 };

        // Bedienelemente gleichmäßig zwischen Namensschild und Anzeige verteilen
        juce::Rectangle<int> mid (plateW + 10, 0, meterArea.getX() - plateW - 20, H);
        if (eq != nullptr)
        {
            curveArea = mid.removeFromLeft (230).reduced (6, 9);
            mid.removeFromLeft (4);
        }
        int need = 0;
        for (auto& c : controls) need += c->width();
        const float stretch = juce::jlimit (0.8f, 1.12f, (float) mid.getWidth() / (float) juce::jmax (1, need));
        float x = (float) mid.getX();
        const int labelY = low ? 4 : 8, labelH = 13;
        for (auto& c : controls)
        {
            const float cw = (float) c->width() * stretch;
            const juce::Rectangle<int> cell ((int) x, 0, (int) cw, H);
            c->label = cell.withY (labelY).withHeight (labelH);
            const int top = labelY + labelH;
            if (c->slider != nullptr)
            {
                c->slider->setBounds (cell.withTop (top - 2).withBottom (H - (low ? 3 : 6)));
                c->value = c->slider->getBounds().removeFromBottom (16);
            }
            else if (c->box != nullptr)
                c->box->setBounds (cell.reduced (4, 0).withY (juce::jmax (top + 4, (H - 28) / 2)).withHeight (28));
            else if (c->toggle != nullptr)
                c->toggle->setBounds (cell.withTrimmedLeft (4).withY (juce::jmax (top + 2, (H - 34) / 2)).withHeight (34));
            x += cw;
        }
        renderBackground();
    }

    void paint (juce::Graphics& g) override
    {
        g.drawImage (background, getLocalBounds().toFloat());

        // Geladene Profile / Boxen statt Programm-Menü
        if (names[0].isNotEmpty() || names[1].isNotEmpty())
        {
            g.setFont (lnf.labelFontRegular (12.0f));
            const auto r = lowerLeft.toFloat();
            for (int i = 0; i < 2; ++i)
            {
                g.setColour (names[(size_t) i].endsWith (u8 ("\xe2\x80\x93")) ? logo.withAlpha (0.4f) : logo.withAlpha (0.9f));
                g.drawFittedText (names[(size_t) i], r.withHeight (14.0f).translated (0.0f, (float) i * 14.0f - 1.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
            }
        }

        for (auto& c : controls)
        {
            const float a = c->dimmed ? 0.45f : 1.0f;
            g.setColour (ink.withAlpha (a));
            g.setFont (lnf.labelFont (10.5f, 0.08f));
            g.drawFittedText (c->labelText, c->label, juce::Justification::centred, 1, 0.75f);
            if (c->slider != nullptr)
            {
                g.setFont (lnf.labelFontRegular (12.0f));
                g.setColour (ink.withAlpha (0.8f * a));
                g.drawFittedText (c->dimmed && syncOn ? juce::String ("IM TAKT") : c->slider->getTextFromValue (c->slider->getValue()),
                                  c->value, juce::Justification::centred, 1, 0.8f);
            }
        }
        if (eq != nullptr) paintCurve (g);
        paintMeters (g);

        if (highlighted)
        {
            g.setColour (gold.brighter (0.4f));
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 6.0f, 2.0f);
        }
    }

private:
    struct Ctl
    {
        juce::String id, labelText;
        juce::RangedAudioParameter* param = nullptr;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::ComboBox> box;
        std::unique_ptr<juce::ToggleButton> toggle;
        std::unique_ptr<juce::SliderParameterAttachment> sa;
        std::unique_ptr<juce::ComboBoxParameterAttachment> ca;
        std::unique_ptr<juce::ButtonParameterAttachment> ba;
        juce::Rectangle<int> label, value;
        bool dimmed = false;
        int width() const { return slider != nullptr ? 88 : (box != nullptr ? 118 : 104); }
    };

    void addControl (const Control& d)
    {
        auto* p = findParam (module, d.id);
        jassert (p != nullptr);
        if (p == nullptr) return;
        auto c = std::make_unique<Ctl>();
        c->id = d.id;
        c->labelText = u8 (d.label);
        c->param = p;
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr)
        {
            c->toggle = std::make_unique<juce::ToggleButton> ("x");
            c->toggle->getProperties().set ("onText", d.on);
            c->toggle->getProperties().set ("offText", d.off);
            c->toggle->getProperties().set ("lamp", (int) lampAmber.getARGB());
            c->ba = std::make_unique<juce::ButtonParameterAttachment> (*p, *c->toggle);
            addAndMakeVisible (*c->toggle);
        }
        else if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p))
        {
            c->box = std::make_unique<juce::ComboBox>();
            c->box->addItemList (choice->choices, 1);
            c->ca = std::make_unique<juce::ComboBoxParameterAttachment> (*p, *c->box);
            addAndMakeVisible (*c->box);
        }
        else
        {
            c->slider = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox);
            c->slider->setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
            c->slider->getProperties().set ("noScale", true);
            c->sa = std::make_unique<juce::SliderParameterAttachment> (*p, *c->slider);
            c->slider->setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));
            c->slider->setTooltip (p->getName (64));
            auto* raw = c.get();
            c->slider->onValueChange = [this, raw] { repaint (raw->value); };
            addAndMakeVisible (*c->slider);
        }
        controls.push_back (std::move (c));
    }

    static juce::String shortHz (float f) { return f < 1000.0f ? juce::String (juce::roundToInt (f)) + " HZ" : juce::String (f / 1000.0f, f < 9950.0f ? 1 : 0).replaceCharacter ('.', ',') + " KHZ"; }

    // Was sich ohne eigenes Ereignis ändert: Programmwahl, geladene Dateien
    void refreshTexts()
    {
        if (programs.isVisible() && programs.getSelectedId() != module.getCurrentProgram() + 1 && ! programs.isPopupActive())
            programs.setSelectedId (module.getCurrentProgram() + 1, juce::dontSendNotification);

        std::array<juce::String, 2> n;
        auto fill = [&n] (auto& m)
        {
            for (int i = 0; i < 2; ++i)
            {
                const auto info = m.getSlotInfo (i);
                n[(size_t) i] = juce::String (i == 0 ? "A  " : "B  ") + (info.loaded ? info.name : u8 ("\xe2\x80\x93"));
            }
        };
        if (auto* d = dynamic_cast<DuoAudioProcessor*> (&module)) fill (*d);
        if (auto* b = dynamic_cast<BoxAudioProcessor*> (&module)) fill (*b);
        if (n != names) { names = n; repaint (lowerLeft.expanded (2)); }
    }

    void refreshStates (bool force)
    {
        // Tempo im Songtakt: der freie Regler wirkt dann nicht (und umgekehrt der Notenwert)
        const bool s = syncParam != nullptr && syncParam->getValue() > 0.001f;
        const bool off = innerOn != nullptr && ! isOn (innerOn);
        if (force || s != syncOn || off != innerOff)
        {
            syncOn = s; innerOff = off;
            for (auto& c : controls)
            {
                if (syncParam != nullptr && (c->id == "speed" || c->id == "time" || c->id == "e_time")) c->dimmed = s;
                if (c->id == "division") c->dimmed = ! s;
                if (auto* comp = c->slider != nullptr ? (juce::Component*) c->slider.get() : (juce::Component*) c->box.get())
                    comp->setAlpha (c->dimmed ? 0.45f : 1.0f);
            }
            repaint();
        }

        if (eq == nullptr) return;
        double sum = eq->currentSampleRate.load();
        for (int b = 0; b < eq::numBands; ++b)
        {
            const auto bs = eq->getBandSettings (b);
            sum = sum * 1.0009 + bs.freq + 31.0 * bs.gain + 7.0 * bs.q + (bs.on ? 113.0 : 0.0) + 17.0 * bs.slope;
        }
        if (! force && juce::exactlyEqual (sum, eqHash)) return;
        eqHash = sum;
        for (auto& c : controls)
            if (c->id.endsWith ("_gain"))
            {
                const auto bs = eq->getBandSettings (c->id.substring (1, 2).getIntValue() - 1);
                c->labelText = shortHz (bs.freq);
                c->dimmed = ! bs.on;
                c->slider->setAlpha (bs.on ? 1.0f : 0.45f);
            }
        repaint();
    }

    void paintCurve (juce::Graphics& g)
    {
        const auto r = curveArea.toFloat();
        g.setColour (juce::Colour (0xff17130f));
        g.fillRoundedRectangle (r, 4.0f);
        const auto p = r.reduced (4.0f, 5.0f);
        g.setColour (logo.withAlpha (0.12f));
        for (double f : { 100.0, 1000.0, 10000.0 })
            g.drawVerticalLine ((int) (p.getX() + p.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0))), p.getY(), p.getBottom());
        g.setColour (logo.withAlpha (0.25f));
        g.drawHorizontalLine ((int) p.getCentreY(), p.getX(), p.getRight());

        const double sr = eq->currentSampleRate.load();
        std::array<eq::BandCoeffs, eq::numBands> bc;
        std::array<bool, eq::numBands> on {};
        for (int b = 0; b < eq::numBands; ++b)
        {
            const auto s = eq->getBandSettings (b);
            on[(size_t) b] = s.on;
            bc[(size_t) b] = eq::makeBand (eq::typeForBand (b), sr, s.freq, s.gain, s.q, s.slope);
        }
        juce::Path path;
        for (float x = 0.0f; x <= p.getWidth(); x += 2.0f)
        {
            const double f = 20.0 * std::pow (1000.0, (double) (x / p.getWidth()));
            double db = 0.0;
            for (int b = 0; b < eq::numBands; ++b)
                if (on[(size_t) b]) db += f < sr * 0.5 ? eq::magnitudeDb (bc[(size_t) b], f, sr) : -120.0;
            const float y = p.getCentreY() - (float) juce::jlimit (-18.0, 18.0, db) / 18.0f * p.getHeight() * 0.5f;
            if (juce::exactlyEqual (x, 0.0f)) path.startNewSubPath (p.getX(), y); else path.lineTo (p.getX() + x, y);
        }
        g.setColour (lampAmber);
        g.strokePath (path, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
    }

    juce::Rectangle<int> meterBar (int row) const
    {
        const int rh = (meterArea.getHeight() - 12) / 3;
        return { meterArea.getX() + 34, meterArea.getY() + 6 + row * rh + (rh - 9) / 2, meterArea.getWidth() - 34 - 42, 9 };
    }

    void paintMeters (juce::Graphics& g)
    {
        const char* rows[] = { "EIN", "AUS", "RED." };
        g.setFont (lnf.labelFont (10.0f, 0.06f));
        for (int k = 0; k < 3; ++k)
        {
            if (k == 2 && meterState[2] < 0) break;
            const auto b = meterBar (k).toFloat();
            g.setColour (logo.withAlpha (0.65f));
            g.drawText (rows[k], b.withX ((float) meterArea.getX() + 8.0f).withWidth (28.0f).expanded (0.0f, 3.0f), juce::Justification::centredLeft);
            g.setColour (juce::Colours::black);
            g.fillRect (b);
            const float px = k < 2 ? (float) meterState[(size_t) k] : (float) meterState[2] / (reductionRange * 10.0f) * b.getWidth();
            for (float x = 0.0f; x < b.getWidth() - 1.0f; x += 4.0f)   // Leuchtpunkte
            {
                const bool lit = x + 1.0f < px;
                const auto col = k < 2 ? levelColour (x / b.getWidth()) : reductionBlue;
                g.setColour (lit ? col : col.withAlpha (0.13f));
                g.fillRect (b.getX() + x + 0.5f, b.getY() + 1.5f, 3.0f, b.getHeight() - 3.0f);
            }
            g.setColour (logo.withAlpha (0.85f));
            const float db = k < 2 ? px / b.getWidth() * 54.0f - 54.0f : (float) meterState[2] * 0.1f;
            const auto text = k < 2 ? (px < 1.0f ? u8 ("\xe2\x80\x93") : (db < -0.5f ? u8 ("\xe2\x88\x92") : juce::String()) + juce::String (std::abs (juce::roundToInt (db))))
                                    : (db < 0.05f ? juce::String ("0") : u8 ("\xe2\x88\x92") + juce::String (db, 1).replaceCharacter ('.', ','));
            g.drawText (text, b.withX (b.getRight() + 4.0f).withWidth (32.0f).expanded (0.0f, 3.0f), juce::Justification::centredRight);
        }
        if (innerOff)
        {
            g.setColour (juce::Colour (0xee17130f));
            g.fillRoundedRectangle (meterArea.toFloat().reduced (3.0f), 4.0f);
            g.setColour (lampAmber);
            g.setFont (lnf.labelFont (11.0f, 0.08f));
            g.drawFittedText ("SCHALTER IM MODUL STEHT AUF AUS", meterArea.reduced (10, 4), juce::Justification::centred, 2, 0.9f);
        }
    }

    void renderBackground()
    {
        // Hintergrund einmal in doppelter Auflösung zeichnen, damit er auch auf Retina scharf bleibt
        background = juce::Image (juce::Image::ARGB, juce::jmax (1, getWidth()) * 2, juce::jmax (1, getHeight()) * 2, true);
        juce::Graphics g (background);
        g.addTransform (juce::AffineTransform::scale (2.0f));
        const auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setGradientFill (juce::ColourGradient (cream.brighter (0.06f), 0, r.getY(), creamDark, 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 6.0f);
        juce::Random rnd (11 + item);
        for (int y = 2; y < getHeight() - 2; ++y)
        {
            g.setColour ((rnd.nextBool() ? juce::Colours::white : ink).withAlpha (rnd.nextFloat() * 0.05f));
            g.drawHorizontalLine (y, 4.0f, (float) getWidth() - 4.0f);
        }
        // dunkles Namensschild links, dunkles Anzeigefeld rechts
        const auto plate = juce::Rectangle<float> (4.0f, 4.0f, (float) plateW - 2.0f, (float) getHeight() - 8.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c241f), 0, plate.getY(), juce::Colour (0xff1a1512), 0, plate.getBottom(), false));
        g.fillRoundedRectangle (plate, 4.0f);
        g.setColour (gold.withAlpha (0.5f));
        g.drawRoundedRectangle (plate, 4.0f, 1.0f);
        g.setColour (juce::Colour (0xff17130f));
        g.fillRoundedRectangle (meterArea.toFloat(), 4.0f);
        g.setColour (gold.withAlpha (0.5f));
        g.drawRoundedRectangle (meterArea.toFloat(), 4.0f, 1.0f);
        g.setColour (gold.darker (0.5f));
        g.drawRoundedRectangle (r, 6.0f, 1.4f);
    }

    static constexpr int plateW = 200, meterW = 172;

    KP& proc;
    VintageLookAndFeel& lnf;
    const int item, type;
    juce::AudioProcessor& module;
    KlangbildAudioProcessor* eq = nullptr;
    juce::RangedAudioParameter* syncParam = nullptr;
    juce::RangedAudioParameter* innerOn = nullptr;

    juce::TextButton nameKey;
    juce::ToggleButton power;
    std::unique_ptr<juce::ButtonParameterAttachment> powerAttachment;
    juce::ComboBox programs;
    std::vector<std::unique_ptr<Ctl>> controls;
    std::array<juce::String, 2> names;

    juce::Rectangle<int> lowerLeft, meterArea, curveArea;
    std::array<int, 3> meterState { 0, 0, -1 };
    juce::Image background;
    double eqHash = 0.0;
    int slowTick = 0;
    bool syncOn = false, innerOff = false, highlighted = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Strip)
};

//==============================================================================
RackView::RackView (KP& p, VintageLookAndFeel& l) : proc (p), lnf (l)
{
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (10);
    viewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, gold.withAlpha (0.7f));
    addAndMakeVisible (viewport);
}

RackView::~RackView() = default;

void RackView::sync()
{
    std::vector<int> want;
    for (int item : proc.getOrder())
        if (proc.isItemOn (item) || item == revealed)
            want.push_back (item);

    bool changed = want != shown;
    for (int i = 0; i < KP::numItems; ++i)
    {
        auto& s = strips[(size_t) i];
        const bool visible = std::find (want.begin(), want.end(), i) != want.end();
        if (s != nullptr && (! visible || s->getType() != proc.slotType (i)))
        {
            s.reset();
            changed = true;
        }
        if (visible && s == nullptr)
        {
            s = std::make_unique<Strip> (proc, lnf, i, [this] (int item) { if (onOpen) onOpen (item); });
            content.addAndMakeVisible (*s);
            changed = true;
        }
        if (s != nullptr)
        {
            s->setHighlighted (i == revealed);
            s->setAlpha (proc.isItemOn (i) ? 1.0f : 0.6f);
        }
    }
    if (changed)
    {
        shown = std::move (want);
        layoutStrips();
        repaint();
    }
}

void RackView::layoutStrips()
{
    const int n = (int) shown.size(), H = viewport.getHeight();
    if (n == 0 || H <= 0)
    {
        content.setSize (viewport.getWidth(), 1);
        return;
    }
    // Je mehr Module laufen, desto flacher die Streifen; erst wenn auch das nicht reicht, wird gescrollt
    const int h = juce::jlimit (minStrip, maxStrip, (H + gap) / n - gap);
    const int total = n * (h + gap) - gap;
    const bool scroll = total > H;
    const int w = viewport.getWidth() - (scroll ? viewport.getScrollBarThickness() + 4 : 0);
    content.setSize (w, total);
    for (int k = 0; k < n; ++k)
    {
        auto& s = *strips[(size_t) shown[(size_t) k]];
        s.setBounds (0, k * (h + gap), w, h);
        s.setWheelEnabled (! scroll);      // beim Scrollen keine Regler verstellen
    }
}

void RackView::update (const ItemLevels& l)
{
    float in = l.inputDb;
    for (int item : shown)
    {
        const bool on = proc.isItemOn (item);
        const float out = on ? l.outDb[(size_t) item] : in;
        if (auto* s = strips[(size_t) item].get())
            s->update (in, out, on ? l.reduction[(size_t) item] : juce::jmin (0.0f, l.reduction[(size_t) item]));
        in = out;
    }
}

void RackView::reveal (int item)
{
    revealed = item;
    sync();
    if (item >= 0)
        if (auto* s = strips[(size_t) item].get())
        {
            const auto view = viewport.getViewArea();
            if (s->getY() < view.getY())                viewport.setViewPosition (0, s->getY());
            else if (s->getBottom() > view.getBottom()) viewport.setViewPosition (0, s->getBottom() - view.getHeight());
        }
}

void RackView::resized()
{
    viewport.setBounds (getLocalBounds());
    layoutStrips();
}

void RackView::paint (juce::Graphics& g)
{
    if (! shown.empty()) return;
    g.setColour (logo.withAlpha (0.5f));
    g.setFont (lnf.labelFontRegular (18.0f));
    g.drawText (u8 ("Kein Modul eingeschaltet \xe2\x80\x93 oben einen Schalter auf AN stellen"), getLocalBounds(), juce::Justification::centred);
}
