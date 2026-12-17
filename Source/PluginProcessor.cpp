#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>
#include <algorithm>

RDZASynthVoice::RDZASynthVoice(juce::AudioProcessorValueTreeState& state)
    : apvts(state)
{
}

bool RDZASynthVoice::canPlaySound(juce::SynthesiserSound* sound)
{
    return dynamic_cast<RDZASynthSound*>(sound) != nullptr;
}

void RDZASynthVoice::prepare(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    ampEnv.setSampleRate(sampleRate);
    filterEnv.setSampleRate(sampleRate);

    juce::dsp::ProcessSpec spec { sampleRate, static_cast<juce::uint32>(samplesPerBlock), 1 };
    filter1.prepare(spec);
    filter2.prepare(spec);

    cutoffSmoothed.reset(sampleRate, 0.015);
    gainSmoothed.reset(sampleRate, 0.01);

    voiceBuffer.setSize(1, samplesPerBlock, false, true, true);
}

void RDZASynthVoice::startNote(int midiNoteNumber, float velocity, juce::SynthesiserSound*, int currentPitchWheelPosition)
{
    currentNoteHz = static_cast<float>(juce::MidiMessage::getMidiNoteInHertz(midiNoteNumber));
    pitchBendSemis = ((currentPitchWheelPosition - 8192) / 8192.0f) * 2.0f;
    noteVelocity = velocity;
    phase1 = 0.0f;
    phase2 = 0.25f;
    subPhase = 0.0f;

    juce::ADSR::Parameters ampP {
        apvts.getRawParameterValue("ATTACK")->load(),
        apvts.getRawParameterValue("DECAY")->load(),
        apvts.getRawParameterValue("SUSTAIN")->load(),
        apvts.getRawParameterValue("RELEASE")->load()
    };
    ampEnv.setParameters(ampP);

    juce::ADSR::Parameters filtP {
        apvts.getRawParameterValue("F_ATTACK")->load(),
        apvts.getRawParameterValue("F_DECAY")->load(),
        apvts.getRawParameterValue("F_SUSTAIN")->load(),
        apvts.getRawParameterValue("F_RELEASE")->load()
    };
    filterEnv.setParameters(filtP);

    filter1.reset();
    filter2.reset();
    ampEnv.noteOn();
    filterEnv.noteOn();
}

void RDZASynthVoice::stopNote(float, bool allowTailOff)
{
    if (allowTailOff)
    {
        ampEnv.noteOff();
        filterEnv.noteOff();
    }
    else
    {
        clearCurrentNote();
        ampEnv.reset();
        filterEnv.reset();
    }
}

void RDZASynthVoice::pitchWheelMoved(int newPitchWheelValue)
{
    pitchBendSemis = ((newPitchWheelValue - 8192) / 8192.0f) * 2.0f;
}

void RDZASynthVoice::controllerMoved(int controllerNumber, int newControllerValue)
{
    if (controllerNumber == 1)
        modWheelValue = newControllerValue / 127.0f;
}

static float generateWave(int type, float phase, int engineMode)
{
    float s = 0.0f;
    switch (type)
    {
        case 0: s = std::sin(phase * juce::MathConstants<float>::twoPi); break;
        case 1: s = 2.0f * std::abs(2.0f * (phase - std::floor(phase + 0.5f))) - 1.0f; break;
        case 2: s = (2.0f * phase) - 1.0f; break;
        default: s = (phase < 0.5f) ? 1.0f : -1.0f; break;
    }

    // Charakter silników Roland Fantom EX
    if (engineMode == 0) // ACB Analog
        s = std::tanh(s * 1.35f);
    else if (engineMode == 2) // n/zyme Wavetable fold
        s = std::sin(s * 2.4f);
    else if (engineMode == 3) // V-Piano harmonic bite
        s = 0.7f * s + 0.3f * std::sin(phase * 3.0f * juce::MathConstants<float>::twoPi);
    else if (engineMode == 4) // VTW Organ drawbars
        s = 0.55f * std::sin(phase * juce::MathConstants<float>::twoPi)
          + 0.30f * std::sin(phase * 2.0f * juce::MathConstants<float>::twoPi)
          + 0.15f * std::sin(phase * 4.0f * juce::MathConstants<float>::twoPi);

    return s;
}

