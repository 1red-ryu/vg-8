#pragma once
#include "PluginProcessor.h"
#include "../../gui/Skin.h"

// Two views. CLASSIC: the front panel, laid out like the drawing in the owner's manual (page 8), with the sockets, the GK-2A
// and the pedals in a strip below. MOUSE: a large display that is dragged, wheeled and clicked itself, over a list of patches.
class VG8Editor final : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer, private juce::ChangeListener
{
public:
    static constexpr int kW = 1200, kH = 776;

    explicit VG8Editor (VG8Processor&);
    ~VG8Editor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    class Panel;
    class Look;
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void open (const juce::Array<juce::File>&);
    void chooseSystem();
    void showMenu (juce::Component*);
    void showCardMenu (juce::Component*);
    void say (const juce::String&);

    VG8Processor& m_proc;
    std::unique_ptr<Look> m_look;
    juce::SharedResourcePointer<vg8skin::Shared> m_skin;
    std::unique_ptr<Panel> m_panel;
    vg8skin::Grain m_grain;
    juce::TooltipWindow m_tips { this, 700 };
    std::unique_ptr<juce::FileChooser> m_chooser;
    friend class Panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VG8Editor)
};
