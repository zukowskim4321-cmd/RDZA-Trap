          #include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>
#include <algorithm>

RDZASynthVoice::RDZASynthVoice(juce::AudioProcessorValueTreeState& state,
                               const juce::AudioBuffer<float>& sampleBuf,
                               const juce::SpinLock& sampleLock)
    : apvts(state), sharedSampleBuffer(sampleBuf), sharedSampleLock(sampleLock)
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
    gainSmoothed.reset(sampleRate, 0.01);

    voiceBuffer.setSize(1, samplesPerBlock, false, true, true);
}

void RDZASynthVoice::startNote(int midiNoteNumber, float velocity, juce::SynthesiserSound*, int currentPitchWheelPosition)
{
    currentMidiNote = midiNoteNumber;
    const float targetHz = static_cast<float>(juce::MidiMessage::getMidiNoteInHertz(midiNoteNumber));
    if (glideCurrentHz <= 20.0f)
        glideCurrentHz = targetHz;
    currentNoteHz = targetHz;

    pitchBendSemis = ((currentPitchWheelPosition - 8192) / 8192.0f) * 2.0f;
    noteVelocity = velocity;
    phase1 = 0.0f;
    phase2 = 0.25f;
    subPhase = 0.0f;
    pitchEnvTime = 0.0f;
    sampleHoldCounter = 0;

    for (int u = 0; u < 7; ++u)
        unisonPhases[(size_t)u] = (float)u * 0.1428f;

    const float startRatio = apvts.getRawParameterValue("SMPL_START")->load();
    {
        const juce::SpinLock::ScopedLockType sl(sharedSampleLock);
        samplePlayPos = startRatio * (double)sharedSampleBuffer.getNumSamples();
    }

    ampEnv.setParameters({
        apvts.getRawParameterValue("ATTACK")->load(),
        apvts.getRawParameterValue("DECAY")->load(),
        apvts.getRawParameterValue("SUSTAIN")->load(),
        apvts.getRawParameterValue("RELEASE")->load()
    });

    filterEnv.setParameters({
        apvts.getRawParameterValue("F_ATTACK")->load(),
        apvts.getRawParameterValue("F_DECAY")->load(),
        apvts.getRawParameterValue("F_SUSTAIN")->load(),
        apvts.getRawParameterValue("F_RELEASE")->load()
    });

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

static float basicOsc(int type, float phase)
{
    switch (type)
    {
        case 0: return std::sin(phase * juce::MathConstants<float>::twoPi);
        case 1: return 2.0f * std::abs(2.0f * (phase - std::floor(phase + 0.5f))) - 1.0f;
        case 2: return (2.0f * phase) - 1.0f;
        default: return (phase < 0.5f) ? 1.0f : -1.0f;
    }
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
    const bool satOn = apvts.getRawParameterValue("SAT_ON")->load() > 0.5f;
    const float drive = satOn ? (1.0f + apvts.getRawParameterValue("DRIVE")->load() * 6.5f) : 1.0f;
    const float detune = apvts.getRawParameterValue("DETUNE")->load();
    const float subLvl = apvts.getRawParameterValue("SUB_LEVEL")->load();

    const float lfo1Rate = apvts.getRawParameterValue("LFO_RATE")->load();
    const float lfo1Depth = apvts.getRawParameterValue("LFO_DEPTH")->load() + (modWheelValue * 0.4f);
    const float lfo2Rate = apvts.getRawParameterValue("LFO2_RATE")->load();
    const float lfo2Depth = apvts.getRawParameterValue("LFO2_DEPTH")->load();

    const int bitDepth = static_cast<int>(apvts.getRawParameterValue("BIT_DEPTH")->load());

    const bool samplerOn = apvts.getRawParameterValue("SMPL_ON")->load() > 0.5f;
    const float smplLenRatio = std::clamp(apvts.getRawParameterValue("SMPL_LENGTH")->load(), 0.05f, 1.0f);
    const float smplPitchSemis = apvts.getRawParameterValue("SMPL_PITCH")->load();
    const bool smplLoop = apvts.getRawParameterValue("SMPL_LOOP")->load() > 0.5f;

    const float z1 = apvts.getRawParameterValue("ZONE1")->load();
    const float z2 = apvts.getRawParameterValue("ZONE2")->load();
    const float z3 = apvts.getRawParameterValue("ZONE3")->load();
    const float z4 = apvts.getRawParameterValue("ZONE4")->load();
    const float synthZoneMix = std::clamp((z1 + z2 + z3) * 0.45f, 0.0f, 1.5f);

    const float masterGain = apvts.getRawParameterValue("MASTER_GAIN")->load();
    gainSmoothed.setTargetValue(masterGain);

    auto fType = juce::dsp::StateVariableTPTFilterType::lowpass;
    if (filterMode == 2) fType = juce::dsp::StateVariableTPTFilterType::bandpass;
    else if (filterMode == 3) fType = juce::dsp::StateVariableTPTFilterType::highpass;

    filter1.setType(fType);
    filter2.setType(fType);
    filter1.setResonance(res);
    filter2.setResonance(res * 0.85f);

    const float pitchMod = apvts.getRawParameterValue("PITCH_WHEEL")->load() * 2.0f + pitchBendSemis;
    const float incLfo1 = lfo1Rate / static_cast<float>(currentSampleRate);
    const float incLfo2 = lfo2Rate / static_cast<float>(currentSampleRate);
    const float dt = 1.0f / static_cast<float>(currentSampleRate);

    const double smplSpeed = std::exp2(((double)(currentMidiNote - 60) + (double)smplPitchSemis + (double)pitchMod) / 12.0);
    const float quantLevels = (bitDepth == 12) ? 64.0f : ((bitDepth == 16) ? 512.0f : 32768.0f);

    float* tempPtr = voiceBuffer.getWritePointer(0);
    constexpr float twoPi = juce::MathConstants<float>::twoPi;

    for (int i = 0; i < samplesToProcess; ++i)
    {
        const float lfo1 = std::sin(lfo1Phase * twoPi);
        lfo1Phase += incLfo1; if (lfo1Phase >= 1.0f) lfo1Phase -= 1.0f;

        const float lfo2 = std::sin(lfo2Phase * twoPi);
        lfo2Phase += incLfo2; if (lfo2Phase >= 1.0f) lfo2Phase -= 1.0f;

        pitchEnvTime += dt;

        float activeHz = currentNoteHz;
        if (engineMode == 3)
        {
            glideCurrentHz += (currentNoteHz - glideCurrentHz) * 0.0028f;
            activeHz = glideCurrentHz * std::exp2((lfo2 * 0.35f) / 12.0f);
        }
        else
        {
            glideCurrentHz = currentNoteHz;
            activeHz = currentNoteHz * std::exp2((lfo2 * lfo2Depth * 1.5f) / 12.0f);
        }

        float punchMult = 1.0f;
        if (engineMode == 0 && pitchEnvTime < 0.045f)
            punchMult = 1.0f + 2.6f * std::exp(-pitchEnvTime * 85.0f);

        const float freq1 = activeHz * punchMult * std::exp2(pitchMod / 12.0f);
        const float freq2 = freq1 * std::exp2((detune * 0.35f) / 12.0f);
        const float subFreq = freq1 * 0.5f;

        const float inc1 = freq1 * dt;
        const float inc2 = freq2 * dt;
        const float incSub = subFreq * dt;

        phase1 += inc1; if (phase1 >= 1.0f) phase1 -= 1.0f;
        phase2 += inc2; if (phase2 >= 1.0f) phase2 -= 1.0f;
        subPhase += incSub; if (subPhase >= 1.0f) subPhase -= 1.0f;

        float engineSample = 0.0f;

        switch (engineMode)
        {
            case 0:
            {
                float s = std::sin(phase1 * twoPi) * 0.85f + std::sin(subPhase * twoPi) * subLvl;
                engineSample = std::tanh(s * 1.8f);
                break;
            }
            case 1:
            {
                float modIdx = 3.2f * std::exp(-pitchEnvTime * 5.5f) + 0.25f;
                float mod = std::sin(phase1 * 3.5f * twoPi) * modIdx;
                engineSample = std::sin(phase1 * twoPi + mod) * 0.75f + std::sin(phase1 * 2.0f * twoPi) * 0.25f;
                break;
            }
            case 2:
            {
                float hammer = (pitchEnvTime < 0.012f) ? (std::sin(pitchEnvTime * 4200.0f) * 0.45f) : 0.0f;
                float body = std::sin(phase1 * twoPi) * 0.65f
                           + std::sin(phase1 * 2.0f * twoPi) * 0.25f * std::exp(-pitchEnvTime * 2.5f)
                           + std::sin(phase1 * 3.0f * twoPi) * 0.12f * std::exp(-pitchEnvTime * 4.5f);
                engineSample = (body + hammer) * (1.0f + 0.15f * lfo1);
                break;
            }
            case 3:
            {
                engineSample = std::sin(phase1 * twoPi) * 0.75f + basicOsc(1, phase2) * 0.25f;
                break;
            }
            case 4:
            {
                float sum = 0.0f;
                const float spreads[7] = { -0.45f, -0.28f, -0.12f, 0.0f, 0.12f, 0.28f, 0.45f };
                for (int u = 0; u < 7; ++u)
                {
                    float uInc = inc1 * std::exp2((spreads[u] * (0.15f + detune)) / 12.0f);
                    unisonPhases[(size_t)u] += uInc;
                    if (unisonPhases[(size_t)u] >= 1.0f) unisonPhases[(size_t)u] -= 1.0f;
                    sum += basicOsc(waveType, unisonPhases[(size_t)u]);
                }
                engineSample = (sum / 4.2f) + std::sin(subPhase * twoPi) * subLvl * 0.5f;
                break;
            }
            case 5:
            {
                float rot = 1.0f + 0.22f * std::sin(lfo1Phase * twoPi * 2.5f);
                engineSample = (0.45f * std::sin(phase1 * twoPi)
                              + 0.30f * std::sin(phase1 * 2.0f * twoPi)
                              + 0.22f * std::sin(phase1 * 3.0f * twoPi)
                              + 0.18f * std::sin(phase1 * 4.0f * twoPi)
                              + 0.10f * std::sin(phase1 * 6.0f * twoPi)) * rot;
                break;
            }
            case 6:
            {
                float saw = basicOsc(2, phase1) * 0.5f + basicOsc(2, phase2) * 0.5f;
                float formant = std::sin(phase1 * 4.0f * twoPi) * 0.35f + std::sin(phase1 * 7.0f * twoPi) * 0.20f;
                engineSample = saw * 0.65f + formant;
                break;
            }
            default:
            {
                if (++sampleHoldCounter >= 4)
                {
                    sampleHoldCounter = 0;
                    sampleHoldVal = basicOsc(waveType, phase1) * 0.6f + std::sin(subPhase * twoPi) * subLvl;
                }
                engineSample = std::round(sampleHoldVal * 48.0f) / 48.0f;
                break;
            }
        }

        float raw = engineSample * synthZoneMix;

        if (samplerOn)
        {
            const juce::SpinLock::ScopedTryLockType sl(sharedSampleLock);
            if (sl.isLocked() && sharedSampleBuffer.getNumSamples() > 1)
            {
                int maxIdx = std::max(1, (int)(sharedSampleBuffer.getNumSamples() * smplLenRatio));
                int idx = (int)samplePlayPos;
                if (idx < maxIdx)
                {
                    raw += sharedSampleBuffer.getSample(0, idx) * z4 * 1.25f;
                    samplePlayPos += smplSpeed;
                    if (samplePlayPos >= (double)maxIdx && smplLoop)
                        samplePlayPos = 0.0;
                }
            }
        }

        if (bitDepth < 24)
            raw = std::round(raw * quantLevels) / quantLevels;

        const float driven = std::tanh(raw * drive);

        const float fEnvVal = filterEnv.getNextSample();
        const float modCutoff = std::clamp(baseCutoff * (1.0f + lfo1 * lfo1Depth * 0.75f + fEnvVal * 0.65f), 25.0f, 19500.0f);
        filter1.setCutoffFrequency(modCutoff);
        float filtered = filter1.processSample(0, driven);

        if (filterMode == 0)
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
    formatManager.registerBasicFormats();
    buildDefaultBuiltinSample();

    for (int i = 0; i < 16; ++i)
        stepEnabled[(size_t)i].store(i % 2 == 0 || i == 7 || i == 11 || i == 15);

    for (int i = 0; i < 12; ++i)
        synth.addVoice(new RDZASynthVoice(apvts, sampleBuffer, sampleLock));

    synth.addSound(new RDZASynthSound());

    build300Presets();
    loadPresetByIndex(0);
}

void RDZAAudioProcessor::buildDefaultBuiltinSample()
{
    const juce::SpinLock::ScopedLockType sl(sampleLock);
    const int len = 44100 * 2;
    sampleBuffer.setSize(1, len);
    auto* ptr = sampleBuffer.getWritePointer(0);

    for (int i = 0; i < len; ++i)
    {
        double t = (double)i / 44100.0;
        double env = std::exp(-t * 1.8);
        double chord = std::sin(2.0 * juce::MathConstants<double>::pi * 220.0 * t) * 0.45
                     + std::sin(2.0 * juce::MathConstants<double>::pi * 261.63 * t) * 0.35
                     + std::sin(2.0 * juce::MathConstants<double>::pi * 329.63 * t) * 0.30
                     + std::sin(2.0 * juce::MathConstants<double>::pi * 392.00 * t) * 0.25;
        double grit = std::sin(t * 9500.0) * 0.04;
        double s = (chord + grit) * env;
        ptr[i] = static_cast<float>(std::round(s * 64.0) / 64.0);
    }
}

bool RDZAAudioProcessor::loadSampleFromFile(const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (reader == nullptr)
        return false;

    const int maxSamples = static_cast<int>(std::min<juce::int64>(reader->lengthInSamples, (juce::int64)(reader->sampleRate * 5.0)));
    if (maxSamples <= 0)
        return false;

    juce::AudioBuffer<float> tempBuf(1, maxSamples);
    reader->read(&tempBuf, 0, maxSamples, 0, true, false);

    {
        const juce::SpinLock::ScopedLockType sl(sampleLock);
        sampleBuffer = std::move(tempBuf);
        loadedSampleName = file.getFileNameWithoutExtension().toUpperCase();
    }

    if (auto* p = apvts.getParameter("SMPL_ON"))
        p->setValueNotifyingHost(1.0f);

    return true;
}

void RDZAAudioProcessor::getWaveformPreview(std::vector<float>& minMaxOut, int numPoints) const
{
    minMaxOut.assign((size_t)numPoints, 0.0f);
    const juce::SpinLock::ScopedTryLockType sl(sampleLock);
    if (!sl.isLocked() || sampleBuffer.getNumSamples() <= 1 || numPoints <= 0)
        return;

    const int total = sampleBuffer.getNumSamples();
    const int step = std::max(1, total / numPoints);
    const auto* ptr = sampleBuffer.getReadPointer(0);

    for (int i = 0; i < numPoints; ++i)
    {
        int start = i * step;
        int end = std::min(total, start + step);
        float peak = 0.0f;
        for (int s = start; s < end; ++s)
            peak = std::max(peak, std::abs(ptr[s]));
        minMaxOut[(size_t)i] = peak;
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout RDZAAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID("ENGINE_MODE", 1), "Engine", 0, 7, 0));
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID("WAVEFORM", 1), "Waveform", 0, 3, 2));
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID("FILTER_TYPE", 1), "Filter Mode", 0, 4, 0));
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID("BIT_DEPTH", 1), "Bit Depth", 12, 24, 16));

    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("SMPL_ON", 1), "Sampler On", false));
    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("SMPL_LOOP", 1), "Sampler Loop", false));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("SMPL_START", 1), "Sampler Start", 0.0f, 0.9f, 0.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("SMPL_LENGTH", 1), "Sampler Length", 0.05f, 1.0f, 1.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("SMPL_PITCH", 1), "Sampler Pitch", -24.0f, 24.0f, 0.0f));

    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("SAT_ON", 1), "Saturation On", true));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("CUTOFF", 1), "Cutoff", juce::NormalisableRange<float>(25.0f, 20000.0f, 1.0f, 0.25f), 3200.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("RESONANCE", 1), "Resonance", juce::NormalisableRange<float>(0.707f, 9.0f, 0.01f), 1.3f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("DRIVE", 1), "Drive", 0.0f, 1.0f, 0.32f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("SUB_LEVEL", 1), "Sub Osc", 0.0f, 1.0f, 0.45f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("DETUNE", 1), "Detune", 0.0f, 1.0f, 0.18f));

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("ATTACK", 1), "Attack", 0.001f, 2.0f, 0.005f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("DECAY", 1), "Decay", 0.01f, 3.0f, 0.35f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("SUSTAIN", 1), "Sustain", 0.0f, 1.0f, 0.72f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("RELEASE", 1), "Release", 0.01f, 4.0f, 0.30f));

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("F_ATTACK", 1), "Filter Attack", 0.001f, 2.0f, 0.01f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("F_DECAY", 1), "Filter Decay", 0.01f, 3.0f, 0.40f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("F_SUSTAIN", 1), "Filter Sustain", 0.0f, 1.0f, 0.30f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("F_RELEASE", 1), "Filter Release", 0.01f, 4.0f, 0.25f));

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("LFO_RATE", 1), "LFO 1 Rate", 0.1f, 20.0f, 2.5f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("LFO_DEPTH", 1), "LFO 1 Depth", 0.0f, 1.0f, 0.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("LFO2_RATE", 1), "LFO 2 Rate", 0.1f, 20.0f, 4.5f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("LFO2_DEPTH", 1), "LFO 2 Depth", 0.0f, 1.0f, 0.0f));

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("CHORUS_MIX", 1), "Chorus Mix", 0.0f, 1.0f, 0.15f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("DELAY_MIX", 1), "Delay Mix", 0.0f, 1.0f, 0.12f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("REVERB_MIX", 1), "Reverb Mix", 0.0f, 1.0f, 0.18f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("SHIMMER_MIX", 1), "Shimmer", 0.0f, 1.0f, 0.0f));

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("ZONE1", 1), "Zone 1", 0.0f, 1.0f, 0.85f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("ZONE2", 1), "Zone 2", 0.0f, 1.0f, 0.65f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("ZONE3", 1), "Zone 3", 0.0f, 1.0f, 0.45f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("ZONE4", 1), "Zone 4", 0.0f, 1.0f, 0.75f));

    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("ARP_ON", 1), "Arp/Seq On", false));
    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("ARP_HOLD", 1), "Arp Hold", false));
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID("ARP_OCTAVE", 1), "Arp Octave", 1, 4, 2));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("ARP_GATE", 1), "Arp Gate", 0.1f, 1.0f, 0.65f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("ARP_SWING", 1), "Arp Swing", 0.0f, 0.5f, 0.08f));

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("PITCH_WHEEL", 1), "Pitch Wheel", -1.0f, 1.0f, 0.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("MOD_WHEEL", 1), "Mod Wheel", 0.0f, 1.0f, 0.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("MASTER_GAIN", 1), "Master Volume", 0.0f, 1.0f, 0.68f));

    return { p.begin(), p.end() };
}
void RDZAAudioProcessor::build300Presets()
{
    presets.clear();

    struct FolderDef {
        juce::String folderName;
        std::vector<juce::String> titles;
        int engine;
        int wave;
        float cutMin, cutMax;
        float res, drive, sub, detune;
        float att, dec, sus, rel;
        float chorus, delay, rev, shim;
        int bits;
        bool useSampler;
    };

    const std::vector<FolderDef> folders = {
        { "01. TRAP & 808 SUBS",
          { "METRO SUB 808", "SPINZ 808 HEAVY", "ZAYTOVEN DIST 808", "SOUTHSIDE PUNCH 808", "LEX LUGER BOOM", "RUSTY OXIDE SUB", "PIERRE SLIDE 808", "TM88 THUNDER BASS", "808 MAFIA RUMBLE", "ATLANTA LOW END" },
          0, 0, 340.0f, 820.0f, 1.35f, 0.65f, 0.92f, 0.08f, 0.002f, 0.85f, 0.28f, 0.42f, 0.05f, 0.0f, 0.08f, 0.0f, 16, false },

        { "02. HIP-HOP & BOOM BAP",
          { "J DILLA DUSTY KEYS", "PETE ROCK SP1200", "PREMIER CHOP PAD", "MOBB DEEP NOCTURNE", "WU-TANG GRITTY SOUL", "NAS ILLMATIC RHODES", "ALCHEMIST VINYL LOOP", "HAVOC DARK PIANO", "9TH WONDER WARMTH", "MADLIB LO-FI CHORD" },
          2, 1, 1500.0f, 3600.0f, 1.15f, 0.35f, 0.35f, 0.22f, 0.012f, 0.48f, 0.62f, 0.38f, 0.28f, 0.18f, 0.28f, 0.0f, 12, false },

        { "03. DRILL & DARK BELLS",
          { "UK DRILL FM BELL", "POP SMOKE GHOST BELL", "TRAVIS DARK CHIME", "CATHEDRAL RUST BELL", "ICE COLD FM PLUCK", "HAUNTED MUSIC BOX", "LONDON FOG BELL", "NIGHTMARE CELESTA", "STEEL TUBULAR BELL", "SHADOW FM PLUCK" },
          1, 0, 3200.0f, 8800.0f, 1.65f, 0.28f, 0.20f, 0.30f, 0.003f, 0.65f, 0.12f, 0.72f, 0.35f, 0.38f, 0.48f, 0.25f, 16, false },

        { "04. WEST COAST & G-FUNK",
          { "DR DRE G-FUNK WHISTLE", "SNOOP DOGG WORM LEAD", "COMPTON HIGH SINE", "WARREN G REGULATE", "DEATH ROW GLIDE", "CALI SUNSET LEAD", "NATE DOGG MOOG BASS", "LOWRIDER SAW LEAD", "LONG BEACH SYNTH", "CHRONICLES LEAD" },
          3, 0, 3800.0f, 9600.0f, 2.20f, 0.30f, 0.25f, 0.18f, 0.020f, 0.30f, 0.88f, 0.28f, 0.32f, 0.28f, 0.22f, 0.0f, 24, false },

        { "05. DETROIT & TRAP LEADS",
          { "FUTURE TOXIC UNISON", "LIL BABY STREET SAW", "YOUNG THUG ACID", "CARTI RAGE 7X LEAD", "DETROIT SCAMMER LEAD", "ICEWEAR VEXX SYNTH", "POLIVOKS SCREAMER", "RUSTY SAWTOOTH 7X", "CORRODED SQUARE", "HYPER TRAP UNISON" },
          4, 2, 4500.0f, 13500.0f, 2.75f, 0.55f, 0.45f, 0.52f, 0.006f, 0.35f, 0.80f, 0.25f, 0.45f, 0.30f, 0.30f, 0.10f, 16, false },

        { "06. V-PIANO & LO-FI KEYS",
          { "ZAYTOVEN TRAP PIANO", "FANTOM V-PIANO DARK", "RUSTY UPRIGHT PIANO", "TAPE WOBBLE KEYS", "BROKEN HAMMER PIANO", "MIDNIGHT GRAND EX", "DETROIT PIANO STAB", "OLD SCHOOL ELECTRIC", "WARM TINE KEYS", "CHAMBER PIANO" },
          2, 1, 2400.0f, 6200.0f, 1.10f, 0.22f, 0.20f, 0.16f, 0.004f, 0.65f, 0.42f, 0.45f, 0.25f, 0.20f, 0.35f, 0.0f, 24, false },

        { "07. VTW ORGAN & BRASS",
          { "VTW GOSPEL ORGAN", "DIRTY B3 DRAWBAR", "ROTOR LESLIE ORGAN", "DARK CHURCH ORGAN", "808 MAFIA BRASS 7X", "TRAP SYMPHONY HORN", "RICK ROSS ORCHESTRA", "HEAVY STAB BRASS", "ROYAL TRAP HORN", "STEEL BRASS SECTION" },
          5, 2, 2800.0f, 7200.0f, 1.40f, 0.38f, 0.45f, 0.35f, 0.025f, 0.40f, 0.85f, 0.32f, 0.40f, 0.22f, 0.42f, 0.0f, 24, false },

        { "08. DARK PADS & CHOIRS",
          { "DARK CHOIR FORMANT", "HAUNTED VOCAL PAD", "TRAV ASTROWORLD PAD", "SHIMMER HEAVEN PAD", "RUSTY INDUSTRIAL DRONE", "POST APOCALYPSE PAD", "DEEP SPACE STRINGS", "TOXIC MIST PAD", "NOCTURNE SYMPHONY", "ETHEREAL EX PAD" },
          6, 2, 1300.0f, 3400.0f, 1.25f, 0.20f, 0.30f, 0.55f, 0.42f, 0.90f, 0.88f, 1.10f, 0.55f, 0.35f, 0.65f, 0.45f, 24, false },

        { "09. 12-BIT SAMPLER CHOPS",
          { "MPC60 SOUL CHOP", "SP1200 GRITTY SAMPLE", "12-BIT PITCHED CHORD", "VINYL DUST SAMPLE", "LO-FI CHOP ENGINE", "AKAI S950 TEXTURE", "RUSTY TAPE SAMPLER", "HYBRID SYNTH + SMPL", "CRUNCHY 12-BIT HIT", "SAMPLER LOOP MODE" },
          7, 1, 2600.0f, 6800.0f, 1.30f, 0.35f, 0.25f, 0.15f, 0.008f, 0.50f, 0.70f, 0.35f, 0.20f, 0.25f, 0.30f, 0.0f, 12, true },

        { "10. ARPS & SEQUENCES",
          { "MINILOGUE XD ARP", "TRAP FM PLUCK ARP", "DARK DRILL SEQUENCE", "ACID 303 RUNNER", "CYBERPUNK STEP ARP", "HYPNOTIC BELL ARP", "FAST 1/16TH BASS", "NOCTURNE ARP EX", "RUSTY PULSE SEQ", "SPACE PLUCK ARP" },
          1, 3, 3200.0f, 9200.0f, 2.20f, 0.34f, 0.30f, 0.28f, 0.003f, 0.28f, 0.40f, 0.22f, 0.30f, 0.40f, 0.35f, 0.15f, 16, false }
    };

    juce::Random rng(8082026);
    for (size_t f = 0; f < folders.size(); ++f)
    {
        const auto& fd = folders[f];
        for (int i = 0; i < 30; ++i)
        {
            RDZAPreset pr;
            pr.category = fd.folderName;
            juce::String baseTitle = fd.titles[(size_t)(i % (int)fd.titles.size())];
            int variant = (i / (int)fd.titles.size()) + 1;
            pr.name = (variant == 1) ? baseTitle : (baseTitle + " V" + juce::String(variant));

            pr.engineMode = fd.engine;
            pr.waveform = fd.wave;
            pr.filterType = (f == 4 && i % 4 == 0) ? 2 : 0;
            pr.cutoff = fd.cutMin + rng.nextFloat() * (fd.cutMax - fd.cutMin);
            pr.resonance = std::clamp(fd.res + (rng.nextFloat() - 0.5f) * 0.6f, 0.8f, 6.0f);
            pr.drive = std::clamp(fd.drive + (rng.nextFloat() - 0.5f) * 0.2f, 0.05f, 0.95f);
            pr.subLevel = fd.sub;
            pr.detune = fd.detune;
            pr.attack = fd.att;
            pr.decay = fd.dec;
            pr.sustain = fd.sus;
            pr.release = fd.rel;
            pr.chorusMix = fd.chorus;
            pr.delayMix = fd.delay;
            pr.reverbMix = fd.rev;
            pr.shimmerMix = fd.shim;
            pr.bitDepth = fd.bits;
            pr.samplerOn = fd.useSampler;

            presets.push_back(pr);
        }
    }
}

