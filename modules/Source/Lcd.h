// The pages of the module the way the display of the unit shows them, in 160 x 64 dots, with knobs that take the mouse.
// Own drawing and own 5 x 7 letters; nothing from the unit's memory is in here.
#pragma once
#include "../../gui/Skin.h"
#include "Processor.h"

class ModuleLcd final : public juce::Component
{
public:
    explicit ModuleLcd (ModuleProcessor& p) : m_proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); setTitle ("Display"); }

    // What takes the mouse: a value and its place in dots
    struct Item { int param; juce::Rectangle<int> area; };
    const std::vector<Item>& items() const { return m_items; }
    juce::Point<float> middle (const Item& i) const { return i.area.toFloat().getCentre() * (getWidth() / 160.f); }
    int pages() const { return (int) m_pages.size(); }
    void turnPage() { if (pages()) { m_page = (m_page + 1) % pages(); refresh(); } }
    int mainList() const { return m_main; }
    void refresh()
    {
        draw();
        if (m_dots != m_seen) { m_seen = m_dots; repaint(); }
    }
    void step (int p, int by)       // to the next one this unit has
    {
        const auto n = m_proc.now();
        const auto& q = m_proc.def.params[(size_t) p];
        const int last = (int) q.text.size() - 1;
        int v = n[p];
        if (! q.words) { m_proc.set (p, juce::jlimit (0, last, v + by)); return; }
        for (int i = v + by; i >= 0 && i <= last; i += by) if (q.has (n.unit, i)) { m_proc.choose (p, i); return; }
    }

    void newLook() { m_drawn = {}; repaint(); }
    void paint (juce::Graphics& g) override
    {
        const float s = getWidth() / 160.f;
        if (vg8skin::real())
        {
            if (m_picture.isNull() || m_drawn != m_seen) { m_drawn = m_seen; vg8skin::lcd (m_picture, m_drawn, true); }
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImage (m_picture, getLocalBounds().toFloat());
            vg8skin::lcdGlass (g, getLocalBounds().toFloat());
            return;
        }
        g.fillAll (juce::Colour (0xffb7c4a6));
        g.setColour (juce::Colour (0xff1c2620));
        for (int y = 0; y < 64; ++y) for (int x = 0; x < 160; ++x) if (m_seen[(size_t) (y * 160 + x)]) g.fillRect ((float) x * s, (float) y * s, s * 0.92f, s * 0.92f);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        m_held = nullptr;
        const int x = (int) (e.position.x * 160 / getWidth()), y = (int) (e.position.y * 160 / getWidth());
        if (y < 9 && x > 159 - pages() * 7 && pages() > 1) { m_page = juce::jlimit (0, pages() - 1, (x - 160 + pages() * 7) / 7); refresh(); return; }
        const int p = at (e.position);
        if (p < 0) return;
        if (m_proc.def.params[(size_t) p].words) { menu (p); return; }
        m_held = &m_proc.par (p);
        m_param = p;
        m_start = m_proc.value (p);
        m_held->beginChangeGesture();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (m_held == nullptr) return;
        const auto d = e.getOffsetFromDragStart();
        const int last = (int) m_proc.def.params[(size_t) m_param].text.size() - 1;
        const float per = e.mods.isShiftDown() ? 0.1f : juce::jlimit (0.15f, 5.f, (float) last / 200.f);     // the whole range in 200 points
        m_held->setValueNotifyingHost (m_held->convertTo0to1 (juce::jlimit (0.f, (float) last, std::round ((float) m_start + (float) (d.x - d.y) * per))));
    }
    void mouseUp (const juce::MouseEvent&) override { if (m_held != nullptr) m_held->endChangeGesture(); m_held = nullptr; }
    void mouseDoubleClick (const juce::MouseEvent& e) override { const int p = at (e.position); if (p >= 0 && ! m_proc.def.params[(size_t) p].words) m_proc.set (p, m_proc.def.params[(size_t) p].def); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const float by = (std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : w.deltaX) * (w.isReversed ? -1.f : 1.f);
        if (const int p = at (e.position); p >= 0 && by != 0) step (p, by > 0 ? 1 : -1);
    }
    void menu (int p)
    {
        juce::PopupMenu m;
        const auto n = m_proc.now();
        const auto& q = m_proc.def.params[(size_t) p];
        for (int i = 0; i < (int) q.text.size(); ++i) if (q.has (n.unit, i)) m.addItem (i + 1, q.text[(size_t) i], true, n[p] == i);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe = juce::Component::SafePointer<ModuleLcd> (this), p] (int r) { if (safe != nullptr && r > 0) safe->m_proc.choose (p, r - 1); });
    }

