#include "Editor.h"
#include "Lcd.h"
#include "PresetBrowser.h"
#include "Vg8ArtModule.h"
using namespace juce;
using namespace vg8m;

namespace
{
    const Colour kBack (0xff000000);
    using vg8skin::real; using vg8skin::film;
    Colour cText() { return real() ? vg8skin::kInk : Colours::white; }
    Colour cDim() { return real() ? vg8skin::kInkDim : Colour (0xff8a8a8a); }
    Colour cLine() { return Colour (real() ? 0xff4a4a4a : 0xff2c2c2c); }
    Colour cAccent() { return real() ? vg8skin::kOrange : Colour (0xff8f86ff); }
    Colour cOff() { return Colour (real() ? 0xff626262 : 0xff505050); }
    // a value as a bar of light in a slot
    void bar (Graphics& g, Rectangle<float> r, float v)
    {
        if (! real()) { g.setColour (cLine()); g.fillRect (r); g.setColour (cAccent()); g.fillRect (r.withWidth (r.getWidth() * v)); return; }
        vg8skin::slot (g, r.expanded (0, 1.2f), 2.f);
        if (v <= 0) return;
        Path p; p.addRoundedRectangle (r.withWidth (jmax (2.f, r.getWidth() * v)).reduced (1, 0), 1.f);
        vg8skin::glow (g, p, cAccent());
    }
    constexpr int kFoot = 30;       // the link
    constexpr int kStrip = 34;      // the row with the preset
    Font font (float h, bool bold = false) { return Font (FontOptions ("Arial", h, bold ? Font::bold : Font::plain)); }

    class Word final : public Button
    {
    public:
        Word (const String& s, std::function<bool()> lit) : Button (s), m_lit (std::move (lit)) { setMouseCursor (MouseCursor::PointingHandCursor); }
        void paintButton (Graphics& g, bool over, bool) override
        {
            const bool on = m_lit != nullptr && m_lit();
            if (on) { if (real()) bar (g, { 8.f, (float) getHeight() - 3, (float) getWidth() - 16, 2.f }, 1); else { g.setColour (cAccent()); g.fillRect (0, getHeight() - 2, getWidth(), 2); } }
            g.setColour (on || over ? cText() : cDim());
            g.setFont (font (13, true));
            g.drawText (getName(), getLocalBounds(), Justification::centred, false);
        }
    private:
        std::function<bool()> m_lit;
    };

    class Key final : public Button     // a key cap of the unit
    {
    public:
        explicit Key (const String& s) : Button (s) { setMouseCursor (MouseCursor::PointingHandCursor); }
        void paintButton (Graphics& g, bool over, bool down) override
        {
            if (real()) { vg8skin::cap (g, getLocalBounds().toFloat(), down); g.setColour (vg8skin::kInk); g.setFont (font (12, true)); g.drawText (getName(), getLocalBounds(), Justification::centred, false); return; }
            const auto b = getLocalBounds().toFloat().reduced (1);
            g.setGradientFill (ColourGradient (Colour (down ? 0xffa8acb2 : over ? 0xffe6e8ec : 0xffd4d7dc), 0, 0, Colour (down ? 0xff90949a : 0xffb2b6bc), 0, b.getBottom(), false));
            g.fillRoundedRectangle (b, 4);
            g.setColour (Colour (0xff17191c));
            g.setFont (font (12, true));
            g.drawText (getName(), getLocalBounds(), Justification::centred, false);
        }
    };
}

