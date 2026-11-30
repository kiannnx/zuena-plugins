#pragma once
#include "../Processor.h"

namespace sirena
{
class PanelStyle final : public juce::LookAndFeel_V4
{
  public:
    bool dark = false;
    juce::Colour paper() const;
    juce::Colour ink() const;
    juce::Colour muted() const;
    juce::Colour rim() const;
    void apply(bool);
    void drawRotarySlider(juce::Graphics &, int, int, int, int, float, float, float, juce::Slider &) override;
    void drawButtonBackground(juce::Graphics &, juce::Button &, const juce::Colour &, bool, bool) override;
    juce::Font getTextButtonFont(juce::TextButton &, int) override;
    juce::Font getComboBoxFont(juce::ComboBox &) override;
    juce::Font getPopupMenuFont() override;
    juce::Label *createSliderTextBox(juce::Slider &) override;
};

class Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
  public:
    explicit Editor(Processor &);
    ~Editor() override;
    void paint(juce::Graphics &) override;
    void resized() override;

    static constexpr int baseWidth = 960, baseHeight = 620;
    static constexpr std::size_t historyLength = 1000; // 4 s a un punto cada 4 ms

  private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    Processor &processor;
    PanelStyle style;
    std::array<juce::Slider, dials.size()> knobs;
    juce::ComboBox preset, key, scale, voice, mode;
    juce::TextButton midi, bypass, theme;
    std::array<std::unique_ptr<SliderAttachment>, dials.size()> knobLinks;
    std::array<std::unique_ptr<ComboAttachment>, 4> comboLinks;
    std::array<std::unique_ptr<ButtonAttachment>, 2> buttonLinks;
    juce::TooltipWindow tooltips{this, 550};
    juce::Rectangle<int> header, selectors, graph, readoutArea, controlsArea;
    std::array<juce::Rectangle<int>, dials.size()> labels;
    std::array<juce::Rectangle<int>, 4> selectorLabels;
    std::array<PitchFrame, historyLength> history{};
    std::array<PitchFrame, 256> incoming{};
    std::size_t historyHead = 0;
    LiveReadout shown;
    double centre = 60.0;
    bool liveShown = false;
    void timerCallback() override;
    void drawGraph(juce::Graphics &) const;
    void drawReadout(juce::Graphics &) const;
    void refreshTheme(bool);
    void refreshMode();
};

/** Nombre de nota en español con octava científica (60 = Do4). */
juce::String noteName(int midi);
} // namespace sirena
