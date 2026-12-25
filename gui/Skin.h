// The looks of all VG-8 plugins, shared by them.
//   FILM   the unit rendered in Blender, with the glow of the display and film grain
//   LIGHT  the same unit without any effect: one picture, and only what changes is drawn again
//   PLAIN  the drawn panel, without pictures
// The last choice counts for every plugin and every project (Documents\VG-8\look.txt). The same file holds how long the
// plugins have been in use: the case gets more scratched over the months.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace vg8skin
{
using namespace juce;
enum Look { kFilm, kLight, kPlain };
inline std::atomic<int> g_look { kFilm };
inline std::atomic<int> g_drawn { 0 };       // how often the case or the grain was drawn, for the tests
inline bool real() { return g_look.load() != kPlain; }
inline bool film() { return g_look.load() == kFilm; }

// ---------------------------------------------------------------------------------------------------------------------
class Shared final : public ChangeBroadcaster, private Timer
{
public:
    Shared() { read(); startTimer (1000); }
    ~Shared() override { stopTimer(); }

    int look() const { return m_look; }
    int wearMode() const { return m_wear; }             // 0 grows, 1 as new, 2 used, 3 worn
    bool grainMoves() const { return m_moves; }
    bool classic() const { return m_classic; }          // the view last chosen, for new instances
    double hours() const { return m_minutes / 60.0; }
    void setLook (int v) { m_look = v; write ("look", String (v)); tell(); }
    void setWearMode (int v) { m_wear = v; write ("wear", String (v)); tell(); }
    void setGrainMoves (bool v) { m_moves = v; write ("grain", v ? "1" : "0"); tell(); }
    void setClassic (bool v) { if (v != m_classic) { m_classic = v; write ("view", v ? "classic" : "mouse"); } }

    // 0 .. 1. An hour a day gives 24 % after a month, 56 % after three, 80 % after half a year
    static float ageOf (double hours) { return (float) (1.0 - std::exp (-hours / 110.0)); }
    float age() const { return m_wear == 0 ? ageOf (hours()) : m_wear == 1 ? 0.f : m_wear == 2 ? 0.5f : 1.f; }
    void used() { m_used.store (true, std::memory_order_relaxed); }      // from the audio thread, or an open window

    static File file()
    {
        const auto test = SystemStats::getEnvironmentVariable ("VG8_LOOK_FILE", {});
        return test.isNotEmpty() ? File (test) : File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("VG-8/look.txt");
    }
    // One minute more, once a minute however many plugins ask, and at most three hours a day
    static bool addMinute (StringPairArray& s, Time now)
    {
        const auto last = s["last"].getLargeIntValue(), at = now.toMilliseconds() / 1000;
        if (at - last < 55 && at >= last) return false;
        const String day = now.formatted ("%Y-%m-%d");
        const int today = s["day"] == day ? s["today"].getIntValue() : 0;
        if (today >= 180) return false;
        s.set ("last", String (at)); s.set ("day", day); s.set ("today", String (today + 1)); s.set ("minutes", String (s["minutes"].getLargeIntValue() + 1));
        return true;
    }

private:
    static StringPairArray load()
    {
        StringPairArray s;
        StringArray l;
        file().readLines (l);
        for (auto& x : l) if (x.containsChar ('=')) s.set (x.upToFirstOccurrenceOf ("=", false, false).trim(), x.fromFirstOccurrenceOf ("=", false, false).trim());
        return s;
    }
    static void save (const StringPairArray& s)
    {
        String t;
        for (auto& k : s.getAllKeys()) t << k << "=" << s[k] << "\n";
        file().getParentDirectory().createDirectory();
        file().replaceWithText (t);
    }
    template <class F> void change (F&& f)
    {
        InterProcessLock lock ("VG8Look");
        if (! lock.enter (200)) return;
        auto s = load();
        if (f (s)) save (s);
        m_seen = file().getLastModificationTime();
        lock.exit();
        take (s);       // with what another plugin has written since
    }
    void write (const char* key, const String& v) { change ([&] (StringPairArray& s) { s.set (key, v); return true; }); }
    void read()
    {
        m_seen = file().getLastModificationTime();
        take (load());
    }
    void take (const StringPairArray& s)
    {
        m_look = jlimit (0, 2, s["look"].getIntValue());
        m_wear = jlimit (0, 3, s["wear"].getIntValue());
        m_moves = s["grain"] != "0";
        m_classic = s["view"] == "classic";
        m_minutes = (double) s["minutes"].getLargeIntValue();
        g_look = m_look;
    }
    void tell() { g_look = m_look; sendSynchronousChangeMessage(); }
    void timerCallback() override
    {
        const int look = m_look, wear = m_wear; const bool moves = m_moves;
        if (++m_ticks >= 60 && m_used.exchange (false))
        {
            m_ticks = 0;
            change ([] (StringPairArray& s) { return addMinute (s, Time::getCurrentTime()); });
        }
        if (file().getLastModificationTime() != m_seen) read();     // another plugin has written it
        if (look != m_look || wear != m_wear || moves != m_moves) tell();
    }

    int m_look = 0, m_wear = 0, m_ticks = 0;
    bool m_moves = true, m_classic = false;
    double m_minutes = 0;
    Time m_seen;
    std::atomic<bool> m_used { false };
};

inline void showMenu (Component& at, Shared& s)
{
    PopupMenu m, w;
    const bool r = s.look() != kPlain;
    m.addItem (1, "Film: glowing display, film grain", true, s.look() == kFilm);
    m.addItem (2, "Light: the same unit, least CPU", true, s.look() == kLight);
    m.addItem (3, "Plain: the drawn panel", true, s.look() == kPlain);
    m.addSeparator();
    w.addItem (10, "Grows with use (now " + String (roundToInt (Shared::ageOf (s.hours()) * 100)) + " %)", true, s.wearMode() == 0);
    w.addItem (11, "As new", true, s.wearMode() == 1); w.addItem (12, "Used", true, s.wearMode() == 2); w.addItem (13, "Worn", true, s.wearMode() == 3);
    m.addSubMenu ("Scratches", w, r);
    m.addItem (4, "Moving film grain", s.look() == kFilm, s.grainMoves());
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&at), [] (int i)
    {
        SharedResourcePointer<Shared> h;
        if (i >= 1 && i <= 3) h->setLook (i - 1);
        if (i == 4) h->setGrainMoves (! h->grainMoves());
        if (i >= 10) h->setWearMode (i - 10);
    });
}

