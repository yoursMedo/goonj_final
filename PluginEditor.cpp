#include "PluginEditor.h"

namespace
{
    struct KnobInfo { const char* id; const char* name; const char* suffix; int decimals; };

    // Left to right in signal-flow order.
    constexpr std::array<KnobInfo, 6> knobInfo {{
        { "predelay",   "Predelay",   " ms", 0 },
        { "size",       "Size",       "",    2 },
        { "decay",      "Decay",      " s",  2 },
        { "brightness", "Brightness", "",    0 },
        { "diffusion",  "Diffusion",  "",    2 },
        { "mix",        "Mix",        "",    2 },
    }};

    struct Preset { const char* name; float predelay, size, decay, brightness, diffusion, mix; };

    constexpr std::array<Preset, 3> presets {{
        { "Room",   5.0f, 0.5f, 0.8f, 40.0f, 0.5f, 0.25f },
        { "Hall",  35.0f, 1.6f, 3.0f, 60.0f, 0.5f, 0.30f },
        { "Plate",  0.0f, 0.8f, 2.2f, 85.0f, 0.8f, 0.35f },
    }};

    // A small screw head, for the rack-panel look.
    void drawScrew (juce::Graphics& g, float cx, float cy)
    {
        const float r = 4.0f;
        g.setColour (GoonjColours::knobBody);
        g.fillEllipse (cx - r, cy - r, 2.0f * r, 2.0f * r);
        g.setColour (GoonjColours::track);
        g.drawEllipse (cx - r, cy - r, 2.0f * r, 2.0f * r, 1.0f);
        g.setColour (GoonjColours::dim.withAlpha (0.6f));
        g.drawLine (cx - 2.2f, cy + 2.2f, cx + 2.2f, cy - 2.2f, 1.0f);
    }
}

//==============================================================================
GoonjLookAndFeel::GoonjLookAndFeel()
{
    using namespace GoonjColours;

    setColour (juce::Slider::textBoxTextColourId,          text);
    setColour (juce::Slider::textBoxOutlineColourId,       juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId,    juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId,     accent.withAlpha (0.4f));
    setColour (juce::Label::textColourId,                  dim);
    setColour (juce::ComboBox::backgroundColourId,         panel);
    setColour (juce::ComboBox::outlineColourId,            track);
    setColour (juce::ComboBox::textColourId,               text);
    setColour (juce::ComboBox::arrowColourId,              accent);
    setColour (juce::PopupMenu::backgroundColourId,        panel);
    setColour (juce::PopupMenu::textColourId,              text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
    setColour (juce::PopupMenu::highlightedTextColourId,   background);
    setColour (juce::TextButton::textColourOffId,          dim);
    setColour (juce::TextButton::textColourOnId,           background);
    setColour (juce::TextEditor::backgroundColourId,       panel);
    setColour (juce::TextEditor::textColourId,             text);
    setColour (juce::TextEditor::highlightColourId,        accent.withAlpha (0.4f));
    setColour (juce::CaretComponent::caretColourId,        accent);
}

void GoonjLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                         float sliderPos, float startAngle, float endAngle,
                                         juce::Slider& slider)
{
    juce::ignoreUnused (slider);
    using namespace GoonjColours;

    const auto bounds    = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
    const float radius   = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto  centre   = bounds.getCentre();
    const float arcR     = radius - 8.0f;            // leave room for the tick marks outside
    const float lineW    = 3.5f;
    // sliderPos is the knob's travel from 0 to 1, already skewed by the parameter's range.
    const float angle    = startAngle + sliderPos * (endAngle - startAngle);
    const juce::PathStrokeType stroke (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    // Tick marks around the dial, like a hardware scale.
    g.setColour (dim.withAlpha (0.45f));
    for (int i = 0; i <= 10; ++i)
    {
        const float a = startAngle + static_cast<float> (i) / 10.0f * (endAngle - startAngle);
        const float r0 = arcR + 4.5f, r1 = arcR + 7.0f;
        g.drawLine (centre.x + r0 * std::sin (a), centre.y - r0 * std::cos (a),
                    centre.x + r1 * std::sin (a), centre.y - r1 * std::cos (a), 1.0f);
    }

    // Full-range track, then the copper value arc on top.
    juce::Path trackArc;
    trackArc.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (track);
    g.strokePath (trackArc, stroke);

    juce::Path valueArc;
    valueArc.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, angle, true);
    g.setColour (accent);
    g.strokePath (valueArc, stroke);

    // Knob cap: dark body, copper rim, faint machined inner ring.
    const float capR = arcR - 7.0f;
    g.setColour (knobBody);
    g.fillEllipse (centre.x - capR, centre.y - capR, 2.0f * capR, 2.0f * capR);
    g.setColour (accent.withAlpha (0.6f));
    g.drawEllipse (centre.x - capR, centre.y - capR, 2.0f * capR, 2.0f * capR, 1.0f);
    const float innerR = capR * 0.72f;
    g.setColour (track);
    g.drawEllipse (centre.x - innerR, centre.y - innerR, 2.0f * innerR, 2.0f * innerR, 1.0f);

    // Pointer. JUCE angles start at 12 o'clock and go clockwise.
    const float p0 = capR * 0.25f, p1 = capR - 3.0f;
    g.setColour (accent);
    g.drawLine (centre.x + p0 * std::sin (angle), centre.y - p0 * std::cos (angle),
                centre.x + p1 * std::sin (angle), centre.y - p1 * std::cos (angle), 2.5f);
}

void GoonjLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                             const juce::Colour& backgroundColour,
                                             bool isMouseOverButton, bool isButtonDown)
{
    juce::ignoreUnused (backgroundColour, isButtonDown);
    using namespace GoonjColours;

    const auto b  = button.getLocalBounds().toFloat().reduced (0.5f);
    const float r = 5.0f;
    const bool on = button.getToggleState();

    // Square off the edges where two buttons join, so they read as one segmented switch.
    juce::Path p;
    p.addRoundedRectangle (b.getX(), b.getY(), b.getWidth(), b.getHeight(), r, r,
                           ! (button.isConnectedOnLeft()  || button.isConnectedOnTop()),
                           ! (button.isConnectedOnRight() || button.isConnectedOnTop()),
                           ! (button.isConnectedOnLeft()  || button.isConnectedOnBottom()),
                           ! (button.isConnectedOnRight() || button.isConnectedOnBottom()));

    if (on)
        g.setColour (accent);
    else if (isMouseOverButton)
        g.setColour (track.withAlpha (0.6f));
    else
        g.setColour (juce::Colours::transparentBlack);
    g.fillPath (p);

    g.setColour (on ? accent : track);
    g.strokePath (p, juce::PathStrokeType (1.0f));
}

//==============================================================================
AudioPluginAudioProcessorEditor::AudioPluginAudioProcessorEditor (AudioPluginAudioProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p), spectrum (p.spectrumFifo)
{
    spectrum.setPalette ({ GoonjColours::background,
                           GoonjColours::dim.withAlpha (0.15f),
                           GoonjColours::dim,
                           GoonjColours::accent });
    addAndMakeVisible (spectrum);

    for (std::size_t i = 0; i < knobs.size(); ++i)
    {
        auto& k = knobs[i];
        const auto& info = knobInfo[i];

        k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
        addAndMakeVisible (k.slider);

        // The attachment copies the parameter's range, including the Predelay and Decay skew.
        k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processorRef.apvts, info.id, k.slider);

        // Must come after the attachment, which installs its own text formatting.
        const int decimals = info.decimals;
        const juce::String suffix (info.suffix);
        k.slider.textFromValueFunction = [decimals, suffix] (double v) { return juce::String (v, decimals) + suffix; };
        k.slider.updateText();

        // Double-click a knob to return it to the parameter's default.
        if (auto* param = processorRef.apvts.getParameter (info.id))
            k.slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));

        k.label.setText (info.name, juce::dontSendNotification);
        k.label.setJustificationType (juce::Justification::centred);
        k.label.setFont (juce::FontOptions (13.0f));
        addAndMakeVisible (k.label);
    }

    presetBox.setTextWhenNothingSelected ("Presets");
    for (int i = 0; i < static_cast<int> (presets.size()); ++i)
        presetBox.addItem (presets[static_cast<std::size_t> (i)].name, i + 1);
    presetBox.onChange = [this] { applyPreset (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    // Diffuser: two buttons drawn as one segmented switch, kept in sync with the
    // "diffuser" parameter in both directions by a ParameterAttachment.
    diffuserLabel.setText ("Diffuser", juce::dontSendNotification);
    diffuserLabel.setFont (juce::FontOptions (13.0f));
    addAndMakeVisible (diffuserLabel);

    allpassButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    velvetButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    allpassButton.onClick = [this] { diffuserAttachment->setValueAsCompleteGesture (0.0f); };
    velvetButton.onClick  = [this] { diffuserAttachment->setValueAsCompleteGesture (1.0f); };
    addAndMakeVisible (allpassButton);
    addAndMakeVisible (velvetButton);

    if (auto* param = processorRef.apvts.getParameter ("diffuser"))
    {
        diffuserAttachment = std::make_unique<juce::ParameterAttachment> (
            *param, [this] (float value) { updateDiffuserButtons (juce::roundToInt (value)); });
        diffuserAttachment->sendInitialUpdate();
    }

    // Apply the theme last: this re-styles every child control, including the knobs'
    // value boxes, which were created with default colours before the knobs were added.
    setLookAndFeel (&lookAndFeel);

    setSize (720, 470);
}

AudioPluginAudioProcessorEditor::~AudioPluginAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void AudioPluginAudioProcessorEditor::updateDiffuserButtons (int index)
{
    allpassButton.setToggleState (index == 0, juce::dontSendNotification);
    velvetButton.setToggleState  (index == 1, juce::dontSendNotification);
}

void AudioPluginAudioProcessorEditor::applyPreset (int index)
{
    if (index < 0 || index >= static_cast<int> (presets.size()))
        return;

    const auto& pr = presets[static_cast<std::size_t> (index)];

    // Setting the parameter moves its knob through the attachment.
    // convertTo0to1 applies the skew, so skewed knobs land in the right place.
    auto set = [this] (const char* id, float value)
    {
        if (auto* param = processorRef.apvts.getParameter (id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 (value));
            param->endChangeGesture();
        }
    };

    set ("predelay",   pr.predelay);
    set ("size",       pr.size);
    set ("decay",      pr.decay);
    set ("brightness", pr.brightness);
    set ("diffusion",  pr.diffusion);
    set ("mix",        pr.mix);
}

juce::Rectangle<int> AudioPluginAudioProcessorEditor::getPanelBounds() const
{
    return getLocalBounds().withTrimmedTop (76).reduced (16, 0).withTrimmedBottom (16);
}

void AudioPluginAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace GoonjColours;
    const float w = static_cast<float> (getWidth());
    const float h = static_cast<float> (getHeight());

    g.fillAll (background);

    // Header: name and subtitle.
    auto header = getLocalBounds().removeFromTop (64).reduced (28, 0);
    g.setColour (text);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold).withKerningFactor (0.08f));
    g.drawText ("Goonj", header.removeFromLeft (110), juce::Justification::centredLeft);
    g.setColour (dim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (juce::String::fromUTF8 ("FDN reverb \xc2\xb7 16 lines"), header.removeFromLeft (220),
                juce::Justification::centredLeft);

    // Copper hairline under the header.
    g.setColour (accent.withAlpha (0.45f));
    g.fillRect (24.0f, 63.0f, w - 48.0f, 1.0f);

    // Raised panel behind the controls.
    const auto panelArea = getPanelBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (panelArea, 10.0f);
    g.setColour (track);
    g.drawRoundedRectangle (panelArea.reduced (0.5f), 10.0f, 1.0f);

    // Rack screws in the four corners.
    drawScrew (g, 10.0f, 10.0f);
    drawScrew (g, w - 10.0f, 10.0f);
    drawScrew (g, 10.0f, h - 10.0f);
    drawScrew (g, w - 10.0f, h - 10.0f);
}

void AudioPluginAudioProcessorEditor::resized()
{
    auto header = getLocalBounds().removeFromTop (64);
    presetBox.setBounds (header.removeFromRight (196).reduced (24, 18));

    auto area = getPanelBounds().reduced (16);

    spectrum.setBounds (area.removeFromTop (170));
    area.removeFromTop (14);

    auto knobRow = area.removeFromTop (122);
    const int columnWidth = knobRow.getWidth() / static_cast<int> (knobs.size());
    for (auto& k : knobs)
    {
        auto column = knobRow.removeFromLeft (columnWidth);
        k.label.setBounds (column.removeFromTop (18));
        k.slider.setBounds (column.reduced (6, 0));
    }

    area.removeFromTop (10);
    auto diffuserRow = area.removeFromTop (26);
    diffuserLabel.setBounds (diffuserRow.removeFromLeft (72));
    allpassButton.setBounds (diffuserRow.removeFromLeft (84));
    velvetButton.setBounds (diffuserRow.removeFromLeft (84));
}
