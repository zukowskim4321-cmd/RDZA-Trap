#pragma once
#include "PluginProcessor.h"
#include "BinaryData.h"
#include <juce_audio_utils/juce_audio_utils.h>

class RDZALookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, const float rotaryStartAngle,
                          const float rotaryEndAngle, juce::Slider&) override
    {
        auto radius = (float)juce::jmin(width / 2, height / 2) - 1.5f;
        auto cx = (float)x + (float)width * 0.5f;
        auto cy = (float)y + (float)height * 0.5f;
        auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        g.setColour(juce::Colour(0xff141614));
        g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

        g.setColour(juce::Colour(0xff4e574c));
        g.drawEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, 1.5f);

        juce::Path p;
        p.addRectangle(-1.4f, -radius + 1.5f, 2.8f, radius * 0.72f);
        p.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));

        g.setColour(juce::Colour(0xff76ff03));
        g.fillPath(p);
    }

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float, float,
                          const juce::Slider::SliderStyle, juce::Slider&) override
    {
        float cx = (float)x + (float)width * 0.5f;
        g.setColour(juce::Colour(0xff0b0d0b));
        g.fillRect(cx - 1.5f, (float)y, 3.0f, (float)height);

        float capH = 11.0f;
        float capW = (float)width - 2.0f;
        g.setColour(juce::Colour(0xff2c312c));
        g.fillRoundedRectangle(cx - capW * 0.5f, sliderPos - capH * 0.5f, capW, capH, 2.0f);
        g.setColour(juce::Colour(0xff76ff03));
        g.fillRect(cx - capW * 0.38f, sliderPos - 0.8f, capW * 0.76f, 1.6f);
    }
};

class RDZAKeyboardComponent : public juce::MidiKeyboardComponent
{
public:
    RDZAKeyboardComponent(juce::MidiKeyboardState& state)
        : juce::MidiKeyboardComponent(state, juce::MidiKeyboardComponent::horizontalKeyboard)
    {
        setAvailableRange(36, 84); // 4 oktawy (C2 - C6) = 29 białych klawiszy
        setKeyWidth(29.1f);        // 29 * 29.1 = 844 px (idealnie wypełnia wnękę!)
    }

protected:
    void drawWhiteNote(int midiNoteNumber, juce::Graphics& g, juce::Rectangle<float> area,
                       bool isDown, bool isOver, juce::Colour, juce::Colour) override
    {
        auto keyRect = area.reduced(0.7f, 1.0f);
        if (isDown)
            keyRect.translate(0.0f, 3.5f);

        g.setColour(isDown ? juce::Colour(0xff9bb38e) : (isOver ? juce::Colour(0xffd8d2c2) : juce::Colour(0xffc9c1ae)));
        g.fillRoundedRectangle(keyRect, 2.0f);

        g.setColour(juce::Colour(0xff1a1a18));
        g.drawRoundedRectangle(keyRect, 2.0f, 1.0f);

        if (isDown)
        {
            g.setColour(juce::Colour(0xff76ff03).withAlpha(0.75f));
            g.drawRoundedRectangle(keyRect.reduced(1.0f), 2.0f, 1.8f);
        }

        if (midiNoteNumber % 12 == 0)
        {
            g.setColour(juce::Colours::black.withAlpha(0.65f));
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
            keyRect.translate(0.0f, 3.0f);

        g.setColour(isDown ? juce::Colour(0xff2c3d24) : (isOver ? juce::Colour(0xff282826) : juce::Colour(0xff161615)));
        g.fillRoundedRectangle(keyRect, 2.0f);

        g.setColour(isDown ? juce::Colour(0xff76ff03) : juce::Colour(0xff3a3a36));
        g.drawRoundedRectangle(keyRect, 2.0f, isDown ? 1.4f : 0.8f);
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

    RDZAAudioProcessor& audioProcessor;
    RDZALookAndFeel rdzaLookAndFeel;
    juce::Image backgroundImage;
    juce::Rectangle<int> oledDisplayRect;
    juce::Rectangle<int> samplerWaveRect;

    juce::TextButton prevPresetBtn { "<" }, nextPresetBtn { ">" };
    juce::TextButton categoryBtn { "FOLDERS" }, randomBtn { "RND" };

    // 5S Sampler przyciski i gałki
    juce::TextButton samplerOnBtn { "ON" }, samplerLoopBtn { "LOOP" };
    juce::Slider smplStartKnob, smplLengthKnob, smplPitchKnob;

    // 16 przycisków krokowych Arpeggiatora / Sekwencera
    std::array<juce::TextButton, 16> stepButtons;
    juce::TextButton arpToggleBtn { "ARP" }, holdToggleBtn { "HOLD" };

    // Gałki syntezatora i efektów
    juce::Slider cutoffKnob, resKnob, driveKnob, subKnob, detuneKnob;
    juce::Slider lfoRateKnob, lfoDepthKnob;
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
    std::unique_ptr<ButtonAtt> arpBtnAtt, holdBtnAtt, smplOnAtt, smplLoopAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RDZAAudioProcessorEditor)
};