// ---------------------------------------------------------------------------------------------------------------------
// The case at its present age and in the size of the window. "down" is the same with every key and pedal pressed.
class Plates
{
public:
    using Loader = const char* (*) (const char*, int&);
    explicit Plates (Loader l) : m_load (l) {}

    struct Want
    {
        String view, over, name;    // a case, one that covers part of it, the name of the unit
        bool lit = false;
        float age = 0;
        int width = 0;              // pixels
        int height = 0;             // of a module, in points; 0: the picture as it is
        bool operator== (const Want& o) const { return same (o) && width == o.width; }
        bool same (const Want& o) const { return view == o.view && over == o.over && name == o.name && lit == o.lit && std::abs (age - o.age) < 0.004f && height == o.height; }
    };
    // While the window is dragged to another size the old picture is stretched; tick() makes the new one afterwards
    void want (const Want& w)
    {
        if (m_up.isNull() || ! w.same (m_have)) make (w);
        else if (! (w == m_have) && ! (w == m_next)) { m_next = w; m_wait = 4; }
    }
    bool tick() { if (m_wait == 0 || --m_wait > 0) return false; make (m_next); return true; }

    // Draws the part under a component that lies at "at" (in points of the panel)
    void draw (Graphics& g, bool down, float points, Point<int> at = {}) const
    {
        const auto& i = down ? m_down : m_up;
        if (i.isNull()) return;
        ++g_drawn;
        g.setOpacity (1.f);
        g.drawImageTransformed (i, AffineTransform::scale (points / (float) i.getWidth()).translated ((float) -at.x, (float) -at.y));
    }
    const Image& dial() { if (m_dial.isNull()) m_dial = picture ("classicdial_jpg"); return m_dial; }

private:
    Image picture (const String& n) const { int size = 0; const char* d = m_load (n.toRawUTF8(), size); return d ? SoftwareImageType().convert (ImageFileFormat::loadFrom (d, (size_t) size)) : Image(); }