class ModuleEditor::Words final : public Component
{
public:
    static constexpr int kLeft = 112, kRow = 26;
    Words (const String& label, StringArray words, std::function<int()> now, std::function<void (int)> pick) : m_label (label), m_words (std::move (words)), m_now (std::move (now)), m_pick (std::move (pick)) { setMouseCursor (MouseCursor::PointingHandCursor); setTitle (label); use.insertMultiple (0, true, m_words.size()); }
    Array<bool> use;            // which this unit has
    bool active = true;         // false: something else has taken its place
    int place (int width)       // returns the height
    {
        m_spots.clearQuick();
        int x = kLeft, y = 0;
        for (int i = 0; i < m_words.size(); ++i)
        {
            if (! use[i]) { m_spots.add ({}); continue; }
            const int w = GlyphArrangement::getStringWidthInt (font (13, true), m_words[i]) + 18;
            if (x + w > width && x > kLeft) { x = kLeft; y += kRow; }
            m_spots.add ({ x, y, w, kRow });
            x += w;
        }
        return y + kRow;
    }
    Rectangle<int> spot (int i) const { return m_spots[i]; }
    int count() const { return m_words.size(); }
    void paint (Graphics& g) override
    {
        g.setFont (font (13));
        g.setColour (cDim());
        g.drawText (m_label, 0, 0, kLeft - 6, kRow - 2, Justification::centredLeft, false);
        const int now = m_now();
        g.setFont (font (13, true));
        for (int i = 0; i < m_spots.size(); ++i)
        {
            const auto b = m_spots[i];
            if (b.isEmpty()) continue;
            if (i == now) { const Rectangle<float> u ((float) b.getX() + 7, (float) b.getBottom() - 4, (float) b.getWidth() - 14, 2.f); if (real() && active) bar (g, u, 1); else { g.setColour (active ? cAccent() : cOff()); g.fillRect (u); } }
            g.setColour (i == m_over ? cText() : ! active ? cOff() : i == now ? cText() : cDim());
            g.drawText (m_words[i], b.withTrimmedBottom (2), Justification::centred, false);
        }
    }
    void mouseMove (const MouseEvent& e) override { over (at (e.getPosition())); }
    void mouseExit (const MouseEvent&) override { over (-1); }
    void mouseDown (const MouseEvent& e) override { if (const int i = at (e.getPosition()); i >= 0) { m_pick (i); repaint(); } }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override
    {
        const float by = w.deltaY * (w.isReversed ? -1.f : 1.f);
        for (int i = m_now() + (by > 0 ? -1 : 1); by != 0 && i >= 0 && i < m_words.size(); i += by > 0 ? -1 : 1) if (use[i]) { m_pick (i); repaint(); return; }
    }
private:
    int at (Point<int> p) const { for (int i = 0; i < m_spots.size(); ++i) if (m_spots[i].contains (p)) return i; return -1; }
    void over (int i) { if (i != m_over) { m_over = i; repaint(); } }
    String m_label;
    StringArray m_words;
    std::function<int()> m_now;
    std::function<void (int)> m_pick;
    Array<Rectangle<int>> m_spots;
    int m_over = -1;
};

// Drag sideways, wheel, double click for the default
class ModuleEditor::Row final : public Slider
{
public:
    Row (ModuleProcessor& p, const String& id, const String& label) : Slider (LinearHorizontal, NoTextBox), m_label (label), m_par (*p.state.getParameter (id))
    {
        m_att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.state, id, *this);
        setDoubleClickReturnValue (true, p.state.getParameterRange (id).convertFrom0to1 (m_par.getDefaultValue()));
        setTitle (m_par.getName (64));
        setMouseCursor (MouseCursor::LeftRightResizeCursor);
    }
    void paint (Graphics& g) override
    {
        const auto b = getLocalBounds();
        g.setFont (font (14));
        g.setColour (cText());
        g.drawText (m_label, b.withTrimmedBottom (6), Justification::centredLeft, false);
        const String unit = m_par.getLabel();
        g.drawText (m_par.getCurrentValueAsText() + (unit.isEmpty() ? "" : " " + unit), b.withTrimmedBottom (6), Justification::centredRight, false);
        bar (g, { 0.f, (float) getHeight() - 4, (float) getWidth(), 2.f }, (float) valueToProportionOfLength (getValue()));
    }
private:
    String m_label;
    RangedAudioParameter& m_par;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> m_att;
};

