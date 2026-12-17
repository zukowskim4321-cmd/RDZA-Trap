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
    categoryBtn.onClick = [this]() { openFolderMenu(); };
    randomBtn.onClick = [this]() { audioProcessor.randomizeCurrentPatch(); repaint(); };

    // 5S Sampler przyciski ON / LOOP
    samplerOnBtn.setClickingTogglesState(true);
    samplerLoopBtn.setClickingTogglesState(true);
    samplerOnBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff1c201b));
    samplerOnBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff4caf50));
    samplerLoopBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff1c201b));
    samplerLoopBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff4caf50));
    addAndMakeVisible(samplerOnBtn);
    addAndMakeVisible(samplerLoopBtn);

    smplOnAtt = std::make_unique<ButtonAtt>(audioProcessor.apvts, "SMPL_ON", samplerOnBtn);
    smplLoopAtt = std::make_unique<ButtonAtt>(audioProcessor.apvts, "SMPL_LOOP", samplerLoopBtn);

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

    // Wszystkie gałki (Syntezator + Sampler + Efekty + Arp + Master)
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
    addKnob(chorusKnob, "CHORUS_MIX");
    addKnob(delayKnob, "DELAY_MIX");
    addKnob(reverbKnob, "REVERB_MIX");
    addKnob(shimmerKnob, "SHIMMER_MIX");
    addKnob(arpGateKnob, "ARP_GATE");
    addKnob(arpSwingKnob, "ARP_SWING");
    addKnob(masterKnob, "MASTER_GAIN");

    // Wszystkie 14 suwaków pionowych (4 Strefy + Amp ADSR + Filter ADSR + Pitch/Mod)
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
bool RDZAAudioProcessorEditor::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase(".wav") || f.endsWithIgnoreCase(".mp3") || f.endsWithIgnoreCase(".flac") || f.endsWithIgnoreCase(".aif"))
            return true;
    return false;
}

void RDZAAudioProcessorEditor::filesDropped(const juce::StringArray& files, int, int)
{
    if (files.size() > 0)
    {
        audioProcessor.loadSampleFromFile(juce::File(files[0]));
        repaint();
    }
}

void RDZAAudioProcessorEditor::mouseDown(const juce::MouseEvent& e)
{
    if (oledDisplayRect.contains(e.getPosition()))
    {
        openFolderMenu();
        return;
    }

    if (samplerWaveRect.contains(e.getPosition()))
    {
        auto chooser = std::make_shared<juce::FileChooser>("Wybierz sampel WAV / MP3 (do 5s)...",
                                                           juce::File::getSpecialLocation(juce::File::userDesktopDirectory),
                                                           "*.wav;*.mp3;*.flac;*.aif");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                             [this, chooser](const juce::FileChooser& fc)
                             {
                                 auto file = fc.getResult();
                                 if (file.existsAsFile())
                                 {
                                     audioProcessor.loadSampleFromFile(file);
                                     repaint();
                                 }
                             });
    }
}

void RDZAAudioProcessorEditor::openFolderMenu()
{
    juce::PopupMenu rootMenu;
    const auto& all = audioProcessor.getAllPresets();
    juce::StringArray folderNames;

    for (const auto& pr : all)
        folderNames.addIfNotAlreadyThere(pr.category);

    for (const auto& folder : folderNames)
    {
        juce::PopupMenu subMenu;
        for (int i = 0; i < (int)all.size(); ++i)
        {
            if (all[(size_t)i].category == folder)
            {
                bool isCurrent = (i == audioProcessor.getCurrentPresetIndex());
                subMenu.addItem(i + 1, juce::String(i + 1).paddedLeft('0', 3) + ": " + all[(size_t)i].name, true, isCurrent);
            }
        }
        rootMenu.addSubMenu(folder, subMenu);
    }

    rootMenu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&categoryBtn),
                           [this](int selectedId)
                           {
                               if (selectedId > 0)
                               {
                                   audioProcessor.loadPresetByIndex(selectedId - 1);
                                   repaint();
                               }
                           });
}