    // Between two ages
    Image aged (const String& view, const String& what, float age) const
    {
        const float p = jlimit (0.f, 3.f, age * 3.f);
        const int k = jmin (2, (int) p), f = roundToInt ((p - (float) k) * 256.f);
        auto a = picture (view + "w" + String (f >= 256 ? k + 1 : k) + what + "_jpg");
        if (f == 0 || f >= 256 || a.isNull()) return a;
        const auto b = picture (view + "w" + String (k + 1) + what + "_jpg");
        Image::BitmapData x (a, Image::BitmapData::readWrite);
        const Image::BitmapData y (b, Image::BitmapData::readOnly);
        for (int r = 0; r < x.height; ++r)
        {
            auto* s = x.getLinePointer (r); const auto* t = y.getLinePointer (r);
            for (int i = 0; i < x.width * x.pixelStride; ++i) s[i] = (uint8) (s[i] + ((t[i] - s[i]) * f >> 8));
        }
        return a;
    }
    static Image shrink (Image i, int w, int h)
    {
        while (i.getWidth() > w * 2)       // halves first, so that no line gets lost
        {
            Image n (Image::RGB, i.getWidth() / 2, i.getHeight() / 2, false, SoftwareImageType());
            const Image::BitmapData a (i, Image::BitmapData::readOnly); Image::BitmapData b (n, Image::BitmapData::writeOnly);
            for (int y = 0; y < b.height; ++y) for (int x = 0; x < b.width; ++x) for (int c = 0; c < 3; ++c)
                b.getPixelPointer (x, y)[c] = (uint8) ((a.getPixelPointer (2 * x, 2 * y)[c] + a.getPixelPointer (2 * x + 1, 2 * y)[c] + a.getPixelPointer (2 * x, 2 * y + 1)[c] + a.getPixelPointer (2 * x + 1, 2 * y + 1)[c] + 2) / 4);
            i = n;
        }
        if (i.getWidth() == w && i.getHeight() == h) return i;
        Image n (Image::RGB, w, h, false, SoftwareImageType());
        Graphics g (n);
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.drawImage (i, 0, 0, w, h, 0, 0, i.getWidth(), i.getHeight());
        return n;
    }
    void make (const Want& w)
    {
        m_have = w; m_wait = 0; m_next = {};
        if (w.height > 0)       // a module: the top and the bottom of the tall case, faded into each other
        {
            const auto a = aged (w.view, "up", w.age);
            if (a.isNull()) return;
            const int W = a.getWidth(), k = W / 640, h = w.height * k, foot = 110 * k, fade = 50 * k;
            Image n (Image::RGB, W, h, false, SoftwareImageType());
            const Image::BitmapData s (a, Image::BitmapData::readOnly); Image::BitmapData d (n, Image::BitmapData::writeOnly);
            for (int y = 0; y < h; ++y)
            {
                const int m = jlimit (0, 256, (y - (h - foot - fade)) * 256 / fade);
                const auto* t = s.getLinePointer (jmin (y, s.height - 1)); const auto* b = s.getLinePointer (jmax (0, s.height - h + y)); auto* o = d.getLinePointer (y);
                for (int i = 0; i < W * d.pixelStride; ++i) o[i] = (uint8) (t[i] + ((b[i] - t[i]) * m >> 8));
            }
            m_up = NativeImageType().convert (shrink (n, w.width, roundToInt ((double) w.width * w.height / 640)));
            m_down = {};
            return;
        }
        auto up = aged (w.view, "up", w.age), down = aged (w.view, "down", w.age);
        if (up.isNull()) return;
        const int k = up.getWidth() / 1200;
        {
            Graphics g (up), q (down);
            if (w.over.isNotEmpty())
            {
                const Rectangle<int> r (0, 364 * k, up.getWidth(), 288 * k);
                g.drawImageAt (aged (w.over, "up", w.age).getClippedImage (r), 0, r.getY()); q.drawImageAt (aged (w.over, "down", w.age).getClippedImage (r), 0, r.getY());
            }
            if (const auto n = picture (w.view + w.name + "_png"); ! n.isNull())
            {
                const auto c = w.view == "mouse" ? Point<int> (1056 - 60, 178 - 40) : Point<int> (1036 - 110, 262 - 40);
                g.drawImageAt (n, c.x * k, c.y * k);
            }
            if (w.lit) if (const auto n = picture (w.view + "glow_png"); ! n.isNull()) for (auto* t : { &g, &q }) t->drawImage (n, up.getBounds().toFloat());
        }
        const int h = roundToInt (w.width * 776.0 / 1200.0);
        m_up = NativeImageType().convert (shrink (up, w.width, h));
        m_down = NativeImageType().convert (shrink (down, w.width, h));
    }

    Loader m_load;
    Want m_have, m_next;
    int m_wait = 0;
    Image m_up, m_down, m_dial;
};