class ModuleEditor::Cell final : public Slider
{
public:
    Cell (ModuleProcessor& p, int param) : Slider (LinearHorizontal, NoTextBox), m_par (p.par (param))
    {
        m_att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.state, p.def.params[(size_t) param].id, *this);
        setDoubleClickReturnValue (true, p.def.params[(size_t) param].def);
        setTitle (m_par.getName (64));
        setMouseCursor (MouseCursor::LeftRightResizeCursor);
    }
    void paint (Graphics& g) override
    {
        if (real()) vg8skin::slot (g, getLocalBounds().toFloat());
        g.setColour (cLine());
        if (! real()) g.drawRect (getLocalBounds(), 1);
        g.setColour (cAccent());
        g.fillRect (1.f, (float) getHeight() - 3, (float) ((getWidth() - 2) * valueToProportionOfLength (getValue())), 2.f);
        g.setColour (cText());
        g.setFont (font (13));
        g.drawText (m_par.getCurrentValueAsText(), getLocalBounds().withTrimmedBottom (2), Justification::centred, false);
    }
private:
    RangedAudioParameter& m_par;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> m_att;
};

// Paint over the bars with the mouse
class ModuleEditor::Bars final : public Component
{
public:
    Bars (ModuleProcessor& p, int first, int count) : m_proc (p), m_first (first), m_count (count) { setMouseCursor (MouseCursor::PointingHandCursor); setTitle ("Resonators"); }
    void paint (Graphics& g) override
    {
        const float w = (float) getWidth() / (float) m_count, h = (float) getHeight() - 4;
        if (real()) vg8skin::slot (g, getLocalBounds().toFloat().withTrimmedBottom (1));
        g.setColour (cLine());
        for (int i = 0; i < m_count; ++i) g.fillRect ((float) i * w + 1, h + 2, w - 3, 2.f);
        g.setColour (cAccent());
        for (int i = 0; i < m_count; ++i) { const float v = (float) m_proc.value (m_first + i) / 7.f * h; g.fillRect ((float) i * w + 1, h - v, w - 3, v); }
    }
    void mouseDown (const MouseEvent& e) override { put (e); }
    void mouseDrag (const MouseEvent& e) override { put (e); }
private:
    void put (const MouseEvent& e)
    {
        const int i = jlimit (0, m_count - 1, (int) (e.position.x * (float) m_count / (float) getWidth()));
        m_proc.set (m_first + i, jlimit (0, 7, roundToInt (7.f * (1 - e.position.y / (float) (getHeight() - 4)))));
        repaint();
    }
    ModuleProcessor& m_proc;
    int m_first, m_count;
};

class ModuleEditor::Name final : public Component
{
public:
    explicit Name (ModuleEditor& e) : m_ed (e) { setMouseCursor (MouseCursor::PointingHandCursor); setTitle ("Preset"); }
    void paint (Graphics& g) override
    {
        const auto& p = m_ed.m_proc;
        const auto l = p.presets();
        const int i = p.preset(), x = Words::kLeft + 7;
        const bool open = m_ed.browsing();
        g.setFont (font (13));
        g.setColour (cDim());
        g.drawText ("PRESET", 0, 0, Words::kLeft - 6, getHeight() - 2, Justification::centredLeft, false);
        if (i < 0)
        {
            g.setFont (font (13, true));
            g.setColour (open || isMouseOver() ? cText() : cDim());
            g.drawText ("CHOOSE ONE OF " + String (l->size()), x, 0, 300, getHeight() - 2, Justification::centredLeft, false);
            return;
        }
        const auto& q = (*l)[(size_t) i];
        g.setColour (cAccent());
        g.drawText (String (q.place), x, 0, 44, getHeight() - 2, Justification::centredLeft, false);
        g.setFont (font (13, true));
        g.setColour (cText());
        g.drawText (String (q.name), x + 42, 0, 84, getHeight() - 2, Justification::centredLeft, false);
        g.setFont (font (13));
        g.setColour (isMouseOver() ? cText() : cDim());
        g.drawText (p.edited() ? String ("EDITED") : String (q.comment).trim(), x + 128, 0, getWidth() - x - 128, getHeight() - 2, Justification::centredLeft, false);
    }
    void mouseEnter (const MouseEvent&) override { repaint(); }
    void mouseExit (const MouseEvent&) override { repaint(); }
    void mouseDown (const MouseEvent&) override { m_ed.browse (! m_ed.browsing()); }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override
    {
        m_wheel += w.deltaY * (w.isReversed ? -1.f : 1.f) * 4.f;
        if (const int n = (int) m_wheel) { m_wheel -= (float) n; m_ed.stepPreset (-n); }
    }
private:
    ModuleEditor& m_ed;
    float m_wheel = 0;
};

