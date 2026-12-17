#pragma once
#include "PluginProcessor.h"
#include "BinaryData.h"

class RDZAKnobLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, const float rotaryStartAngle,
                          const float rotaryEndAngle, juce::Slider&) override
    {
        auto radius = (float)juce::jmin(width / 2, height / 2) - 4.0f;
        auto centreX = (float)x + (float)width * 0.5f;
        auto centreY = (float)y + (float)height * 0.5f;
        auto rx = centreX - radius;
        auto ry = centreY - radius;
        auto rw = radius * 2.0f;
        auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        // Korpus gałki (ciemny metal)
        g.setColour(juce::Colour(0xff141614));
        g.fillEllipse(rx, ry, rw, rw);

        // Obramowanie
        g.setColour(juce::Colour(0xff4a5248));
        g.drawEllipse(rx, ry, rw, rw, 2.0f);

        // Toksycznie zielony wskaźnik pozycji na skali
        juce::Path p;
        auto pointerLength = radius * 0.72f;
        auto pointerThickness = 3.0f;
        p.addRectangle(-pointerThickness * 0.5f, -radius + 2.0f, pointerThickness, pointerLength);
        p.applyTransform(juce::AffineTransform::rotation(angle).translated(centreX, centreY));

        g.setColour(juce::Colour(0xff76ff03));
        g.fillPath(p);
    }
};

class RDZAAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit RDZAAudioProcessorEditor(RDZAAudioProcessor&);
    ~RDZAAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    RDZAAudioProcessor& audioProcessor;
    RDZAKnobLookAndFeel rdzaLookAndFeel;
    juce::Image backgroundImage;

    juce::Slider cutoffSlider, resSlider, driveSlider, masterSlider;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> cutoffAttachment, resAttachment, driveAttachment, masterAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RDZAAudioProcessorEditor)
};