void RDZASynthVoice::renderNextBlock(juce::AudioBuffer<float>& outputBuffer, int startSample, int numSamples)
{
    if (!isVoiceActive())
        return;

    const int samplesToProcess = std::min(numSamples, voiceBuffer.getNumSamples());

    const int engineMode = static_cast<int>(apvts.getRawParameterValue("ENGINE_MODE")->load());
    const int waveType = static_cast<int>(apvts.getRawParameterValue("WAVEFORM")->load());
    const int filterMode = static_cast<int>(apvts.getRawParameterValue("FILTER_TYPE")->load());
    const float baseCutoff = apvts.getRawParameterValue("CUTOFF")->load();
    const float res = std::clamp(apvts.getRawParameterValue("RESONANCE")->load(), 0.707f, 9.5f);
    const float drive = 1.0f + apvts.getRawParameterValue("DRIVE")->load() * 5.0f;
    const float detune = apvts.getRawParameterValue("DETUNE")->load();
    const float subLvl = apvts.getRawParameterValue("SUB_LEVEL")->load();
    const float lfoRate = apvts.getRawParameterValue("LFO_RATE")->load();
    const float lfoDepth = apvts.getRawParameterValue("LFO_DEPTH")->load() + (modWheelValue * 0.4f);
    const int bitDepth = static_cast<int>(apvts.getRawParameterValue("BIT_DEPTH")->load());

    // 4-strefowy mikser głośności (Zone 1-4)
    const float z1 = apvts.getRawParameterValue("ZONE1")->load();
    const float z2 = apvts.getRawParameterValue("ZONE2")->load();
    const float z3 = apvts.getRawParameterValue("ZONE3")->load();
    const float z4 = apvts.getRawParameterValue("ZONE4")->load();
    const float zoneMix = std::clamp((z1 + z2 + z3 + z4) * 0.45f, 0.0f, 1.5f);

    const float masterGain = apvts.getRawParameterValue("MASTER_GAIN")->load() * zoneMix;
    gainSmoothed.setTargetValue(masterGain);

    auto fType = juce::dsp::StateVariableTPTFilterType::lowpass;
    if (filterMode == 2) fType = juce::dsp::StateVariableTPTFilterType::bandpass;
    else if (filterMode == 3) fType = juce::dsp::StateVariableTPTFilterType::highpass;

    filter1.setType(fType);
    filter2.setType(fType);
    filter1.setResonance(res);
    filter2.setResonance(res * 0.85f);

    const float pitchMod = apvts.getRawParameterValue("PITCH_WHEEL")->load() * 2.0f + pitchBendSemis;
    const float freq1 = currentNoteHz * std::exp2(pitchMod / 12.0f);
    const float freq2 = freq1 * std::exp2((detune * 0.35f) / 12.0f);
    const float subFreq = freq1 * 0.5f;

    const float inc1 = freq1 / static_cast<float>(currentSampleRate);
    const float inc2 = freq2 / static_cast<float>(currentSampleRate);
    const float incSub = subFreq / static_cast<float>(currentSampleRate);
    const float incLfo = lfoRate / static_cast<float>(currentSampleRate);

    const float quantLevels = (bitDepth == 12) ? 64.0f : ((bitDepth == 16) ? 512.0f : 32768.0f);

    float* tempPtr = voiceBuffer.getWritePointer(0);

    for (int i = 0; i < samplesToProcess; ++i)
    {
        const float lfoVal = std::sin(lfoPhase * juce::MathConstants<float>::twoPi);
        lfoPhase += incLfo;
        if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;

        const float osc1 = generateWave(waveType, phase1, engineMode);
        const float osc2 = generateWave((waveType + 1) % 4, phase2, engineMode);
        const float sub = std::sin(subPhase * juce::MathConstants<float>::twoPi) * subLvl;

        phase1 += inc1; if (phase1 >= 1.0f) phase1 -= 1.0f;
        phase2 += inc2; if (phase2 >= 1.0f) phase2 -= 1.0f;
        subPhase += incSub; if (subPhase >= 1.0f) subPhase -= 1.0f;

        float raw = (osc1 * 0.55f + osc2 * 0.45f + sub);

        // 12/16/24-bit Sampler / Bitcrusher character
        if (bitDepth < 24)
            raw = std::round(raw * quantLevels) / quantLevels;

        const float driven = std::tanh(raw * drive);

        const float fEnvVal = filterEnv.getNextSample();
        const float modCutoff = std::clamp(baseCutoff * (1.0f + lfoVal * lfoDepth * 0.75f + fEnvVal * 0.65f), 25.0f, 19500.0f);
        filter1.setCutoffFrequency(modCutoff);
        float filtered = filter1.processSample(0, driven);

        if (filterMode == 0) // LP24 (podwójny stopień nachylenia)
        {
            filter2.setCutoffFrequency(modCutoff);
            filtered = filter2.processSample(0, filtered);
        }

        if (!std::isfinite(filtered))
        {
            filtered = 0.0f;
            filter1.reset();
            filter2.reset();
        }

        const float env = ampEnv.getNextSample();
        tempPtr[i] = filtered * env * noteVelocity * gainSmoothed.getNextValue();

        if (!ampEnv.isActive())
        {
            clearCurrentNote();
            for (int ch = 0; ch < outputBuffer.getNumChannels(); ++ch)
                outputBuffer.addFrom(ch, startSample, tempPtr, i + 1);
            return;
        }
    }

    for (int ch = 0; ch < outputBuffer.getNumChannels(); ++ch)
        outputBuffer.addFrom(ch, startSample, tempPtr, samplesToProcess);
}

RDZAAudioProcessor::RDZAAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    for (int i = 0; i < 16; ++i)
        stepEnabled[(size_t)i].store(i % 2 == 0 || i == 7 || i == 11 || i == 15);

    for (int i = 0; i < 12; ++i)
        synth.addVoice(new RDZASynthVoice(apvts));

    synth.addSound(new RDZASynthSound());

    build300Presets();
    loadPresetByIndex(0);
}

juce::AudioProcessorValueTreeState::ParameterLayout RDZAAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID("ENGINE_MODE", 1), "Engine", 0, 4, 0));
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID("WAVEFORM", 1), "Waveform", 0, 3, 2));
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID("FILTER_TYPE", 1), "Filter Mode", 0, 4, 0));
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID("BIT_DEPTH", 1), "Bit Depth", 12, 24, 16));

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("CUTOFF", 1), "Cutoff", juce::NormalisableRange<float>(25.0f, 20000.0f, 1.0f, 0.25f), 3200.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("RESONANCE", 1), "Resonance", juce::NormalisableRange<float>(0.707f, 9.0f, 0.01f), 1.3f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("DRIVE", 1), "Drive", 0.0f, 1.0f, 0.28f));
