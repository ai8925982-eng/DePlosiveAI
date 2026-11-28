#pragma once
#include "PluginProcessor.h"

class DePlosiveEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DePlosiveEditor (DePlosiveAudioProcessor&);
    ~DePlosiveEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
    };

    struct GoldLookAndFeel : juce::LookAndFeel_V4
    {
        GoldLookAndFeel();
        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    } laf;

    DePlosiveAudioProcessor& proc;
    Knob cut, sens, depth, release, mix;
    juce::ToggleButton listen { "LISTEN  (hear what is removed)" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> listenAttach;

    static constexpr int kHist = 200;
    std::array<float, kHist> probHist {}, redHist {};
    int histPos = 0;
    juce::ComponentBoundsConstrainer constrainer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DePlosiveEditor)
};
