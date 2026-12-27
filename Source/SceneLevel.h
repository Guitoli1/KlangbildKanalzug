#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "LoudnessDsp.h"

class KanalzugAudioProcessor;

// Szenen gleich laut machen: Eine unsichtbare Kopie des Kanalzugs spielt jede Szene mit derselben Gitarre durch
// (den letzten gespielten Takten, sonst einer eingebauten Testgitarre) und misst die Lautheit nach BS.1770.
namespace live
{
// Merkt sich die letzten Sekunden, in denen wirklich gespielt wurde (Pausen zählen nicht)
class PhraseRecorder
{
public:
    static constexpr double keepSeconds = 8.0, needSeconds = 4.0;
    void prepare (double sampleRate);
    void feed (const float* l, const float* r, int n);               // Audio-Thread
    juce::AudioBuffer<float> latest() const;                         // Message-Thread; leer = noch zu wenig gespielt
private:
    mutable juce::SpinLock lock;
    std::vector<float> ring;
    size_t pos = 0, filled = 0;
    int hang = 0;
    double sr = 48000;
};

juce::AudioBuffer<float> testGuitar (double sampleRate);

struct Measured { bool ok = false; double lufs = -200, peakDb = -200, out = 0; };

// Neue Ausgangspegel: alle Szenen auf gleiche Lautheit, plus der gewünschte Zuschlag je Szene.
// reference = Szene, die ihre Lautstärke behält (-1 = mittlere). Übersteuert etwas, werden alle gemeinsam leiser.
struct LevelPlan { std::array<float, 8> out {}; double lowered = 0; std::array<double, 8> missing {}; };   // missing: so viel zu leise bleibt die Szene
LevelPlan planLevels (const std::array<Measured, 8>&, const std::array<float, 8>& boost, int reference, double minOut, double maxOut);

class Leveler : private juce::Thread, private juce::AsyncUpdater
{
public:
    explicit Leveler (KanalzugAudioProcessor&);
    ~Leveler() override;
    void start();                                                    // alles Öffentliche: Message-Thread
    bool isRunning() const { return running; }
    int currentScene() const { return scene.load(); }
    bool usedOwnPlaying() const { return ownPlaying; }
    std::function<void (const std::array<Measured, 8>&)> onDone;
private:
    void run() override;
    void handleAsyncUpdate() override;
    KanalzugAudioProcessor& owner;
    std::unique_ptr<KanalzugAudioProcessor> copy;
    juce::AudioBuffer<float> phrase;
    std::array<Measured, 8> result;
    std::atomic<int> scene { -1 };
    bool running = false, ownPlaying = false;
    double sr = 48000;
};
} // namespace live
