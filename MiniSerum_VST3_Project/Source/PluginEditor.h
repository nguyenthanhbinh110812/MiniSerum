#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include <memory>

//==============================================================================
class SerumLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SerumLookAndFeel();

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPosProportional, float rotaryStartAngle,
                          float rotaryEndAngle, juce::Slider& slider) override;
};

//==============================================================================
class WavetableDisplay : public juce::Component, private juce::Timer
{
public:
    explicit WavetableDisplay(MiniSerumAudioProcessor& p);
    ~WavetableDisplay() override { stopTimer(); }

    void paint(juce::Graphics& g) override;

private:
    void timerCallback() override;

    MiniSerumAudioProcessor& processor;
    float displayedWtPos = 0.25f;
};

//==============================================================================
class MiniSerumAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit MiniSerumAudioProcessorEditor(MiniSerumAudioProcessor&);
    ~MiniSerumAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    struct RotaryKnob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void setupKnob(RotaryKnob& knob, const juce::String& paramId, const juce::String& labelText);
    void layoutKnob(RotaryKnob& knob, juce::Rectangle<int> area);

    MiniSerumAudioProcessor& audioProcessor;
    SerumLookAndFeel serumLnf;
    WavetableDisplay wavetableDisplay;

    // OSC A
    RotaryKnob wtPosKnob;
    RotaryKnob unisonKnob;
    RotaryKnob detuneKnob;
    RotaryKnob subLevelKnob;

    // FILTER
    juce::ComboBox filterTypeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> filterTypeAttachment;
    RotaryKnob cutoffKnob;
    RotaryKnob resoKnob;

    // AMP ADSR
    RotaryKnob attackKnob;
    RotaryKnob decayKnob;
    RotaryKnob sustainKnob;
    RotaryKnob releaseKnob;

    // LFO & MASTER
    RotaryKnob lfoRateKnob;
    RotaryKnob lfoToWtKnob;
    RotaryKnob lfoToCutoffKnob;
    RotaryKnob driveKnob;
    RotaryKnob masterGainKnob;

    juce::MidiKeyboardComponent keyboardComponent;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MiniSerumAudioProcessorEditor)
};
