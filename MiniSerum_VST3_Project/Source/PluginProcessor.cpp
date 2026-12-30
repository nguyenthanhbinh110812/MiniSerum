#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

//==============================================================================
WavetableBank::WavetableBank()
{
    const double twoPi = juce::MathConstants<double>::twoPi;

    for (int i = 0; i < tableSize; ++i)
    {
        const double phase = static_cast<double>(i) / static_cast<double>(tableSize);
        const double theta = twoPi * phase;

        // Frame 0: Pure Sine
        tables[0][static_cast<size_t>(i)] = static_cast<float>(std::sin(theta));

        // Frame 1: Band-limited Triangle
        double tri = 0.0;
        for (int h = 1; h <= 25; h += 2)
        {
            const double sign = (((h - 1) / 2) % 2 == 0) ? 1.0 : -1.0;
            tri += sign * std::sin(static_cast<double>(h) * theta) / static_cast<double>(h * h);
        }
        tables[1][static_cast<size_t>(i)] = static_cast<float>(tri);

        // Frame 2: Band-limited Sawtooth
        double saw = 0.0;
        for (int h = 1; h <= 32; ++h)
            saw += std::sin(static_cast<double>(h) * theta) / static_cast<double>(h);
        tables[2][static_cast<size_t>(i)] = static_cast<float>(saw);

        // Frame 3: Band-limited Square
        double sqr = 0.0;
        for (int h = 1; h <= 31; h += 2)
            sqr += std::sin(static_cast<double>(h) * theta) / static_cast<double>(h);
        tables[3][static_cast<size_t>(i)] = static_cast<float>(sqr);

        // Frame 4: Modern FM / Metallic Harmonic Wave
        const double fm = std::sin(theta + 1.8 * std::sin(3.0 * theta))
                        + 0.35 * std::sin(5.0 * theta);
        tables[4][static_cast<size_t>(i)] = static_cast<float>(fm);
    }

    for (auto& frame : tables)
        normalizeFrame(frame);
}

void WavetableBank::normalizeFrame(std::array<float, tableSize>& frame) noexcept
{
    float maxAbs = 0.0f;
    for (float s : frame)
        maxAbs = juce::jmax(maxAbs, std::abs(s));

    if (maxAbs > 0.0001f)
    {
        const float inv = 1.0f / maxAbs;
        for (float& s : frame)
            s *= inv;
    }
}

float WavetableBank::getSample(double phase01, float wtPos) const noexcept
{
    const float clampedWt = juce::jlimit(0.0f, 1.0f, wtPos);
    double wrappedPhase = phase01 - std::floor(phase01);
    if (wrappedPhase < 0.0)
        wrappedPhase += 1.0;

    const float scaledPos = clampedWt * static_cast<float>(numFrames - 1);
    const int frameA = juce::jlimit(0, numFrames - 1, static_cast<int>(scaledPos));
    const int frameB = juce::jmin(frameA + 1, numFrames - 1);
    const float frameFrac = scaledPos - static_cast<float>(frameA);

    const double tableIdx = wrappedPhase * static_cast<double>(tableSize);
    const int idx0 = static_cast<int>(tableIdx) & (tableSize - 1);
    const int idx1 = (idx0 + 1) & (tableSize - 1);
    const float frac = static_cast<float>(tableIdx - std::floor(tableIdx));

    const auto& tA = tables[static_cast<size_t>(frameA)];
    const auto& tB = tables[static_cast<size_t>(frameB)];

    const float sA = tA[static_cast<size_t>(idx0)] * (1.0f - frac)
                   + tA[static_cast<size_t>(idx1)] * frac;
    const float sB = tB[static_cast<size_t>(idx0)] * (1.0f - frac)
                   + tB[static_cast<size_t>(idx1)] * frac;

    return sA + frameFrac * (sB - sA);
}

//==============================================================================
MiniSerumVoice::MiniSerumVoice(const WavetableBank& bank)
    : wavetableBank(bank)
{
}

bool MiniSerumVoice::canPlaySound(juce::SynthesiserSound* sound)
{
    return dynamic_cast<MiniSerumSound*>(sound) != nullptr;
}