ModuleEditor::ModuleEditor (ModuleProcessor& p) : AudioProcessorEditor (p), m_proc (p)
{
    const auto& def = p.def;
    for (int i = 0; i < (int) def.params.size(); ++i)
    {
        const auto& q = def.params[(size_t) i];
        Words* w = nullptr;
        Row* r = nullptr;
        if (q.words)
        {
            StringArray t;
            for (const auto& s : q.text) t.add (String (s).toUpperCase());
            w = new Words (def.id == "cosm" || q.text.size() < 5 ? String (q.name).toUpperCase() : String (q.label), t, [&p, i] { return p.now()[i]; }, [&p, i] (int v) { p.choose (i, v); });
            addChildComponent (w);
        }
        else { r = new Row (p, q.id, q.label); addChildComponent (r); }
        m_words.add (w);
        m_rows.add (r);
    }
    int bars = -1, count = 0;
    for (const auto& c : def.controls)
    {
        Cell* cell = nullptr;
        if (c.spot == kCell && def.id == "pitch") { cell = new Cell (p, c.param); addChildComponent (cell); }
        else if (c.spot == kCell && def.id == "body") { if (bars < 0) bars = c.param; ++count; }
        m_cells.add (cell);
    }
    if (count) { m_bars = std::make_unique<Bars> (p, bars, count); addChildComponent (*m_bars); }
    if (p.hasStrings())
    {
        m_input = std::make_unique<Words> ("INPUT", StringArray { "GUITAR", "SOLO", "GK 1-6" }, [&p] { return roundToInt (p.state.getRawParameterValue ("input")->load()); }, [&p] (int v)
        {
            auto* q = p.state.getParameter ("input");
            q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 ((float) v)); q->endChangeGesture();
        });
        addAndMakeVisible (*m_input);
    }
    addAndMakeVisible (m_levels.add (new Row (p, "in", "IN")));
    addAndMakeVisible (m_levels.add (new Row (p, "out", "OUT")));
    for (int i = 0; i < 5; ++i)
    {
        static const char* const n[] = { "VG-8", "VG-8EX", "MOUSE", "CLASSIC", "ON" };
        auto* w = new Word (n[i], [this, i] { return i < 2 ? m_proc.now().unit == i : i < 4 ? classic() == (i == 3) : m_proc.state.getRawParameterValue ("bypass")->load() < 0.5f; });
        w->onClick = [this, i]
        {
            if (i < 2) m_proc.setUnit (i);
            else if (i < 4) { m_proc.state.state.setProperty ("view", i - 2, nullptr); m_skin->setClassic (i == 3); }
            else { auto* q = m_proc.state.getParameter ("bypass"); q->beginChangeGesture(); q->setValueNotifyingHost (q->getValue() < 0.5f ? 1.f : 0.f); q->endChangeGesture(); }
            timerCallback();
        };
        addChildComponent (m_tops.add (w));
        w->setVisible (! (def.exOnly && i == 0));
    }
    m_lcd = std::make_unique<ModuleLcd> (p);
    addChildComponent (*m_lcd);
    for (int i = 0; i < 3; ++i)
    {
        auto* k = new Key (i == 0 ? "TYPE  -" : i == 1 ? "TYPE  +" : "PAGE");
        k->onClick = [this, i] { if (i == 2) m_lcd->turnPage(); else if (m_lcd->mainList() >= 0) m_lcd->step (m_lcd->mainList(), i ? 1 : -1); };
        addChildComponent (m_keys.add (k));
    }
    if (def.menu)
    {
        m_menu = std::make_unique<Word> (def.menuName, nullptr);
        m_menu->onClick = [this] { menu(); };
        addChildComponent (*m_menu);
    }
    m_name = std::make_unique<Name> (*this);
    addChildComponent (*m_name);
    m_prev = std::make_unique<Word> ("<", nullptr);
    m_next = std::make_unique<Word> (">", nullptr);
    m_prev->setTitle ("Previous preset"); m_next->setTitle ("Next preset");
    m_prev->onClick = [this] { stepPreset (-1); };
    m_next->onClick = [this] { stepPreset (1); };
    addChildComponent (*m_prev);
    addChildComponent (*m_next);
    m_browser = std::make_unique<PresetBrowser> (p);
    m_browser->onClose = [this] { browse (false); };
    addChildComponent (*m_browser);
    m_files = std::make_unique<Word> ("CHOOSE FILES", nullptr);
    m_files->onClick = [this]
    {
        m_chooser = std::make_unique<FileChooser> ("The system files of the VG-8 or VG-8EX", File(), "*.mid;*.syx;*.zip");
        m_chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems, [this] (const FileChooser& c) { StringArray a; for (auto& f : c.getResults()) a.add (f.getFullPathName()); if (! a.isEmpty()) filesDropped (a, 0, 0); });
    };
    addChildComponent (*m_files);

    m_look = std::make_unique<Word> ("LOOK", nullptr);
    m_look->onClick = [this] { vg8skin::showMenu (*m_look, *m_skin); };
    addAndMakeVisible (*m_look);
    addAndMakeVisible (m_link);
    m_grain.setAlwaysOnTop (true);
    addChildComponent (m_grain);
    m_skin->addChangeListener (this);

    // The window is as high as the largest page
    m_height = (m_input ? 484 : 450) + kFoot;     // the display of the classic view
    for (int u = def.exOnly ? 1 : 0; u < 2; ++u)
    {
        auto n = p.now();
        n.unit = u;
        for (size_t i = 0; i < def.params.size(); ++i) n.value[i] = def.params[i].def;
        m_height = jmax (m_height, arrange (&n));
        for (size_t i = 0; i < def.params.size(); ++i)
        {
            if (! def.params[i].words) continue;
            const auto keep = n;
            for (int v = 0; v < (int) def.params[i].text.size(); ++v)
            {
                n.value[i] = v;
                m_height = jmax (m_height, arrange (&n));
                if (const int s = def.find ("split"); s >= 0) { n.value[(size_t) s] = 1; m_height = jmax (m_height, arrange (&n)); n.value[(size_t) s] = 0; }
            }
            n = keep;
        }
    }
    setResizable (true, true);
    setResizeLimits (kW * 3 / 4, m_height * 3 / 4, kW * 3, m_height * 3);
    getConstrainer()->setFixedAspectRatio ((double) kW / m_height);
    setSize (kW, m_height);
    timerCallback();
    changeListenerCallback (nullptr);
    startTimerHz (30);
}
ModuleEditor::~ModuleEditor() { stopTimer(); m_skin->removeChangeListener (this); }
void ModuleEditor::changeListenerCallback (ChangeBroadcaster*)
{
    m_grain.run (film(), m_skin->grainMoves());
    m_shown = {};
    m_lcd->newLook(); m_browser->newLook();
    setOpaque (true);
    repaint();
}

