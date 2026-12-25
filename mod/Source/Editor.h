#pragma once
#include "Processor.h"
#include "../../gui/Skin.h"
namespace Vg8ArtModule { const char* getNamedResource (const char*, int&); }

class ModEditor final : public juce::AudioProcessorEditor, private juce::Timer, private juce::ChangeListener
{
public:
    static constexpr int kW = 620, kH = 460;
    explicit ModEditor (ModProcessor&);
    ~ModEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class View;
    class Row;
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void arrange();
    int look() const;      // changes when something else has to be on the panel

    ModProcessor& m_proc;
    juce::SharedResourcePointer<vg8skin::Shared> m_skin;
    vg8skin::Plates m_plates { Vg8ArtModule::getNamedResource };
    vg8skin::Grain m_grain;
    std::unique_ptr<juce::Button> m_look;
    vg8skin::Link m_link;
    bool m_bypassed = false;
    std::unique_ptr<View> m_view;
    juce::OwnedArray<juce::Component> m_types;
    juce::OwnedArray<Row> m_rows;
    std::unique_ptr<juce::Component> m_on;
    juce::OwnedArray<juce::Component> m_tops;      // VG-8, VG-8EX, MOUSE, CLASSIC
    juce::OwnedArray<juce::Component> m_keys;      // below the display: TYPE back and forth, PAGE
    std::unique_ptr<class LcdPage> m_lcd;
    bool classic() const { return m_proc.state.state.getProperty ("view", m_skin->classic() ? 1 : 0).equals (1); }
    int m_shown = -1;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModEditor)
};