void RDZAAudioProcessor::loadPresetByIndex(int index)
{
    if (presets.empty()) return;
    currentPresetIndex = (index + (int)presets.size()) % (int)presets.size();
    const auto& pr = presets[(size_t)currentPresetIndex];

    auto setParam = [this](const juce::String& id, float realVal)
    {
        if (auto* param = apvts.getParameter(id))
            param->setValueNotifyingHost(param->convertTo0to1(realVal));
    };

    setParam("ENGINE_MODE", (float)pr.engineMode);
    setParam("WAVEFORM", (float)pr.waveform);
    setParam("FILTER_TYPE", (float)pr.filterType);
    setParam("CUTOFF", pr.cutoff);
    setParam("RESONANCE", pr.resonance);
    setParam("DRIVE", pr.drive);
    setParam("SUB_LEVEL", pr.subLevel);
    setParam("DETUNE", pr.detune);
    setParam("ATTACK", pr.attack);
    setParam("DECAY", pr.decay);
    setParam("SUSTAIN", pr.sustain);
    setParam("RELEASE", pr.release);
    setParam("LFO_RATE", pr.lfoRate);
    setParam("LFO_DEPTH", pr.lfoDepth);
    setParam("CHORUS_MIX", pr.chorusMix);
    setParam("DELAY_MIX", pr.delayMix);
    setParam("REVERB_MIX", pr.reverbMix);
    setParam("SHIMMER_MIX", pr.shimmerMix);
    setParam("BIT_DEPTH", (float)pr.bitDepth);
    if (pr.samplerOn) setParam("SMPL_ON", 1.0f);
}
void RDZAAudioProcessor::nextPreset() { loadPresetByIndex(currentPresetIndex + 1); }
void RDZAAudioProcessor::prevPreset() { loadPresetByIndex(currentPresetIndex - 1); }