private:
    int at (juce::Point<float> q) const
    {
        const auto d = (q * (160.f / (float) getWidth())).toInt();
        for (const auto& i : m_items) if (i.area.contains (d)) return i.param;
        return -1;
    }
    static const char* glyph (juce::juce_wchar c)       // 7 rows of 5 dots, two hex digits a row
    {
        static const char* const letters[26] = {
            "0E11111F111111", "1E11111E11111E", "0E11101010110E", "1E11111111111E", "1F10101E10101F", "1F10101E101010", "0E11101713110F", "1111111F111111", "0E04040404040E",
            "0702020202120C", "11121418141211", "1010101010101F", "111B1515111111", "11191513111111", "0E11111111110E", "1E11111E101010", "0E11111115120D", "1E11111E141211",
            "0F10100E01011E", "1F040404040404", "1111111111110E", "11111111110A04", "1111111515150A", "11110A040A1111", "11110A04040404", "1F01020408101F" };
        static const char* const digits[10] = {
            "0E11131519110E", "040C040404040E", "0E11010204081F", "1F02040201110E", "02060A121F0202", "1F101E0101110E", "0608101E11110E", "1F010204080808", "0E11110E11110E", "0E11110F01020C" };
        if (c >= '0' && c <= '9') return digits[c - '0'];
        switch (c)
        {
            case 'z': return "00001F0204081F";
            case 'm': return "00001A15151515";
            case 'b': return "10101E1111111E";
            case '-': return "0000000E000000";
            case '+': return "0004041F040400";
            case '.': return "00000000000C0C";
            case ':': return "000C0C000C0C00";
            case '/': return "00010204081000";
            case '#': return "0A0A1F0A1F0A0A";
            case '(': return "02040808080402";
            case ')': return "08040202020408";
            case '[': return "0E08080808080E";
            case ']': return "0E02020202020E";
            case '&': return "0C12140815120D";
        }
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c >= 'A' && c <= 'Z') return letters[c - 'A'];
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
    void line (int y) { for (int x = 0; x < 160; ++x) dot (x, y); }

    // COSM has no page like that on the unit: a list of what is chosen
    void drawList (const vg8m::Now& n)
    {
        const auto& def = m_proc.def;
        text ("COSM", 2, 0);
        line (8);
        m_pages = { 0 };
        int y = 10;
        const bool guitar = n[def.find ("body")] == 0 && n[def.find ("synth")] == 0;
        for (auto* id : { "pickup", "position", "body", "amp", "speaker", "mic", "synth" })
        {
            const int p = def.find (id);
            const auto& q = def.params[(size_t) p];
            const bool used = juce::String (id) == "body" || juce::String (id) == "synth" || (guitar && (juce::String (id) != "position" || n[def.find ("pickup")] != 0) && (juce::String (id) != "mic" || n[def.find ("speaker")] != 0));
            text (juce::String (q.name).toUpperCase(), 6, y);
            if (q.on (n.unit)) text (used ? juce::String (q.text[(size_t) n[p]]).toUpperCase() : juce::String ("-"), 66, y, used && n[p] != 0 && juce::String (id) != "position");
            if (q.on (n.unit)) m_items.push_back ({ p, { 0, y - 1, 160, 8 } });
            y += 8;
        }
    }

    void draw()
    {
        using namespace vg8m;
        m_dots.fill (false);
        m_items.clear();
        const auto& def = m_proc.def;
        const auto n = m_proc.now();
        if (def.id == "cosm") { drawList (n); return; }

        m_pages.clear();
        for (const auto& c : def.controls) if (shown (c, n) && std::find (m_pages.begin(), m_pages.end(), c.page) == m_pages.end()) m_pages.push_back (c.page);
        std::sort (m_pages.begin(), m_pages.end());
        m_page = juce::jlimit (0, juce::jmax (0, pages() - 1), m_page);
        const int page = m_pages.empty() ? 0 : m_pages[(size_t) m_page];
        std::vector<const Control*> list;
        int type = -1;
        bool table = false, second = false;
        for (const auto& c : def.controls) if (c.page == page && shown (c, n)) { list.push_back (&c); if (c.spot == kType) type = c.param; table |= c.spot == kCell && def.id != "synth"; second |= c.spot == vg8m::k2; }
        const int model = def.model >= 0 ? def.model : def.find ("type") >= 0 ? def.find ("type") : def.find ("model");
        m_main = type >= 0 ? type : model;
        if (type < 0) type = model;
        const auto word = [&] (int p) { return juce::String (def.params[(size_t) p].text[(size_t) juce::jmax (0, n[p])]).toUpperCase(); };

        juce::String title = page < (int) def.pages.size() ? juce::String (def.pages[(size_t) page]) : juce::String();
        // The type stands on the left like on the unit, unless there is no room; then it is in the title
        const bool aside = type >= 0 && ! table && ! second && (page == 0 || (list.size() && std::any_of (list.begin(), list.end(), [&] (auto* c) { return c->spot == kType; })));
        if (type >= 0 && ! aside)
        {
            title = (title.isEmpty() ? juce::String() : title + " ") + "[" + word (type) + "]";
            m_items.push_back ({ type, { 0, 0, 160 - (pages() > 1 ? pages() * 7 + 2 : 0), 9 } });
        }
        text (title.substring (0, (158 - (pages() > 1 ? pages() * 7 : 0)) / 6), 2, 0);
        line (8);
        if (pages() > 1) for (int b = 0; b < pages(); ++b) for (int j = 0; j < 6; ++j) for (int i = 0; i < 7; ++i) if (b == m_page || i == 0 || j == 0 || i == 6 || j == 5) dot (159 - pages() * 7 + b * 7 + i, 1 + j);
        if (aside)
        {
            juce::StringArray w;
            const auto s = word (type);
            if (s.length() > 11 && s.containsChar (' ')) { w.add (s.upToLastOccurrenceOf (" ", false, false)); w.add (s.fromLastOccurrenceOf (" ", false, false)); } else w.add (s);
            for (int i = 0; i < w.size(); ++i) text (w[i], 66 - w[i].length() * 6, 16 + (i - w.size() + 1) * 5 + (w.size() > 1 ? i * 4 : 0) - (w.size() > 1 ? 2 : 0), true);
            text (type == model ? juce::String (def.params[(size_t) type].label) : juce::String ("MODE"), 66 - 6 * (int) (type == model ? def.params[(size_t) type].label.size() : 4), 28);
            m_items.push_back ({ type, { 0, 9, 74, 27 } });
        }
        if (table) { drawTable (n, list); return; }

        static constexpr int kX[] = { 0, 0, 28, 51, 76, 99, 124, 142, 124 }, kY[] = { 0, 0, 42, 10, 42, 10, 42, 10, 42 };
        for (const auto* c : list)
        {
            if (c->spot < vg8m::k1) continue;
            const int x = kX[c->spot], y = kY[c->spot];
            const auto& q = def.params[(size_t) c->param];
            const juce::String label = c->label, v = q.words ? word (c->param) : juce::String (q.text[(size_t) n[c->param]]);
            text (label, juce::jlimit (0, 160 - label.length() * 6, x - (c->spot == vg8m::k6 ? 0 : 5) - label.length() * 3), y + 15);
            m_items.push_back ({ c->param, { x - 24, y - 1, 36, 24 } });
            if (q.words || v.length() > 3 + (v.startsWithChar ('+') || v.startsWithChar ('-'))) { text (v, juce::jlimit (0, 160 - v.length() * 6, x - 5 - v.length() * 3), y + 4, q.words); continue; }
            text (v, juce::jmin (x + 1, 160 - v.length() * 6), y);
            knob ((float) x - 9.5f, y + 5, (float) n[c->param] / (float) (q.text.size() - 1));
        }
    }
    void knob (float cx, int cy, float at)      // a dark disc with a light pointer, seven o'clock to five o'clock
    {
        const float a = juce::degreesToRadians (-150.f + 300.f * at);
        for (int j = -8; j <= 8; ++j) for (int i = -8; i <= 8; ++i)
        {
            if (i * i + j * j > 60) continue;
            const float along = (float) i * std::sin (a) - (float) j * std::cos (a), across = std::abs ((float) i * std::cos (a) + (float) j * std::sin (a));
            dot ((int) std::floor (cx) + i, cy + j, ! (along > 0.5f && along < 7.f && across < 0.9f));
        }
    }
    void drawTable (const vg8m::Now& n, const std::vector<const vg8m::Control*>& list)
    {
        const auto& def = m_proc.def;
        int columns = 0;
        for (auto* c : list) if (c->spot == vg8m::kCell) columns = juce::jmax (columns, c->col + 1);
        if (columns > 6)    // resonators: bars of 0 to 7
        {
            for (auto* c : list)
            {
                const int x = 9 + c->col * 6, v = n[c->param];
                for (int k = 0; k <= v; ++k) for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) dot (x + i, 57 - k * 6 + j);
                m_items.push_back ({ c->param, { x - 1, 10, 6, 54 } });
            }
            return;
        }
        const auto rowY = [] (int r) { return 20 + r * 9; };
        bool used[5] {};
        for (auto* c : list)
        {
            if (c->spot != vg8m::kCell) continue;
            const auto& q = def.params[(size_t) c->param];
            const int x = columns == 1 ? 90 : 40 + c->col * 20, y = rowY (c->row);
            used[c->row] = true;
            if (c->col == 0) text (juce::String (q.label).substring (0, columns == 1 ? 12 : 6), 2, y);
            const juce::String v = q.text[(size_t) n[c->param]];
            text (columns == 1 ? "ALL" : juce::String (c->col + 1), x + 6, 10);
            text (v, x + (columns == 1 ? 6 : juce::jmax (0, 18 - v.length() * 6)), y);
            m_items.push_back ({ c->param, { columns == 1 ? 0 : x, y - 1, columns == 1 ? 160 : 20, 9 } });
        }
        int r = 0;
        for (auto* c : list)
        {
            if (c->spot == vg8m::kCell || c->spot == vg8m::kType) continue;
            while (r < 4 && used[r]) ++r;
            used[r] = true;
            const auto& q = def.params[(size_t) c->param];
            text (q.label, 2, rowY (r));
            text (q.text[(size_t) n[c->param]], 96, rowY (r));
            m_items.push_back ({ c->param, { 0, rowY (r) - 1, 160, 9 } });
        }
    }

    ModuleProcessor& m_proc;
    std::array<bool, 160 * 64> m_dots {}, m_seen {};
    decltype (m_seen) m_drawn {};
    juce::Image m_picture;
    std::vector<int> m_pages;
    std::vector<Item> m_items;
    int m_page = 0, m_main = -1, m_param = -1, m_start = 0;
    juce::RangedAudioParameter* m_held = nullptr;
};
