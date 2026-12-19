#pragma once
#include "PluginProcessor.h"
#include <juce_audio_utils/juce_audio_utils.h>

class RDZALookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, const float rotaryStartAngle,
                          const float rotaryEndAngle, juce::Slider&) override
    {
        auto radius = (float)juce::jmin(width / 2, height / 2) - 2.0f;
        auto cx = (float)x + (float)width * 0.5f;
        auto cy = (float)y + (float)height * 0.5f;
        auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        // Wklęsłe gniazdo w metalu
        g.setColour(juce::Colour(0xff0c0e0c));
        g.fillEllipse(cx - radius - 2.0f, cy - radius - 2.0f, (radius + 2.0f) * 2.0f, (radius + 2.0f) * 2.0f);

        // Korpus gałki
        g.setColour(juce::Colour(0xff232722));
        g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

        g.setColour(juce::Colour(0xff5e685c));
        g.drawEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, 1.4f);

        // Świecąca zielona wskazówka
        juce::Path p;
        p.addRectangle(-1.5f, -radius + 1.5f, 3.0f, radius * 0.72f);
        p.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));

        g.setColour(juce::Colour(0xff76ff03));
        g.fillPath(p);
    }

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float, float,
                          const juce::Slider::SliderStyle, juce::Slider&) override
    {
        float cx = (float)x + (float)width * 0.5f;

        // Szczelina suwaka + podziałka
        g.setColour(juce::Colour(0xff090b09));
        g.fillRect(cx - 2.0f, (float)y, 4.0f, (float)height);

        g.setColour(juce::Colour(0xff4a5248));
        for (int t = 0; t <= 4; ++t)
        {
            float ty = (float)y + ((float)height * t / 4.0f);
            g.drawHorizontalLine((int)ty, cx - 7.0f, cx - 3.0f);
            g.drawHorizontalLine((int)ty, cx + 3.0f, cx + 7.0f);
        }

        // Metalowa główka suwaka
        float capH = 12.0f;
        float capW = (float)width - 2.0f;
        g.setColour(juce::Colour(0xff2e342d));
        g.fillRoundedRectangle(cx - capW * 0.5f, sliderPos - capH * 0.5f, capW, capH, 2.0f);
        g.setColour(juce::Colour(0xff76ff03));
        g.fillRect(cx - capW * 0.38f, sliderPos - 1.0f, capW * 0.76f, 2.0f);
    }
};

class RDZAKeyboardComponent : public juce::MidiKeyboardComponent
{
public:
    RDZAKeyboardComponent(juce::MidiKeyboardState& state)
        : juce::MidiKeyboardComponent(state, juce::MidiKeyboardComponent::horizontalKeyboard)
    {
        setAvailableRange(36, 84); // 4 oktawy (C2 - C6) = 29 białych klawiszy
        setKeyWidth(29.2f);
    }

protected:
    void drawWhiteNote(int midiNoteNumber, juce::Graphics& g, juce::Rectangle<float> area,
                       bool isDown, bool isOver, juce::Colour, juce::Colour) override
    {
        auto keyRect = area.reduced(0.8f, 1.0f);

        if (isDown)
        {
            // Cień na górze wnęki po wciśnięciu klawisza
            g.setColour(juce::Colour(0xff0a0c0a));
            g.fillRoundedRectangle(keyRect, 2.0f);

            keyRect.removeFromTop(6.0f); // Wyraźne ugięcie klawisza w dół o 6 px!
            g.setColour(juce::Colour(0xff8fb87a));
            g.fillRoundedRectangle(keyRect, 2.0f);

            g.setColour(juce::Colour(0xff76ff03));
            g.drawRoundedRectangle(keyRect, 2.0f, 2.0f);
        }
        else
        {
            g.setColour(isOver ? juce::Colour(0xffe2dcd0) : juce::Colour(0xffcfc7b4));
            g.fillRoundedRectangle(keyRect, 2.0f);

            // Jasny rant 3D na górze niewciśniętego klawisza
            g.setColour(juce::Colours::white.withAlpha(0.45f));
            g.fillRect(keyRect.getX() + 1.0f, keyRect.getY() + 1.0f, keyRect.getWidth() - 2.0f, 3.0f);

            g.setColour(juce::Colour(0xff181a18));
            g.drawRoundedRectangle(keyRect, 2.0f, 1.0f);
        }

        if (midiNoteNumber % 12 == 0)
        {
            g.setColour(juce::Colours::black.withAlpha(0.7f));
            g.setFont(9.5f);
            g.drawText("C" + juce::String((midiNoteNumber / 12) - 1),
                       keyRect.removeFromBottom(14.0f), juce::Justification::centred);
        }
    }

