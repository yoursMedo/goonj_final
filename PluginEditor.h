#pragma once

#include "PluginProcessor.h"
#include <array>
#include <memory>

// ---- Goonj "Copper rack" theme. Every colour in the UI comes from here. ----
namespace GoonjColours
{
    inline const juce::Colour background { 0xff1a1715 };   // window
    inline const juce::Colour panel      { 0xff24201c };   // raised panel
    inline const juce::Colour track      { 0xff3a332c };   // knob tracks, outlines
    inline const juce::Colour knobBody   { 0xff2e2924 };   // knob caps, screws
    inline const juce::Colour accent     { 0xffd08a4e };   // copper
    inline const juce::Colour text       { 0xffece3d8 };
    inline const juce::Colour dim        { 0xff9b8f82 };   // labels, secondary text
}

// Draws knobs, buttons and menus in the Copper rack style.
class GoonjLookAndFeel : public juce::LookAndFeel_V4
{
public:
    GoonjLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float startAngle, float endAngle,
                           juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool isMouseOverButton, bool isButtonDown) override;
};

class AudioPluginAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit AudioPluginAudioProcessorEditor (AudioPluginAudioProcessor&);
    ~AudioPluginAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label  label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void applyPreset (int index);
    void updateDiffuserButtons (int index);
    juce::Rectangle<int> getPanelBounds() const;

    AudioPluginAudioProcessor& processorRef;
    GoonjLookAndFeel lookAndFeel;     // declared first, so it's destroyed after every control using it

    SpectrumComponent spectrum;
    std::array<Knob, 6> knobs;
    juce::ComboBox presetBox;

    juce::Label diffuserLabel;
    juce::TextButton allpassButton { "Allpass" };
    juce::TextButton velvetButton  { "Velvet" };
    std::unique_ptr<juce::ParameterAttachment> diffuserAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioPluginAudioProcessorEditor)
};
