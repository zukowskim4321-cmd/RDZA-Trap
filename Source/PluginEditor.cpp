#include "PluginEditor.h"

RDZAAudioProcessorEditor::RDZAAudioProcessorEditor(RDZAAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p), keyboardComponent(p.keyboardState)
{
    backgroundImage = juce::ImageCache::getFromMemory(BinaryData::background_v2_png, BinaryData::background_v2_pngSize);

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
    categoryBtn.onClick = [this]() { audioProcessor.nextCategory(); repaint(); };
    randomBtn.onClick = [this]() { audioProcessor.randomizeCurrentPatch(); repaint(); };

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

    addKnob(cutoffKnob, "CUTOFF");
    addKnob(resKnob, "RESONANCE");
    addKnob(driveKnob, "DRIVE");
    addKnob(subKnob, "SUB_LEVEL");
    addKnob(detuneKnob, "DETUNE");
    addKnob(lfoRateKnob, "LFO_RATE");
    addKnob(lfoDepthKnob, "LFO_DEPTH");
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
    addFader(pitchWheelSlider, "PITCH_WHEEL");
    addFader(modWheelSlider, "MOD_WHEEL");

    pitchWheelSlider.onDragEnd = [this]()
    {
        pitchWheelSlider.setValue(0.0, juce::sendNotificationSync);
    };

    addAndMakeVisible(keyboardComponent);

    setSize(1360, 765);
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

void RDZAAudioProcessorEditor::paint(juce::Graphics& g)
{
    if (backgroundImage.isValid())
        g.drawImage(backgroundImage, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
    else
        g.fillAll(juce::Colour(0xff141614));

    // Wyświetlacz OLED Presetu i Kategorii
    const auto& pr = audioProcessor.getCurrentPreset();
    const int idx = audioProcessor.getCurrentPresetIndex() + 1;

    g.setColour(juce::Colour(0xff0b190b));
    g.fillRoundedRectangle(76.0f, 52.0f, 224.0f, 44.0f, 3.0f);

    g.setColour(juce::Colour(0xff76ff03));
    g.setFont(juce::Font(15.0f, juce::Font::bold));
    juce::String numStr = juce::String(idx).paddedLeft('0', 3);
    g.drawText(numStr + ": " + pr.name, 82, 54, 212, 22, juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xffa5d6a7));
    g.setFont(juce::Font(11.0f, juce::Font::bold));
    g.drawText(pr.category, 82, 74, 212, 18, juce::Justification::centredLeft);

    // 16 świecących diod LED nad przyciskami krokowymi Arpeggiatora / Sekwencera
    int activeStep = audioProcessor.currentArpStep.load();
    bool isPlaying = audioProcessor.arpPlaying.load();

    for (int i = 0; i < 16; ++i)
    {
        float ledX = 338.0f + i * 47.2f;
        float ledY = 553.0f;
        bool stepOn = audioProcessor.stepEnabled[(size_t)i].load();
        bool isCurrent = isPlaying && (activeStep == i);

        if (isCurrent)
        {
            g.setColour(juce::Colour(0xff76ff03).withAlpha(0.45f));
            g.fillEllipse(ledX - 4.0f, ledY - 4.0f, 16.0f, 16.0f);
            g.setColour(juce::Colour(0xffccff90));
        }
        else if (stepOn)
        {
            g.setColour(juce::Colour(0xff4caf50));
        }
        else
        {
            g.setColour(juce::Colour(0xff1c221c));
        }

        g.fillEllipse(ledX, ledY, 8.0f, 8.0f);
    }
}

void RDZAAudioProcessorEditor::resized()
{
    // Przyciski przy ekranie presetów
    prevPresetBtn.setBounds(42, 54, 30, 40);
    nextPresetBtn.setBounds(304, 54, 30, 40);
    categoryBtn.setBounds(376, 48, 92, 24);
    randomBtn.setBounds(376, 78, 92, 22);

    // Master Volume
    masterKnob.setBounds(1136, 56, 56, 56);

    // 4-Zone Mixer (suwaki stref)
    zone1Slider.setBounds(48, 252, 24, 102);
    zone2Slider.setBounds(116, 252, 24, 102);
    zone3Slider.setBounds(184, 252, 24, 102);
    zone4Slider.setBounds(252, 252, 24, 102);

    // Sound Engines & Osc
    detuneKnob.setBounds(474, 260, 40, 40);
    subKnob.setBounds(610, 314, 42, 42);

    // Dual Filter (VCF)
    cutoffKnob.setBounds(1042, 212, 44, 44);
    resKnob.setBounds(1124, 212, 44, 44);
    driveKnob.setBounds(1204, 212, 44, 44);

    // LFO
    lfoRateKnob.setBounds(458, 424, 38, 38);
    lfoDepthKnob.setBounds(514, 424, 38, 38);

    // FX Rack
    chorusKnob.setBounds(874, 448, 36, 36);
    delayKnob.setBounds(970, 448, 36, 36);
    reverbKnob.setBounds(1098, 448, 36, 36);
    shimmerKnob.setBounds(1148, 448, 36, 36);

    // 16 przycisków krokowych Arpeggiatora / Sekwencera
    for (int i = 0; i < 16; ++i)
    {
        stepButtons[(size_t)i].setBounds(328 + i * 47, 568, 30, 26);
    }

    arpToggleBtn.setBounds(1092, 566, 48, 28);
    holdToggleBtn.setBounds(1146, 566, 48, 28);
    arpGateKnob.setBounds(1210, 564, 34, 34);
    arpSwingKnob.setBounds(1254, 564, 34, 34);

    // Kółka Pitch & Mod oraz uginająca się 4-oktawowa klawiatura
    pitchWheelSlider.setBounds(48, 622, 26, 96);
    modWheelSlider.setBounds(92, 622, 26, 96);
    keyboardComponent.setBounds(168, 616, 1148, 128);
}

