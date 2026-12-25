// The list of the factory patches in a module plugin: what each of them has for this module. Search, click, wheel, arrows.
#pragma once
#include "../../gui/Skin.h"
#include "Processor.h"

class PresetBrowser final : public juce::Component, private juce::KeyListener
{
public:
    static constexpr int kRowH = 24, kTop = 34;
    explicit PresetBrowser (ModuleProcessor& p) : m_proc (p)
    {
        using namespace juce;
        newLook();
        m_search.setTextToShowWhenEmpty ("Search: name, sound, number", Colour (0xff8a8a8a));
        m_search.setFont (Font (FontOptions ("Arial", 14, Font::plain)));
        m_search.setIndents (9, 5);
        m_search.setSelectAllWhenFocused (true);
        m_search.setColour (TextEditor::backgroundColourId, Colour (0xff141414));
        m_search.setColour (TextEditor::textColourId, Colours::white);
        m_search.setColour (TextEditor::outlineColourId, Colour (0xff2c2c2c));
        m_search.onTextChange = [this] { m_top = 0; fill(); };
        m_search.onReturnKey = [this] { if (onClose) onClose(); };
        m_search.onEscapeKey = [this] { if (m_search.isEmpty()) { if (onClose) onClose(); } else m_search.clear(); };
        m_search.addKeyListener (this);
        addAndMakeVisible (m_search);
        setTitle ("Presets");
    }
    ~PresetBrowser() override { m_search.removeKeyListener (this); }

    std::function<void()> onClose;
    void open() { fill(); show (m_proc.preset()); }
    void fill()
    {
        m_list = m_proc.presets();
        m_items.clear();
        const auto words = juce::StringArray::fromTokens (m_search.getText().toLowerCase(), true);
        for (int i = 0; i < (int) m_list->size(); ++i)
        {
            const auto& p = (*m_list)[(size_t) i];
            const auto t = juce::String (p.place + " " + p.place.substr (1) + " " + p.name + " " + p.comment + " " + p.what).toLowerCase();
            bool ok = true;
            for (auto& w : words) ok = ok && t.contains (w);
            if (ok) m_items.push_back (i);
        }
        scrollBy (0);
        repaint();
    }
    void search (const juce::String& s) { m_search.setText (s); fill(); }
    int found() const { return (int) m_items.size(); }
    juce::Rectangle<int> row (int k) const { return { 0, kTop + (k - m_top) * kRowH, getWidth() - 8, kRowH }; }
    void step (int d)       // from the search box: the next of those shown
    {
        if (m_items.empty()) return;
        int at = -1;
        for (int k = 0; k < found(); ++k) if (m_items[(size_t) k] == m_proc.preset()) at = k;
        const int to = juce::jlimit (0, found() - 1, at < 0 ? 0 : at + d);
        m_proc.choosePreset (m_items[(size_t) to]);
        show (m_items[(size_t) to]);
    }

