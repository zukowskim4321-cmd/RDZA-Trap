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

    if (engineMode == 0)
        s = std::tanh(s * 1.35f);
    else if (engineMode == 2)
        s = std::sin(s * 2.4f);
    else if (engineMode == 3)
        s = 0.7f * s + 0.3f * std::sin(phase * 3.0f * juce::MathConstants<float>::twoPi);
    else if (engineMode == 4)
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

        if (bitDepth < 24)
            raw = std::round(raw * quantLevels) / quantLevels;

        const float driven = std::tanh(raw * drive);

        const float fEnvVal = filterEnv.getNextSample();
        const float modCutoff = std::clamp(baseCutoff * (1.0f + lfoVal * lfoDepth * 0.75f + fEnvVal * 0.65f), 25.0f, 19500.0f);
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
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("SUB_LEVEL", 1), "Sub Osc", 0.0f, 1.0f, 0.4f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("DETUNE", 1), "Detune", 0.0f, 1.0f, 0.15f));

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("ATTACK", 1), "Attack", 0.001f, 2.0f, 0.005f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("DECAY", 1), "Decay", 0.01f, 3.0f, 0.35f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("SUSTAIN", 1), "Sustain", 0.0f, 1.0f, 0.72f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("RELEASE", 1), "Release", 0.01f, 4.0f, 0.30f));

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("F_ATTACK", 1), "Filter Attack", 0.001f, 2.0f, 0.01f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("F_DECAY", 1), "Filter Decay", 0.01f, 3.0f, 0.40f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("F_SUSTAIN", 1), "Filter Sustain", 0.0f, 1.0f, 0.30f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("F_RELEASE", 1), "Filter Release", 0.01f, 4.0f, 0.25f));

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("LFO_RATE", 1), "LFO Rate", 0.1f, 20.0f, 2.5f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("LFO_DEPTH", 1), "LFO Depth", 0.0f, 1.0f, 0.0f));

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("CHORUS_MIX", 1), "Chorus Mix", 0.0f, 1.0f, 0.15f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("DELAY_MIX", 1), "Delay Mix", 0.0f, 1.0f, 0.12f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("REVERB_MIX", 1), "Reverb Mix", 0.0f, 1.0f, 0.18f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("SHIMMER_MIX", 1), "Shimmer", 0.0f, 1.0f, 0.0f));

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("ZONE1", 1), "Zone 1", 0.0f, 1.0f, 0.85f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("ZONE2", 1), "Zone 2", 0.0f, 1.0f, 0.65f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("ZONE3", 1), "Zone 3", 0.0f, 1.0f, 0.45f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("ZONE4", 1), "Zone 4", 0.0f, 1.0f, 0.50f));

    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("ARP_ON", 1), "Arp/Seq On", false));
    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("ARP_HOLD", 1), "Arp Hold", false));
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID("ARP_OCTAVE", 1), "Arp Octave", 1, 4, 2));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("ARP_GATE", 1), "Arp Gate", 0.1f, 1.0f, 0.65f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("ARP_SWING", 1), "Arp Swing", 0.0f, 0.5f, 0.08f));

    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("PITCH_WHEEL", 1), "Pitch Wheel", -1.0f, 1.0f, 0.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("MOD_WHEEL", 1), "Mod Wheel", 0.0f, 1.0f, 0.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("MASTER_GAIN", 1), "Master Volume", 0.0f, 1.0f, 0.65f));

    return { p.begin(), p.end() };
}
void RDZAAudioProcessor::build300Presets()
{
    presets.clear();
    const std::vector<juce::String> cats = {
        "808 & SUB BASS", "DETROIT LEADS", "BOOM BAP KEYS", "WEST COAST",
        "DARK PADS", "PLUCKED & BELLS", "BRASS & STABS", "STRINGS EX",
        "ACID & POLIVOKS", "INDUSTRIAL FX", "12-BIT SAMPLER", "V-PIANO EX",
        "VTW ORGAN", "N/ZYME WAVETABLE", "VOCODER TONES", "ARPS & SEQUENCES", "DRILL & TRAP"
    };

    const std::vector<juce::String> adjs = {
        "RUSTY", "TOXIC", "CORRODED", "HEAVY", "DARK", "ANALOG", "DIRTY",
        "GRITTY", "STEEL", "IRON", "COPPER", "ACID", "DEEP", "RAW", "VINTAGE", "NOCTURNE", "SUB", "OXIDE"
    };

    const std::vector<juce::String> nouns = {
        "808", "BASS", "LEAD", "KEYS", "PAD", "PLUCK", "BELL", "BRASS",
        "STRING", "CHORD", "ARP", "WAVE", "ORGAN", "PIANO", "VOICE", "DRONE", "STAB"
    };

    juce::Random rng(8082026);
    for (int i = 0; i < 300; ++i)
    {
        RDZAPreset pr;
        int catIdx = i % (int)cats.size();
        pr.category = cats[(size_t)catIdx];
        pr.name = adjs[(size_t)(i % adjs.size())] + " " + nouns[(size_t)((i / 3) % nouns.size())];

        pr.engineMode = catIdx % 5;
        pr.waveform = (catIdx == 0) ? 0 : ((catIdx % 3) + 1);
        pr.filterType = (catIdx == 8) ? 2 : 0;

        if (catIdx == 0 || catIdx == 16)
        {
            pr.cutoff = 420.0f + rng.nextFloat() * 850.0f;
            pr.resonance = 1.1f + rng.nextFloat() * 1.4f;
            pr.drive = 0.35f + rng.nextFloat() * 0.45f;
            pr.subLevel = 0.75f;
            pr.attack = 0.002f;
            pr.decay = 0.65f + rng.nextFloat() * 0.8f;
            pr.sustain = 0.25f;
            pr.release = 0.35f;
            pr.bitDepth = 16;
        }
        else if (catIdx == 4 || catIdx == 7)
        {
            pr.cutoff = 1400.0f + rng.nextFloat() * 3500.0f;
            pr.resonance = 1.0f + rng.nextFloat() * 1.5f;
            pr.drive = 0.15f;
            pr.detune = 0.45f;
            pr.attack = 0.35f + rng.nextFloat() * 0.65f;
            pr.decay = 0.8f;
            pr.sustain = 0.85f;
            pr.release = 0.95f;
            pr.chorusMix = 0.45f;
            pr.reverbMix = 0.55f;
            pr.shimmerMix = 0.35f;
        }
        else
        {
            pr.cutoff = 1800.0f + rng.nextFloat() * 9500.0f;
            pr.resonance = 1.2f + rng.nextFloat() * 3.8f;
            pr.drive = 0.20f + rng.nextFloat() * 0.40f;
            pr.detune = 0.10f + rng.nextFloat() * 0.35f;
            pr.attack = 0.005f + rng.nextFloat() * 0.04f;
            pr.decay = 0.25f + rng.nextFloat() * 0.45f;
            pr.sustain = 0.55f;
            pr.release = 0.25f;
            pr.delayMix = 0.22f;
            pr.reverbMix = 0.25f;
            pr.bitDepth = (catIdx == 10 || catIdx == 2) ? 12 : 24;
        }
        presets.push_back(pr);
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
}

void RDZAAudioProcessor::nextPreset() { loadPresetByIndex(currentPresetIndex + 1); }
void RDZAAudioProcessor::prevPreset() { loadPresetByIndex(currentPresetIndex - 1); }

void RDZAAudioProcessor::nextCategory()
{
    if (presets.empty()) return;
    const auto currentCat = presets[(size_t)currentPresetIndex].category;
    for (int offset = 1; offset < (int)presets.size(); ++offset)
    {
        int idx = (currentPresetIndex + offset) % (int)presets.size();
        if (presets[(size_t)idx].category != currentCat)
        {
            loadPresetByIndex(idx);
            return;
        }
    }
}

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

    float peakL = 0.0f, peakR = 0.0f;
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        auto* ptr = buffer.getWritePointer(ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            ptr[i] = std::tanh(ptr[i]);
            float a = std::abs(ptr[i]);
            if (ch == 0) peakL = std::max(peakL, a);
            else peakR = std::max(peakR, a);
        }
    }
    outputLevelL.store(peakL);
    outputLevelR.store(peakR);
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

