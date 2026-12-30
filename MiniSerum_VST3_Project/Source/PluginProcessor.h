#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

//==============================================================================
class WavetableBank
{
public:
    static constexpr int numFrames = 5;
    static constexpr int tableSize = 2048;

    WavetableBank();

    float getSample(double phase01, float wtPos) const noexcept;

private:
    std::array<std::array<float, tableSize>, numFrames> tables {};

    static void normalizeFrame(std::array<float, tableSize>& frame) noexcept;
};

//==============================================================================
struct SynthParams
{
    float wtPos = 0.25f;
    int unison = 3;
    float detune = 0.25f;
    float subLevel = 0.2f;

    int filterType = 0; // 0 = LP, 1 = HP, 2 = BP
    float filterCutoff = 12000.0f;
    float filterReso = 0.15f;

    float attack = 0.01f;
    float decay = 0.25f;
    float sustain = 0.7f;
    float release = 0.35f;

    float lfoRate = 2.0f;
    float lfoToWt = 0.0f;
    float lfoToCutoff = 0.0f;
};

//==============================================================================
class MiniSerumSound : public juce::SynthesiserSound
{
public:
    bool appliesToNote(int) override    { return true; }
    bool appliesToChannel(int) override { return true; }
};

//==============================================================================
class MiniSerumVoice : public juce::SynthesiserVoice
{
public:
    explicit MiniSerumVoice(const WavetableBank& bank);

    bool canPlaySound(juce::SynthesiserSound* sound) override;

    void prepareToPlay(double sampleRate, int samplesPerBlock);
    void updateParameters(const SynthParams& newParams);

    void startNote(int midiNoteNumber, float velocity,
                   juce::SynthesiserSound* sound, int currentPitchWheelPosition) override;
    void stopNote(float velocity, bool allowTailOff) override;
    void pitchWheelMoved(int newPitchWheelValue) override;
    void controllerMoved(int controllerNumber, int newControllerValue) override;

    void renderNextBlock(juce::AudioBuffer<float>& outputBuffer,
                         int startSample, int numSamples) override;

private:
    static constexpr int maxUnison = 7;

    const WavetableBank& wavetableBank;
    SynthParams params {};

    double currentSampleRate = 44100.0;
    double baseFrequency = 440.0;
    double pitchBendRatio = 1.0;
    float noteVelocity = 1.0f;

    std::array<double, maxUnison> unisonPhases {};
    double subPhase = 0.0;
    double lfoPhase = 0.0;

    juce::ADSR adsr;
    juce::dsp::StateVariableTPTFilter<float> filter;
    juce::Random rng;

    bool isPrepared = false;
};

//==============================================================================
class MiniSerumAudioProcessor : public juce::AudioProcessor
{
public:
    MiniSerumAudioProcessor();
    ~MiniSerumAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override    { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Init"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;

    const WavetableBank& getWavetableBank() const noexcept { return wavetableBank; }
    float getCurrentWtPos() const noexcept { return currentWtPosAtomic.load(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    WavetableBank wavetableBank;
    juce::Synthesiser synth;

    std::atomic<float> currentWtPosAtomic { 0.25f };

    std::atomic<float>* wtPosParam = nullptr;
    std::atomic<float>* unisonParam = nullptr;
    std::atomic<float>* detuneParam = nullptr;
    std::atomic<float>* subLevelParam = nullptr;

    std::atomic<float>* filterTypeParam = nullptr;
    std::atomic<float>* filterCutoffParam = nullptr;
    std::atomic<float>* filterResoParam = nullptr;

    std::atomic<float>* attackParam = nullptr;
    std::atomic<float>* decayParam = nullptr;
    std::atomic<float>* sustainParam = nullptr;
    std::atomic<float>* releaseParam = nullptr;

    std::atomic<float>* lfoRateParam = nullptr;
    std::atomic<float>* lfoToWtParam = nullptr;
    std::atomic<float>* lfoToCutoffParam = nullptr;

    std::atomic<float>* driveParam = nullptr;
    std::atomic<float>* masterGainParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MiniSerumAudioProcessor)
};