void RDZAAudioProcessor::randomizeCurrentPatch()
{
    juce::Random r;
    loadPresetByIndex(r.nextInt((int)presets.size()));
}

int RDZAAudioProcessor::getNumPrograms() { return (int)presets.size(); }
int RDZAAudioProcessor::getCurrentProgram() { return currentPresetIndex; }
void RDZAAudioProcessor::setCurrentProgram(int index) { loadPresetByIndex(index); }
const juce::String RDZAAudioProcessor::getProgramName(int index)
{
    if (index >= 0 && index < (int)presets.size())
        return presets[(size_t)index].name;
    return "Init";
}

void RDZAAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    sampleRateHz = sampleRate;
    synth.setCurrentPlaybackSampleRate(sampleRate);
    for (int i = 0; i < synth.getNumVoices(); ++i)
    {
        if (auto* voice = dynamic_cast<RDZASynthVoice*>(synth.getVoice(i)))
            voice->prepare(sampleRate, samplesPerBlock);
    }

    juce::dsp::ProcessSpec stereoSpec { sampleRate, static_cast<juce::uint32>(samplesPerBlock), 2 };
    chorus.prepare(stereoSpec);
    chorus.setRate(1.2f);
    chorus.setDepth(0.25f);
    chorus.setCentreDelay(7.0f);
    chorus.setFeedback(0.2f);

    reverb.prepare(stereoSpec);
    delayBuffer.setSize(2, static_cast<int>(sampleRate * 2.0), false, true, true);
    delayWritePos = 0;
}

