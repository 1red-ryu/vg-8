// The parts of the mouse view: the display that takes the mouse, the number, and the list of patches with its search
#pragma once
#include "Controls.h"
#include "PluginProcessor.h"
#include "../../core/pointer.h"

namespace vg8ui
{
// Changing patches with the wheel or a drag: the number runs ahead, and the unit follows when it stands still
class PatchStepper
{
public:
    explicit PatchStepper (VG8Processor& p) : m_p (p) {}
    int shown() const { return m_pending >= 0 ? m_pending : jmax (0, m_p.engine.listedPatch()); }
    bool pending() const { return m_pending >= 0; }
    void step (int d)
    {
        if (! m_p.engine.ready()) return;
        const int n = m_p.engine.patchCount();
        m_pending = ((shown() + d) % n + n) % n;
        m_at = Time::getMillisecondCounter();
        m_sent = false;
    }
    void choose (int n)
    {
        if (! m_p.engine.ready()) return;
        m_pending = n;
        m_at = Time::getMillisecondCounter();
        m_sent = true;
        m_p.choosePatch (n);
    }
    bool tick()     // true when the number changed
    {
        if (m_pending < 0) return false;
        const auto age = Time::getMillisecondCounter() - m_at;
        if (! m_sent && age > 140) { m_sent = true; m_p.choosePatch (m_pending); }
        else if (m_sent && ((age > 300 && m_p.engine.listedPatch() == m_pending) || age > 3000)) { m_pending = -1; return true; }
        return false;
    }
private:
    VG8Processor& m_p;
    int m_pending = -1;
    uint32 m_at = 0;
    bool m_sent = false;
};

// Turns wheel events into whole notches
struct Wheel
{
    float rest = 0;
    int notches (const MouseWheelDetails& w)
    {
        if (w.isInertial) return 0;
        rest += (w.isReversed ? -w.deltaY : w.deltaY) / 0.234f;
        const int n = (int) rest;
        rest -= (float) n;
        return n;
    }
};

// Lies over the picture of the display. Values: drag or wheel. Names, icons and black tabs: click.
class Screen final : public Component
{
public:
    Screen (VG8Processor& p, PatchStepper& s) : m_p (p), m_step (s) { setWantsKeyboardFocus (false); }
    std::function<void()> onName;
    using Hit = vg8::Pointer::Hit;

