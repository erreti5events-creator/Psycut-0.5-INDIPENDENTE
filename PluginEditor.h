#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

// Colour palette inspired by a pixel-art sunburst / rainbow cover: sky-blue and pink rays,
// rainbow stripes, dark navy panels.
namespace theme
{
    inline const juce::Colour bg        { 0xff0e1030 };
    inline const juce::Colour panel     { 0xf0121538 };
    inline const juce::Colour panel2    { 0xff1d2252 };
    inline const juce::Colour line      { 0xff4a52b0 };
    inline const juce::Colour text      { 0xfff4f6ff };
    inline const juce::Colour dim       { 0xffa3abe0 };

    inline const juce::Colour pink      { 0xffff2d95 };
    inline const juce::Colour pinkLight { 0xffff8cc6 };
    inline const juce::Colour blue      { 0xff1a86d9 };
    inline const juce::Colour blueLight { 0xff9cc8f0 };
    inline const juce::Colour red       { 0xffff3b3b };
    inline const juce::Colour orange    { 0xffff9a1f };
    inline const juce::Colour yellow    { 0xffffe14a };
    inline const juce::Colour green     { 0xff2bdc5a };
    inline const juce::Colour cyan      { 0xff35e0ff };
    inline const juce::Colour purple    { 0xffb04dff };

    // legacy names used by the step grid / scopes
    inline const juce::Colour accent    = pink;
    inline const juce::Colour accent2   = purple;
    inline const juce::Colour warn      = cyan;

    juce::Colour rainbow (float t);   // 0..1 -> red .. purple
}

class PsyLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PsyLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float sliderPos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
};

class PsyCutEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PsyCutEditor (PsyCutProcessor&);
    ~PsyCutEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void showPage (int index);
    void timerCallback() override;
    bool lastPlaying = false;

    PsyCutProcessor& proc;
    PsyLookAndFeel laf;           // must outlive the child components
    juce::Image background;

    juce::TextButton tabMain { "CUT" }, tabMod { "MODULATION" }, tabSteps { "STEP SEQUENCER" }, tabFx { "FX RACK" };
    std::unique_ptr<juce::Component> pageMain, pageMod, pageSteps, pageFx;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PsyCutEditor)
};
