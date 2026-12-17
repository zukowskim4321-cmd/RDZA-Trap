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
        auto radius = (float)juce::jmin(width / 2, height / 2) - 2.0f;
        auto cx = (float)x + (float)width * 0.5f;
        auto cy = (float)y + (float)height * 0.5f;
        auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        g.setColour(juce::Colour(0xff141614));
        g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

        g.setColour(juce::Colour(0xff4a5248));
        g.drawEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, 1.8f);

        juce::Path p;
        p.addRectangle(-1.6f, -radius + 2.0f, 3.2f, radius * 0.72f);
        p.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));

        g.setColour(juce::Colour(0xff76ff03));
        g.fillPath(p);
    }

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float, float,
                          const juce::Slider::SliderStyle, juce::Slider&) override
    {
        float cx = (float)x + (float)width * 0.5f;
        g.setColour(juce::Colour(0xff0f110f));
        g.fillRect(cx - 2.0f, (float)y, 4.0f, (float)height);

        float capH = 14.0f;
        float capW = (float)width - 4.0f;
        g.setColour(juce::Colour(0xff2a2e2a));
        g.fillRoundedRectangle(cx - capW * 0.5f, sliderPos - capH * 0.5f, capW, capH, 2.0f);
        g.setColour(juce::Colour(0xff76ff03));
        g.fillRect(cx - capW * 0.4f, sliderPos - 1.0f, capW * 0.8f, 2.0f);
    }
};

class RDZAKeyboardComponent : public juce::MidiKeyboardComponent
{
public:
    RDZAKeyboardComponent(juce::MidiKeyboardState& state)
        : juce::MidiKeyboardComponent(state, juce::MidiKeyboardComponent::horizontalKeyboard)
    {
        setAvailableRange(36, 84); // 4 oktawy (C2 - C6)
        setKeyWidth(22.5f);
    }

protected:
    void drawWhiteNote(int midiNoteNumber, juce::Graphics& g, juce::Rectangle<float> area,
                       bool isDown, bool isOver, juce::Colour, juce::Colour) override
    {
        auto keyRect = area.reduced(0.8f, 1.0f);
        if (isDown)
            keyRect.translate(0.0f, 4.0f); // Fizyczne ugięcie klawisza w dół!

        g.setColour(isDown ? juce::Colour(0xff9bb38e) : (isOver ? juce::Colour(0xffd8d2c2) : juce::Colour(0xffc9c1ae)));
        g.fillRoundedRectangle(keyRect, 2.0f);

        g.setColour(juce::Colour(0xff1a1a18));
        g.drawRoundedRectangle(keyRect, 2.0f, 1.0f);

        if (isDown)
        {
            g.setColour(juce::Colour(0xff76ff03).withAlpha(0.65f));
            g.drawRoundedRectangle(keyRect.reduced(1.0f), 2.0f, 2.0f);
        }

        if (midiNoteNumber % 12 == 0)
        {
            g.setColour(juce::Colours::black.withAlpha(0.6f));
            g.setFont(10.0f);
            g.drawText("C" + juce::String((midiNoteNumber / 12) - 1),
                       keyRect.removeFromBottom(16.0f), juce::Justification::centred);
        }
    }

    void drawBlackNote(int, juce::Graphics& g, juce::Rectangle<float> area,
                       bool isDown, bool isOver, juce::Colour) override
    {
        auto keyRect = area.reduced(0.5f, 0.0f);
        if (isDown)
            keyRect.translate(0.0f, 3.5f); // Fizyczne ugięcie czarnego klawisza!

        g.setColour(isDown ? juce::Colour(0xff2c3d24) : (isOver ? juce::Colour(0xff282826) : juce::Colour(0xff161615)));
        g.fillRoundedRectangle(keyRect, 2.0f);

        g.setColour(isDown ? juce::Colour(0xff76ff03) : juce::Colour(0xff3a3a36));
        g.drawRoundedRectangle(keyRect, 2.0f, isDown ? 1.5f : 0.8f);
    }
};

class RDZAAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit RDZAAudioProcessorEditor(RDZAAudioProcessor&);
    ~RDZAAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;

private:
    RDZAAudioProcessor& audioProcessor;
    RDZALookAndFeel rdzaLookAndFeel;
    juce::Image backgroundImage;

    // Przyciski nawigacji presetów przy ekranie OLED
    juce::TextButton prevPresetBtn { "<" }, nextPresetBtn { ">" };
    juce::TextButton categoryBtn { "CAT" }, randomBtn { "RND" };

    // 16 przycisków krokowych Arpeggiatora / Sekwencera
    std::array<juce::TextButton, 16> stepButtons;
    juce::TextButton arpToggleBtn { "ARP" }, holdToggleBtn { "HOLD" };

    // Główne gałki, suwaki stref i kółka Pitch/Mod
    juce::Slider cutoffKnob, resKnob, driveKnob, subKnob, detuneKnob;
    juce::Slider lfoRateKnob, lfoDepthKnob;
    juce::Slider chorusKnob, delayKnob, reverbKnob, shimmerKnob;
    juce::Slider arpGateKnob, arpSwingKnob, masterKnob;
    juce::Slider zone1Slider, zone2Slider, zone3Slider, zone4Slider;
    juce::Slider pitchWheelSlider, modWheelSlider;

    RDZAKeyboardComponent keyboardComponent;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::vector<std::unique_ptr<SliderAtt>> sliderAttachments;
    std::unique_ptr<ButtonAtt> arpBtnAtt, holdBtnAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RDZAAudioProcessorEditor)
};
