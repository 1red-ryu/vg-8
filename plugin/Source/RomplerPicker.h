#pragma once
#include "RomplerHost.h"
#include "Controls.h"

// The list of instruments with a search field, over the panel
class RomplerPicker final : public juce::Component, private juce::ListBoxModel, private juce::KeyListener
{
public:
    static constexpr int kW = 560, kH = 540;
    std::function<void (juce::File)> onPick;
    std::function<void()> onBrowse;

    RomplerPicker()
    {
        using namespace vg8ui;
        m_search.setTextToShowWhenEmpty ("Search instruments", kDim);
        m_search.setFont (font (16));
        m_search.setIndents (11, 8);
        for (auto [id, c] : { std::pair (juce::TextEditor::backgroundColourId, kLine), std::pair (juce::TextEditor::textColourId, juce::Colours::white),
                              std::pair (juce::TextEditor::outlineColourId, juce::Colour (0xff4b4f56)), std::pair (juce::TextEditor::focusedOutlineColourId, kAccent) }) m_search.setColour (id, c);
        m_search.setColour (juce::CaretComponent::caretColourId, kAccent);
        m_search.onTextChange = [this] { filter(); };
        m_search.onReturnKey = [this] { take (m_list.getSelectedRow()); };
        m_search.onEscapeKey = [this] { setVisible (false); };
        m_search.addKeyListener (this);
        m_list.setModel (this);
        m_list.setRowHeight (30);
        m_list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        m_browse.setButtonText ("Other VST3 file...");
        m_browse.onClick = [this] { setVisible (false); if (onBrowse) onBrowse(); };
        m_close.setButtonText ("Close");
        m_close.onClick = [this] { setVisible (false); };
        for (auto* c : std::initializer_list<juce::Component*> { &m_search, &m_list, &m_browse, &m_close }) addAndMakeVisible (c);
        setSize (kW, kH);
    }
    void open() { m_search.clear(); filter(); setVisible (true); toFront (false); if (isShowing()) m_search.grabKeyboardFocus(); }
    void search (const juce::String& s) { m_search.setText (s, juce::sendNotificationSync); }
    int found() const { return (int) m_rows.size(); }
    void take (int row) { if (row >= 0 && row < found()) { const auto f = m_rows[(size_t) row]->file; setVisible (false); if (onPick) onPick (f); } }

    void paint (juce::Graphics& g) override
    {
        g.setColour (juce::Colour (vg8ui::real() ? 0xf4101113 : 0xff232529)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 6);
        g.setColour (vg8ui::accent()); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.75f), 6, 1.5f);
        if (m_rows.empty()) { g.setColour (vg8ui::kDim); g.setFont (vg8ui::font (15)); g.drawText ("No instrument with this name", m_list.getBounds(), juce::Justification::centred, false); }
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        m_search.setBounds (r.removeFromTop (38));
        auto b = r.removeFromBottom (32);
        m_browse.setBounds (b.removeFromLeft (170)); m_close.setBounds (b.removeFromRight (90));
        m_list.setBounds (r.reduced (0, 10));
    }

private:
    int getNumRows() override { return found(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= found()) return;
        const auto& e = *m_rows[(size_t) row];
        if (selected) { g.setColour (juce::Colour (vg8ui::real() ? 0xff33200a : 0xff4a4f57)); g.fillRoundedRectangle (0, 0, (float) w, (float) h, 3); }
        g.setFont (vg8ui::font (15)); g.setColour (selected ? juce::Colours::white : vg8ui::kText);
        g.drawText (e.name, 10, 0, w * 3 / 5 - 10, h, juce::Justification::centredLeft, true);
        g.setFont (vg8ui::font (13)); g.setColour (vg8ui::kDim);
        g.drawText (e.vendor, w * 3 / 5, 0, w * 2 / 5 - 12, h, juce::Justification::centredRight, true);
    }
    void listBoxItemClicked (int row, const juce::MouseEvent&) override { take (row); }
    bool keyPressed (const juce::KeyPress& k, juce::Component*) override
    {
        const int d = k == juce::KeyPress::upKey ? -1 : k == juce::KeyPress::downKey ? 1 : 0;
        if (d && found()) m_list.selectRow (juce::jlimit (0, found() - 1, m_list.getSelectedRow() + d));
        return d != 0;
    }
    void filter()
    {
        const auto words = juce::StringArray::fromTokens (m_search.getText(), " ", "");
        m_rows.clear();
        for (auto& e : RomplerHost::instruments())
        {
            bool all = true;
            for (auto& w : words) all &= w.isEmpty() || e.name.containsIgnoreCase (w) || e.vendor.containsIgnoreCase (w);
            if (all) m_rows.push_back (&e);
        }
        m_list.updateContent();
        m_list.selectRow (0);
        repaint();
    }
    juce::TextEditor m_search;
    juce::ListBox m_list;
    juce::TextButton m_browse, m_close;
    std::vector<const RomplerHost::Entry*> m_rows;
};
