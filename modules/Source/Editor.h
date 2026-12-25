#pragma once
#include "Processor.h"
#include "../../gui/Skin.h"
namespace Vg8ArtModule { const char* getNamedResource (const char*, int&); }

class ModuleEditor final : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer, private juce::ChangeListener
{
public:
    static constexpr int kW = 640;
    explicit ModuleEditor (ModuleProcessor&);
    ~ModuleEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override { arrange(); }
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int, int) override;
    bool classic() const { return m_proc.state.state.getProperty ("view", m_skin->classic() ? 1 : 0).equals (1); }
    void refresh() { timerCallback(); }
    void browse (bool on);
    void stepPreset (int by);

    class Words;    // a list, all words to pick from side by side
    class Row;      // LABEL ... VALUE with a bar
    class Cell;     // a number in a table
    class Bars;     // the resonators of the body
    class Name;     // the preset: click for the list, wheel for the next
    class PresetBrowser& browser() { return *m_browser; }
    bool browsing() const;
private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    int arrange (const vg8m::Now* measure = nullptr);     // returns the height it needs; places nothing when it only measures
    juce::String look() const;                            // changes when something else has to be on the panel
    void menu();

    ModuleProcessor& m_proc;
    juce::SharedResourcePointer<vg8skin::Shared> m_skin;
    vg8skin::Plates m_plates { Vg8ArtModule::getNamedResource };
    vg8skin::Grain m_grain;
    std::unique_ptr<juce::Button> m_look;
    vg8skin::Link m_link;
    int m_height = 300;
    juce::OwnedArray<Words> m_words;            // per parameter, null for numbers
    juce::OwnedArray<Row> m_rows;               // per parameter, null for lists
    juce::OwnedArray<Cell> m_cells;             // per control, null unless it is in a table
    std::unique_ptr<Bars> m_bars;
    std::unique_ptr<Words> m_input;
    juce::OwnedArray<Row> m_levels;             // IN, OUT
    juce::OwnedArray<juce::Component> m_tops;   // VG-8, VG-8EX, MOUSE, CLASSIC, ON
    juce::OwnedArray<juce::Component> m_keys;   // classic: TYPE - +, PAGE
    std::unique_ptr<juce::Button> m_menu, m_files, m_prev, m_next;
    std::unique_ptr<Name> m_name;
    std::unique_ptr<class PresetBrowser> m_browser;
    std::unique_ptr<class ModuleLcd> m_lcd;
    std::unique_ptr<juce::FileChooser> m_chooser;
    std::vector<std::tuple<juce::String, int, int>> m_texts;    // text, x, y: headings of the table
    juce::String m_shown, m_error, m_values;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModuleEditor)
};