    void tick (const vg8::Engine::Panel& p, bool on, int ms)
    {
        m_on = on;
        m_panel = p;
        if (! on) { m_pointer.stop(); setHover ({}); return; }
        if (m_wheelHold > 0 && (m_wheelHold -= ms) <= 0) m_pointer.release();
        m_pointer.tick (m_p.engine, p, ms);
        if (! m_down && isMouseOver()) look (m_at);
    }
    void paint (Graphics& g) override
    {
        if (m_hit.kind == Hit::none) return;
        const float k = scale();
        const auto r = Rectangle<float> (m_hit.x * k, m_hit.y * k, m_hit.w * k, m_hit.h * k).getIntersection (getLocalBounds().toFloat()).reduced (1);
        g.setColour (real() ? Colours::black.withAlpha (m_down ? 0.14f : 0.07f) : kAccent.withAlpha (m_down ? 0.20f : 0.10f));
        g.fillRoundedRectangle (r, 4);
        g.setColour (real() ? Colour (0xb0202604) : kAccent.withMultipliedBrightness (0.8f));
        g.drawRoundedRectangle (r, 4, m_down ? 2.5f : 1.6f);
    }
    void mouseMove (const MouseEvent& e) override { m_at = e.position; look (m_at); }
    void mouseExit (const MouseEvent&) override { setHover ({}); }
    void mouseDown (const MouseEvent& e) override
    {
        if (! m_on) return;
        m_at = e.position;
        if (e.mods.isPopupMenu())   // back to PLAY
        {
            m_pointer.stop();
            m_p.engine.setButton (vg8::kPlay, true); m_p.engine.setButton (vg8::kPlay, false);
            return;
        }
        m_down = m_fresh = true;
        m_rest = 0;
        m_wheelHold = 0;
        m_last = e.position;
        const auto h = m_pointer.press (m_p.engine, m_panel, m_at.x / scale(), m_at.y / scale());
        setHover (h);
        repaint();
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (! m_down) return;
        if (m_fresh && e.position.getDistanceFrom (m_last) < 3) return;
        if (m_fresh && e.source.isDragging() && m_hit.kind != Hit::patch) e.source.enableUnboundedMouseMovement (true);
        m_fresh = false;
        const auto d = e.position - m_last;
        m_last = e.position;
        const bool patch = m_hit.kind == Hit::patch;
        m_rest += (patch ? -d.y / 14 : (d.x - d.y) / 3.f) * (e.mods.isShiftDown() ? 0.15f : 1.f);
        const int n = (int) m_rest;
        if (n == 0) return;
        m_rest -= (float) n;
        if (patch) m_step.step (n); else m_pointer.turn (n);
    }
    void mouseUp (const MouseEvent&) override
    {
        if (! m_down) return;
        m_down = false;
        m_pointer.release();
        if (m_fresh && m_hit.kind == Hit::patch && onName) onName();
        repaint();
    }
    void mouseDoubleClick (const MouseEvent&) override { m_pointer.restore (m_panel); }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        const int n = m_wheel.notches (w);
        if (! m_on || m_down || n == 0) return;
        m_at = e.position;
        const auto h = vg8::Pointer::hit (m_panel, m_at.x / scale(), m_at.y / scale());
        if (h.kind == Hit::patch) { m_step.step (n); return; }
        if (h.kind != Hit::field) return;
        if (m_wheelHold <= 0 || m_pointer.target() != h.index) m_pointer.press (m_p.engine, m_panel, m_at.x / scale(), m_at.y / scale());
        m_pointer.turn (n);
        m_wheelHold = 600;
    }
    Hit::Kind over() const { return m_hit.kind; }

private:
    float scale() const { return (float) getWidth() / 160.f; }
    void look (Point<float> at) { setHover (m_on ? vg8::Pointer::hit (m_panel, at.x / scale(), at.y / scale()) : Hit {}); }
    void setHover (Hit h)
    {
        if (h.kind == m_hit.kind && h.index == m_hit.index && h.x == m_hit.x && h.y == m_hit.y && h.w == m_hit.w) return;
        m_hit = h;
        setMouseCursor (h.kind == Hit::field ? MouseCursor::UpDownLeftRightResizeCursor : h.kind == Hit::key ? MouseCursor::PointingHandCursor
                        : h.kind == Hit::patch ? MouseCursor::UpDownResizeCursor : MouseCursor::NormalCursor);
        repaint();
    }

    VG8Processor& m_p;
    PatchStepper& m_step;
    vg8::Pointer m_pointer;
    vg8::Engine::Panel m_panel;
    Hit m_hit;
    Wheel m_wheel;
    Point<float> m_at, m_last;
    bool m_on = false, m_down = false, m_fresh = false;
    float m_rest = 0;
    int m_wheelHold = 0;
};

// The names of all patches
class PatchNames
{
public:
    explicit PatchNames (VG8Processor& p) : m_p (p) {}
    const std::vector<vg8::Engine::PatchName>& all() const { return m_all; }
    int groups() const { return (int) m_all.size() / 32; }
    bool refresh()
    {
        auto n = m_p.engine.patchNames();
        if (n.size() == m_all.size() && std::equal (n.begin(), n.end(), m_all.begin(), [] (auto& a, auto& b) { return a.name == b.name && a.comment == b.comment && a.instrument == b.instrument; })) return false;
        m_all = std::move (n);
        return true;
    }
    static String group (int g) { return (g < 2 ? "USER " : "PRESET ") + String::charToString ((juce_wchar) ('A' + (g < 2 ? g : g - 2))); }
    void menu (PopupMenu& m, int current) const
    {
        for (int g = 0; g < groups(); ++g)
        {
            PopupMenu sub;
            for (int i = g * 32; i < g * 32 + 32; ++i)
            {
                if (i % 16 == 0 && i % 32) sub.addColumnBreak();
                if (i % 4 == 0 && i % 16) sub.addSeparator();
                sub.addItem (i + 1, VG8Processor::patchNumber (i).substring (1) + "   " + String (m_all[(size_t) i].name), true, i == current);
            }
            m.addSubMenu (group (g), sub, true, nullptr, current / 32 == g);
        }
    }
private:
    VG8Processor& m_p;
    std::vector<vg8::Engine::PatchName> m_all;
};

