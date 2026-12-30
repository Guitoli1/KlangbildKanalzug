#pragma once

#include "VintageUI.h"

// Creme-Platte mit Goldrand für ein Bedienfeld neben dem Schriftzug
class HeaderPlate : public juce::Component
{
public:
    HeaderPlate (VintageLookAndFeel& l, juce::String t) : lnf (l), title (std::move (t)) {}
    void paint (juce::Graphics& g) override
    {
        using namespace vintage;
        const auto r = getLocalBounds().toFloat().reduced (3.0f);
        g.setGradientFill (juce::ColourGradient (gold.brighter (0.3f), 0, r.getY(), gold.darker (0.6f), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r.expanded (2.5f), 7.0f);
        g.setGradientFill (juce::ColourGradient (cream.brighter (0.05f), 0, r.getY(), creamDark, 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 5.0f);
        juce::Random rnd (5);
        for (int y = (int) r.getY() + 2; y < (int) r.getBottom() - 2; ++y)
        {
            g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colour (0xff6b5534)).withAlpha (0.015f + rnd.nextFloat() * 0.035f));
            g.drawHorizontalLine (y, r.getX() + 1.0f, r.getRight() - 1.0f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.drawRoundedRectangle (r, 5.0f, 1.0f);
        engrave (g, title, { r.getX() + 12.0f, r.getY() + 6.0f, r.getWidth() - 24.0f, 24.0f }, lnf.labelFont (15.0f, 0.2f), juce::Justification::centredLeft);
        paintPlate (g);
    }
    static void engrave (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Font f, juce::Justification j)
    {
        g.setFont (f);
        g.setColour (juce::Colours::white.withAlpha (0.55f)); g.drawText (t, r.translated (0.0f, 1.0f), j, true);
        g.setColour (vintage::ink); g.drawText (t, r, j, true);
    }
protected:
    virtual void paintPlate (juce::Graphics&) {}
    VintageLookAndFeel& lnf;
private:
    juce::String title;
};
