// The MODULATION page as the display of the unit shows it, in 160 x 64 dots, with knobs that take the mouse.
// Own drawing and own 5 x 7 letters; nothing from the unit's memory is in here.
#pragma once
#include "../../gui/Skin.h"
#include "Processor.h"

class LcdPage final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit LcdPage (ModProcessor& p) : m_proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); setTitle ("Modulation page"); }

    struct Knob { const char* id; const char* label; int x, y; };       // place of the number, as in the unit's own table
    static std::vector<Knob> knobs (int type, bool ex, int page)
    {
        using namespace vg8mod;
        const Knob fb { "fback", "F-BACK", 99, 10 }, lev { "level", type == kFlanger ? "FL-LEV" : "CHO-LEV", 147, 10 }, pd { "pdelay", "P-DELAY", 28, 42 },
                   dep { "depth", "DEPTH", 76, 42 }, rate { "rate", "RATE", 124, 42 }, res { "reso", "RESO", 99, 10 }, fr { "freq", "FREQ", 147, 10 }, ph { "mphase", "M-PHASE", 28, 42 };
        switch (type)
        {
            case kDimCho: return { lev, pd, dep, rate };
            case kTwinCho: case kStCho: return { fb, lev, pd, dep, rate };
            case kFlanger: if (page) return { ph }; return { fb, lev, pd, dep, rate };
            case kAPhaser: if (ex) return { res, fr, ph, dep, rate }; return { res, ph, dep, rate };
            case kMPhaser: return { res, fr };
            default: return { ph, dep, rate };
        }
    }
    bool pages() const { return m_proc.params().type == vg8mod::kFlanger; }
    void turnPage() { m_page = pages() && ! m_page; repaint(); }
    void refresh()
    {
        if (! pages()) m_page = 0;
        draw();
        if (m_dots != m_shown) { m_shown = m_dots; repaint(); }
    }
    // the middle of a knob in the component, for the tests
    juce::Point<float> place (const char* id) const
    {
        const auto p = m_proc.params();
        for (const auto& k : knobs (p.type, p.ex, m_page)) if (juce::String (k.id) == id) return { ((float) k.x - 9.f) * getWidth() / 160.f, ((float) k.y + 5.f) * getHeight() / 64.f };
        return {};
    }

    void newLook() { m_drawn = {}; repaint(); }
    void paint (juce::Graphics& g) override
    {
        const float s = getWidth() / 160.f;
        if (vg8skin::real())
        {
            if (m_picture.isNull() || m_drawn != m_shown) { m_drawn = m_shown; vg8skin::lcd (m_picture, m_drawn, true); }
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImage (m_picture, getLocalBounds().toFloat());
            vg8skin::lcdGlass (g, getLocalBounds().toFloat());
            return;
        }
        g.fillAll (juce::Colour (0xffb7c4a6));
        g.setColour (juce::Colour (0xff1c2620));
        for (int y = 0; y < 64; ++y) for (int x = 0; x < 160; ++x) if (m_shown[(size_t) (y * 160 + x)]) g.fillRect ((float) x * s, (float) y * s, s * 0.92f, s * 0.92f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        m_held = at (e.position);
        m_from = nullptr;
        if (m_held == kPageBox) { turnPage(); return; }
        if (m_held == kType) { menu(); return; }
        if (auto* p = par (m_held)) { m_from = p; m_start = p->convertFrom0to1 (p->getValue()); p->beginChangeGesture(); }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (m_from == nullptr) return;
        const auto d = e.getOffsetFromDragStart();
        const float step = (float) (d.x - d.y) * (e.mods.isShiftDown() ? 0.1f : 0.5f);
        if (juce::String (m_from->paramID) == "rate") m_from->setValueNotifyingHost (juce::jlimit (0.f, 1.f, m_from->convertTo0to1 (m_start) + step / 100.f));
        else set (*m_from, m_start + std::round (step));
    }
    void mouseUp (const juce::MouseEvent&) override { if (m_from != nullptr) m_from->endChangeGesture(); m_from = nullptr; }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (auto* p = par (at (e.position))) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); } }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const float by = (std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : w.deltaX) * (w.isReversed ? -1.f : 1.f);
        if (by == 0) return;
        const int i = at (e.position), n = by > 0 ? 1 : -1;
        if (i == kType) { stepType (n); return; }
        if (auto* p = par (i)) { p->beginChangeGesture(); set (*p, p->convertFrom0to1 (p->getValue()) + (float) n * (juce::String (p->paramID) == "rate" ? 0.1f : 1.f)); p->endChangeGesture(); }
    }
    void stepType (int n)
    {
        const auto l = m_proc.types();
        const int now = (int) (std::find (l.begin(), l.end(), m_proc.params().type) - l.begin());
        m_proc.setType (l[(size_t) juce::jlimit (0, (int) l.size() - 1, now + n)]);
    }