// The red number
class Number final : public Component, public SettableTooltipClient
{
public:
    Number (PatchStepper& s, PatchNames& n) : m_step (s), m_names (n) { setMouseCursor (MouseCursor::UpDownResizeCursor); }
    std::function<void()> onClick;
    void paint (Graphics& g) override
    {
        if (! isMouseOver (true)) return;
        g.setColour (kAccent.withAlpha (0.8f));
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1), 5, 1.4f);
    }
    void mouseEnter (const MouseEvent&) override { repaint(); }
    void mouseExit (const MouseEvent&) override { repaint(); }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override { if (const int n = m_wheel.notches (w)) m_step.step (n); }
    void mouseDown (const MouseEvent& e) override
    {
        m_menu = e.mods.isPopupMenu();
        m_done = 0;
        if (m_menu) showMenu();
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (m_menu) return;
        const int n = -e.getDistanceFromDragStartY() / 14;
        if (n != m_done) { m_step.step (n - m_done); m_done = n; m_dragged = true; }
    }
    void mouseUp (const MouseEvent&) override { if (! m_menu && ! m_dragged && onClick) onClick(); m_dragged = false; }
    void showMenu()
    {
        m_names.refresh();
        PopupMenu m;
        m_names.menu (m, m_step.shown());
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [me = SafePointer<Number> (this)] (int r) { if (me && r > 0) me->m_step.choose (r - 1); });
    }
private:
    PatchStepper& m_step;
    PatchNames& m_names;
    Wheel m_wheel;
    int m_done = 0;
    bool m_menu = false, m_dragged = false;
};

// All patches of a group as tiles, or what the search finds
class Browser final : public Component
{
public:
    Browser (PatchStepper& s, PatchNames& n) : m_step (s), m_names (n) {}
    static constexpr int kCols = 8, kRowH = 59;

    void setGroup (int g) { m_group = g; fill(); }
    int group() const { return m_group; }
    void setSearch (const String& s) { m_search = s.trim(); m_pick = 0; m_top = 0; fill(); }
    bool searching() const { return m_search.isNotEmpty(); }
    int found() const { return (int) m_items.size(); }
    void fill()
    {
        m_items.clear();
        const auto& all = m_names.all();
        if (! searching()) { for (int i = m_group * 32; i < jmin ((int) all.size(), m_group * 32 + 32); ++i) m_items.push_back (i); }
        else
        {
            const auto words = StringArray::fromTokens (m_search.toLowerCase(), true);
            for (int i = 0; i < (int) all.size(); ++i)
            {
                const auto& n = all[(size_t) i];
                const auto t = (VG8Processor::patchNumber (i) + " " + VG8Processor::patchNumber (i, true) + " " + n.name + " " + n.comment + " " + n.instrument).toLowerCase();
                bool ok = true;
                for (auto& w : words) ok = ok && t.contains (w);
                if (ok) m_items.push_back (i);
            }
        }
        scrollBy (0);
        repaint();
    }
    // Arrows and Return in the search box
    void movePick (int d) { if (! m_items.empty()) { m_pick = jlimit (0, found() - 1, m_pick + d); m_top = jlimit (jmax (0, m_pick / kCols - rows() + 1), m_pick / kCols, m_top); repaint(); } }
    void takePick() { if (m_pick < found()) m_step.choose (m_items[(size_t) m_pick]); }

