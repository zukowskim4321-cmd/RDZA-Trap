#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

RDZABasicVoice::RDZABasicVoice(std::atomic<float>* cutoffParam, std::atomic<float>* resParam, std::atomic<float>* driveParam, std::atomic<float>* gainParam)
    : cutoffPtr(cutoffParam), resPtr(resParam), drivePtr(driveParam), gainPtr(gainParam)
{
}

bool RDZABasicVoice::canPlaySound(juce::SynthesiserSound* sound)
{
    return dynamic_cast<RDZABasicSound*>(sound) != nullptr;
}

void RDZABasicVoice::prepare(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    ampEnv.setSampleRate(sampleRate);
    ampEnv.setParameters(envParams);

    juce::dsp::ProcessSpec spec { sampleRate, static_cast<juce::uint32>(samplesPerBlock), 1 };
    filter.prepare(spec);
    filter.setType(juce::dsp::StateVariableTPTFilterType::lowpass);

    cutoffSmoothed.reset(sampleRate, 0.02);
    gainSmoothed.reset(sampleRate, 0.01);

    voiceBuffer.setSize(1, samplesPerBlock, false, true, true);
}

void RDZABasicVoice::startNote(int midiNoteNumber, float velocity, juce::SynthesiserSound*, int currentPitchWheelPosition)
{
    currentNoteHz = static_cast<float>(juce::MidiMessage::getMidiNoteInHertz(midiNoteNumber));
    pitchBendSemis = ((currentPitchWheelPosition - 8192) / 8192.0f) * 2.0f;
    noteVelocity = velocity;
    phase = 0.0f;

    filter.reset();
    ampEnv.noteOn();
}

void RDZABasicVoice::stopNote(float, bool allowTailOff)
{
    if (allowTailOff)
        ampEnv.noteOff();
    else
    {
        clearCurrentNote();
        ampEnv.reset();
    }
}

void RDZABasicVoice::pitchWheelMoved(int newPitchWheelValue)
{
    pitchBendSemis = ((newPitchWheelValue - 8192) / 8192.0f) * 2.0f;
}

void RDZABasicVoice::renderNextBlock(juce::AudioBuffer<float>& outputBuffer, int startSample, int numSamples)
{
    if (!isVoiceActive())
        return;

    const int samplesToProcess = std::min(numSamples, voiceBuffer.getNumSamples());

    cutoffSmoothed.setTargetValue(cutoffPtr->load(std::memory_order_relaxed));
    gainSmoothed.setTargetValue(gainPtr->load(std::memory_order_relaxed));
    filter.setResonance(std::clamp(resPtr->load(std::memory_order_relaxed), 0.707f, 10.0f));
    const float drive = 1.0f + (drivePtr->load(std::memory_order_relaxed) * 4.0f);

    const float freq = currentNoteHz * std::exp2(pitchBendSemis / 12.0f);
    const float phaseInc = freq / static_cast<float>(currentSampleRate);

    float* tempPtr = voiceBuffer.getWritePointer(0);

    for (int i = 0; i < samplesToProcess; ++i)
    {
        const float saw = (2.0f * phase) - 1.0f;
        phase += phaseInc;
        if (phase >= 1.0f) phase -= 1.0f;

        const float driven = std::tanh(saw * drive);
        filter.setCutoffFrequency(cutoffSmoothed.getNextValue());
        float filtered = filter.processSample(0, driven);

        if (!std::isfinite(filtered))
        {
            filtered = 0.0f;
            filter.reset();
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
    auto* cutoff = apvts.getRawParameterValue("CUTOFF");
    auto* res = apvts.getRawParameterValue("RESONANCE");
    auto* drive = apvts.getRawParameterValue("DRIVE");
    auto* gain = apvts.getRawParameterValue("MASTER_GAIN");

    for (int i = 0; i < 12; ++i)
        synth.addVoice(new RDZABasicVoice(cutoff, res, drive, gain));

    synth.addSound(new RDZABasicSound());
}

juce::AudioProcessorValueTreeState::ParameterLayout RDZAAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("CUTOFF", 1), "Cutoff",
        juce::NormalisableRange<float>(20.0f, 20000.0f, 1.0f, 0.25f), 3200.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("RESONANCE", 1), "Resonance",
        juce::NormalisableRange<float>(0.707f, 8.0f, 0.01f), 1.2f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("DRIVE", 1), "Drive",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.25f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("MASTER_GAIN", 1), "Master Volume",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.6f));

    return { params.begin(), params.end() };
}

void RDZAAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    synth.setCurrentPlaybackSampleRate(sampleRate);
    for (int i = 0; i < synth.getNumVoices(); ++i)
    {
        if (auto* voice = dynamic_cast<RDZABasicVoice*>(synth.getVoice(i)))
            voice->prepare(sampleRate, samplesPerBlock);
    }
}

void RDZAAudioProcessor::releaseResources() {}

bool RDZAAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void RDZAAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    synth.renderNextBlock(buffer, midiMessages, 0, buffer.getNumSamples());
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