    static juce::Colour accentNow() { return vg8skin::real() ? vg8skin::kOrange : juce::Colour (0xff8f86ff); }
    void newLook()
    {
        m_search.setColour (juce::TextEditor::focusedOutlineColourId, accentNow());
        m_search.setColour (juce::TextEditor::highlightColourId, accentNow().withAlpha (0.5f));
        m_search.setColour (juce::CaretComponent::caretColourId, accentNow());
        repaint();
    }
    void resized() override { m_search.setBounds (0, 0, getWidth(), 26); scrollBy (0); }
    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        if (vg8skin::real()) { vg8skin::slot (g, getLocalBounds().toFloat(), 3); g.setColour (Colour (0xff0a0a0b)); g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1), 3); } else g.fillAll (Colours::black);
        const Colour dim (0xff8a8a8a), accent = accentNow();
        const auto put = [&] (const String& s, int x, int w, Rectangle<int> r, bool bold, Colour c) { g.setColour (c); g.setFont (Font (FontOptions ("Arial", 13, bold ? Font::bold : Font::plain))); g.drawText (s, x, r.getY(), w, r.getHeight() - 2, Justification::centredLeft, true); };
        if (m_items.empty()) { put (m_list->empty() ? "No patches: the system files of this unit are missing." : "Nothing matches \"" + m_search.getText() + "\".", 9, getWidth() - 20, { 0, kTop, getWidth(), 30 }, false, dim); return; }
        const int now = m_proc.preset();
        for (int k = m_top; k < jmin (found(), m_top + rows()); ++k)
        {
            const auto& p = (*m_list)[(size_t) m_items[(size_t) k]];
            const auto r = row (k);
            const bool on = m_items[(size_t) k] == now, over = k == m_hover;
            if (on || over) { g.setColour (Colour (on ? (vg8skin::real() ? 0xff33200a : 0xff262440) : 0xff1a1a1a)); g.fillRect (r); }
            if (on) { g.setColour (accent); g.fillRect (r.withWidth (3)); }
            put (String (p.place), 9, 44, r, false, accent);
            put (String (p.name), 56, 80, r, true, Colours::white);
            put (String (p.comment).trim(), 140, 164, r, false, dim);
            put (String (p.what), 308, r.getRight() - 312, r, false, on || over ? Colours::white : dim);
        }
        if (found() > rows())
        {
            const float h = (float) (getHeight() - kTop);
            g.setColour (dim.withAlpha (0.6f));
            g.fillRect ((float) getWidth() - 4, (float) kTop + h * (float) m_top / (float) found(), 4.f, jmax (8.f, h * (float) rows() / (float) found()));
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { hover (at (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override { hover (-1); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        m_bar = e.x >= getWidth() - 10 && found() > rows();
        if (m_bar) { mouseDrag (e); return; }
        if (const int k = at (e.getPosition()); k >= 0) { m_proc.choosePreset (m_items[(size_t) k]); repaint(); }
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (m_bar) { m_top = juce::roundToInt ((float) (e.y - kTop) / (float) (getHeight() - kTop) * (float) found()) - rows() / 2; scrollBy (0); } }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (at (e.getPosition()) >= 0 && onClose) onClose(); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        m_wheel += w.deltaY * (w.isReversed ? -1.f : 1.f) * 12.f;     // a notch is about a quarter: three rows
        const int n = (int) m_wheel;
        m_wheel -= (float) n;
        if (n) { scrollBy (-n); hover (at (e.getPosition())); }
    }

private:
    int rows() const { return juce::jmax (1, (getHeight() - kTop) / kRowH); }
    int at (juce::Point<int> p) const { for (int k = m_top; k < juce::jmin (found(), m_top + rows()); ++k) if (row (k).contains (p)) return k; return -1; }
    void hover (int k) { if (k != m_hover) { m_hover = k; setMouseCursor (k >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); repaint(); } }
    void scrollBy (int d) { m_top = juce::jlimit (0, juce::jmax (0, found() - rows()), m_top + d); repaint(); }
    void show (int item) { for (int k = 0; k < found(); ++k) if (m_items[(size_t) k] == item && (k < m_top || k >= m_top + rows())) m_top = k - rows() / 2; scrollBy (0); }
    bool keyPressed (const juce::KeyPress& k, juce::Component*) override
    {
        const int d = k.isKeyCode (juce::KeyPress::downKey) ? 1 : k.isKeyCode (juce::KeyPress::upKey) ? -1 : k.isKeyCode (juce::KeyPress::pageDownKey) ? rows() : k.isKeyCode (juce::KeyPress::pageUpKey) ? -rows() : 0;
        if (d) step (d);
        return d != 0;
    }

    ModuleProcessor& m_proc;
    std::shared_ptr<const std::vector<vg8m::Preset>> m_list = std::make_shared<const std::vector<vg8m::Preset>>();
    std::vector<int> m_items;       // index in m_list
    juce::TextEditor m_search;
    float m_wheel = 0;
    int m_top = 0, m_hover = -1;
    bool m_bar = false;
};
