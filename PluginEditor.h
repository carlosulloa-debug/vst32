#pragma once
#include "PluginProcessor.h"
#include "VelvetLookAndFeel.h"

class VelvetEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VelvetEditor (VelvetProcessor&);
    ~VelvetEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };

    void addKnob (int index, const juce::String& paramId, const juce::String& name,
                  std::function<juce::String (double)> format);
    void timerCallback() override;

    void drawInset (juce::Graphics&, juce::Rectangle<float>, float radius = 14.f) const;
    void drawEQCurve (juce::Graphics&, juce::Rectangle<float>) const;
    void drawSatCurve (juce::Graphics&, juce::Rectangle<float>) const;

    VelvetProcessor& proc;
    VelvetLookAndFeel laf;
    std::array<Knob, 12> knobs;

    const juce::Rectangle<float> eqCard  { 24.f, 24.f, 520.f, 170.f };
    const juce::Rectangle<float> satCard { 564.f, 24.f, 212.f, 170.f };
    float level = 0.f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VelvetEditor)
};