bool ModuleEditor::browsing() const { return m_browser != nullptr && m_browser->isVisible(); }
void ModuleEditor::browse (bool on)
{
    m_browser->setVisible (on);
    if (on) { arrange(); m_browser->open(); m_browser->toFront (false); }
    m_name->repaint();
}
void ModuleEditor::stepPreset (int by)
{
    const int n = (int) m_proc.presets()->size(), now = m_proc.preset();
    if (n == 0) return;
    m_proc.choosePreset (now < 0 ? (by > 0 ? 0 : n - 1) : jlimit (0, n - 1, now + by));
    if (browsing()) m_browser->open();
    m_name->repaint();
}

void ModuleEditor::menu()
{
    const auto list = m_proc.def.menu (m_proc.now());
    PopupMenu m;
    for (int i = 0; i < (int) list.size(); ++i) m.addItem (i + 1, list[(size_t) i].name);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (*m_menu), [safe = SafePointer<ModuleEditor> (this), list] (int r)
    {
        if (safe != nullptr && r > 0) for (const auto& [p, v] : list[(size_t) r - 1].set) safe->m_proc.set (p, v);
    });
}

void ModuleEditor::filesDropped (const StringArray& a, int, int)
{
    Array<File> f;
    for (auto& s : a) f.add (File (s));
    m_error = m_proc.install (f);
    m_shown = {};
    repaint();
}

