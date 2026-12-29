#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Szenen für die Bühne: acht gespeicherte Klänge des ganzen Kanalzugs, umschaltbar per Knopf,
// Automation (Parameter „Szene“) oder MIDI. Umgeschaltet wird im Audio-Thread am Blockanfang –
// also ohne Wartezeit und auch beim schnellen Bouncen an der richtigen Stelle.
namespace live
{
constexpr int numScenes = 8;

// Was ein Fußschalter auslösen kann
enum Action { scene1 = 0, next = numScenes, previous, tunerToggle, wahPedal, nextSong, previousSong, numActions };

// Eine Zuordnung, gepackt in eine Zahl: Art · 1000 + Nummer. 0 = keine
struct Binding
{
    enum Kind { none = 0, program = 1, controller = 2, note = 3 };
    static int pack (int kind, int number) { return kind * 1000 + number; }
    static int kind (int v) { return v / 1000; }
    static int number (int v) { return v % 1000; }
    static juce::String text (int v)
    {
        switch (kind (v))
        {
            case program:    return "PC " + juce::String (number (v) + 1);
            case controller: return "CC " + juce::String (number (v));
            case note:       return "NOTE " + juce::String (number (v));
            default:         return juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93"));
        }
    }
};

// Gespeicherter Klang (Message-Thread): Werte in echten Einheiten, damit spätere Fassungen sie noch verstehen
struct Scene
{
    bool used = false;
    juce::String name;
    juce::String order;
    std::array<juce::String, 4> files;         // Amp A, Amp B (Duo), Box A, Box B
    bool hasFiles = false;                      // Szenen aus älteren Fassungen kannten nur einen Amp für alle
    float boost = 0;                            // gewollter Zuschlag in dB, z. B. fürs Solo (steckt schon in „out“)
    std::map<juce::String, float> values;      // "main/on_drive", "drive/tone", "s1.wah/pedal" …
};

// Ein Song der Setliste: acht eigene Szenen, dazu Name und Notiz für die Bühne
struct Song
{
    juce::String name, note;                    // Notiz: Stimmung, Kapo, Einsatz …
    int start = -1;                             // mit dieser Szene geht es los, -1 = mit der ersten belegten
    std::array<Scene, numScenes> scenes;
    std::array<juce::String, 4> pedals;         // Dateien der NAM-Pedale je Steckplatz (gelten für alle Szenen des Songs)

    int firstScene() const
    {
        if (juce::isPositiveAndBelow (start, numScenes) && scenes[(size_t) start].used) return start;
        for (int i = 0; i < numScenes; ++i) if (scenes[(size_t) i].used) return i;
        return -1;
    }
};

// Dieselbe Szene fertig aufgelöst für den Audio-Thread
struct Compiled
{
    bool used = false;
    juce::uint64 order = 0;
    std::array<int, 2> rig { 0, 0 };            // welches Duo, welche Box (Platz im Vorrat)
    std::array<bool, 2> rigOn { false, false };
    std::array<std::vector<std::pair<juce::AudioProcessorParameter*, float>>, 2> rigValues;
    std::vector<std::pair<juce::AudioProcessorParameter*, float>> values;
};
} // namespace live
