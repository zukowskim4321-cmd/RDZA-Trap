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

void RDZAAudioProcessorEditor::loadAudioFileDialog()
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

void RDZAAudioProcessorEditor::mouseDown(const juce::MouseEvent& e)
{
    if (oledDisplayRect.contains(e.getPosition()))
        openFolderMenu();
    else if (samplerWaveRect.contains(e.getPosition()))
        loadAudioFileDialog();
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

static void drawRustedPanel(juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& title)
{
    g.setColour(juce::Colour(0xff1e1c1a));
    g.fillRoundedRectangle(bounds.toFloat(), 4.0f);

    // Rysy i patyna rdzy na blasze
    g.setColour(juce::Colour(0xff3b271c).withAlpha(0.35f));
    g.fillRoundedRectangle(bounds.reduced(2).toFloat(), 3.0f);

    g.setColour(juce::Colour(0xff524a42));
    g.drawRoundedRectangle(bounds.toFloat(), 4.0f, 1.4f);

    // Nagłówek sekcji
    auto header = bounds.removeFromTop(18);
    g.setColour(juce::Colour(0xff121312));
    g.fillRect(header);
    g.setColour(juce::Colour(0xffc9c1ae));
    g.setFont(juce::Font(10.5f, juce::Font::bold));
    g.drawText(title, header, juce::Justification::centred);

    // Śruby w rogach
    g.setColour(juce::Colour(0xff6b635b));
    g.fillEllipse((float)bounds.getX() + 4.0f, (float)bounds.getY() + 2.0f, 4.0f, 4.0f);
    g.fillEllipse((float)bounds.getRight() - 8.0f, (float)bounds.getY() + 2.0f, 4.0f, 4.0f);
}

static void drawLabelBelow(juce::Graphics& g, const juce::Component& c, const juce::String& text)
{
    g.setColour(juce::Colour(0xffb8b0a0));
    g.setFont(juce::Font(8.5f, juce::Font::bold));
    g.drawText(text, c.getX() - 8, c.getBottom() + 1, c.getWidth() + 16, 11, juce::Justification::centred);
}

void RDZAAudioProcessorEditor::paint(juce::Graphics& g)
{
    // Główna obudowa ze zardzewiałej stali
    g.fillAll(juce::Colour(0xff121110));

    // Górny pasek: Presety | Grill miedziany | Logo & Master
    drawRustedPanel(g, { 8, 8, 354, 88 }, "PRESET & FOLDERS");
    drawRustedPanel(g, { 368, 8, 264, 88 }, "TUBE & COPPER VENT");
    drawRustedPanel(g, { 638, 8, 354, 88 }, "RDZA - SYNTH  //  WORKSTATION EX");

    // Grill wentylacyjny z miedzianym żarzeniem
    juce::Rectangle<int> vent(382, 32, 236, 54);
    g.setColour(juce::Colour(0xff0a0807));
    g.fillRect(vent);
    g.setColour(juce::Colour(0xffb85d28).withAlpha(0.55f));
    for (int r = 0; r < 4; ++r)
        g.fillRoundedRectangle((float)vent.getX() + 12.0f, (float)vent.getY() + 8.0f + r * 11.0f, (float)vent.getWidth() - 24.0f, 5.0f, 2.0f);
    g.setColour(juce::Colour(0xff3d3935));
    for (int gx = vent.getX(); gx <= vent.getRight(); gx += 12)
        g.drawVerticalLine(gx, (float)vent.getY(), (float)vent.getBottom());
    for (int gy = vent.getY(); gy <= vent.getBottom(); gy += 12)
        g.drawHorizontalLine(gy, (float)vent.getX(), (float)vent.getRight());

    // Logo po prawej stronie
    g.setColour(juce::Colour(0xffd6cfc2));
    g.setFont(juce::Font(24.0f, juce::Font::bold));
    g.drawText("RDZA - SYNTH", 650, 34, 210, 28, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xff76ff03));
    g.setFont(juce::Font(9.5f, juce::Font::bold));
    g.drawText("8-ENGINE HYBRID WORKSTATION", 652, 62, 210, 14, juce::Justification::centredLeft);

    // Rząd 1: 4 bloki obok siebie
    drawRustedPanel(g, { 8, 102, 216, 146 }, "4-ZONE MIXER");
    drawRustedPanel(g, { 230, 102, 266, 146 }, "8 SOUND ENGINES & OSC");
    drawRustedPanel(g, { 502, 102, 248, 146 }, "5S SAMPLER (12/16/24-BIT)");
    drawRustedPanel(g, { 756, 102, 236, 146 }, "DUAL FILTER (VCF)");

    // Rząd 2: 3 bloki obok siebie
    drawRustedPanel(g, { 8, 254, 248, 134 }, "ENVELOPES (AMP & FILTER)");
    drawRustedPanel(g, { 262, 254, 240, 134 }, "DUAL LFO 1 & LFO 2");
    drawRustedPanel(g, { 508, 254, 484, 134 }, "FX RACK & SATURATION");

    // Rząd 3: Sekwencer i klawiatura
    drawRustedPanel(g, { 8, 394, 984, 161 }, "16-STEP ARPEGGIATOR / SEQUENCER  &  4-OCTAVE KEYBOARD");

    // Ekran OLED Presetu
    const auto& pr = audioProcessor.getCurrentPreset();
    const int idx = audioProcessor.getCurrentPresetIndex() + 1;
    g.setColour(juce::Colour(0xff091609));
    g.fillRoundedRectangle(oledDisplayRect.toFloat(), 3.0f);
    g.setColour(juce::Colour(0xff3e5c3e));
    g.drawRoundedRectangle(oledDisplayRect.toFloat(), 3.0f, 1.0f);

    g.setColour(juce::Colour(0xff76ff03));
    g.setFont(juce::Font(13.0f, juce::Font::bold));
    juce::String numStr = juce::String(idx).paddedLeft('0', 3);
    g.drawText(numStr + ": " + pr.name, oledDisplayRect.reduced(6, 2).removeFromTop(22), juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xffa5d6a7));
    g.setFont(juce::Font(10.0f, juce::Font::bold));
    g.drawText(pr.category, oledDisplayRect.reduced(6, 2).removeFromBottom(16), juce::Justification::centredLeft);

    // Podświetlenie aktywnego z 8 silników
    int curEng = (int)audioProcessor.apvts.getRawParameterValue("ENGINE_MODE")->load();
    for (int i = 0; i < 8; ++i)
    {
        engineButtons[(size_t)i].setColour(juce::TextButton::buttonColourId,
            (i == curEng) ? juce::Colour(0xff2e5922) : juce::Colour(0xff1e221d));
    }

    // Ekran 5S SAMPLER
    g.setColour(juce::Colour(0xff081408));
    g.fillRoundedRectangle(samplerWaveRect.toFloat(), 3.0f);
    g.setColour(juce::Colour(0xff3e5c3e));
    g.drawRoundedRectangle(samplerWaveRect.toFloat(), 3.0f, 1.0f);

    std::vector<float> peaks;
    audioProcessor.getWaveformPreview(peaks, samplerWaveRect.getWidth());
    float midY = (float)samplerWaveRect.getCentreY();
    float halfH = (float)samplerWaveRect.getHeight() * 0.40f;

    g.setColour(juce::Colour(0xff76ff03));
    for (int x = 0; x < (int)peaks.size(); ++x)
    {
        float h = peaks[(size_t)x] * halfH;
        g.drawVerticalLine(samplerWaveRect.getX() + x, midY - h, midY + h);
    }

    g.setColour(juce::Colour(0xffccff90));
    g.setFont(juce::Font(8.5f, juce::Font::bold));
    g.drawText(audioProcessor.getLoadedSampleName(), samplerWaveRect.reduced(4, 1).removeFromBottom(11), juce::Justification::centredLeft);

    // Podpisy wszystkich gałek i suwaków (idealnie wyśrodkowane pod każdym elementem!)
    drawLabelBelow(g, masterKnob, "MASTER");
    drawLabelBelow(g, zone1Slider, "ZONE 1");
    drawLabelBelow(g, zone2Slider, "ZONE 2");
    drawLabelBelow(g, zone3Slider, "ZONE 3");
    drawLabelBelow(g, zone4Slider, "ZONE 4");

    drawLabelBelow(g, detuneKnob, "DETUNE");
    drawLabelBelow(g, subKnob, "SUB OSC");

    drawLabelBelow(g, smplStartKnob, "START");
    drawLabelBelow(g, smplLengthKnob, "LENGTH");
    drawLabelBelow(g, smplPitchKnob, "PITCH");

    drawLabelBelow(g, cutoffKnob, "CUTOFF");
    drawLabelBelow(g, resKnob, "RESO");
    drawLabelBelow(g, driveKnob, "DRIVE");

    drawLabelBelow(g, ampAttackSlider, "A");
    drawLabelBelow(g, ampDecaySlider, "D");
    drawLabelBelow(g, ampSustainSlider, "S");
    drawLabelBelow(g, ampReleaseSlider, "R");

    drawLabelBelow(g, filtAttackSlider, "FA");
    drawLabelBelow(g, filtDecaySlider, "FD");
    drawLabelBelow(g, filtSustainSlider, "FS");
    drawLabelBelow(g, filtReleaseSlider, "FR");

    drawLabelBelow(g, lfoRateKnob, "LFO1 SPD");
    drawLabelBelow(g, lfoDepthKnob, "LFO1 DEP");
    drawLabelBelow(g, lfo2RateKnob, "LFO2 SPD");
    drawLabelBelow(g, lfo2DepthKnob, "LFO2 DEP");

    drawLabelBelow(g, chorusKnob, "CHORUS");
    drawLabelBelow(g, delayKnob, "DELAY");
    drawLabelBelow(g, reverbKnob, "REVERB");
    drawLabelBelow(g, shimmerKnob, "SHIMMER");

    drawLabelBelow(g, arpGateKnob, "GATE");
    drawLabelBelow(g, arpSwingKnob, "SWING");