    void paint (Graphics& g) override
    {
        if (m_items.empty()) { text (g, searching() ? "No patch matches \"" + m_search + "\"" : String(), (float) getWidth() / 2, 60, 15, kDim, false, Justification::centred, 700); return; }
        const auto& all = m_names.all();
        const int now = m_step.shown();
        for (int k = m_top * kCols; k < jmin (found(), (m_top + rows()) * kCols); ++k)
        {
            const int i = m_items[(size_t) k];
            const auto& n = all[(size_t) i];
            const auto r = cell (k).toFloat().reduced (2);
            const bool on = i == now;
            if (real()) g.setColour (on ? Colour (0xff33200a) : k == m_hover ? Colour (0xff232427) : Colour (0xff101113));
            else g.setColour (on ? Colour (0xff4a3a22) : k == m_hover ? Colour (0xff3f434a) : Colour (0xff24262a));
            g.fillRoundedRectangle (r, 4);
            if (on || (searching() && k == m_pick)) { g.setColour (on ? accent() : kDim); g.drawRoundedRectangle (r.reduced (0.7f), 4, 1.4f); }
            const auto in = r.reduced (7, 4);
            g.setColour (kRed);
            g.setFont (font (11, true));
            const auto number = searching() ? VG8Processor::patchNumber (i) : VG8Processor::patchNumber (i).substring (1);
            if (on) vg8skin::glowText (g, number, in.withHeight (13), Justification::centredLeft, kRed); else g.drawText (number, in.withHeight (13), Justification::centredLeft, false);
            g.setColour (accent());
            g.setFont (font (8.5f, true));
            if (String (n.instrument) != "AMP") g.drawText (n.instrument, in.withHeight (13), Justification::centredRight, false);
            g.setColour (Colours::white);
            g.setFont (font (15, true));
            g.drawText (String (n.name), in.withTrimmedTop (13).withHeight (19), Justification::centredLeft, false);
            g.setColour (kDim);
            g.setFont (font (10.5f));
            g.drawFittedText (String (n.comment), in.withTrimmedTop (32).toNearestInt(), Justification::centredLeft, 1, 0.8f);
        }
        const int total = (found() + kCols - 1) / kCols;
        if (total > rows())
        {
            const float h = (float) getHeight(), bar = h * (float) rows() / (float) total;
            g.setColour (kDim.withAlpha (0.6f));
            g.fillRoundedRectangle ((float) getWidth() - 4, h * (float) m_top / (float) total, 4, bar, 2);
        }
    }
    void mouseMove (const MouseEvent& e) override { hover (at (e.getPosition())); }
    void mouseExit (const MouseEvent&) override { hover (-1); }
    void mouseDown (const MouseEvent& e) override { if (const int k = at (e.getPosition()); k >= 0) { m_pick = k; m_step.choose (m_items[(size_t) k]); repaint(); } }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        const int n = m_wheel.notches (w);
        if (n == 0) return;
        if (searching()) scrollBy (-n);
        else if (onGroup) onGroup (jlimit (0, jmax (0, m_names.groups() - 1), m_group - n));
        hover (at (e.getPosition()));
    }
    std::function<void (int)> onGroup;

private:
    int rows() const { return jmax (1, getHeight() / kRowH); }
    Rectangle<int> cell (int k) const { const int w = (getWidth() - 6) / kCols; return { k % kCols * w, (k / kCols - m_top) * kRowH, w, kRowH }; }
    int at (Point<int> p) const { for (int k = m_top * kCols; k < jmin (found(), (m_top + rows()) * kCols); ++k) if (cell (k).contains (p)) return k; return -1; }
    void hover (int k) { if (k != m_hover) { m_hover = k; setMouseCursor (k >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); repaint(); } }
    void scrollBy (int d) { m_top = jlimit (0, jmax (0, (found() + kCols - 1) / kCols - rows()), m_top + d); repaint(); }

    PatchStepper& m_step;
    PatchNames& m_names;
    std::vector<int> m_items;
    String m_search;
    Wheel m_wheel;
    int m_group = 0, m_top = 0, m_hover = -1, m_pick = 0;
};
}
