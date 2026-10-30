#include "PluginEditor.h"

namespace
{
    struct ParamInfo { const char* id; const char* name; int decimals; };

    constexpr std::array<ParamInfo, 6> params {{
        { "predelay",   "Predelay (ms)", 0 },
        { "size",       "Size",          2 },
        { "decay",      "Decay (s)",     2 },
        { "brightness", "Brightness",    0 },
        { "diffusion",  "Diffusion",     2 },
        { "mix",        "Mix",           2 },
    }};
}

AudioPluginAudioProcessorEditor::AudioPluginAudioProcessorEditor (AudioPluginAudioProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p), spectrum (p.spectrumFifo)
{
    addAndMakeVisible (spectrum);

    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        auto& row = rows[i];

        row.label.setText (params[i].name, juce::dontSendNotification);
        addAndMakeVisible (row.label);

        row.slider.setSliderStyle (juce::Slider::LinearHorizontal);
        row.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
        addAndMakeVisible (row.slider);

        // Connects the slider to the parameter, in both directions.
        row.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processorRef.apvts, params[i].id, row.slider);

        // Show 2 decimals instead of the parameter's default 7.
        const int decimals = params[i].decimals;
        row.slider.textFromValueFunction = [decimals] (double v) { return juce::String (v, decimals); };
        row.slider.updateText();
    }

    setSize (640, 472);
}

void AudioPluginAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}

void AudioPluginAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (12);

    spectrum.setBounds (area.removeFromTop (220));
    area.removeFromTop (12);

    for (auto& row : rows)
    {
        auto r = area.removeFromTop (36);
        row.label.setBounds (r.removeFromLeft (120));
        row.slider.setBounds (r);
    }
}