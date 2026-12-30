#include "KanalzugRack.h"
#include "RackEq.h"

#include "../Modules/Duo/PluginProcessor.h"
#include "../Modules/Box/PluginProcessor.h"
#include "../Modules/EQ/PluginProcessor.h"
#include "../Modules/Pedal/PluginProcessor.h"

using KP = KanalzugAudioProcessor;

namespace
{
// Die wichtigsten Bedienelemente je Modul – Art (Drehregler, Schalter, Menü) ergibt sich aus dem Parameter
const std::vector<kb::RackControl>& controlsFor (int item, int slotType)
{
    static const std::vector<kb::RackControl> fixed[KP::numFixed] = {
        /* kal   */ { { "mode", "MODUS" }, { "iface", "MAX. EINGANG" }, { "ref", "REFERENZ" }, { "target", "ZIEL-SPITZE" }, { "trim", "FEINABGLEICH" } },
        /* drive */ { { "mode", "CHARAKTER" }, { "drive", "DRIVE" }, { "tone", "TON" }, { "level", "PEGEL" } },
        /* duo   */ { { "in", "EINGANG" }, { "gate", "NOISE GATE" }, { "gain_a", "GAIN A" }, { "level_a", "PEGEL A" }, { "blend", "A / B" }, { "level_b", "PEGEL B" }, { "gain_b", "GAIN B" }, { "touch", "ANSCHLAG", "A / B", "AUS" }, { "touch_thr", "UMSCHLAG" }, { "out", "AUSGANG" } },
        /* box   */ { { "level_a", "PEGEL A" }, { "blend", "A / B" }, { "level_b", "PEGEL B" }, { "lowcut", "LOW CUT" }, { "highcut", "HIGH CUT" }, { "mic", "MIKROFON" }, { "life", "LEBEN" }, { "out", "AUSGANG" } },
        /* opto  */ { { "pr", "PEAK REDUCTION" }, { "gain", "GAIN" }, { "emphasis", "EMPHASIS" }, { "mix", "MIX" }, { "limit", "ARBEITSWEISE", "LIMIT", "COMPRESS" }, { "tube", "R\xc3\x96HRE" } },
        /* eq    */ kb::rackeq::controls(),
        /* raum  */ { { "d_on", "DOUBLER" }, { "d_mix", "MIX" }, { "e_on", "ECHO" }, { "e_time", "ZEIT" }, { "e_fb", "FEEDBACK" }, { "e_mix", "MIX" },
                      { "s_on", "FEDERHALL" }, { "s_decay", "L\xc3\x84NGE" }, { "s_mix", "MIX" } },
        /* gate  */ { { "thr", "SCHWELLE" }, { "range", "TIEFE" }, { "hold", "HALTEN" }, { "release", "RELEASE" } },
    };
    static const std::vector<kb::RackControl> slot[KP::numSlotTypes] = {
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
        /* harmonie */ { { "key", "TONART", "", "", 96 }, { "scale", "TONLEITER", "", "", 128 }, { "int1", "STIMME 1", "", "", 128 }, { "level1", "PEGEL 1" }, { "int2", "STIMME 2", "", "", 128 }, { "level2", "PEGEL 2" },
                        { "dry", "DIREKT" }, { "solo", "BEI AKKORDEN", "STUMM", "MIT" } },
        /* akustik */ { { "shape", "KORPUSFORM", "", "", 128 }, { "electric", "QUELLE", "E-GIT.", "PIEZO" }, { "body", "KORPUS" }, { "tame", "ENTSCH\xc3\x84RFEN" }, { "bass", "BASS" }, { "air", "LUFT" }, { "room", "RAUM" }, { "out", "AUSGANG" } },
        /* schwell */ { { "time", "SCHWELLZEIT" }, { "depth", "TIEFE" }, { "sens", "EMPFINDLICH" }, { "freeze", "FREEZE", "HALTEN", "AUS" }, { "auto", "AUTO-FREEZE" }, { "pad", "FL\xc3\x84" "CHE" }, { "fade", "\xc3\x9c" "BERGANG" }, { "shimmer", "SCHIMMER" } },
        /* nam pedal */ { { "in", "EINGANG" }, { "bass", "TIEFEN" }, { "tone", "H\xc3\x96HEN" }, { "mix", "MIX" }, { "out", "AUSGANG" }, { "match", "LAUTST\xc3\x84RKE", "GLEICH", "ORIGINAL" } },
    };
    return KP::isSlot (item) ? slot[(size_t) juce::jlimit (0, KP::numSlotTypes - 1, slotType)] : fixed[(size_t) item];
}

float paramValue (juce::AudioProcessor& p, const juce::String& id)
{
    for (auto* q : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (q))
            if (r->paramID == id)
                return r->getValue();
    return 0.0f;
}
bool isRate (const juce::String& id) { return id == "speed" || id == "time" || id == "e_time"; }
bool hasSync (juce::AudioProcessor& p)
{
    for (auto* q : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (q)) if (r->paramID == "sync" || r->paramID == "e_sync") return true;
    return false;
}
}

