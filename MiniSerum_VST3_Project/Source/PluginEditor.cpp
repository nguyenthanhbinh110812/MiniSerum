#include "PluginEditor.h"

namespace
{
    const juce::Colour kBgDark      = juce::Colour(0xff10141b);
    const juce::Colour kPanelBg     = juce::Colour(0xff181f2a);
    const juce::Colour kPanelBorder = juce::Colour(0xff273244);
    const juce::Colour kAccentCyan  = juce::Colour(0xff00e5ff);
    const juce::Colour kTextLight   = juce::Colour(0xffe6edf7);
    const juce::Colour kTextMuted   = juce::Colour(0xff8c9ab0);
}

//==============================================================================
SerumLookAndFeel::SerumLookAndFeel()
{
    setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff11161f));
    setColour(juce::ComboBox::outlineColourId, kPanelBorder);
    setColour(juce::ComboBox::textColourId, kAccentCyan);
    setColour(juce::ComboBox::arrowColourId, kAccentCyan);
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff141b26));
    setColour(juce::PopupMenu::textColourId, kTextLight);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, kAccentCyan.withAlpha(0.25f));
    setColour(juce::Slider::textBoxTextColourId, kTextLight);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
}

void SerumLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                        float sliderPos, float rotaryStartAngle,
                                        float rotaryEndAngle, juce::Slider&)
{
    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                               static_cast<float>(width), static_cast<float>(height)).reduced(4.0f);
    const float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float cx = bounds.getCentreX();
    const float cy = bounds.getCentreY();
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    // Outer track
    juce::Path trackArc;
    trackArc.addCentredArc(cx, cy, radius - 2.0f, radius - 2.0f, 0.0f,
                           rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(juce::Colour(0xff273244));
    g.strokePath(trackArc, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Active cyan arc
    juce::Path valueArc;
    valueArc.addCentredArc(cx, cy, radius - 2.0f, radius - 2.0f, 0.0f,
                           rotaryStartAngle, angle, true);
    g.setColour(kAccentCyan);
    g.strokePath(valueArc, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Knob body
    const float innerR = radius - 7.5f;
    g.setColour(juce::Colour(0xff222b38));
    g.fillEllipse(cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f);
    g.setColour(juce::Colour(0xff354357));
    g.drawEllipse(cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f, 1.2f);

    // Pointer indicator
    juce::Path pointer;
    pointer.addRoundedRectangle(-1.6f, -innerR + 3.0f, 3.2f, innerR * 0.52f, 1.5f);
    pointer.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));
    g.setColour(kAccentCyan);
    g.fillPath(pointer);
}

//==============================================================================
WavetableDisplay::WavetableDisplay(MiniSerumAudioProcessor& p)
    : processor(p)
{
    startTimerHz(30);
}

void WavetableDisplay::timerCallback()
{
    const float latest = processor.getCurrentWtPos();
    if (std::abs(latest - displayedWtPos) > 0.0005f)
    {
        displayedWtPos = latest;
        repaint();
    }
}

