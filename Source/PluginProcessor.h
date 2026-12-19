#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <vector>

struct RDZAPreset
{
    juce::String category;
    juce::String name;
    int engineMode = 0; // 0: 808 Pitch, 1: FM Bell, 2: V-Piano, 3: G-Funk Glide, 4: SuperUnison, 5: VTW Organ, 6: Choir Formant, 7: SP1200 12-Bit
    int waveform = 2;   // 0: Sine, 1: Tri, 2: Saw, 3: Pulse
    int filterType = 0; // 0: LP24, 1: LP12, 2: BP12, 3: HP12, 4: Notch
    float cutoff = 3200.0f;
    float resonance = 1.2f;
    float drive = 0.25f;
    float subLevel = 0.35f;
    float detune = 0.15f;
    float attack = 0.005f;
    float decay = 0.25f;
    float sustain = 0.75f;
    float release = 0.30f;
    float lfoRate = 2.0f;
    float lfoDepth = 0.0f;
    float chorusMix = 0.15f;
    float delayMix = 0.10f;
    float reverbMix = 0.15f;
    float shimmerMix = 0.0f;
    int bitDepth = 16;
    bool samplerOn = false;
};

struct RDZASynthSound : public juce::SynthesiserSound
{
    bool appliesToNote(int) override { return true; }
    bool appliesToChannel(int) override { return true; }
};

class RDZASynthVoice : public juce::SynthesiserVoice
{
public:
    RDZASynthVoice(juce::AudioProcessorValueTreeState& state,
                   const juce::AudioBuffer<float>& sampleBuf,
                   const juce::SpinLock& sampleLock);

    bool canPlaySound(juce::SynthesiserSound* sound) override;
    void prepare(double sampleRate, int samplesPerBlock);

    void startNote(int midiNoteNumber, float velocity, juce::SynthesiserSound*, int currentPitchWheelPosition) override;
    void stopNote(float velocity, bool allowTailOff) override;
    void pitchWheelMoved(int newPitchWheelValue) override;
    void controllerMoved(int controllerNumber, int newControllerValue) override;

    void renderNextBlock(juce::AudioBuffer<float>& outputBuffer, int startSample, int numSamples) override;

private:
    juce::AudioProcessorValueTreeState& apvts;
    const juce::AudioBuffer<float>& sharedSampleBuffer;
    const juce::SpinLock& sharedSampleLock;

    double currentSampleRate = 44100.0;
    float currentNoteHz = 440.0f;
    float glideCurrentHz = 440.0f;
    int currentMidiNote = 60;
    float pitchBendSemis = 0.0f;
    float modWheelValue = 0.0f;

    float phase1 = 0.0f;
    float phase2 = 0.0f;
    float subPhase = 0.0f;
    float lfo1Phase = 0.0f;
    float lfo2Phase = 0.0f;
    float pitchEnvTime = 0.0f;
    std::array<float, 7> unisonPhases {};

    float sampleHoldVal = 0.0f;
    int sampleHoldCounter = 0;

    double samplePlayPos = 0.0;
    float noteVelocity = 0.0f;

    juce::ADSR ampEnv;
    juce::ADSR filterEnv;

    juce::dsp::StateVariableTPTFilter<float> filter1;
    juce::dsp::StateVariableTPTFilter<float> filter2;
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

    const juce::String getName() const override { return "Rdza Synth"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.8; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    void loadPresetByIndex(int index);
    void nextPreset();
    void prevPreset();
    void randomizeCurrentPatch();

    bool loadSampleFromFile(const juce::File& file);
    void getWaveformPreview(std::vector<float>& minMaxOut, int numPoints) const;
    juce::String getLoadedSampleName() const { return loadedSampleName; }

    int getCurrentPresetIndex() const { return currentPresetIndex; }
    const RDZAPreset& getCurrentPreset() const { return presets[(size_t)currentPresetIndex]; }
    const std::vector<RDZAPreset>& getAllPresets() const { return presets; }

    std::array<std::atomic<bool>, 16> stepEnabled;
    std::atomic<int> currentArpStep { 0 };
    std::atomic<bool> arpPlaying { false };

    juce::MidiKeyboardState keyboardState;
    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void build300Presets();
    void buildDefaultBuiltinSample();
    void processArpeggiator(juce::MidiBuffer& midiMessages, int numSamples);

    juce::Synthesiser synth;
    std::vector<RDZAPreset> presets;
    int currentPresetIndex = 0;

    juce::AudioFormatManager formatManager;
    juce::AudioBuffer<float> sampleBuffer;
    juce::SpinLock sampleLock;
    juce::String loadedSampleName { "BUILTIN: RUSTY CHOP 12-BIT" };

    double sampleRateHz = 44100.0;
    double stepSampleCounter = 0.0;
    int lastPlayedArpNote = -1;
    std::vector<int> heldNotes;

    juce::dsp::Chorus<float> chorus;
    juce::dsp::Reverb reverb;
    juce::AudioBuffer<float> delayBuffer;
    int delayWritePos = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RDZAAudioProcessor)
};