    void drawBlackNote(int, juce::Graphics& g, juce::Rectangle<float> area,
                       bool isDown, bool isOver, juce::Colour) override
    {
        auto keyRect = area.reduced(0.5f, 0.0f);
        if (isDown)
        {
            keyRect.removeFromTop(5.0f); // Wyraźne zapadnięcie czarnego klawisza!
            g.setColour(juce::Colour(0xff2c4222));
            g.fillRoundedRectangle(keyRect, 2.0f);
            g.setColour(juce::Colour(0xff76ff03));
            g.drawRoundedRectangle(keyRect, 2.0f, 1.8f);
        }
        else
        {
            g.setColour(isOver ? juce::Colour(0xff2a2d29) : juce::Colour(0xff151715));
            g.fillRoundedRectangle(keyRect, 2.0f);
            g.setColour(juce::Colour(0xff454a44));
            g.drawRoundedRectangle(keyRect, 2.0f, 1.0f);
        }
    }
};

class RDZAAudioProcessorEditor : public juce::AudioProcessorEditor,
                                 public juce::FileDragAndDropTarget,
                                 private juce::Timer
{
public:
    explicit RDZAAudioProcessorEditor(RDZAAudioProcessor&);
    ~RDZAAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void timerCallback() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    void openFolderMenu();
    void loadAudioFileDialog();

    RDZAAudioProcessor& audioProcessor;
    RDZALookAndFeel rdzaLookAndFeel;

    juce::Rectangle<int> oledDisplayRect;
    juce::Rectangle<int> samplerWaveRect;

    juce::TextButton prevPresetBtn { "<" }, nextPresetBtn { ">" };
    juce::TextButton categoryBtn { "FOLDERS" }, randomBtn { "RND" };

    // Wybór jednego z 8 silników dźwiękowych
    std::array<juce::TextButton, 8> engineButtons;

    // 5S Sampler przyciski i gałki
    juce::TextButton samplerOnBtn { "ON" }, samplerLoopBtn { "LOOP" }, samplerLoadBtn { "LOAD WAV" };
    juce::Slider smplStartKnob, smplLengthKnob, smplPitchKnob;

    // 16 przycisków krokowych Arpeggiatora / Sekwencera
    std::array<juce::TextButton, 16> stepButtons;
    juce::TextButton arpToggleBtn { "ARP" }, holdToggleBtn { "HOLD" };

    // Gałki syntezatora, LFO 1 & 2, Saturation ON oraz efektów
    juce::TextButton satOnBtn { "SAT ON" };
    juce::Slider cutoffKnob, resKnob, driveKnob, subKnob, detuneKnob;
    juce::Slider lfoRateKnob, lfoDepthKnob, lfo2RateKnob, lfo2DepthKnob;
    juce::Slider chorusKnob, delayKnob, reverbKnob, shimmerKnob;
    juce::Slider arpGateKnob, arpSwingKnob, masterKnob;

    // Suwaki: 4 Strefy + Amp ADSR + Filter ADSR + Pitch/Mod
    juce::Slider zone1Slider, zone2Slider, zone3Slider, zone4Slider;
    juce::Slider ampAttackSlider, ampDecaySlider, ampSustainSlider, ampReleaseSlider;
    juce::Slider filtAttackSlider, filtDecaySlider, filtSustainSlider, filtReleaseSlider;
    juce::Slider pitchWheelSlider, modWheelSlider;

    RDZAKeyboardComponent keyboardComponent;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::vector<std::unique_ptr<SliderAtt>> sliderAttachments;
    std::unique_ptr<ButtonAtt> arpBtnAtt, holdBtnAtt, smplOnAtt, smplLoopAtt, satOnAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RDZAAudioProcessorEditor)
};