void RDZAAudioProcessor::releaseResources() {}

bool RDZAAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void RDZAAudioProcessor::processArpeggiator(juce::MidiBuffer& midiMessages, int numSamples)
{
    const bool arpOn = apvts.getRawParameterValue("ARP_ON")->load() > 0.5f;
    const bool holdOn = apvts.getRawParameterValue("ARP_HOLD")->load() > 0.5f;

    if (!arpOn)
    {
        arpPlaying.store(false);
        return;
    }

    juce::MidiBuffer passthrough;
    for (const auto metadata : midiMessages)
    {
        const auto msg = metadata.getMessage();
        if (msg.isNoteOn())
        {
            if (std::find(heldNotes.begin(), heldNotes.end(), msg.getNoteNumber()) == heldNotes.end())
                heldNotes.push_back(msg.getNoteNumber());
        }
        else if (msg.isNoteOff() && !holdOn)
        {
            heldNotes.erase(std::remove(heldNotes.begin(), heldNotes.end(), msg.getNoteNumber()), heldNotes.end());
        }
        else if (!msg.isNoteOnOrOff())
        {
            passthrough.addEvent(msg, metadata.samplePosition);
        }
    }

    midiMessages.swapWith(passthrough);

    if (heldNotes.empty())
    {
        arpPlaying.store(false);
        if (lastPlayedArpNote >= 0)
        {
            midiMessages.addEvent(juce::MidiMessage::noteOff(1, lastPlayedArpNote), 0);
            lastPlayedArpNote = -1;
        }
        return;
    }

    arpPlaying.store(true);

    double bpm = 135.0;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm())
                bpm = *b;
        }
    }

    const int octaves = static_cast<int>(apvts.getRawParameterValue("ARP_OCTAVE")->load());
    const float gate = apvts.getRawParameterValue("ARP_GATE")->load();
    const double samplesPer16th = (sampleRateHz * 60.0 / bpm) / 4.0;

    for (int s = 0; s < numSamples; ++s)
    {
        stepSampleCounter += 1.0;
        if (stepSampleCounter >= samplesPer16th)
        {
            stepSampleCounter -= samplesPer16th;
            int nextStep = (currentArpStep.load() + 1) % 16;
            currentArpStep.store(nextStep);

            if (lastPlayedArpNote >= 0)
            {
                midiMessages.addEvent(juce::MidiMessage::noteOff(1, lastPlayedArpNote), s);
                lastPlayedArpNote = -1;
            }

            if (stepEnabled[(size_t)nextStep].load())
            {
                std::sort(heldNotes.begin(), heldNotes.end());
                int noteIdx = nextStep % (int)heldNotes.size();
                int octShift = (nextStep / (int)heldNotes.size()) % std::max(1, octaves);
                int midiNote = std::clamp(heldNotes[(size_t)noteIdx] + (octShift * 12), 24, 108);

                midiMessages.addEvent(juce::MidiMessage::noteOn(1, midiNote, (juce::uint8)110), s);
                lastPlayedArpNote = midiNote;
            }
        }
        else if (lastPlayedArpNote >= 0 && stepSampleCounter >= samplesPer16th * gate)
        {
            midiMessages.addEvent(juce::MidiMessage::noteOff(1, lastPlayedArpNote), s);
            lastPlayedArpNote = -1;
        }
    }
}

void RDZAAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    keyboardState.processNextMidiBuffer(midiMessages, 0, buffer.getNumSamples(), true);
    processArpeggiator(midiMessages, buffer.getNumSamples());

    synth.renderNextBlock(buffer, midiMessages, 0, buffer.getNumSamples());

    const float chorusMix = apvts.getRawParameterValue("CHORUS_MIX")->load();
    if (chorusMix > 0.01f)
    {
        chorus.setMix(chorusMix);
        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> ctx(block);
        chorus.process(ctx);
    }

    const float delayMix = apvts.getRawParameterValue("DELAY_MIX")->load();
    if (delayMix > 0.01f && delayBuffer.getNumSamples() > 0)
    {
        const int delaySamples = static_cast<int>(sampleRateHz * 0.375);
        const int bufLen = delayBuffer.getNumSamples();
        auto* left = buffer.getWritePointer(0);
        auto* right = buffer.getWritePointer(1);
        auto* dL = delayBuffer.getWritePointer(0);
        auto* dR = delayBuffer.getWritePointer(1);

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            int readPos = (delayWritePos - delaySamples + bufLen) % bufLen;
            float tapL = dL[readPos];
            float tapR = dR[readPos];

            dL[delayWritePos] = left[i] + tapR * 0.42f;
            dR[delayWritePos] = right[i] + tapL * 0.42f;

            left[i] += tapL * delayMix;
            right[i] += tapR * delayMix;

            delayWritePos = (delayWritePos + 1) % bufLen;
        }
    }

    const float revMix = apvts.getRawParameterValue("REVERB_MIX")->load();
    if (revMix > 0.01f)
    {
        juce::dsp::Reverb::Parameters rp;
        rp.roomSize = 0.72f;
        rp.damping = 0.35f;
        rp.wetLevel = revMix * 0.65f;
        rp.dryLevel = 1.0f;
        rp.width = 1.0f;
        reverb.setParameters(rp);

        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> ctx(block);
        reverb.process(ctx);
    }

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        auto* ptr = buffer.getWritePointer(ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            ptr[i] = std::tanh(ptr[i]);
    }
}

void RDZAAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void RDZAAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xmlState));
}

juce::AudioProcessorEditor* RDZAAudioProcessor::createEditor()
{
    return new RDZAAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RDZAAudioProcessor();
}

