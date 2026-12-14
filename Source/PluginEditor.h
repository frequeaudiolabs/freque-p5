#pragma once
#include "PluginProcessor.h"
class P5Editor : public juce::AudioProcessorEditor {
public:
    explicit P5Editor(P5Processor&);
    ~P5Editor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    struct Ctl {
        const p5::PDef* d = nullptr; juce::Label label;
        std::unique_ptr<juce::Slider> s; std::unique_ptr<juce::ToggleButton> t; std::unique_ptr<juce::ComboBox> c;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sa;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> ba;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> ca;
    };
    struct Group { juce::String name; juce::GroupComponent box; std::vector<Ctl*> knobs, toggles, combos; int w = 0, h = 0; };
    void refreshBank(); void refreshName(); void choose(int i);
    P5Processor& proc; juce::LookAndFeel_V4 laf;
    std::vector<std::unique_ptr<Ctl>> ctls; std::vector<std::unique_ptr<Group>> groups;
    juce::TextEditor nameBox; juce::ComboBox bankBox; juce::TextButton prev{ "<" }, next{ ">" }, load{ "Load .syx" }, save{ "Save .syx" };
    juce::ToggleButton eight{ "8 voices" }; juce::Slider master; juce::Label masterLab{ {}, "MASTER" }, status;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> eightA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterA;
    std::unique_ptr<juce::FileChooser> chooser;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(P5Editor)
};