drawLabelBelow(g, pitchWheelSlider, "PITCH");
drawLabelBelow(g, modWheelSlider, "MOD");
// 16 świecących diod LED nad przyciskami krokowymi Arpeggiatora / Sekwencera
int activeStep = audioProcessor.currentArpStep.load();
bool isPlaying = audioProcessor.arpPlaying.load();
for (int i = 0; i < 16; ++i)
{
float ledX = 247.0f + i * 35.0f;
float ledY = 415.0f;
bool stepOn = audioProcessor.stepEnabled[(size_t)i].load();
bool isCurrent = isPlaying && (activeStep == i);
if (isCurrent)
{
g.setColour(juce::Colour(0xff76ff03).withAlpha(0.55f));
g.fillEllipse(ledX - 3.0f, ledY - 3.0f, 13.0f, 13.0f);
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
g.fillEllipse(ledX, ledY, 7.0f, 7.0f);
}
}
void RDZAAudioProcessorEditor::resized()
{
// Górny pasek
prevPresetBtn.setBounds(18, 36, 26, 44);
oledDisplayRect = { 48, 36, 200, 44 };
nextPresetBtn.setBounds(252, 36, 26, 44);
categoryBtn.setBounds(284, 36, 68, 21);
randomBtn.setBounds(284, 59, 68, 21);
masterKnob.setBounds(910, 32, 46, 46);
// 4-Zone Mixer
zone1Slider.setBounds(30, 132, 24, 96);
zone2Slider.setBounds(80, 132, 24, 96);
zone3Slider.setBounds(130, 132, 24, 96);
zone4Slider.setBounds(180, 132, 24, 96);
// 8 Silników dźwiękowych (2 rzędy po 4 przyciski) + gałki Detune / Sub
for (int i = 0; i < 8; ++i)
{
int col = i % 4;
int row = i / 4;
engineButtons[(size_t)i].setBounds(240 + col * 62, 128 + row * 26, 58, 22);
}
detuneKnob.setBounds(286, 190, 40, 40);
subKnob.setBounds(394, 190, 40, 40);
// 5S Sampler
samplerWaveRect = { 512, 126, 166, 58 };
samplerOnBtn.setBounds(684, 126, 56, 26);
samplerLoadBtn.setBounds(684, 156, 56, 28);
smplStartKnob.setBounds(518, 192, 38, 38);
smplLengthKnob.setBounds(572, 192, 38, 38);
smplPitchKnob.setBounds(626, 192, 38, 38);
samplerLoopBtn.setBounds(684, 196, 56, 28);
// Dual Filter (VCF)
cutoffKnob.setBounds(774, 152, 52, 52);
resKnob.setBounds(848, 152, 52, 52);
driveKnob.setBounds(922, 152, 52, 52);
// Envelopes (Amp ADSR & Filter ADSR)
ampAttackSlider.setBounds(20, 282, 20, 88);
ampDecaySlider.setBounds(48, 282, 20, 88);
ampSustainSlider.setBounds(76, 282, 20, 88);
ampReleaseSlider.setBounds(104, 282, 20, 88);
filtAttackSlider.setBounds(144, 282, 20, 88);
filtDecaySlider.setBounds(172, 282, 20, 88);
filtSustainSlider.setBounds(200, 282, 20, 88);
filtReleaseSlider.setBounds(228, 282, 20, 88);
// Dual LFO 1 & LFO 2
lfoRateKnob.setBounds(280, 300, 42, 42);
lfoDepthKnob.setBounds(332, 300, 42, 42);
lfo2RateKnob.setBounds(392, 300, 42, 42);
lfo2DepthKnob.setBounds(444, 300, 42, 42);
// FX Rack & Saturation ON/OFF
satOnBtn.setBounds(524, 306, 68, 32);
chorusKnob.setBounds(618, 298, 46, 46);
delayKnob.setBounds(708, 298, 46, 46);
reverbKnob.setBounds(798, 298, 46, 46);
shimmerKnob.setBounds(888, 298, 46, 46);
// 16 przycisków krokowych Arpeggiatora / Sekwencera
for (int i = 0; i < 16; ++i)
{
stepButtons[(size_t)i].setBounds(238 + i * 35, 425, 26, 22);
}
arpToggleBtn.setBounds(806, 424, 42, 24);
holdToggleBtn.setBounds(852, 424, 44, 24);
arpGateKnob.setBounds(904, 416, 30, 30);
arpSwingKnob.setBounds(944, 416, 30, 30);
// Kółka Pitch & Mod oraz pełna 4-oktawowa klawiatura (z wyraźnym uginaniem!)
pitchWheelSlider.setBounds(28, 458, 24, 80);
modWheelSlider.setBounds(66, 458, 24, 80);
keyboardComponent.setBounds(118, 456, 848, 92);
}
