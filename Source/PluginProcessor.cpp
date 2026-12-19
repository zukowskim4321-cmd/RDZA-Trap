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