void WavetableDisplay::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour(juce::Colour(0xff0b0f15));
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(kPanelBorder);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.2f);

    // Subtle grid lines
    g.setColour(juce::Colour(0xff1b2432));
    g.drawHorizontalLine(static_cast<int>(bounds.getCentreY()), bounds.getX() + 4.0f, bounds.getRight() - 4.0f);
    g.drawVerticalLine(static_cast<int>(bounds.getCentreX()), bounds.getY() + 4.0f, bounds.getBottom() - 4.0f);

    // Waveform path
    const auto& bank = processor.getWavetableBank();
    const auto drawArea = bounds.reduced(10.0f, 12.0f);
    const int numPoints = 180;

    juce::Path wavePath;
    for (int i = 0; i <= numPoints; ++i)
    {
        const double phase = static_cast<double>(i) / static_cast<double>(numPoints);
        const float sample = bank.getSample(phase, displayedWtPos);
        const float px = drawArea.getX() + static_cast<float>(phase) * drawArea.getWidth();
        const float py = drawArea.getCentreY() - sample * (drawArea.getHeight() * 0.45f);

        if (i == 0)
            wavePath.startNewSubPath(px, py);
        else
            wavePath.lineTo(px, py);
    }

    // Cyan glow + crisp core stroke
    g.setColour(kAccentCyan.withAlpha(0.22f));
    g.strokePath(wavePath, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(kAccentCyan);
    g.strokePath(wavePath, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Wave name badge
    const char* names[] = { "SINE", "TRI", "SAW", "SQR", "FM" };
    const int nearest = juce::jlimit(0, 4, static_cast<int>(std::round(displayedWtPos * 4.0f)));
    g.setColour(kTextMuted);
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    g.drawText(names[nearest], bounds.reduced(8.0f, 4.0f), juce::Justification::topRight);
}

//==============================================================================
MiniSerumAudioProcessorEditor::MiniSerumAudioProcessorEditor(MiniSerumAudioProcessor& p)
    : AudioProcessorEditor(&p),
      audioProcessor(p),
      wavetableDisplay(p),
      keyboardComponent(p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel(&serumLnf);

    addAndMakeVisible(wavetableDisplay);

    setupKnob(wtPosKnob,    "wtPos",    "WT POS");
    setupKnob(unisonKnob,   "unison",   "UNISON");
    setupKnob(detuneKnob,   "detune",   "DETUNE");
    setupKnob(subLevelKnob, "subLevel", "SUB");

    filterTypeBox.addItemList({ "LowPass", "HighPass", "BandPass" }, 1);
    addAndMakeVisible(filterTypeBox);
    filterTypeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.apvts, "filterType", filterTypeBox);

    setupKnob(cutoffKnob, "filterCutoff", "CUTOFF");
    setupKnob(resoKnob,   "filterReso",   "RESO");

    setupKnob(attackKnob,  "attack",  "ATK");
    setupKnob(decayKnob,   "decay",   "DEC");
    setupKnob(sustainKnob, "sustain", "SUS");
    setupKnob(releaseKnob, "release", "REL");

    setupKnob(lfoRateKnob,     "lfoRate",     "RATE");
    setupKnob(lfoToWtKnob,     "lfoToWt",     "-> WT");
    setupKnob(lfoToCutoffKnob, "lfoToCutoff", "-> CUT");
    setupKnob(driveKnob,       "drive",       "DRIVE");
    setupKnob(masterGainKnob,  "masterGain",  "GAIN");

    keyboardComponent.setAvailableRange(36, 84);
    addAndMakeVisible(keyboardComponent);

    setSize(780, 490);
}

MiniSerumAudioProcessorEditor::~MiniSerumAudioProcessorEditor()
{
    setLookAndFeel(nullptr);
}

void MiniSerumAudioProcessorEditor::setupKnob(RotaryKnob& knob,
                                              const juce::String& paramId,
                                              const juce::String& labelText)
{
    knob.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 58, 16);
    addAndMakeVisible(knob.slider);

    knob.label.setText(labelText, juce::dontSendNotification);
    knob.label.setJustificationType(juce::Justification::centred);
    knob.label.setColour(juce::Label::textColourId, kTextMuted);
    knob.label.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
    addAndMakeVisible(knob.label);

    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, paramId, knob.slider);
}

void MiniSerumAudioProcessorEditor::layoutKnob(RotaryKnob& knob, juce::Rectangle<int> area)
{
    knob.label.setBounds(area.removeFromTop(18));
    knob.slider.setBounds(area);
}

void MiniSerumAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(kBgDark);

    // Header bar
    auto header = getLocalBounds().removeFromTop(42);
    g.setColour(juce::Colour(0xff141b25));
    g.fillRect(header);
    g.setColour(kAccentCyan);
    g.setFont(juce::Font(juce::FontOptions(20.0f, juce::Font::bold)));
    g.drawText("MINI SERUM", header.reduced(16, 0), juce::Justification::centredLeft);

    g.setColour(kTextMuted);
    g.setFont(juce::Font(juce::FontOptions(12.0f)));
    g.drawText("WAVETABLE SYNTHESIZER  |  VST3", header.reduced(16, 0), juce::Justification::centredRight);

    auto drawPanel = [&g](juce::Rectangle<int> r, const juce::String& title)
    {
        g.setColour(kPanelBg);
        g.fillRoundedRectangle(r.toFloat(), 8.0f);
        g.setColour(kPanelBorder);
        g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 8.0f, 1.2f);

        g.setColour(kAccentCyan);
        g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        g.drawText(title, r.reduced(12, 8).removeFromTop(16), juce::Justification::centredLeft);
    };

    auto content = getLocalBounds().reduced(12);
    content.removeFromTop(40);
    content.removeFromBottom(76); // keyboard area

    auto topRow = content.removeFromTop(185);
    auto oscArea = topRow.removeFromLeft(495);
    topRow.removeFromLeft(10);
    auto filterArea = topRow;

    content.removeFromTop(10);
    auto bottomRow = content;
    auto adsrArea = bottomRow.removeFromLeft(330);
    bottomRow.removeFromLeft(10);
    auto lfoMasterArea = bottomRow;

    drawPanel(oscArea,       "OSC A  -  WAVETABLE");
    drawPanel(filterArea,    "FILTER");
    drawPanel(adsrArea,      "AMP ENV  (ADSR)");
    drawPanel(lfoMasterArea, "LFO 1  &  MASTER");
}

void MiniSerumAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced(12);
    area.removeFromTop(40);

    // Keyboard at bottom
    auto keyArea = area.removeFromBottom(66);
    keyboardComponent.setBounds(keyArea);
    area.removeFromBottom(10);

    // Top row: OSC A + FILTER
    auto topRow = area.removeFromTop(185);
    auto oscPanel = topRow.removeFromLeft(495).reduced(10);
    oscPanel.removeFromTop(22);

    auto waveBox = oscPanel.removeFromLeft(195);
    wavetableDisplay.setBounds(waveBox.reduced(2, 6));
    oscPanel.removeFromLeft(8);

    const int oscKnobW = oscPanel.getWidth() / 4;
    layoutKnob(wtPosKnob,    oscPanel.removeFromLeft(oscKnobW).reduced(2));
    layoutKnob(unisonKnob,   oscPanel.removeFromLeft(oscKnobW).reduced(2));
    layoutKnob(detuneKnob,   oscPanel.removeFromLeft(oscKnobW).reduced(2));
    layoutKnob(subLevelKnob, oscPanel.reduced(2));

    topRow.removeFromLeft(10);
    auto filterPanel = topRow.reduced(10);
    filterPanel.removeFromTop(22);
    filterTypeBox.setBounds(filterPanel.removeFromTop(26).reduced(2, 0));
    filterPanel.removeFromTop(8);
    const int filterKnobW = filterPanel.getWidth() / 2;
    layoutKnob(cutoffKnob, filterPanel.removeFromLeft(filterKnobW).reduced(2));
    layoutKnob(resoKnob,   filterPanel.reduced(2));

    // Bottom row: ADSR + LFO/MASTER
    area.removeFromTop(10);
    auto bottomRow = area;

    auto adsrPanel = bottomRow.removeFromLeft(330).reduced(10);
    adsrPanel.removeFromTop(22);
    const int adsrW = adsrPanel.getWidth() / 4;
    layoutKnob(attackKnob,  adsrPanel.removeFromLeft(adsrW).reduced(2));
    layoutKnob(decayKnob,   adsrPanel.removeFromLeft(adsrW).reduced(2));
    layoutKnob(sustainKnob, adsrPanel.removeFromLeft(adsrW).reduced(2));
    layoutKnob(releaseKnob, adsrPanel.reduced(2));

    bottomRow.removeFromLeft(10);
    auto lfoPanel = bottomRow.reduced(10);
    lfoPanel.removeFromTop(22);
    const int lfoW = lfoPanel.getWidth() / 5;
    layoutKnob(lfoRateKnob,     lfoPanel.removeFromLeft(lfoW).reduced(2));
    layoutKnob(lfoToWtKnob,     lfoPanel.removeFromLeft(lfoW).reduced(2));
    layoutKnob(lfoToCutoffKnob, lfoPanel.removeFromLeft(lfoW).reduced(2));
    layoutKnob(driveKnob,       lfoPanel.removeFromLeft(lfoW).reduced(2));
    layoutKnob(masterGainKnob,  lfoPanel.reduced(2));
}