void MiniSerumVoice::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    adsr.setSampleRate(currentSampleRate);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = currentSampleRate;
    spec.maximumBlockSize = static_cast<juce::uint32>(juce::jmax(1, samplesPerBlock));
    spec.numChannels = 2;

    filter.prepare(spec);
    filter.reset();
    isPrepared = true;
}

void MiniSerumVoice::updateParameters(const SynthParams& newParams)
{
    params = newParams;

    juce::ADSR::Parameters adsrParams;
    adsrParams.attack  = juce::jmax(0.001f, params.attack);
    adsrParams.decay   = juce::jmax(0.001f, params.decay);
    adsrParams.sustain = juce::jlimit(0.0f, 1.0f, params.sustain);
    adsrParams.release = juce::jmax(0.005f, params.release);
    adsr.setParameters(adsrParams);

    if (params.filterType == 0)
        filter.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
    else if (params.filterType == 1)
        filter.setType(juce::dsp::StateVariableTPTFilterType::highpass);
    else
        filter.setType(juce::dsp::StateVariableTPTFilterType::bandpass);

    const float qValue = 0.707f + juce::jlimit(0.0f, 1.0f, params.filterReso) * 7.5f;
    filter.setResonance(qValue);
}

void MiniSerumVoice::startNote(int midiNoteNumber, float velocity,
                               juce::SynthesiserSound*, int currentPitchWheelPosition)
{
    baseFrequency = juce::MidiMessage::getMidiNoteInHertz(midiNoteNumber);
    noteVelocity = velocity;
    pitchWheelMoved(currentPitchWheelPosition);

    // Slight random phase per unison voice (Serum-style RAND phase)
    for (int i = 0; i < maxUnison; ++i)
        unisonPhases[static_cast<size_t>(i)] = static_cast<double>(rng.nextFloat());

    subPhase = 0.0;
    lfoPhase = 0.0;

    filter.reset();
    adsr.noteOn();
}

void MiniSerumVoice::stopNote(float, bool allowTailOff)
{
    if (allowTailOff)
    {
        adsr.noteOff();
    }
    else
    {
        adsr.reset();
        clearCurrentNote();
    }
}

void MiniSerumVoice::pitchWheelMoved(int newPitchWheelValue)
{
    const double normalized = (static_cast<double>(newPitchWheelValue) - 8192.0) / 8192.0;
    const double semitones = normalized * 2.0; // +/- 2 semitones
    pitchBendRatio = std::pow(2.0, semitones / 12.0);
}

void MiniSerumVoice::controllerMoved(int, int)
{
}