private:
    static constexpr int kNone = -1, kType = -2, kPageBox = -3;
    int at (juce::Point<float> q) const
    {
        const float x = q.x * 160.f / (float) getWidth(), y = q.y * 64.f / (float) getHeight();
        if (y < 9) return pages() && x > 143 ? kPageBox : kNone;
        const auto p = m_proc.params();
        const auto l = knobs (p.type, p.ex, m_page);
        for (int i = 0; i < (int) l.size(); ++i) if (std::abs (x - (float) l[(size_t) i].x + 3) < 24 && y > (float) l[(size_t) i].y - 5 && y < (float) l[(size_t) i].y + 24) return i;
        return ! m_page && x < 75 && y < 36 ? kType : kNone;
    }
    juce::RangedAudioParameter* par (int i) const
    {
        const auto p = m_proc.params();
        const auto l = knobs (p.type, p.ex, m_page);
        return i >= 0 && i < (int) l.size() ? m_proc.state.getParameter (l[(size_t) i].id) : nullptr;
    }
    static void set (juce::RangedAudioParameter& p, float v) { p.setValueNotifyingHost (p.convertTo0to1 (p.getNormalisableRange().getRange().clipValue (v))); }
    void menu()
    {
        juce::PopupMenu m;
        for (int t : m_proc.types()) m.addItem (t, ModProcessor::typeName (t), true, t == m_proc.params().type);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe = juce::Component::SafePointer<LcdPage> (this)] (int t) { if (safe != nullptr && t > 0) safe->m_proc.setType (t); });
    }

    static const char* glyph (juce::juce_wchar c)       // 7 rows of 5 dots, as octal-ish digits: two characters a row
    {
        static const char* const letters[26] = {
            "0E11111F111111", "1E11111E11111E", "0E11101010110E", "1E11111111111E", "1F10101E10101F", "1F10101E101010", "0E11101713110F", "1111111F111111", "0E04040404040E",
            "0702020202120C", "11121418141211", "1010101010101F", "111B1515111111", "11191513111111", "0E11111111110E", "1E11111E101010", "0E11111115120D", "1E11111E141211",
            "0F10100E01011E", "1F040404040404", "1111111111110E", "11111111110A04", "1111111515150A", "11110A040A1111", "11110A04040404", "1F01020408101F" };
        static const char* const digits[10] = {
            "0E11131519110E", "040C040404040E", "0E11010204081F", "1F02040201110E", "02060A121F0202", "1F101E0101110E", "0608101E11110E", "1F010204080808", "0E11110E11110E", "0E11110F01020C" };
        if (c >= 'A' && c <= 'Z') return letters[c - 'A'];
        if (c >= '0' && c <= '9') return digits[c - '0'];
        if (c == 'z') return "00001F0204081F";
        if (c == '-') return "0000000E000000";
        if (c == '.') return "00000000000C0C";
        return "00000000000000";
    }
    void dot (int x, int y, bool on = true) { if (x >= 0 && y >= 0 && x < 160 && y < 64) m_dots[(size_t) (y * 160 + x)] = on; }
    void text (const juce::String& s, int x, int y, bool inverse = false)
    {
        const auto hex = [] (char c) { return c <= '9' ? c - '0' : c - 'A' + 10; };
        if (inverse) for (int j = -1; j < 8; ++j) for (int i = -1; i < s.length() * 6; ++i) dot (x + i, y + j);
        for (int n = 0; n < s.length(); ++n)
        {
            const char* q = glyph (s[n]);
            for (int j = 0; j < 7; ++j) for (int i = 0; i < 5; ++i) if ((hex (q[j * 2]) * 16 + hex (q[j * 2 + 1])) >> (4 - i) & 1) dot (x + n * 6 + i, y + j, ! inverse);
        }
    }
    void draw()
    {
        m_dots.fill (false);
        const auto p = m_proc.params();
        text ("MODULATION", 2, 0);
        for (int x = 0; x < 160; ++x) dot (x, 8);
        if (pages()) for (int b = 0; b < 2; ++b) for (int j = 0; j < 6; ++j) for (int i = 0; i < 7; ++i) if (b == m_page || i == 0 || j == 0 || i == 6 || j == 5) dot (145 + b * 7 + i, 1 + j);
        if (! m_page) { const juce::String n = ModProcessor::typeName (p.type); text (n, 66 - n.length() * 6, 16, true); text ("TYPE", 36, 27); }
        for (const auto& k : knobs (p.type, p.ex, m_page))
        {
            auto& q = *m_proc.state.getParameter (k.id);
            const juce::String label (k.label);
            const int lx = juce::jlimit (0, 160 - label.length() * 6, k.x - 5 - label.length() * 3);
            text (label, lx, k.y + 15);
            const auto v = q.getCurrentValueAsText();
            if (juce::String (k.id) == "rate") { text (v + "Hz", k.x - 24, k.y + 5); continue; }
            text (v, k.x, k.y);
            // a dark disc with a light pointer, seven o'clock to five o'clock
            const float cx = (float) k.x - 9.5f, cy = (float) k.y + 5.f, a = juce::degreesToRadians (-150.f + 300.f * q.getValue());
            for (int j = -8; j <= 8; ++j) for (int i = -8; i <= 8; ++i)
            {
                if (i * i + j * j > 60) continue;
                const float along = (float) i * std::sin (a) - (float) j * std::cos (a), across = std::abs ((float) i * std::cos (a) + (float) j * std::sin (a));
                dot ((int) std::floor (cx) + i, (int) cy + j, ! (along > 0.5f && along < 7.f && across < 0.9f));
            }
        }
    }

    ModProcessor& m_proc;
    std::array<bool, 160 * 64> m_dots {}, m_shown {};
    decltype (m_shown) m_drawn {};
    juce::Image m_picture;
    int m_page = 0, m_held = kNone;
    juce::RangedAudioParameter* m_from = nullptr;
    float m_start = 0;
};
