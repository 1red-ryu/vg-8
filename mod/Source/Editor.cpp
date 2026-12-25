#include "Editor.h"
#include "Lcd.h"
#include "Vg8ArtModule.h"
#include <complex>
using namespace juce;
using namespace vg8mod;

namespace
{
    const Colour kBack (0xff000000), kOther (0xffff5cf0);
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
    Font font (float h, bool bold = false) { return Font (FontOptions ("Arial", h, bold ? Font::bold : Font::plain)); }
    // rows of the mouse view from the left: level, feedback, pre-delay, reso, freq, m-phase, depth, rate
    int rowsOf (const Params& p)
    {
        switch (p.type)
        {
            case kDimCho: return 0b11000101;
            case kTwinCho: case kStCho: return 0b11000111;
            case kFlanger: return 0b11100111;
            case kAPhaser: return p.ex ? 0b11111000 : 0b11101000;
            case kMPhaser: return 0b00011000;
            default: return 0b11100000;
        }
    }

    // A word that is lit when it is on
    class Word final : public Button
    {
    public:
        Word (const String& s, std::function<bool()> lit) : Button (s), m_lit (std::move (lit)) { setMouseCursor (MouseCursor::PointingHandCursor); }
        void paintButton (Graphics& g, bool over, bool) override
        {
            const bool on = m_lit();
            if (on) { if (real()) bar (g, { 8.f, (float) getHeight() - 3, (float) getWidth() - 16, 2.f }, 1); else { g.setColour (cAccent()); g.fillRect (0, getHeight() - 2, getWidth(), 2); } }
            g.setColour (on || over ? cText() : cDim());
            g.setFont (font (13, true));
            g.drawText (getName(), getLocalBounds(), Justification::centred, false);
        }
    private:
        std::function<bool()> m_lit;
    };

    // A key cap of the unit, for the classic view
    class Key final : public Button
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

// LABEL .... VALUE with a bar. Drag sideways, wheel, double click for the default, arrow keys.
class ModEditor::Row final : public Slider
{
public:
    Row (ModProcessor& p, const char* id, const char* label) : Slider (LinearHorizontal, NoTextBox), m_label (label), m_par (*p.state.getParameter (id))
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

// Phasers: the frequency response right now, left and right. Tremolo and choruses: volume or delay of the voices over
// one turn of the LFO.
class ModEditor::View final : public Component
{
public:
    explicit View (ModProcessor& p) : m_proc (p) { setInterceptsMouseClicks (false, false); }

    static int32_t wrap (int64_t v) { return (int32_t) ((uint32_t) v << 8) >> 8; }
    static double tri (int64_t p) { return std::abs ((double) wrap (p)); }

    // |H| of both phaser outputs at a frequency, from the same coefficients as the sound
    static std::pair<double, double> response (const Coefs& c, int64_t ph, double hz)
    {
        using C = std::complex<double>;
        const double w = MathConstants<double>::twoPi * hz / Core::kRate;
        const auto z = [w] (double d) { return std::polar (1.0, -w * d); };
        const auto chain = [&] (int64_t at)
        {
            const double g = jlimit (0.0, 1.0, (tri (at) * c.sweep / 32768.0 + c.centre * 128.0) / 8388608.0);
            const C ap = (z (1) - g) / (1.0 - g * z (1)), four = ap * ap * ap * ap;
            return std::abs (0.7 + 0.7 * four / (1.0 - c.reso / 32768.0 * four * z (1)));
        };
        return { chain (ph), chain (ph + (int64_t) c.phase * 256) };
    }