void MiniSerumVoice::renderNextBlock(juce::AudioBuffer<float>& outputBuffer,
                                     int startSample, int numSamples)
{
    if (!isPrepared || !adsr.isActive())
        return;

    const int numChannels = outputBuffer.getNumChannels();
    const int unisonCount = juce::jlimit(1, maxUnison, params.unison);
    const float unisonGain = 1.0f / std::sqrt(static_cast<float>(unisonCount));
    const double twoPi = juce::MathConstants<double>::twoPi;
    const double maxSafeCutoff = currentSampleRate * 0.44;

    const double effectiveFreq = baseFrequency * pitchBendRatio;
    const double subInc = (effectiveFreq * 0.5) / currentSampleRate;
    const double lfoInc = static_cast<double>(params.lfoRate) / currentSampleRate;

    // Precompute per-unison frequency increments and stereo pan gains
    std::array<double, maxUnison> unisonIncs {};
    std::array<float, maxUnison> panL {};
    std::array<float, maxUnison> panR {};

    for (int u = 0; u < unisonCount; ++u)
    {
        float normOffset = 0.0f;
        if (unisonCount > 1)
            normOffset = (2.0f * static_cast<float>(u) / static_cast<float>(unisonCount - 1)) - 1.0f;

        const double detuneSemis = static_cast<double>(normOffset * params.detune * 0.45f);
        const double voiceFreq = effectiveFreq * std::pow(2.0, detuneSemis / 12.0);
        unisonIncs[static_cast<size_t>(u)] = voiceFreq / currentSampleRate;

        // Constant-power stereo spread
        const float pan = 0.5f + normOffset * 0.42f;
        panL[static_cast<size_t>(u)] = std::cos(pan * juce::MathConstants<float>::halfPi);
        panR[static_cast<size_t>(u)] = std::sin(pan * juce::MathConstants<float>::halfPi);
    }

    for (int i = 0; i < numSamples; ++i)
    {
        const float env = adsr.getNextSample();
        if (!adsr.isActive())
        {
            clearCurrentNote();
            break;
        }

        // LFO (-1..1)
        const float lfoVal = static_cast<float>(std::sin(twoPi * lfoPhase));
        lfoPhase += lfoInc;
        if (lfoPhase >= 1.0)
            lfoPhase -= 1.0;

        // Modulated WT Pos
        const float modWtPos = juce::jlimit(0.0f, 1.0f, params.wtPos + lfoVal * params.lfoToWt * 0.5f);

        // Modulated Filter Cutoff
        const double cutoffOctaveShift = static_cast<double>(lfoVal * params.lfoToCutoff * 4.0f);
        const float modCutoff = static_cast<float>(
            juce::jlimit(30.0, maxSafeCutoff, static_cast<double>(params.filterCutoff) * std::pow(2.0, cutoffOctaveShift))
        );
        filter.setCutoffFrequency(modCutoff);

        // Wavetable Unison sum
        float sumL = 0.0f;
        float sumR = 0.0f;

        for (int u = 0; u < unisonCount; ++u)
        {
            auto idx = static_cast<size_t>(u);
            const float oscSample = wavetableBank.getSample(unisonPhases[idx], modWtPos);
            sumL += oscSample * panL[idx];
            sumR += oscSample * panR[idx];

            unisonPhases[idx] += unisonIncs[idx];
            if (unisonPhases[idx] >= 1.0)
                unisonPhases[idx] -= 1.0;
        }

        sumL *= unisonGain;
        sumR *= unisonGain;

        // Sub Oscillator (1 octave below, clean sine)
        const float subSample = static_cast<float>(std::sin(twoPi * subPhase)) * params.subLevel * 0.7f;
        subPhase += subInc;
        if (subPhase >= 1.0)
            subPhase -= 1.0;

        float outL = filter.processSample(0, sumL + subSample) * env * noteVelocity * 0.45f;
        float outR = filter.processSample(1, sumR + subSample) * env * noteVelocity * 0.45f;

        const int writeIdx = startSample + i;
        if (numChannels == 1)
        {
            outputBuffer.addSample(0, writeIdx, 0.5f * (outL + outR));
        }
        else if (numChannels >= 2)
        {
            outputBuffer.addSample(0, writeIdx, outL);
            outputBuffer.addSample(1, writeIdx, outR);
        }
    }
}

//==============================================================================
MiniSerumAudioProcessor::MiniSerumAudioProcessor()
    : AudioProcessor(BusesProperties()
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "Parameters", createParameterLayout())
{
    synth.addSound(new MiniSerumSound());
    for (int i = 0; i < 8; ++i)
        synth.addVoice(new MiniSerumVoice(wavetableBank));

    wtPosParam       = apvts.getRawParameterValue("wtPos");
    unisonParam      = apvts.getRawParameterValue("unison");
    detuneParam      = apvts.getRawParameterValue("detune");
    subLevelParam    = apvts.getRawParameterValue("subLevel");

    filterTypeParam   = apvts.getRawParameterValue("filterType");
    filterCutoffParam = apvts.getRawParameterValue("filterCutoff");
    filterResoParam   = apvts.getRawParameterValue("filterReso");

    attackParam  = apvts.getRawParameterValue("attack");
    decayParam   = apvts.getRawParameterValue("decay");
    sustainParam = apvts.getRawParameterValue("sustain");
    releaseParam = apvts.getRawParameterValue("release");

    lfoRateParam     = apvts.getRawParameterValue("lfoRate");
    lfoToWtParam     = apvts.getRawParameterValue("lfoToWt");
    lfoToCutoffParam = apvts.getRawParameterValue("lfoToCutoff");

    driveParam      = apvts.getRawParameterValue("drive");
    masterGainParam = apvts.getRawParameterValue("masterGain");
}