int ModuleEditor::arrange (const Now* measure)
{
    const auto n = measure != nullptr ? *measure : m_proc.now();
    const auto& def = m_proc.def;
    const auto scale = AffineTransform::scale ((float) getWidth() / kW);
    const auto put = [&] (Component& c, int x, int y, int w, int h) { if (measure == nullptr) { c.setTransform (scale); c.setBounds (x, y, w, h); c.setVisible (true); } };
    const bool ready = m_proc.status() != ModuleProcessor::kNoFiles, old = classic() && measure == nullptr;
    if (measure == nullptr)
    {
        for (auto* c : m_words) if (c != nullptr) c->setVisible (false);
        for (auto* c : m_rows) if (c != nullptr) c->setVisible (false);
        for (auto* c : m_cells) if (c != nullptr) c->setVisible (false);
        for (auto* c : m_keys) c->setVisible (false);
        if (m_bars) m_bars->setVisible (false);
        if (m_menu) m_menu->setVisible (false);
        m_lcd->setVisible (false);
        m_files->setVisible (false);
        m_texts.clear();
        const int x[5] = { 196, 262, 352, 424, kW - 60 }, w[5] = { 60, 72, 66, 76, 40 };
        for (int i = 0; i < 5; ++i) { const bool v = m_tops[i]->isVisible(); put (*m_tops[i], x[i], 16, w[i], 26); m_tops[i]->setVisible (v); }
        put (*m_look, 508, 16, 60, 26);
        put (m_link, kW - 120, m_height - 32, 96, 18);
        m_grain.setBounds (getLocalBounds());
    }
    if (measure == nullptr)
    {
        put (*m_name, 20, 54, kW - 40 - 64, 28);
        put (*m_prev, kW - 84, 54, 30, 26);
        put (*m_next, kW - 50, 54, 30, 26);
        const bool open = browsing();
        put (*m_browser, 20, 90, kW - 40, m_height - 102 - kFoot);
        m_browser->setVisible (open && ready);
        for (Component* c : { (Component*) m_name.get(), (Component*) m_prev.get(), (Component*) m_next.get() }) c->setVisible (ready);
    }
    int y = 58 + kStrip;
    if (! ready && measure == nullptr) { put (*m_files, kW / 2 - 80, 190, 160, 30); }
    else if (old)
    {
        put (*m_lcd, 40, 70 + kStrip, 560, 224);
        for (int i = 0; i < 3; ++i) if (i < 2 ? m_lcd->mainList() >= 0 : m_lcd->pages() > 1) put (*m_keys[i], 40 + i * 100, 306 + kStrip, 90, 30);
        if (m_menu && ! def.menu (n).empty()) put (*m_menu, 500, 308 + kStrip, 90, 26);
    }
    else
    {
        // which parameters are in use: the lists always as long as this unit has a choice, the numbers when they do something
        std::vector<char> use (def.params.size(), 0);
        for (const auto& c : def.controls) if (shown (c, n)) use[(size_t) c.param] = c.spot == kCell && def.id != "synth" ? 2 : 1;
        for (size_t i = 0; i < def.params.size(); ++i)
        {
            const auto& q = def.params[i];
            bool any = false;
            for (const auto& c : def.controls) any |= c.param == (int) i;
            if (q.words && (def.id == "cosm" || ! any || (int) i == def.model)) use[i] = q.on (n.unit) ? 1 : 0;
        }
        const bool gk = def.id == "pitch" && n[def.find ("split")] == 1;
        for (int i = 0; i < (int) def.params.size(); ++i)
        {
            if (! use[(size_t) i] || m_words[i] == nullptr) continue;
            auto& w = *m_words[i];
            for (int k = 0; k < w.count(); ++k) w.use.set (k, def.params[(size_t) i].has (n.unit, k));
            const int h = w.place (kW - 40);
            put (w, 20, y, kW - 40, h);
            y += h + 4;
        }
        y += 6;
        if (m_bars && std::any_of (def.controls.begin(), def.controls.end(), [&] (auto& c) { return c.spot == kCell && shown (c, n); }))
        {
            if (measure == nullptr) m_texts.push_back ({ "RESONATORS", 20, y });
            put (*m_bars, 20 + Words::kLeft, y, kW - 40 - Words::kLeft, 64);
            y += 76;
        }
        if (gk)
        {
            int rows = 0;
            for (int c = 0; c < (int) def.controls.size(); ++c)
            {
                const auto& k = def.controls[(size_t) c];
                if (k.spot != kCell || ! shown (k, n)) continue;
                if (k.col == 0 && measure == nullptr) m_texts.push_back ({ def.params[(size_t) k.param].label, 20, y + 24 + k.row * 34 });
                put (*m_cells[c], 20 + Words::kLeft + k.col * 81, y + 20 + k.row * 34, 77, 28);
                rows = jmax (rows, k.row + 1);
            }
            if (measure == nullptr) for (int s = 0; s < 6; ++s) m_texts.push_back ({ "STRING " + String (s + 1), 20 + Words::kLeft + s * 81, y - 2 });
            y += 28 + rows * 34;
        }
        int k = 0;
        for (int i = 0; i < (int) def.params.size(); ++i)
        {
            if (! use[(size_t) i] || m_rows[i] == nullptr || (use[(size_t) i] == 2 && (gk || m_bars))) continue;
            put (*m_rows[i], k % 2 == 0 ? 20 : kW / 2 + 12, y + k / 2 * 40, kW / 2 - 32, 32);
            ++k;
        }
        y += (k + 1) / 2 * 40;
        if (m_menu && ! def.menu (n).empty()) { put (*m_menu, 20, y, 80, 26); y += 32; }
    }
    // IN, OUT and INPUT at the bottom
    const int foot = m_height - 46 - kFoot;
    if (m_input && ready)
    {
        m_input->place (kW);
        put (*m_input, 20, foot - 34, kW - 40, 28);
    }
    else if (m_input && measure == nullptr) m_input->setVisible (false);
    for (int i = 0; i < 2; ++i) { put (*m_levels[i], i ? kW / 2 + 12 : 20, foot, kW / 2 - 32, 32); if (measure == nullptr) m_levels[i]->setVisible (ready); }
    return y + 12 + (m_input ? 34 : 0) + 50 + kFoot;
}

