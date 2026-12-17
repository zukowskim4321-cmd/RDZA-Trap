#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

struct RDZABasicSound : public juce::SynthesiserSound
{
    bool appliesToNote(int) override { return true; }
    bool appliesToChannel(int) override { return true; }
};

class RDZABasicVoice : public juce::SynthesiserVoice
{
public:
    RDZABasicVoice(std::atomic<float>* cutoffParam, std::atomic<float>* resParam, std::atomic<float>* driveParam, std::atomic<float>* gainParam);

    bool canPlaySound(juce::SynthesiserSound* sound) override;
    void prepare(double sampleRate, int samplesPerBlock);

    void startNote(int midiNoteNumber, float velocity, juce::SynthesiserSound*, int currentPitchWheelPosition) override;
    void stopNote(float velocity, bool allowTailOff) override;
    void pitchWheelMoved(int newPitchWheelValue) override;
    void controllerMoved(int, int) override {}

    void renderNextBlock(juce::AudioBuffer<float>& outputBuffer, int startSample, int numSamples) override;

private:
    std::atomic<float>* cutoffPtr = nullptr;
    std::atomic<float>* resPtr = nullptr;
    std::atomic<float>* drivePtr = nullptr;
    std::atomic<float>* gainPtr = nullptr;

    double currentSampleRate = 44100.0;
    float currentNoteHz = 440.0f;
    float pitchBendSemis = 0.0f;
    float phase = 0.0f;
    float noteVelocity = 0.0f;

    juce::ADSR ampEnv;
    juce::ADSR::Parameters envParams { 0.005f, 0.25f, 0.75f, 0.3f };

    juce::dsp::StateVariableTPTFilter<float> filter;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cutoffSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> gainSmoothed;

    juce::AudioBuffer<float> voiceBuffer;
};

class RDZAAudioProcessor : public juce::AudioProcessor
{
public:
    RDZAAudioProcessor();
    ~RDZAAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Rdza Trap"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Init"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::Synthesiser synth;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RDZAAudioProcessor)
};