    void paint (Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        if (real()) { vg8skin::slot (g, b, 3); g.setColour (Colour (0xff0a0a0b)); g.fillRoundedRectangle (b.reduced (1), 3); }
        g.setColour (real() ? Colour (0xff262626) : cLine());
        if (! real()) g.drawRect (b, 1);
        const auto p = m_proc.params();
        const auto c = Coefs::from (p);
        const int64_t ph = m_proc.lfo.load();
        const bool off = m_proc.state.getRawParameterValue ("bypass")->load() > 0.5f;
        const auto in = b.reduced (1);
        Path l, r;
        g.setFont (font (11));
        const auto sweep = [&] (Path& path, auto&& y)
        {
            for (int i = 0; i <= (int) in.getWidth(); ++i)
            {
                const float x = in.getX() + (float) i, v = y ((int64_t) (i / in.getWidth() * 16777216.0));
                if (i == 0) path.startNewSubPath (x, v); else path.lineTo (x, v);
            }
        };
        const auto playhead = [&] (const String& caption)
        {
            g.setColour (cDim());
            if (! off) g.fillRect (in.getX() + (float) (ph & 0xffffff) / 16777216.f * in.getWidth(), in.getY(), 1.f, in.getHeight());
            g.drawText (caption, in.reduced (8, 5), Justification::bottomLeft, false);
        };
        if (p.type <= kStCho || p.type == kFlanger)
        {
            const auto yOf = [&] (double ms) { return in.getBottom() - (float) (ms / (p.type == kFlanger ? 33 : 66)) * in.getHeight(); };
            const bool fl = p.type == kFlanger;
            for (int ms : { fl ? 10 : 20, fl ? 20 : 40, fl ? 30 : 60 })
            {
                g.setColour (cLine());
                g.fillRect (in.getX(), yOf (ms), in.getWidth(), 1.f);
                g.setColour (cDim());
                g.drawText (String (ms) + " MS", Rectangle<float> (in.getX() + 8, yOf (ms) - 15, 60, 14), Justification::left, false);
            }
            const auto voice = [&] (Path& path, int64_t offset) { sweep (path, [&] (int64_t at) { return yOf ((2.0 + c.delay + tri (at + offset) * c.depth / 33554432.0) / 32.0); }); };
            if (p.type == kStCho) { voice (l, 0x400000); voice (l, 0x7fff00); voice (r, -0x400000); voice (r, 0); }
            else if (p.type == kTwinCho) { voice (l, 0); voice (r, 0); voice (r, 0x7fff00); }
            else if (fl) { voice (l, 0); voice (r, (int64_t) c.phase * 256); }
            else { voice (l, 0x7fff00); voice (r, 0); }
            const double slope = 2 * (c.depth / 4.0 / 32000.0) * (c.rate / 16777216.0 * 32000.0);
            playhead ("DELAY OF THE VOICES OVER ONE LFO TURN,  DETUNE " + String (1200 * std::log2 (1 + slope), 1) + " CENTS");
        }
        else if (p.type == kTremolo)
        {
            const auto vol = [&] (double at) { return jlimit (0.0, 1.0, (tri ((int64_t) at) * c.trem / 32768.0 + c.tremBase * 256.0) / 8388608.0); };
            const auto y = [&] (double v) { return in.getBottom() - 24 - (float) v * (in.getHeight() - 36); };
            sweep (l, [&] (int64_t at) { return y (vol ((double) at + c.phase * 256.0)); });
            sweep (r, [&] (int64_t at) { return y (vol ((double) at)); });
            playhead ("VOLUME OVER ONE LFO TURN");
        }
        else
        {
            const auto xOf = [&] (double hz) { return in.getX() + (float) (std::log (hz / 40) / std::log (15000.0 / 40)) * in.getWidth(); };
            const auto yOf = [&] (double db) { return in.getY() + (float) ((18 - db) / 48) * in.getHeight(); };
            for (auto [hz, s] : { std::pair { 100.0, "100" }, { 1000.0, "1K" }, { 10000.0, "10K" } })
            {
                g.setColour (cLine());
                g.fillRect (xOf (hz), in.getY(), 1.f, in.getHeight());
                g.setColour (cDim());
                g.drawText (s, Rectangle<float> (xOf (hz) + 4, in.getBottom() - 18, 40, 14), Justification::left, false);
            }
            g.setColour (cLine());
            g.fillRect (in.getX(), yOf (0), in.getWidth(), 1.f);
            g.setColour (cDim());
            g.drawText ("0 DB", Rectangle<float> (in.getX() + 6, yOf (0) + 2, 40, 14), Justification::left, false);
            for (int i = 0; i <= (int) in.getWidth() * 2; ++i)
            {
                const double hz = 40 * std::pow (15000.0 / 40, i / (in.getWidth() * 2.0));
                const auto [a, d] = response (c, ph, hz);
                const auto y = [&] (double v) { return jlimit (in.getY(), in.getBottom(), yOf (20 * std::log10 (v + 1e-6))); };
                const float x = in.getX() + (float) i / 2;
                if (i == 0) { l.startNewSubPath (x, y (a)); r.startNewSubPath (x, y (d)); } else { l.lineTo (x, y (a)); r.lineTo (x, y (d)); }
            }
        }
        g.setColour (kOther.withAlpha (off ? 0.25f : 0.9f));
        g.strokePath (r, PathStrokeType (1.3f));
        g.setColour (cAccent().withAlpha (off ? 0.25f : 1.f));
        g.strokePath (l, PathStrokeType (1.6f));
        g.setFont (font (11, true));
        g.drawText ("L", in.reduced (8, 6).removeFromRight (24).removeFromTop (14).withWidth (10), Justification::centred, false);
        g.setColour (kOther);
        g.drawText ("R", in.reduced (8, 6).removeFromRight (10).removeFromTop (14), Justification::centred, false);
    }
private:
    ModProcessor& m_proc;
};

ModEditor::ModEditor (ModProcessor& p) : AudioProcessorEditor (p), m_proc (p)
{
    const auto value = [this] (const char* id) { return m_proc.state.getRawParameterValue (id)->load(); };
    const auto set = [this] (const char* id, float v)
    {
        auto* q = m_proc.state.getParameter (id);
        q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture();
    };
    for (int t : { (int) kDimCho, (int) kTwinCho, (int) kStCho, (int) kFlanger, (int) kAPhaser, (int) kMPhaser, (int) kTremolo })
    {
        auto* w = new Word (ModProcessor::typeName (t), [&p, t] { return p.params().type == t; });
        w->onClick = [&p, t] { p.setType (t); };
        addChildComponent (m_types.add (w));
    }
    for (int i = 0; i < 4; ++i)
    {
        auto* w = new Word (i == 0 ? "VG-8" : i == 1 ? "VG-8EX" : i == 2 ? "MOUSE" : "CLASSIC", [this, i] { return i < 2 ? m_proc.ex() == (i == 1) : classic() == (i == 3); });
        w->onClick = [this, set, i] { if (i < 2) set ("unit", (float) i); else { m_proc.state.state.setProperty ("view", i - 2, nullptr); m_skin->setClassic (i == 3); } timerCallback(); };
        addAndMakeVisible (m_tops.add (w));
    }
    m_lcd = std::make_unique<LcdPage> (p);
    addChildComponent (*m_lcd);
    for (int i = 0; i < 3; ++i)
    {
        auto* k = new Key (i == 0 ? "TYPE  -" : i == 1 ? "TYPE  +" : "PAGE");
        k->onClick = [this, i] { if (i < 2) m_lcd->stepType (i ? 1 : -1); else m_lcd->turnPage(); };
        addChildComponent (m_keys.add (k));
    }
    auto on = std::make_unique<Word> ("ON", [value] { return value ("bypass") < 0.5f; });
    on->onClick = [set, value] { set ("bypass", value ("bypass") < 0.5f ? 1.f : 0.f); };
    addAndMakeVisible (*on);
    m_on = std::move (on);
    m_look = std::make_unique<Word> ("LOOK", [] { return false; });
    m_look->onClick = [this] { vg8skin::showMenu (*m_look, *m_skin); };
    addAndMakeVisible (*m_look);
    addAndMakeVisible (m_link);
    m_grain.setAlwaysOnTop (true);
    addChildComponent (m_grain);
    m_skin->addChangeListener (this);
    m_view = std::make_unique<View> (p);
    addAndMakeVisible (*m_view);
    // names as on the display of the unit
    for (auto [id, label] : { std::pair { "level", "CHO-LEV" }, { "fback", "F-BACK" }, { "pdelay", "P-DELAY" }, { "reso", "RESO" }, { "freq", "FREQ" }, { "mphase", "M-PHASE" }, { "depth", "DEPTH" }, { "rate", "RATE" } })
        addChildComponent (m_rows.add (new Row (p, id, label)));
    setResizable (true, true);
    setResizeLimits (kW * 3 / 4, kH * 3 / 4, kW * 3, kH * 3);
    getConstrainer()->setFixedAspectRatio ((double) kW / kH);
    setSize (kW, kH);
    timerCallback();
    changeListenerCallback (nullptr);
    startTimerHz (30);
}
ModEditor::~ModEditor() { stopTimer(); m_skin->removeChangeListener (this); }
void ModEditor::changeListenerCallback (ChangeBroadcaster*)
{
    m_grain.run (film(), m_skin->grainMoves());
    m_shown = -1;
    m_lcd->newLook();
    setOpaque (true);
    repaint();
}

void ModEditor::paint (Graphics& g)
{
    g.fillAll (kBack);
    g.addTransform (AffineTransform::scale ((float) getWidth() / kW));
    if (real())
    {
        // the case is 640 wide
        vg8skin::Plates::Want w; w.view = "module"; w.age = m_skin->age(); w.height = roundToInt (kH * 640.0 / kW);
        w.width = jmax (200, roundToInt (kW * g.getInternalContext().getPhysicalPixelScaleFactor()));
        m_plates.want (w);
        m_plates.draw (g, false, (float) kW);
    }
    g.setColour (cText());
    g.fillRect (20, 18, 96, 22);
    g.setColour (kBack);
    g.setFont (font (14, true));
    g.drawText ("VG-8 MOD", 20, 18, 96, 22, Justification::centred, false);
    if (classic())
    {
        // the front of the unit: grey metal, the display in a black window
        if (real()) vg8skin::slot (g, { 24, 64, 572, 236 }, 3);
        else {
        g.setGradientFill (ColourGradient (Colour (0xff4a4e54), 0, 54, Colour (0xff2c2f33), 0, kH - 16, false));
        g.fillRoundedRectangle (16, 54, kW - 32, kH - 70, 6);
        g.setColour (kBack);
        g.fillRect (24, 64, 572, 236); }
        g.setColour (Colour (0xffc8ccd2));
        g.setFont (font (11));
        g.drawText ("Drag a knob, turn the wheel over it, double click for the default. Click the type for the list.", 30, 370, 560, 20, Justification::centredLeft, false);
    }
}

void ModEditor::resized() { arrange(); }

void ModEditor::arrange()
{
    const auto scale = AffineTransform::scale ((float) getWidth() / kW);
    const auto put = [&] (Component& c, int x, int y, int w, int h) { c.setTransform (scale); c.setBounds (x, y, w, h); };
    put (*m_on, kW - 60, 16, 40, 26);
    put (*m_look, 496, 16, 58, 26);
    put (m_link, kW - 116, kH - 31, 94, 18);
    m_grain.setBounds (getLocalBounds());
    const bool ex = m_proc.ex(), old = classic();
    for (int i = 0; i < 4; ++i) put (*m_tops[i], 158 + i * 78 + (i > 1 ? 30 : 0), 16, 72, 26);
    const int count = ex ? 7 : 6, wide = (kW - 40) / count;
    for (int i = 0, n = 0; i < m_types.size(); ++i)
    {
        const bool use = ! old && (ex || i != 3);
        m_types[i]->setVisible (use);
        if (use) put (*m_types[i], 20 + n++ * wide, 56, wide - 2, 28);
    }
    m_view->setVisible (! old);
    m_lcd->setVisible (old);
    put (*m_lcd, 30, 70, 560, 224);
    for (int i = 0; i < 3; ++i) { m_keys[i]->setVisible (old && (i < 2 || m_lcd->pages())); put (*m_keys[i], 30 + i * 100, 322, 90, 32); }
    put (*m_view, 20, 98, kW - 40, 180);
    const int rows = old ? 0 : rowsOf (m_proc.params());
    int n = 0;
    for (int i = 0; i < m_rows.size(); ++i)
    {
        const bool use = rows >> i & 1;
        m_rows[i]->setVisible (use);
        if (! use) continue;
        put (*m_rows[i], n % 2 == 0 ? 20 : kW / 2 + 12, 294 + n / 2 * 42, kW / 2 - 32, 32);
        ++n;
    }
}

int ModEditor::look() const { const auto p = m_proc.params(); return p.type + (p.ex ? 16 : 0) + (classic() ? 32 : 0); }

void ModEditor::timerCallback()
{
    if (look() != m_shown) { m_shown = look(); arrange(); repaint(); for (auto* w : m_types) w->repaint(); for (auto* w : m_tops) w->repaint(); }
    if (classic()) { m_lcd->refresh(); }
    m_skin->used();
    if (m_plates.tick()) repaint();
    if (const bool b = m_proc.state.getRawParameterValue ("bypass")->load() > 0.5f; b != m_bypassed) { m_bypassed = b; m_on->repaint(); }
    if (m_view->isVisible()) m_view->repaint();
}