String ModuleEditor::look() const
{
    const auto n = m_proc.now();
    String s;
    s << (int) m_proc.presets()->size() << "/" << m_proc.preset() << (int) m_proc.edited() << " " << n.unit << (int) classic() << (int) m_proc.status() << (m_lcd ? m_lcd->pages() : 0) << " ";
    for (size_t i = 0; i < m_proc.def.params.size(); ++i) if (m_proc.def.params[i].words) s << n.value[i] << ".";
    if (const int g = m_proc.def.find ("glide"); g >= 0) s << (int) (n[g] == 33);
    return s;
}

void ModuleEditor::timerCallback()
{
    if (classic()) m_lcd->refresh();
    if (m_proc.status() == ModuleProcessor::kRunning) m_skin->used();
    if (m_plates.tick()) repaint();
    if (const auto l = look() + String ((int) vg8skin::g_look); l != m_shown)
    {
        m_shown = l;
        arrange();
        repaint();
        // COSM: grey what a body or a synthesizer has replaced
        const auto n = m_proc.now();
        const auto& def = m_proc.def;
        for (size_t g = 0; g < def.alone.size(); ++g) for (int p : def.alone[g])
        {
            bool on = true;
            if (g == 0) on = n[def.alone[1][0]] == 0 && n[def.alone[2][0]] == 0;
            if (p == def.find ("position")) on = on && n[def.find ("pickup")] != 0;
            if (p == def.find ("mic") || p == def.find ("micpos")) on = on && n[def.find ("speaker")] != 0;
            if (m_words[p] != nullptr) m_words[p]->active = on;
        }
        for (auto* w : m_tops) w->repaint();
        m_name->repaint();
        if (browsing()) { m_browser->fill(); m_browser->toFront (false); }
    }
    // what a host may have changed
    String v; v << m_proc.state.getRawParameterValue ("bypass")->load();
    if (m_input) v << "/" << m_proc.state.getRawParameterValue ("input")->load();
    const auto n = m_proc.now();
    for (size_t i = 0; i < m_proc.def.params.size(); ++i) v << "/" << n.value[i];
    if (v == m_values) return;
    m_values = v;
    m_tops[4]->repaint();
    for (auto* w : m_words) if (w != nullptr && w->isVisible()) w->repaint();
    if (m_input) m_input->repaint();
    if (m_bars && m_bars->isVisible()) m_bars->repaint();
}

