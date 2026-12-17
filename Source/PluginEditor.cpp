#include "PluginEditor.h"

RDZAAudioProcessorEditor::RDZAAudioProcessorEditor(RDZAAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    backgroundImage = juce::ImageCache::getFromMemory(BinaryData::background_png_png, BinaryData::background_png_pngSize);

    auto setupKnob = [this](juce::Slider& slider)
    {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider.setLookAndFeel(&rdzaLookAndFeel);
        addAndMakeVisible(slider);
    };

    setupKnob(cutoffSlider);
    setupKnob(resSlider);
    setupKnob(driveSlider);
    setupKnob(masterSlider);

    cutoffAttachment = std::make_unique<SliderAttachment>(audioProcessor.apvts, "CUTOFF", cutoffSlider);
    resAttachment = std::make_unique<SliderAttachment>(audioProcessor.apvts, "RESONANCE", resSlider);
    driveAttachment = std::make_unique<SliderAttachment>(audioProcessor.apvts, "DRIVE", driveSlider);
    masterAttachment = std::make_unique<SliderAttachment>(audioProcessor.apvts, "MASTER_GAIN", masterSlider);

    setSize(1200, 860);
}

RDZAAudioProcessorEditor::~RDZAAudioProcessorEditor()
{
    cutoffSlider.setLookAndFeel(nullptr);
    resSlider.setLookAndFeel(nullptr);
    driveSlider.setLookAndFeel(nullptr);
    masterSlider.setLookAndFeel(nullptr);
}

void RDZAAudioProcessorEditor::paint(juce::Graphics& g)
{
    if (backgroundImage.isValid())
        g.drawImage(backgroundImage, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
    else
        g.fillAll(juce::Colours::black);
}

void RDZAAudioProcessorEditor::resized()
{
    // Pozycje dopasowane do gniazd na Twoim tle (skala 1200x860)
    cutoffSlider.setBounds(118, 286, 76, 76);     // FILTER -> CUTOFF
    resSlider.setBounds(198, 286, 56, 56);        // FILTER -> RESONANCE
    driveSlider.setBounds(52, 412, 56, 56);       // FILTER -> DRIVE
    masterSlider.setBounds(902, 72, 84, 84);      // MASTER -> VOLUME
}