std::vector<int> KanalzugRackModel::order() const
{
    const auto o = proc.getOrder();
    return { o.begin(), o.end() };
}

const std::vector<kb::RackControl>& KanalzugRackModel::controls (int item) { return controlsFor (item, proc.slotType (item)); }

std::array<juce::String, 2> KanalzugRackModel::info (int item)
{
    std::array<juce::String, 2> n;
    auto fill = [&n] (auto& m)
    {
        for (int i = 0; i < 2; ++i)
        {
            const auto s = m.getSlotInfo (i);
            n[(size_t) i] = juce::String (i == 0 ? "A  " : "B  ") + (s.loaded ? s.name : juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93")));
        }
    };
    if (auto* d = dynamic_cast<DuoAudioProcessor*> (&module (item))) fill (*d);
    if (auto* b = dynamic_cast<BoxAudioProcessor*> (&module (item))) fill (*b);
    if (auto* p = dynamic_cast<PedalAudioProcessor*> (&module (item)))
    {
        const auto i = p->getInfo();
        n[0] = i.loaded ? i.name : juce::String (juce::CharPointer_UTF8 ("kein Pedal geladen"));
    }
    return n;
}

std::vector<float> KanalzugRackModel::reductions (int item)
{
    const float r = proc.itemReduction (item);
    return r < 0.0f ? std::vector<float>() : std::vector<float> { r };
}

bool KanalzugRackModel::controlState (int item, const juce::String& id, juce::String& label)
{
    if (item == KP::eq)
        return kb::rackeq::controlState (dynamic_cast<KlangbildAudioProcessor&> (module (item)), id, label);
    if (item == KP::duo && id.startsWith ("gain_"))
        if (auto* d = dynamic_cast<DuoAudioProcessor*> (&module (item)))
            return d->hasGain (id == "gain_a" ? 0 : 1);
    if (item == KP::duo && (id == "blend" || id == "touch_thr"))     // der Anschlag mischt: Der Regler A/B ruht
        if (auto* d = dynamic_cast<DuoAudioProcessor*> (&module (item)))
            return d->isTouchOn() == (id == "touch_thr");
    if (item == KP::box && id == "mic")
        if (auto* b = dynamic_cast<BoxAudioProcessor*> (&module (item)))
            return b->hasMic();
    // Tempo im Songtakt: der freie Regler wirkt dann nicht – und umgekehrt der Notenwert
    const bool division = id == "division";
    if (! division && ! isRate (id)) return true;
    if (! hasSync (module (item))) return true;
    const bool synced = paramValue (module (item), item == KP::raum ? "e_sync" : "sync") > 0.001f;
    return division ? synced : ! synced;
}

juce::String KanalzugRackModel::dimmedText (int item, const juce::String& id) { return item == KP::duo && id == "blend" ? juce::String ("ANSCHLAG") : isRate (id) ? juce::String ("IM TAKT") : juce::String(); }

void KanalzugRackModel::curves (int item, const std::vector<double>& freqs, std::vector<std::vector<float>>& db)
{
    kb::rackeq::curve (dynamic_cast<KlangbildAudioProcessor&> (module (item)), freqs, db);
}

double KanalzugRackModel::stateHash (int item) { return kb::rackeq::stateHash (dynamic_cast<KlangbildAudioProcessor&> (module (item))); }