// ---------------------------------------------------------------------------------------------------------------------
// Film grain over everything. The panel below is kept as a picture, so that a new grain costs no drawing.
class Grain final : public Component, private Timer
{
public:
    Grain() { setInterceptsMouseClicks (false, false); setAccessible (false); }
    void run (bool visible, bool moving) { setVisible (visible); if (visible && moving) startTimerHz (10); else stopTimer(); }
    void paint (Graphics& g) override
    {
        if (m_tile.isNull())
        {
            Random r (8);
            m_tile = Image (Image::ARGB, 256, 256, true, SoftwareImageType());
            std::vector<float> n (256 * 256);
            for (auto& x : n) x = (float) (r.nextFloat() + r.nextFloat() + r.nextFloat() - 1.5f);
            Image::BitmapData d (m_tile, Image::BitmapData::writeOnly);
            for (int y = 0; y < 256; ++y) for (int x = 0; x < 256; ++x)
            {
                const auto at = [&] (int a, int b) { return n[(size_t) ((b & 255) * 256 + (a & 255))]; };
                const float v = at (x, y) * 0.75f + (at (x + 1, y) + at (x, y + 1) + at (x - 1, y) + at (x, y - 1)) * 0.22f;     // clumps, not dots
                d.setPixelColour (x, y, (v > 0 ? Colour (0xfffff4e0) : Colours::black).withAlpha (jlimit (0.f, 0.11f, std::abs (v) * (v > 0 ? 0.032f : 0.075f))));
            }
            m_tile = NativeImageType().convert (m_tile);
        }
        ++g_drawn;
        const float s = 1.f / jmax (0.5f, g.getInternalContext().getPhysicalPixelScaleFactor());
        g.setFillType (FillType (m_tile, AffineTransform::translation ((float) m_x, (float) m_y).scaled (s)));
        g.fillAll();
    }
private:
    void timerCallback() override { m_x = m_random.nextInt (256); m_y = m_random.nextInt (256); repaint(); }
    Image m_tile;
    Random m_random;
    int m_x = 0, m_y = 0;
};

// ---------------------------------------------------------------------------------------------------------------------
// The display: 160 x 64 dots into a picture of 640 x 256
template <class Dots> void lcd (Image& to, const Dots& dots, bool on)
{
    if (to.getWidth() != 640) to = Image (Image::RGB, 640, 256, true, SoftwareImageType());
    const int look = g_look.load();
    const Colour off (look == kFilm ? 0xffcbdc12u : look == kLight ? 0xffbccb2au : 0xffbccab0u), ink (look == kFilm ? 0xff2a3204u : look == kLight ? 0xff23290cu : 0xff1c2a24u);
    const float o[3] = { off.getFloatBlue(), off.getFloatGreen(), off.getFloatRed() }, i[3] = { ink.getFloatBlue(), ink.getFloatGreen(), ink.getFloatRed() };
    const auto dot = [&] (int x, int y) { return x >= 0 && y >= 0 && x < 160 && y < 64 && on && dots[(size_t) (y * 160 + x)]; };
    Image::BitmapData d (to, Image::BitmapData::writeOnly);
    for (int y = 0; y < 256; ++y)
        for (int x = 0; x < 640; ++x)
        {
            const bool gap = x % 4 == 3 || y % 4 == 3, set = dot (x / 4, y / 4);
            float a = set ? (gap ? 0.7f : 1.f) : gap ? 0.f : 0.05f;
            if (look != kPlain && ! set && dot ((x - 2) / 4, (y - 2) / 4) && (x - 2) % 4 != 3 && (y - 2) % 4 != 3 && x > 1 && y > 1) a = 0.16f;   // the dots float over the reflector
            float k = 1;
            if (look == kFilm) { const float u = (float) x / 320.f - 1, v = (float) y / 128.f - 1; k = 1.06f - 0.10f * u * u - 0.10f * v * v * v * v; }
            auto* p = d.getPixelPointer (x, y);
            const float c[3] = { (o[0] + (i[0] - o[0]) * a) * k, (o[1] + (i[1] - o[1]) * a) * k, (o[2] + (i[2] - o[2]) * a) * k };
            for (int q = 0; q < 3; ++q) p[q] = (uint8) jlimit (0, 255, roundToInt (c[q] * 255.f));      // PixelRGB: blue, green, red
        }
}
// What lies over it: the shadow of the frame, and in FILM a trace of the room in the glass
inline void lcdGlass (Graphics& g, Rectangle<float> r)
{
    if (! real()) return;
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.38f), 0, r.getY(), Colours::transparentBlack, 0, r.getY() + 9, false)); g.fillRect (r.withHeight (9));
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.28f), r.getX(), 0, Colours::transparentBlack, r.getX() + 7, 0, false)); g.fillRect (r.withWidth (7));
    if (! film()) return;
    Path p; const float w = r.getWidth(), h = r.getHeight();
    p.addQuadrilateral (r.getX() + w * 0.52f, r.getY(), r.getX() + w * 0.80f, r.getY(), r.getX() + w * 0.62f, r.getY() + h, r.getX() + w * 0.34f, r.getY() + h);
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.085f), 0, r.getY(), Colours::white.withAlpha (0.015f), 0, r.getBottom(), false));
    g.fillPath (p);
}

