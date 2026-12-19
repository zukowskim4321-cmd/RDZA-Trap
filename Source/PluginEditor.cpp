#include "PluginEditor.h"

RDZAAudioProcessorEditor::RDZAAudioProcessorEditor(RDZAAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p), keyboardComponent(p.keyboardState)
{
    auto styleBtn = [this](juce::TextButton& btn, juce::Colour bg = juce::Colour(0xff232722))
    {
        btn.setColour(juce::TextButton::buttonColourId, bg);
        btn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff9cff57));
        addAndMakeVisible(btn);
    };

    styleBtn(prevPresetBtn);
    styleBtn(nextPresetBtn);
    styleBtn(categoryBtn);
    styleBtn(randomBtn);

    prevPresetBtn.onClick = [this]() { audioProcessor.prevPreset(); repaint(); };
    nextPresetBtn.onClick = [this]() { audioProcessor.nextPreset(); repaint(); };
    categoryBtn.onClick = [this]() { openFolderMenu(); };
    randomBtn.onClick = [this]() { audioProcessor.randomizeCurrentPatch(); repaint(); };

    // 8 przycisków wyboru silników dźwiękowych
    const char* engineNames[8] = { "808 SUB", "FM BELL", "V-PIANO", "G-FUNK", "7X UNISON", "VTW ORG", "CHOIR", "SP1200" };
    for (int i = 0; i < 8; ++i)
    {
        auto& btn = engineButtons[(size_t)i];
        btn.setButtonText(engineNames[i]);
        btn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff1e221d));
        btn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff9cff57));
        btn.onClick = [this, i]()
        {
            if (auto* param = audioProcessor.apvts.getParameter("ENGINE_MODE"))
                param->setValueNotifyingHost(param->convertTo0to1((float)i));
            repaint();
        };
        addAndMakeVisible(btn);
    }

    // 5S Sampler przyciski ON / LOOP / LOAD WAV
    samplerOnBtn.setClickingTogglesState(true);
    samplerLoopBtn.setClickingTogglesState(true);
    samplerOnBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff1c201b));
    samplerOnBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff4caf50));
    samplerLoopBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff1c201b));
    samplerLoopBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff4caf50));
    styleBtn(samplerLoadBtn, juce::Colour(0xff293326));
    samplerLoadBtn.onClick = [this]() { loadAudioFileDialog(); };

    addAndMakeVisible(samplerOnBtn);
    addAndMakeVisible(samplerLoopBtn);

    smplOnAtt = std::make_unique<ButtonAtt>(audioProcessor.apvts, "SMPL_ON", samplerOnBtn);
    smplLoopAtt = std::make_unique<ButtonAtt>(audioProcessor.apvts, "SMPL_LOOP", samplerLoopBtn);

    // Przycisk Saturation ON/OFF
    satOnBtn.setClickingTogglesState(true);
    satOnBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff1c201b));
    satOnBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff4caf50));
    addAndMakeVisible(satOnBtn);
    satOnAtt = std::make_unique<ButtonAtt>(audioProcessor.apvts, "SAT_ON", satOnBtn);

    // 16 przycisków krokowych Arpeggiatora / Sekwencera
    for (int i = 0; i < 16; ++i)
    {
        auto& btn = stepButtons[(size_t)i];
        btn.setButtonText(juce::String(i + 1));
        btn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff25221e));
        btn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffb5afa2));
        btn.onClick = [this, i]()
        {
            bool cur = audioProcessor.stepEnabled[(size_t)i].load();
            audioProcessor.stepEnabled[(size_t)i].store(!cur);
            repaint();
        };
        addAndMakeVisible(btn);
    }

    arpToggleBtn.setClickingTogglesState(true);
    holdToggleBtn.setClickingTogglesState(true);
    arpToggleBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff1c201b));
    arpToggleBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff4caf50));
    holdToggleBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff1c201b));
    holdToggleBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff4caf50));
    addAndMakeVisible(arpToggleBtn);
    addAndMakeVisible(holdToggleBtn);

    arpBtnAtt = std::make_unique<ButtonAtt>(audioProcessor.apvts, "ARP_ON", arpToggleBtn);
    holdBtnAtt = std::make_unique<ButtonAtt>(audioProcessor.apvts, "ARP_HOLD", holdToggleBtn);

    auto addKnob = [this](juce::Slider& s, const juce::String& paramId)
    {
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setLookAndFeel(&rdzaLookAndFeel);
        addAndMakeVisible(s);
        sliderAttachments.push_back(std::make_unique<SliderAtt>(audioProcessor.apvts, paramId, s));
    };

    auto addFader = [this](juce::Slider& s, const juce::String& paramId)
    {
        s.setSliderStyle(juce::Slider::LinearVertical);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setLookAndFeel(&rdzaLookAndFeel);
        addAndMakeVisible(s);
        sliderAttachments.push_back(std::make_unique<SliderAtt>(audioProcessor.apvts, paramId, s));
    };

    addKnob(smplStartKnob, "SMPL_START");
    addKnob(smplLengthKnob, "SMPL_LENGTH");
    addKnob(smplPitchKnob, "SMPL_PITCH");

    addKnob(cutoffKnob, "CUTOFF");
    addKnob(resKnob, "RESONANCE");
    addKnob(driveKnob, "DRIVE");
    addKnob(subKnob, "SUB_LEVEL");
    addKnob(detuneKnob, "DETUNE");
    addKnob(lfoRateKnob, "LFO_RATE");
    addKnob(lfoDepthKnob, "LFO_DEPTH");
    addKnob(lfo2RateKnob, "LFO2_RATE");
    addKnob(lfo2DepthKnob, "LFO2_DEPTH");
    addKnob(chorusKnob, "CHORUS_MIX");
    addKnob(delayKnob, "DELAY_MIX");
    addKnob(reverbKnob, "REVERB_MIX");
    addKnob(shimmerKnob, "SHIMMER_MIX");
    addKnob(arpGateKnob, "ARP_GATE");
    addKnob(arpSwingKnob, "ARP_SWING");
    addKnob(masterKnob, "MASTER_GAIN");

    addFader(zone1Slider, "ZONE1");
    addFader(zone2Slider, "ZONE2");
    addFader(zone3Slider, "ZONE3");
    addFader(zone4Slider, "ZONE4");

    addFader(ampAttackSlider, "ATTACK");
    addFader(ampDecaySlider, "DECAY");
    addFader(ampSustainSlider, "SUSTAIN");
    addFader(ampReleaseSlider, "RELEASE");

    addFader(filtAttackSlider, "F_ATTACK");
    addFader(filtDecaySlider, "F_DECAY");
    addFader(filtSustainSlider, "F_SUSTAIN");
    addFader(filtReleaseSlider, "F_RELEASE");

    addFader(pitchWheelSlider, "PITCH_WHEEL");
    addFader(modWheelSlider, "MOD_WHEEL");

    pitchWheelSlider.onDragEnd = [this]()
    {
        pitchWheelSlider.setValue(0.0, juce::sendNotificationSync);
    };

    addAndMakeVisible(keyboardComponent);

    setSize(1000, 563);
    startTimerHz(30);
}

RDZAAudioProcessorEditor::~RDZAAudioProcessorEditor()
{
    stopTimer();
    for (auto* comp : getChildren())
    {
        if (auto* sl = dynamic_cast<juce::Slider*>(comp))
            sl->setLookAndFeel(nullptr);
    }
}

void RDZAAudioProcessorEditor::timerCallback()
{
    repaint();
}