juce::AudioProcessorValueTreeState::ParameterLayout MiniSerumAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "wtPos", 1 }, "WT Pos",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.25f));

    params.push_back(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID { "unison", 1 }, "Unison", 1, 7, 3));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "detune", 1 }, "Detune",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.25f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "subLevel", 1 }, "Sub Level",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.20f));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { "filterType", 1 }, "Filter Type",
        juce::StringArray { "LowPass", "HighPass", "BandPass" }, 0));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "filterCutoff", 1 }, "Cutoff",
        juce::NormalisableRange<float>(40.0f, 18000.0f, 1.0f, 0.25f), 12000.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "filterReso", 1 }, "Resonance",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.15f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "attack", 1 }, "Attack",
        juce::NormalisableRange<float>(0.001f, 3.0f, 0.001f, 0.35f), 0.01f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "decay", 1 }, "Decay",
        juce::NormalisableRange<float>(0.005f, 4.0f, 0.001f, 0.35f), 0.25f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "sustain", 1 }, "Sustain",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.70f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "release", 1 }, "Release",
        juce::NormalisableRange<float>(0.005f, 5.0f, 0.001f, 0.35f), 0.35f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "lfoRate", 1 }, "LFO Rate",
        juce::NormalisableRange<float>(0.1f, 16.0f, 0.01f, 0.4f), 2.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "lfoToWt", 1 }, "LFO -> WT",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "lfoToCutoff", 1 }, "LFO -> Cut",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "drive", 1 }, "Drive",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.10f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "masterGain", 1 }, "Master",
        juce::NormalisableRange<float>(0.0f, 1.2f, 0.001f), 0.80f));

    return { params.begin(), params.end() };
}

void MiniSerumAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    synth.setCurrentPlaybackSampleRate(sampleRate);

    for (int i = 0; i < synth.getNumVoices(); ++i)
    {
        if (auto* voice = dynamic_cast<MiniSerumVoice*>(synth.getVoice(i)))
            voice->prepareToPlay(sampleRate, samplesPerBlock);
    }
}

void MiniSerumAudioProcessor::releaseResources()
{
}

bool MiniSerumAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& outSet = layouts.getMainOutputChannelSet();
    return (outSet == juce::AudioChannelSet::mono()
         || outSet == juce::AudioChannelSet::stereo());
}

void MiniSerumAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                           juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    keyboardState.processNextMidiBuffer(midiMessages, 0, buffer.getNumSamples(), true);

    SynthParams p;
    p.wtPos       = wtPosParam->load();
    p.unison      = static_cast<int>(std::round(unisonParam->load()));
    p.detune      = detuneParam->load();
    p.subLevel    = subLevelParam->load();
    p.filterType  = static_cast<int>(std::round(filterTypeParam->load()));
    p.filterCutoff = filterCutoffParam->load();
    p.filterReso  = filterResoParam->load();
    p.attack      = attackParam->load();
    p.decay       = decayParam->load();
    p.sustain     = sustainParam->load();
    p.release     = releaseParam->load();
    p.lfoRate     = lfoRateParam->load();
    p.lfoToWt     = lfoToWtParam->load();
    p.lfoToCutoff = lfoToCutoffParam->load();

    currentWtPosAtomic.store(p.wtPos);

    for (int i = 0; i < synth.getNumVoices(); ++i)
    {
        if (auto* voice = dynamic_cast<MiniSerumVoice*>(synth.getVoice(i)))
            voice->updateParameters(p);
    }

    synth.renderNextBlock(buffer, midiMessages, 0, buffer.getNumSamples());

    // Master Drive (warm soft saturation) + Output Gain
    const float drive = driveParam->load();
    const float gain  = masterGainParam->load();
    const float driveGain = 1.0f + drive * 8.0f;
    const float driveNorm = 1.0f / std::tanh(driveGain);

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        auto* data = buffer.getWritePointer(ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            float s = data[i];
            if (drive > 0.001f)
                s = std::tanh(s * driveGain) * driveNorm;
            data[i] = juce::jlimit(-1.0f, 1.0f, s * gain);
        }
    }
}

juce::AudioProcessorEditor* MiniSerumAudioProcessor::createEditor()
{
    return new MiniSerumAudioProcessorEditor(*this);
}

void MiniSerumAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void MiniSerumAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MiniSerumAudioProcessor();
}