// ---------------------------------------------------------------------------------------------------------------------
// Light that spreads a little in the film
inline void glow (Graphics& g, const Path& p, Colour c)
{
    if (film()) for (auto [w, a] : { std::pair (11.f, 0.07f), std::pair (6.f, 0.11f), std::pair (2.6f, 0.22f) }) { g.setColour (c.withAlpha (a)); g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded)); }
    g.setColour (film() ? c.interpolatedWith (Colours::white, 0.12f) : c);
    g.fillPath (p);
}
inline void glowText (Graphics& g, const String& s, Rectangle<float> r, Justification j, Colour c)      // in the font that is set
{
    if (film())
    {
        g.setColour (c.withAlpha (0.075f));
        for (auto [x, y] : { std::pair (-1.6f, 0.f), std::pair (1.6f, 0.f), std::pair (0.f, -1.6f), std::pair (0.f, 1.6f), std::pair (-1.f, -1.f), std::pair (1.f, 1.f), std::pair (1.f, -1.f), std::pair (-1.f, 1.f) }) g.drawText (s, r.translated (x, y), j, false);
    }
    g.setColour (c);
    g.drawText (s, r, j, false);
}
// A key cap that is not part of the rendered case
inline void cap (Graphics& g, Rectangle<float> r, bool down)
{
    g.setColour (Colour (0xff050506)); g.fillRoundedRectangle (r, 3.5f);
    r = r.reduced (1.5f);
    g.setGradientFill (ColourGradient (Colour (down ? 0xff1a1a1c : 0xff333438), 0, r.getY(), Colour (down ? 0xff131315 : 0xff1c1d1f), 0, r.getBottom(), false)); g.fillRoundedRectangle (r, 2.5f);
    if (down) return;
    g.setColour (Colours::white.withAlpha (0.13f)); g.drawLine (r.getX() + 2, r.getY() + 0.6f, r.getRight() - 2, r.getY() + 0.6f, 1.f);
    g.setColour (Colours::black.withAlpha (0.5f)); g.drawLine (r.getX() + 2, r.getBottom() - 0.6f, r.getRight() - 2, r.getBottom() - 0.6f, 1.f);
}
// A slot milled into the metal
inline void slot (Graphics& g, Rectangle<float> r, float corner = 2.f)
{
    g.setColour (Colours::white.withAlpha (0.07f)); g.fillRoundedRectangle (r.translated (0, 1), corner);
    g.setColour (Colour (0xff070708)); g.fillRoundedRectangle (r, corner);
}
// Opens the website: the line in the corner, and in the classic view the signature. That one is part of the rendered case, so here
// it is only the place to click ("at": its middle, as in gui/layout.py)
class Link final : public Component, public SettableTooltipClient
{
public:
    explicit Link (bool signature = false) : m_sign (signature) { setTooltip ("Opens auxdealer.com"); setMouseCursor (MouseCursor::PointingHandCursor); setTitle ("auxdealer.com"); }
    std::function<void()> onOpen = [] { URL ("https://auxdealer.com/").launchInDefaultBrowser(); };
    static Rectangle<int> around (Point<float> at, float width) { return Rectangle<float> (width, width * 700 / 1800).withCentre (at).toNearestInt(); }
    bool hitTest (int, int) override { return ! m_sign || real(); }
    void paint (Graphics& g) override
    {
        if (m_sign) return;
        g.setFont (Font (FontOptions ("Arial", 10.5f, Font::bold | (isMouseOver() ? Font::underlined : 0))));
        g.setColour (isMouseOver() ? Colours::white : Colour (0xff9a9a96));
        g.drawText ("auxdealer.com", getLocalBounds(), Justification::centredRight, false);
    }
    void mouseEnter (const MouseEvent&) override { if (! m_sign) repaint(); }
    void mouseExit (const MouseEvent&) override { if (! m_sign) repaint(); }
    void mouseUp (const MouseEvent& e) override { if (getLocalBounds().contains (e.getPosition()) && ! e.mods.isPopupMenu()) onOpen(); }
private:
    const bool m_sign;
};
inline const Colour kInk (0xffe2e2dc), kInkDim (0xff9a9a96), kOrange (0xffec8e26), kLamp (0xffd6e61e);
}