void ModuleEditor::paint (Graphics& g)
{
    g.fillAll (kBack);
    g.addTransform (AffineTransform::scale ((float) getWidth() / kW));
    if (real())
    {
        vg8skin::Plates::Want w; w.view = "module"; w.age = m_skin->age(); w.height = m_height;
        w.width = jmax (200, roundToInt (kW * g.getInternalContext().getPhysicalPixelScaleFactor()));
        m_plates.want (w);
        m_plates.draw (g, false, (float) kW);
    }
    const String title (m_proc.def.title);
    const int w = GlyphArrangement::getStringWidthInt (font (14, true), title) + 20;
    g.setColour (cText());
    g.fillRect (20, 18, w, 22);
    g.setColour (kBack);
    g.setFont (font (14, true));
    g.drawText (title, 20, 18, w, 22, Justification::centred, false);
    const auto status = m_proc.status();
    if (status == ModuleProcessor::kNoFiles)
    {
        g.setColour (cText());
        g.setFont (font (15));
        const auto why = m_error.isNotEmpty() ? m_error : m_proc.message();
        g.drawFittedText ("Drop the system files of the " + String (m_proc.now().unit ? "VG-8EX" : "VG-8") + " here (.MID or the .zip)." + (why.isEmpty() ? "" : "\n" + why), 40, 90, kW - 80, 90, Justification::centred, 4);
        return;
    }
    if (classic())
    {
        if (real()) vg8skin::slot (g, Rectangle<int> (34, 64 + kStrip, 572, 236).toFloat(), 3);
        else {
        g.setGradientFill (ColourGradient (Colour (0xff4a4e54), 0, 54.f + kStrip, Colour (0xff2c2f33), 0, 344.f + kStrip, false));
        g.fillRoundedRectangle (16, 54 + kStrip, kW - 32, 290, 6);
        g.setColour (kBack);
        g.fillRect (34, 64 + kStrip, 572, 236); }
    }
    g.setColour (cDim());
    g.setFont (font (12));
    for (const auto& [t, x, y] : m_texts) g.drawText (t, x, y, 110, 18, Justification::centredLeft, false);
    g.setColour (cLine());
    g.fillRect (20, m_height - 56 - kFoot - (m_input ? 34 : 0), kW - 40, 1);
}
