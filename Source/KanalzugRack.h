#pragma once

#include "KanalzugProcessor.h"
#include "RackView.h"

// Verbindet die gemeinsame Rack-Ansicht mit den Modulen des Kanalzugs
class KanalzugRackModel : public kb::RackModel
{
public:
    explicit KanalzugRackModel (KanalzugAudioProcessor& p) : proc (p) {}

    int numItems() const override { return KanalzugAudioProcessor::numItems; }
    std::vector<int> order() const override;
    bool isOn (int item) const override { return proc.isItemOn (item); }
    juce::RangedAudioParameter* onParam (int item) override { return proc.apvts.getParameter (KanalzugAudioProcessor::onParamID (item)); }
    juce::AudioProcessor& module (int item) override { return *proc.getItemProcessor (item); }
    juce::String title (int item) const override { return proc.itemTitle (item); }
    int variant (int item) const override { return proc.itemVariant (item); }
    const std::vector<kb::RackControl>& controls (int item) override;
    std::array<juce::String, 2> info (int item) override;
    std::vector<float> reductions (int item) override;
    bool controlState (int item, const juce::String& id, juce::String& label) override;
    juce::String dimmedText (int item, const juce::String& id) override;
    bool hasCurve (int item) const override { return item == KanalzugAudioProcessor::eq; }
    void curves (int item, const std::vector<double>& freqs, std::vector<std::vector<float>>& db) override;
    double stateHash (int item) override;

private:
    KanalzugAudioProcessor& proc;
};