void RDZAAudioProcessorEditor::paint(juce::Graphics& g)
{
    if (backgroundImage.isValid())
        g.drawImage(backgroundImage, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
    else
        g.fillAll(juce::Colour(0xff141614));

    // Wyświetlacz OLED Presetu i Folderu (kliknij aby otworzyć foldery!)
    const auto& pr = audioProcessor.getCurrentPreset();
    const int idx = audioProcessor.getCurrentPresetIndex() + 1;

    g.setColour(juce::Colour(0xff0b190b));
    g.fillRoundedRectangle(oledDisplayRect.toFloat(), 3.0f);

    g.setColour(juce::Colour(0xff76ff03));
    g.setFont(juce::Font(12.5f, juce::Font::bold));
    juce::String numStr = juce::String(idx).paddedLeft('0', 3);
    g.drawText(numStr + ": " + pr.name, oledDisplayRect.reduced(5, 2).removeFromTop(18), juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xffa5d6a7));
    g.setFont(juce::Font(10.0f, juce::Font::bold));
    g.drawText(pr.category + "  [KLIKNIJ FOLDERY]", oledDisplayRect.reduced(5, 2).removeFromBottom(14), juce::Justification::centredLeft);

    // Ekran 5S SAMPLER (rysuje prawdziwą falę wgranego pliku WAV/MP3)
    g.setColour(juce::Colour(0xff081408));
    g.fillRoundedRectangle(samplerWaveRect.toFloat(), 2.0f);

    std::vector<float> peaks;
    audioProcessor.getWaveformPreview(peaks, samplerWaveRect.getWidth());
    float midY = (float)samplerWaveRect.getCentreY();
    float halfH = (float)samplerWaveRect.getHeight() * 0.42f;

    g.setColour(juce::Colour(0xff76ff03));
    for (int x = 0; x < (int)peaks.size(); ++x)
    {
        float h = peaks[(size_t)x] * halfH;
        g.drawVerticalLine(samplerWaveRect.getX() + x, midY - h, midY + h);
    }

    g.setColour(juce::Colour(0xffccff90).withAlpha(0.85f));
    g.setFont(juce::Font(8.5f, juce::Font::bold));
    g.drawText(audioProcessor.getLoadedSampleName() + " (PRZECIAGNIJ WAV)",
               samplerWaveRect.reduced(4, 1).removeFromBottom(11), juce::Justification::centredLeft);

    // 16 świecących diod LED nad przyciskami krokowymi Arpeggiatora / Sekwencera
    int activeStep = audioProcessor.currentArpStep.load();
    bool isPlaying = audioProcessor.arpPlaying.load();

    for (int i = 0; i < 16; ++i)
    {
        float ledX = 250.0f + i * 34.8f;
        float ledY = 407.0f;
        bool stepOn = audioProcessor.stepEnabled[(size_t)i].load();
        bool isCurrent = isPlaying && (activeStep == i);

        if (isCurrent)
        {
            g.setColour(juce::Colour(0xff76ff03).withAlpha(0.55f));
            g.fillEllipse(ledX - 3.0f, ledY - 3.0f, 12.0f, 12.0f);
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

        g.fillEllipse(ledX, ledY, 6.0f, 6.0f);
    }
}

void RDZAAudioProcessorEditor::resized()
{
    // Wyświetlacz OLED i przyciski presetów (skalibrowane pod 1000 x 563)
    oledDisplayRect = { 56, 38, 165, 34 };
    prevPresetBtn.setBounds(30, 39, 22, 32);
    nextPresetBtn.setBounds(224, 39, 22, 32);
    categoryBtn.setBounds(275, 35, 70, 20);
    randomBtn.setBounds(275, 58, 70, 18);

    // Master Volume
    masterKnob.setBounds(835, 42, 42, 42);

    // 4-Zone Mixer (suwaki stref)
    zone1Slider.setBounds(34, 185, 18, 76);
    zone2Slider.setBounds(84, 185, 18, 76);
    zone3Slider.setBounds(134, 185, 18, 76);
    zone4Slider.setBounds(184, 185, 18, 76);

    // Sound Engines & Osc
    detuneKnob.setBounds(348, 192, 30, 30);
    subKnob.setBounds(448, 232, 32, 32);

    // 5S Sampler (ekran fali + przyciski ON/LOOP + gałki Start/Length/Pitch)
    samplerWaveRect = { 518, 156, 148, 62 };
    samplerOnBtn.setBounds(678, 168, 34, 20);
    samplerLoopBtn.setBounds(618, 234, 32, 22);
    smplStartKnob.setBounds(518, 232, 30, 30);
    smplLengthKnob.setBounds(552, 232, 30, 30);
    smplPitchKnob.setBounds(585, 232, 30, 30);

    // Dual Filter (VCF)
    cutoffKnob.setBounds(766, 156, 34, 34);
    resKnob.setBounds(826, 156, 34, 34);
    driveKnob.setBounds(885, 156, 34, 34);

    // Envelopes (Amp ADSR & Filter ADSR - wszystkie 8 suwaków!)
    ampAttackSlider.setBounds(34, 316, 14, 64);
    ampDecaySlider.setBounds(56, 316, 14, 64);
    ampSustainSlider.setBounds(78, 316, 14, 64);
    ampReleaseSlider.setBounds(100, 316, 14, 64);

    filtAttackSlider.setBounds(146, 316, 14, 64);
    filtDecaySlider.setBounds(168, 316, 14, 64);
    filtSustainSlider.setBounds(190, 316, 14, 64);
    filtReleaseSlider.setBounds(212, 316, 14, 64);

    // LFO
    lfoRateKnob.setBounds(336, 312, 28, 28);
    lfoDepthKnob.setBounds(378, 312, 28, 28);

    // FX Rack
    chorusKnob.setBounds(642, 330, 28, 28);
    delayKnob.setBounds(712, 330, 28, 28);
    reverbKnob.setBounds(806, 330, 28, 28);
    shimmerKnob.setBounds(844, 330, 28, 28);

    // 16 przycisków krokowych Arpeggiatora / Sekwencera
    for (int i = 0; i < 16; ++i)
    {
        stepButtons[(size_t)i].setBounds(242 + i * 35, 418, 24, 20);
    }

    arpToggleBtn.setBounds(806, 417, 36, 22);
    holdToggleBtn.setBounds(846, 417, 38, 22);
    arpGateKnob.setBounds(892, 415, 26, 26);
    arpSwingKnob.setBounds(925, 415, 26, 26);

    // Kółka Pitch & Mod oraz pełna 4-oktawowa klawiatura (bez ucięcia!)
    pitchWheelSlider.setBounds(35, 456, 20, 72);
    modWheelSlider.setBounds(68, 456, 20, 72);
    keyboardComponent.setBounds(122, 452, 845, 95);
}

