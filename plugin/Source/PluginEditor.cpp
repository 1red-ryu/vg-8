#include "PluginEditor.h"
#include "Controls.h"
#include "MouseParts.h"
#include "Vg8Art.h"
#if VG8_ROMPLER
 #include "RomplerPicker.h"
#endif

using namespace juce;
using namespace vg8ui;


class VG8Editor::Look final : public LookAndFeel_V4
{
public:
    Look()
    {
        setColour (PopupMenu::backgroundColourId, Colour (0xff232529));
        setColour (PopupMenu::textColourId, kText);
        setColour (PopupMenu::highlightedBackgroundColourId, Colour (0xff4a4f57));
        setColour (PopupMenu::highlightedTextColourId, Colours::white);
    }
    Font getPopupMenuFont() override { return font (15); }
};

// ---------------------------------------------------------------------------------------------------------------------

class VG8Editor::Panel final : public Component
{
public:
    explicit Panel (VG8Editor& ed) : m_ed (ed), m_p (ed.m_proc), m_volume (m_p.apvts, ids::volume), m_gkVol (m_p.apvts, ids::gkVol), m_trim (m_p.apvts, ids::trim),
        m_exp (m_p.apvts, ids::exp),
       #if ! VG8_ROMPLER
        m_mode (m_p.apvts, ids::mode, { "HEX", "GUITAR", "SOLO", "MIDI" }),
       #endif
        m_sel (m_p.apvts, ids::gkSel, { VG8_ROMPLER ? "ROMPLER" : "GUITAR", "MIX", "SYNTH" }), m_expOn (m_p.apvts, ids::expOn, { "OUT", "IN" }),
        m_unit (m_p.apvts, ids::model, { "VG-8", "VG-8EX" }), m_match (m_p.apvts, ids::match, { "AS IT IS", "TONE MATCH" }), m_view ({ "MOUSE", "CLASSIC" }), m_area ({ "PATCHES", "PEDALS" }), m_groups ({ "USER A" }),
        m_step (m_p), m_names (m_p), m_screen (m_p, m_step), m_number (m_step, m_names), m_browser (m_step, m_names)
    {
        using namespace vg8;
        setOpaque (true);
        m_dial.frames = [this] () -> const Image& { return m_plates.dial(); };
        // Button centres as in the drawing
        key (kUp, 800, 92, "Cursor up"); key (kDown, 800, 188, "Cursor down"); key (kLeft, 752, 140, "Cursor left"); key (kRight, 848, 140, "Cursor right");
        key (kPage, 340, 276, "PAGE"); key (kSystem, 280, 332, "SYSTEM"); key (kPlay, 208, 332, "PLAY. Right-click holds it; with VALUE it sets the contrast");
        static constexpr int f[6] = { kF1, kF2, kF3, kF4, kF5, kF6 };
        for (int i = 0; i < 6; ++i) key (f[i], fx (i), i % 2 ? 276 : 332, "F" + String (i + 1));
        key (kCompare, 768, 276, "COMPARE"); key (kCopy, 824, 276, "COPY"); key (kWrite, 880, 276, "WRITE");
        key (kCommon, 740, 332, "PATCH EDIT: COMMON"); key (kInst, 796, 332, "PATCH EDIT: INST"); key (kEffect, 852, 332, "PATCH EDIT: EFFECT"); key (kEqVol, 908, 332, "PATCH EDIT: EQ/VOL");

        static constexpr const char* foot[6] = { ids::foot[0], ids::foot[1], ids::foot[2], ids::foot[3], ids::bankDown, ids::bankUp };
        for (int i = 0; i < 6; ++i)
        {
            auto& b = press (foot[i], pedalX (i) - 48, 408, 96, 186);
            m_feet.push_back (&b);
            b.draw = [i] (Graphics& g, Rectangle<float> r, bool d) { pedal (g, r, d, i); };
            b.rendered = m_keyDown;
            b.setTooltip ("Right-click holds the pedal down");
        }
        for (int i = 3; i < 6; ++i)     // the functions printed above the pedals: S1 on the GK-2A held, and the pedal
        {
            auto& b = add (pedalX (i) - 62, 382, 124, 22);
            m_feet.push_back (&b); m_groupKeys.push_back (&b);
            b.rendered = [] (Graphics& g, const Press& k) { if (k.down() || k.isMouseOver()) { g.setColour (Colours::white.withAlpha (k.down() ? 0.16f : 0.05f)); g.fillRoundedRectangle (k.getLocalBounds().toFloat(), 3); } return true; };
            b.draw = [i] (Graphics& g, Rectangle<float> r, bool d)
            {
                g.setColour (d ? Colours::white : kText);
                g.setFont (font (14, true));
                g.drawText (i == 3 ? "TUNER" : "GROUP", i == 3 ? r : r.withTrimmedRight (16), Justification::centred, false);
                if (i > 3) arrow (g, { r.getCentreX() + 27, r.getCentreY() }, 5, i == 5 ? 0.f : 180.f);
            };
            b.setTooltip ("S1 + this pedal in one click");
            b.onPress = [this, id = foot[i]] (bool on) { if (on) withS1 (id); };
        }

        const auto small = [this] (const char* id, int x, int y, int w, const String& label, const String& tip)
        {
            auto& b = press (id, x, y, w, 26);
            b.rendered = m_keyDown;
            b.setTooltip (tip);
            b.draw = [label] (Graphics& g, Rectangle<float> r, bool d)
            {
                g.setColour (d ? kAccent : kKey);
                g.fillRoundedRectangle (r.reduced (1), 3);
                g.setColour (Colours::black);
                g.setFont (font (11.5f, true));
                g.drawText (label, r, Justification::centred, false);
            };
        };
        small (ids::s1, 560, 726, 66, "DOWN/S1", "GK-2A switch 1. Right-click holds it");
        small (ids::s2, 632, 726, 60, "UP/S2", "GK-2A switch 2. Right-click holds it");
        small (ids::ext1, 900, 726, 34, "1", "EXT SWITCH jack, switch 1");
        small (ids::ext2, 938, 726, 34, "2", "EXT SWITCH jack, switch 2");

        auto& card = add (996, 712, 92, 40);
        card.draw = [this] (Graphics& g, Rectangle<float> r, bool)
        {
            const bool in = m_p.engine.cardIn();
            if (real())     // the slot is in the picture
            {
                if (in) { g.setGradientFill (ColourGradient (Colour (0xff3a3b40), 0, r.getY(), Colour (0xff222326), 0, r.getBottom(), false)); g.fillRoundedRectangle (r.reduced (5, 6), 2); }
                g.setFont (font (11.5f, true)); g.setColour (in ? kInk : kInkDim.withAlpha (0.6f));
                g.drawText (in ? (m_p.engine.cardProtected() ? "PROTECTED" : "CARD") : "EMPTY", r, Justification::centred, false);
                return;
            }
            g.setColour (kLine);
            g.fillRoundedRectangle (r, 4);
            if (in) { g.setColour (kKey); g.fillRoundedRectangle (r.reduced (5, 6), 2); }
            g.setColour (in ? Colours::black : kDim);
            g.setFont (font (11.5f, true));
            g.drawText (in ? (m_p.engine.cardProtected() ? "PROTECTED" : "CARD") : "EMPTY", r, Justification::centred, false);
        };
        card.onPress = [this, &card] (bool on) { if (on) m_ed.showCardMenu (&card); };
        auto& looks = add (1096, 660, 88, 24);
        looks.setTooltip ("Look: film, light or plain, and how worn the case is. All VG-8 plugins follow");
        looks.draw = [] (Graphics& g, Rectangle<float> r, bool)
        {
            g.setColour (real() ? kInk : kText); g.setFont (font (11, true));
            g.drawText ("LOOK", r.withTrimmedRight (24), Justification::centredRight, false);
            arrow (g, { r.getRight() - 16, r.getCentreY() }, 4, 180, accent());
        };
        looks.onPress = [this, &looks] (bool on) { if (on) vg8skin::showMenu (looks, *m_skin); };
        auto& menu = add (1106, 712, 70, 40);
        menu.rendered = m_keyDown;
        menu.draw = [] (Graphics& g, Rectangle<float> r, bool d)
        {
            g.setColour (d ? kKeyDown : kKey);
            g.fillRoundedRectangle (r, 4);
            g.setColour (Colours::black);
            g.setFont (font (12.5f, true));
            g.drawText ("FILES", r, Justification::centred, false);
        };
        menu.onPress = [this, &menu] (bool on) { if (on) m_ed.showMenu (&menu); };

        m_dial.onTurn = [this] (int n) { m_p.engine.turnDial (n); };
        m_dial.setTooltip ("VALUE: drag round it or use the mouse wheel");
        addAndMakeVisible (m_dial);
        m_dial.setBounds (912, 90, 108, 108);
        m_classic.push_back (&m_dial);
        for (auto* k : { &m_volume, &m_gkVol, &m_trim }) addAndMakeVisible (k);
        m_volume.setBounds (1052, 122, 44, 44);
        m_trim.setBounds (212, 712, 40, 40);
        m_gkVol.setBounds (470, 712, 40, 40);
        m_exp.setSliderStyle (Slider::LinearHorizontal);
        addAndMakeVisible (m_exp);
        m_exp.setBounds (0, 0, 1, 1);
        m_exp.setVisible (false);
        for (auto* s : { &m_sel, &m_expOn }) addAndMakeVisible (s);
       #if ! VG8_ROMPLER
        addAndMakeVisible (m_mode);
        m_mode.setBounds (24, 726, 180, 26);
        m_mode.setTooltip ("HEX: one string per channel, input 1/2, 3/4 and 5/6. GUITAR: an ordinary guitar track. SOLO: single notes, for the HRM sounds. MIDI: any instrument; send its notes to this plugin too, and each goes to its own string");
       #endif
        buildNotes();
        buildToggles();
        m_sel.setBounds (530, 690, 176, 26);
        m_sel.setTooltip (VG8_ROMPLER ? "GK-2A selector: the rompler as it is, both, or the VG-8" : "GK-2A selector: the guitar as it comes in, both, or the VG-8");
        m_expOn.setBounds (820, 726, 64, 26);
        m_expOn.setTooltip ("Plugs the expression pedal in");

        buildMouseView();
        m_load.setButtonText ("Load system files...");
        m_load.onClick = [this] { m_ed.chooseSystem(); };
        addChildComponent (m_load);
        addAndMakeVisible (m_sign); addAndMakeVisible (m_link);
        m_link.setBounds (1096, 754, 82, 16);
        const auto view = m_p.apvts.state.getProperty ("view").toString();
        setMouseView (view.isEmpty() ? ! m_skin->classic() : view != "classic", false);
        update();
    }

    // Words with a lamp that switch a parameter, in the line above the input controls
    void buildToggles()
    {
        const auto toggle = [this] (const char* id, int x, int w, const char* label, const char* tip) -> Press&
        {
            auto& b = add (x, 662, w, 20);
            b.setTooltip (tip);
            b.draw = [this, id, label] (Graphics& g, Rectangle<float> r, bool)
            {
                const bool on = m_p.apvts.getRawParameterValue (id)->load() > 0.5f;
                const Point<float> c (r.getX() + 7, r.getCentreY());
                if (real()) lampOn (g, c, 2.8f, on);
                else { g.setColour (on ? kAccent : kKeyDown.darker (0.3f)); g.fillEllipse (Rectangle<float> (6, 6).withCentre (c)); }
                g.setColour (real() ? (on ? kInk : kInkDim) : (on ? kText : kDim));
                g.setFont (font (11, true));
                g.drawText (label, r.withTrimmedLeft (15), Justification::centredLeft, false);
            };
            b.onPress = [this, id] (bool on) { if (on) set (id, m_p.apvts.getRawParameterValue (id)->load() > 0.5f ? 0.f : 1.f); };
            return b;
        };
       #if ! VG8_ROMPLER
        m_chords = &toggle (ids::chords, 136, 72, "CHORDS", "For GUITAR. Finds the notes of a chord in the sound and gives each its own string, so that the synth sounds play chords from an ordinary guitar track. Adds about a third of a second of delay, which the host makes up for on a recorded track");
       #endif
        toggle (ids::pitch, 276, 104, "ROLAND PITCH", "How the synth sounds follow the strings. On: the way Roland's patents describe it. It often catches a pluck sooner, but slips to wrong notes more. Off: the steadier tracking");
        toggle (ids::dirt, 384, 52, "DIRT", "The flaws of the unit's converters and op-amps: hiss, a little distortion, and highs above 16 kHz that fold back");
    }

    // What belongs to playing from MIDI: the octave of the sound, and in VG-8 Rompler the instrument
    void buildNotes()
    {
        auto& o = add (92, 662, 112, 20);
        m_octave = &o;
        o.setTooltip ("How the sound lies against the keys. Many presets sound an octave lower than the key. AUTO listens and finds out");
        o.draw = [this] (Graphics& g, Rectangle<float> r, bool)
        {
            const int v = roundToInt (m_p.apvts.getRawParameterValue (ids::octave)->load()), f = m_p.splitter.found();
            const String s = v ? (v > 3 ? "+1" : String (v - 3)) : "AUTO " + String (f > 0 ? "+" : "") + String (f);
            g.setColour (real() ? kInk : kText); g.setFont (font (11.5f, true));
            g.drawText ("OCTAVE " + s, r.withTrimmedRight (14), Justification::centredRight, false);
            arrow (g, { r.getRight() - 6, r.getCentreY() }, 4, 180, accent());
        };
        o.onPress = [this, &o] (bool on)
        {
            if (! on) return;
            PopupMenu m;
            const int v = roundToInt (m_p.apvts.getRawParameterValue (ids::octave)->load());
            const char* l[] = { "Auto", "2 octaves below the key", "1 octave below the key", "As the key", "1 octave above the key" };
            for (int i = 0; i < 5; ++i) m.addItem (i + 1, l[i], true, i == v);
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (&o), [me = Component::SafePointer<Panel> (this)] (int r)
            { if (me && r) me->set (ids::octave, me->m_p.apvts.getParameter (ids::octave)->convertTo0to1 ((float) (r - 1))); });
        };
       #if VG8_ROMPLER
        const auto box = [] (Graphics& g, Rectangle<float> r, bool d) { if (real()) { vg8skin::cap (g, r, d); g.setColour (kInk); return; } g.setColour (d ? kKeyDown : kKey); g.fillRoundedRectangle (r, 4); g.setColour (Colours::black); };
        auto& name = add (24, 726, 150, 26);
        m_name = &name;
        name.setTooltip ("Click: opens the instrument. It is there six times, a copy for each string, and the others follow the one you see");
        name.draw = [this, box] (Graphics& g, Rectangle<float> r, bool d)
        {
            box (g, r, d);
            g.setFont (font (12.5f, true));
            const auto& h = m_p.rompler;
            g.drawText (h.name().isEmpty() ? "CHOOSE INSTRUMENT" : h.busy() ? h.name() + "  " + String (h.copies()) + "/6" : h.name(), r.reduced (8, 0), Justification::centred, true);
        };
        name.onPress = [this] (bool on) { if (on) { if (m_p.rompler.loaded()) m_p.rompler.openWindow (this); else m_picker.open(); } };
        auto& more = add (178, 726, 26, 26);
        more.setTooltip ("Another instrument");
        more.draw = [box] (Graphics& g, Rectangle<float> r, bool d) { box (g, r, d); arrow (g, r.getCentre(), 5, 180, real() ? kInk : Colours::black); };
        more.onPress = [this] (bool on) { if (on) m_picker.open(); };
        addChildComponent (m_picker);
        m_picker.setTopLeftPosition ((kW - RomplerPicker::kW) / 2, 90);
        m_picker.onPick = [this] (File f) { loadRompler (f); };
        m_picker.onBrowse = [this]
        {
            m_ed.m_chooser = std::make_unique<FileChooser> ("Instrument", File::getSpecialLocation (File::globalApplicationsDirectory).getChildFile ("Common Files/VST3"), "*.vst3");
            m_ed.m_chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& c) { if (c.getResult() != File()) loadRompler (c.getResult()); });
        };
       #endif
    }

   #if VG8_ROMPLER
    void loadRompler (const File& f)
    {
        say ("Loading " + f.getFileNameWithoutExtension() + "...");
        // after this has been drawn: some take seconds to start
        Timer::callAfterDelay (60, [me = Component::SafePointer<Panel> (this), f]
        {
            if (! me) return;
            const auto e = me->m_p.rompler.load (f);
            if (! me) return;
            me->say (e.isEmpty() ? me->m_p.rompler.name() + " plays the strings now." : e);
            me->m_p.updateHostDisplay (AudioProcessorListener::ChangeDetails().withNonParameterStateChanged (true));
            if (e.isEmpty()) me->m_p.rompler.openWindow (me);
        });
    }
   #endif

    // The mouse view: a display twice as large that takes the mouse itself, so that the cursor, VALUE and F keys can go,
    // and all patches under it
    void buildMouseView()
    {
        using namespace vg8;
        m_unit.setTooltip ("Which unit is on. Each keeps its own patches");
        m_match.setTooltip ("For everything but HEX. TONE MATCH: makes the track into what the divided pickup at the bridge would give, which the pickup models expect. Without it an ordinary track goes through two pickups and gets dull");
        m_view.setTooltip ("MOUSE: everything on the display can be dragged, wheeled and clicked. CLASSIC: the front panel as it is");
        for (auto* c : std::initializer_list<Component*> { &m_unit, &m_match, &m_view }) addAndMakeVisible (c);
        m_match.setBounds (24, 692, 180, 26);
        m_view.onPick = [this] (int i) { setMouseView (i == 0, true); };

        const auto mouse = [this] (Component& c, int x, int y, int w, int h) { addAndMakeVisible (c); c.setBounds (x, y, w, h); m_mouseOnly.push_back (&c); };
        mouse (m_screen, 344, 42, 640, 256);
        m_screen.onName = [this] { showPatches(); };
        mouse (m_number, 124, 62, 158, 112);
        m_number.setTooltip ("Wheel or drag: next patch. Right-click: all patches. Click: find it in the list");
        m_number.onClick = [this] { showPatches(); };
        mouse (m_area, 84, 368, 170, 26);
        m_area.onPick = [this] (int i) { setArea (i == 1); };
        mouse (m_groups, 620, 368, 496, 26);
        m_groups.onPick = [this] (int i) { setGroup (i); };
        mouse (m_browser, 84, 402, 1036, 4 * Browser::kRowH);
        m_browser.onGroup = [this] (int i) { setGroup (i); };

        mouse (m_search, 266, 368, 338, 26);
        m_search.setTextToShowWhenEmpty ("Search all patches: name, sound, number", kDim);
        m_search.setFont (font (14));
        m_search.setIndents (9, 5);
        m_search.setSelectAllWhenFocused (true);
        m_search.setColour (TextEditor::backgroundColourId, kLine);
        m_search.setColour (TextEditor::textColourId, Colours::white);
        m_search.setColour (TextEditor::outlineColourId, Colour (0xff4b4f56));
        m_search.setColour (TextEditor::focusedOutlineColourId, kAccent);
        m_search.setColour (TextEditor::highlightColourId, kAccent.withAlpha (0.5f));
        m_search.setColour (CaretComponent::caretColourId, kAccent);
        m_search.onTextChange = [this]
        {
            m_browser.setSearch (m_search.getText());
            if (m_browser.searching() && m_pedals) setArea (false);
            m_groups.set (m_browser.searching() ? -1 : m_browser.group());
        };
        m_search.onReturnKey = [this] { m_browser.takePick(); };
        m_search.onEscapeKey = [this] { m_search.clear(); m_browser.setSearch ({}); setGroup (m_step.shown() / 32); unfocusAllComponents(); };
        m_search.addKeyListener (&m_arrows);
        m_arrows.move = [this] (int d) { m_browser.movePick (d); };

        const auto pad = [&] (int x, int y, int w, int h, const String& label, const String& tip, std::function<void (bool)> f, std::function<bool()> lit = {}, int lamp = 0)
        {
            auto& b = add (x, y, w, h);
            m_mouseOnly.push_back (&b);
            b.setTooltip (tip);
            b.onPress = std::move (f);
            b.draw = [this, label, lit, lamp] (Graphics& g, Rectangle<float> r, bool d)
            {
                const bool on = lit && lit();
                if (real())     // on the glass of the display: only light
                {
                    g.setColour (Colours::white.withAlpha (d ? 0.14f : 0.05f)); g.fillRoundedRectangle (r.reduced (1.5f), 3);
                    g.setColour (on ? kOrange : kInkDim.withAlpha (0.45f)); g.drawRoundedRectangle (r.reduced (2), 3, 1);
                    g.setFont (font (11.5f, true));
                    vg8skin::glowText (g, label, r, Justification::centred, on ? kOrange : kInk);
                    return;
                }
                g.setColour (kLine);
                g.fillRoundedRectangle (r, 4);
                const auto c = on ? kAccent : kKey;
                g.setGradientFill (ColourGradient (d ? c.darker (0.3f) : c.brighter (0.15f), 0, r.getY(), d ? c.darker (0.4f) : c.darker (0.12f), 0, r.getBottom(), false));
                g.fillRoundedRectangle (r.reduced (2), 3);
                g.setColour (Colours::black);
                g.setFont (font (11.5f, true));
                g.drawText (label, r, Justification::centred, false);
                if (lamp) { g.setColour ((led (3) & lamp) ? kRed : kKeyDown.darker (0.3f)); g.fillEllipse (r.getX() + 7, r.getCentreY() - 3, 6, 6); }
            };
        };
        struct K { const char* label; int button; const char* tip; int gap; const char* title; int lamp; };
        static const K keys[] = { { "PLAY", kPlay, "Back to the PLAY screen. A right-click on the display does the same", 0, "Play", 0 },
            { "INST", kInst, "Pickup, pitch shift, amp or the synth sound of this patch", 0, nullptr, 0 }, { "EFFECT", kEffect, "Modulation, delay, reverb", 0, nullptr, 0 },
            { "EQ/VOL", kEqVol, "3-band EQ and the volume of the patch", 0, nullptr, 0 }, { "COMMON", kCommon, "Pedals, MIDI and name of the patch", 0, nullptr, 0 },
            { "PAGE", kPage, "Next page, when the lamp is on", 0, nullptr, 0x40 }, { "SYSTEM", kSystem, "Settings of the unit", 18, nullptr, 0 },
            { "COMPARE", kCompare, "The stored patch and the edited one in turn", 18, nullptr, 0x80 }, { "COPY", kCopy, "Copy", 0, nullptr, 0 }, { "WRITE", kWrite, "Stores the edited patch", 0, nullptr, 0 } };
        int x = 112;
        for (auto& k : keys)
        {
            x += k.gap;
            pad (x, 318, 80, 30, k.label, k.tip, [this, b = k.button] (bool on) { m_p.engine.setButton (b, on); },
                 k.title ? std::function<bool()> ([this, t = k.title] { return m_status == VG8Processor::Status::running && Pointer::is (m_state, t); }) : nullptr, k.lamp);
            m_buttons.getLast()->rendered = [this, lamp = k.lamp, label = String (k.label), lit = k.title ? std::function<bool()> ([this, t = k.title] { return m_status == VG8Processor::Status::running && Pointer::is (m_state, t); }) : nullptr] (Graphics& g, const Press& b)
            {
                m_keyDown (g, b);
                const auto r = b.getLocalBounds().toFloat();
                if (lamp) lampOn (g, { r.getX() + 9, r.getCentreY() }, 2.6f, (led (3) & lamp) != 0);
                if (lit && lit()) { Path p; p.addRoundedRectangle (r.getX() + 14, r.getBottom() - 7.5f, r.getWidth() - 28, 1.8f, 0.9f); vg8skin::glow (g, p, kOrange); }
                return true;
            };
            x += 85;
        }
        pad (124, 186, 40, 30, "<", "Patch before", [this] (bool on) { if (on) m_step.step (-1); });
        pad (168, 186, 40, 30, ">", "Next patch", [this] (bool on) { if (on) m_step.step (1); });
        pad (214, 186, 110, 30, "TUNER", "Tuner on and off", [this] (bool on) { if (on) { if (m_status == VG8Processor::Status::running && Pointer::is (m_state, "Tuner")) { m_p.engine.setButton (kPlay, true); m_p.engine.setButton (kPlay, false); } else withS1 (ids::foot[3]); } },
             [this] { return m_status == VG8Processor::Status::running && Pointer::is (m_state, "Tuner"); });
        pad (124, 222, 200, 30, "BACK TO THE STORED SOUND", "Loads the patch again and drops the edits", [this] (bool on) { if (on) m_step.choose (m_step.shown()); });
        m_undo = m_buttons.getLast();
    }

    void setMouseView (bool on, bool store)
    {
        m_mouse = on;
        if (store) { m_p.apvts.state.setProperty ("view", on ? "mouse" : "classic", nullptr); m_skin->setClassic (! on); }
        m_view.set (on ? 0 : 1);
        for (auto* c : m_classic) c->setVisible (! on);
        for (auto* c : m_mouseOnly) c->setVisible (on);
        m_unit.setBounds (on ? Rectangle<int> (1000, 208, 118, 26) : Rectangle<int> (972, 322, 136, 24));
        m_view.setBounds (on ? Rectangle<int> (1000, 242, 118, 26) : Rectangle<int> (972, 350, 136, 24));
        m_volume.setBounds (on ? Rectangle<int> (1032, 76, 54, 54) : Rectangle<int> (1052, 122, 44, 44));
        m_sign.setBounds (vg8skin::Link::around ({ 174, 264 }, 208));
        m_sign.setVisible (! on);
        const auto l = lcdArea().toNearestInt();
        m_load.setBounds (Rectangle<int> (200, 28).withCentre ({ l.getCentreX(), l.getY() + l.getHeight() * 7 / 10 + 14 }));
        m_load.toFront (false);
        setArea (m_p.apvts.state.getProperty ("area").toString() == "pedals");
        repaint();
    }

    void setArea (bool pedals)
    {
        m_pedals = pedals;
        m_area.set (pedals ? 1 : 0);
        m_p.apvts.state.setProperty ("area", pedals ? "pedals" : "patches", nullptr);
        for (auto* c : m_feet) c->setVisible (! m_mouse || pedals);
        placeGroupKeys();
        m_browser.setVisible (m_mouse && ! pedals);
        m_groups.setVisible (m_mouse && ! pedals);
        repaint();
    }

    void setGroup (int i)
    {
        if (m_browser.searching()) { m_search.clear(); m_browser.setSearch ({}); }
        m_browser.setGroup (i);
        m_groups.set (i);
    }

    void showPatches()
    {
        if (m_pedals) setArea (false);
        setGroup (m_step.shown() / 32);
    }

    void update()
    {
        m_octave->setVisible (m_p.notesIn());
        if (m_chords) m_chords->setVisible (roundToInt (m_p.apvts.getRawParameterValue (ids::mode)->load()) == vg8::Engine::kGuitar);
        int t = 0;
        for (auto* id : { ids::chords, ids::pitch, ids::dirt }) if (auto* v = m_p.apvts.getRawParameterValue (id)) t = t * 2 + (v->load() > 0.5f);
        if (t != m_togglesDrawn) { m_togglesDrawn = t; repaint (130, 660, 312, 24); }
        if (const int o = m_p.splitter.found() * 16 + roundToInt (m_p.apvts.getRawParameterValue (ids::octave)->load()); o != m_octaveDrawn) { m_octaveDrawn = o; m_octave->repaint(); }
       #if VG8_ROMPLER
        if (const auto n = m_p.rompler.name() + String (m_p.rompler.copies()) + (m_p.rompler.busy() ? "b" : ""); n != m_nameDrawn)
        {
            m_nameDrawn = n; m_name->repaint();
            if (! m_p.rompler.busy() && m_p.rompler.problem().isNotEmpty()) say (m_p.rompler.problem());
        }
       #endif
        if (m_mouse)
        {
            const auto now = Time::getMillisecondCounter();
            const int ms = (int) jlimit (1u, 100u, now - m_ticked);
            m_ticked = now;
            const bool on = m_p.status() == VG8Processor::Status::running;
            m_screen.tick (m_p.engine.panel(), on, ms);
            const int was = m_shown;
            m_step.tick();
            m_shown = m_step.shown();
            if (was != m_shown || m_step.pending() != m_wasPending)
            {
                m_wasPending = m_step.pending();
                if (was != m_shown && ! m_browser.searching() && was / 32 != m_shown / 32) setGroup (m_shown / 32);
                m_browser.repaint();
                repaint (112, 36, 232, 268);
            }
            if (on && (now - m_named > 2000 || m_names.all().empty() || m_p.unit() != m_namesOf))
            {
                m_named = now;
                if (m_names.refresh())
                {
                    StringArray l;
                    for (int g = 0; g < m_names.groups(); ++g) l.add (g < 2 ? PatchNames::group (g) : (m_names.groups() > 4 ? "PRE " : "PRESET ") + String::charToString ((juce_wchar) ('A' + g - 2)));
                    if (! l.isEmpty()) m_groups.setLabels (l);
                    if (m_p.unit() != m_namesOf || m_browser.group() >= m_names.groups()) { m_namesOf = m_p.unit(); setGroup (jlimit (0, jmax (0, m_names.groups() - 1), m_step.shown() / 32)); }
                    m_browser.fill();
                }
                m_namesOf = m_p.unit();
            }
            m_undo->setVisible (on && m_state.edited);
        }
        const auto st = m_p.status();
        const auto p = m_p.engine.panel();
        if (m_newLook || st != m_status || p.lcd != m_state.lcd || p.led != m_state.led || p.edited != m_state.edited || m_p.unit() != m_drawnUnit)
        {
            m_newLook = false;
            if ((st == VG8Processor::Status::running) != (m_status == VG8Processor::Status::running)) repaint();     // the light of the display on the case
            m_status = st;
            if (m_p.unit() != m_drawnUnit) { m_drawnUnit = m_p.unit(); repaint(); }
            m_state = p;
            vg8skin::lcd (m_lcd, p.lcd, st == VG8Processor::Status::running);
            m_load.setVisible (st == VG8Processor::Status::noSystem);
            if (m_mouse) repaint (112, 36, 880, 316); else { repaint (150, 62, 550, 160); repaint (300, 240, 480, 30); }
        }
        int bars[6]; bool moved = false;
        for (int i = 0; i < 6; ++i) { bars[i] = real() ? (int) std::ceil (level (i) * 10 - 0.4f) : roundToInt (level (i) * 46); moved |= bars[i] != m_bars[(size_t) i]; m_bars[(size_t) i] = bars[i]; }
        if (moved) repaint (272, 696, 158, 54);
        if (const bool c = m_p.engine.cardIn(), w = m_p.engine.cardProtected(); c != m_cardIn || w != m_cardProt) { m_cardIn = c; m_cardProt = w; repaint (990, 700, 110, 60); }
        if (const float v = (float) m_exp.getValue(); v != m_expDrawn) { m_expDrawn = v; repaint (736, 688, 160, 66); }
        if (m_plates.tick()) repaint();
        if (m_status == VG8Processor::Status::running) m_skin->used();
    }

    void newLook() { m_newLook = true; colours(); placeGroupKeys(); repaint(); }
    void say (const String& s) { m_note = s; m_noteUntil = Time::getMillisecondCounter() + 6000; repaint (0, 652, kW, 30); }
    void clearNote() { if (m_note.isNotEmpty() && Time::getMillisecondCounter() > m_noteUntil) { m_note = {}; repaint (0, 652, kW, 30); } }

    void paint (Graphics& g) override
    {
        if (real()) paintReal (g); else paintPlain (g);
    }

    // The rendered unit, and on it what lights up or moves
    void paintReal (Graphics& g)
    {
        vg8skin::Plates::Want w;
        w.view = m_mouse ? "mouse" : "classic"; w.over = m_mouse && m_pedals ? "pedals" : ""; w.name = m_p.unit() == vg8::Model::ex ? "ex" : "vg8";
        w.lit = film() && m_status == VG8Processor::Status::running; w.age = m_skin->age();
        w.width = jmax (300, roundToInt (kW * g.getInternalContext().getPhysicalPixelScaleFactor()));
        m_plates.want (w);
        m_plates.draw (g, false, (float) kW);

        const bool mouse = m_mouse;
        const auto touched = [&g] (int x, int y, int cx, int cy) { return g.clipRegionIntersects ({ x, y, cx, cy }); };
        if (touched (100, 30, 900, 280)) {
        digits (g, mouse ? 136.f : 172.f, mouse ? 78.f : 108.f, mouse ? 1.25f : 1.f);
        const char* names[3] = { "USER", "CARD", "PRESET" };
        for (int i = 0; i < 3; ++i)
        {
            const float y = mouse ? 86 + 32.f * (float) i : 106 + 36.f * (float) i, x = mouse ? 292.f : 304.f;
            const bool on = mouse && m_step.pending() ? i == (m_step.shown() < 64 ? 0 : 2) : (led (3) >> i & 1) != 0;
            Path p; p.addTriangle (x - 4, y - 5, x - 4, y + 5, x + 5, y);
            if (on) vg8skin::glow (g, p, kRed); else { g.setColour (Colour (0xff5a5c5e)); g.fillPath (p); }
            text (g, names[i], mouse ? 301.f : 316.f, y, mouse ? 9.5f : 11.f, on ? kInk : kInkDim, true, Justification::centredLeft, 50);
        }
        if (mouse) mouseHints (g);
        lcd (g);
        if (! mouse) { lampOn (g, { 320, 250 }, 4, (led (3) & 0x40) != 0); lampOn (g, { 730, 250 }, 4, (led (3) & 0x80) != 0); }
        }

        if (! touched (0, 652, kW, 124)) return;
        if (touched (0, 658, kW, 28)) {
        text (g, VG8_ROMPLER ? "INSTRUMENT" : "INPUT", 24, 672, 10.5f, kOrange, true, Justification::centredLeft);
        if (m_note.isNotEmpty())
        {
            vg8skin::slot (g, { 14, 659, kW - 118, 24 }); g.setFont (font (13, true));
            vg8skin::glowText (g, m_note, { 20, 659, kW - 130, 24 }, Justification::centred, kInk);
        }
        }
        // Signals of the strings: lamps behind the slots
        if (touched (272, 696, 158, 54)) for (int i = 0; i < 6; ++i)
            for (int k = 0; k < 10; ++k)
            {
                const Rectangle<float> r (279.f + 26.f * (float) i, 741.f - 4.5f * (float) k, 12, 3.2f);
                const bool on = level (i) * 10 > (float) k + 0.4f;
                const auto c = k > 8 ? kRed : k > 6 ? kOrange : Colour (0xff86d03c);
                if (on && film()) { g.setColour (c.withAlpha (0.22f)); g.fillRoundedRectangle (r.expanded (2.5f, 2), 2); }
                g.setColour (on ? c : c.withMultipliedBrightness (0.16f)); g.fillRect (r);
            }
        // The expression pedal, from the side
        if (! touched (736, 688, 160, 66)) return;
        const float v = (float) m_exp.getValue();
        Path tread; tread.addRoundedRectangle (744, 712, 58, 8, 2.5f);
        tread.applyTransform (AffineTransform::rotation (jmap (v, -0.38f, 0.30f), 773, 718));
        g.setGradientFill (ColourGradient (Colour (0xff4a4b4f), 0, 720, Colour (0xff1b1c1e), 0, 748, false)); g.fillRect (767, 720, 12, 26); g.fillRoundedRectangle (747, 743, 52, 5, 1.5f);
        g.setGradientFill (ColourGradient (Colour (0xff8a8c90), 0, 700, Colour (0xff303236), 0, 732, false)); g.fillPath (tread);
        g.setFont (font (12, true));
        vg8skin::glowText (g, String (roundToInt (v * 100)) + " %", { 812, 694, 80, 20 }, Justification::centred, kInk);
    }

    void paintPlain (Graphics& g)
    {
        const bool above = g.clipRegionIntersects ({ 0, 0, kW, 652 });
        g.fillAll (Colour (0xff1b1c1f));
        if (above)
        {
        // Case
        Path body;
        body.addPolygon ({}, 0, 0);
        body.startNewSubPath (4, 48); body.lineTo (102, 5); body.lineTo (1098, 5); body.lineTo (1196, 48); body.lineTo (1196, 652); body.lineTo (4, 652); body.closeSubPath();
        g.setColour (kCheek);
        g.fillPath (body);
        Path top;
        top.startNewSubPath (102, 5); top.lineTo (1098, 5); top.lineTo (1168, 652); top.lineTo (32, 652); top.closeSubPath();
        g.setGradientFill (ColourGradient (kBody.brighter (0.06f), 0, 5, kBody.darker (0.12f), 0, 652, false));
        g.fillPath (top);
        g.setColour (kLine);
        g.strokePath (top, PathStrokeType (1.5f));
        g.strokePath (body, PathStrokeType (1.5f));
        }

        // Sockets along the back edge
        const std::pair<const char*, int> jacks[] = { { "POWER", 262 }, { "MEMORY CARD", 420 }, { "MIDI IN", 560 }, { "MIDI OUT", 630 }, { "EXP PEDAL", 708 }, { "EXT SWITCH", 782 },
                                                      { "PHONES", 846 }, { "MIX OUT", 904 }, { "GK IN", 962 }, { "GUITAR OUT", 1022 } };
        if (above) for (auto& j : jacks) text (g, j.first, (float) j.second, 20, 9, kDim);

        if (above) { if (m_mouse) paintMouse (g); else paintClassic (g); }
        if (! m_mouse || m_pedals) { arrow (g, { 1106, 393 }, 5, 270, kAccent); g.setColour (kText); text (g, "S1", 1121, 393, 11, kText, true); }

        // Strip
        const std::tuple<const char*, int, int> heads[] = { { VG8_ROMPLER ? "INSTRUMENT" : "INPUT", 24, 430 }, { "GK-2A", 454, 266 }, { "EXP PEDAL", 738, 150 }, { "EXT SW", 900, 74 }, { "MEMORY CARD", 990, 104 } };
        g.setColour (kLine);
        for (int x : { 442, 724, 892, 984, 1097 }) g.fillRect (x, 672, 1, 92);
        for (auto& h : heads) text (g, std::get<0> (h), (float) std::get<1> (h), 672, 11, kAccent, true, Justification::centredLeft);
        if (m_note.isNotEmpty())
        {
            g.setColour (Colour (0xff1b1c1f)); g.fillRect (0, 655, kW, 26);
            text (g, m_note, kW / 2.f, 668, 13, Colours::white, true, Justification::centred, 1100);
        }
        text (g, "TRIM", 232, 704, 10, kDim, true);
        text (g, "VOL", 490, 704, 10, kDim, true);

        // String signals
        for (int i = 0; i < 6; ++i)
        {
            const Rectangle<float> r (276 + 26.f * (float) i, 700, 18, 46);
            g.setColour (kLine);
            g.fillRect (r);
            const float db = level (i) * 60 - 60, h = level (i) * r.getHeight();
            g.setColour (db > -1 ? kRed : db > -10 ? kAccent : Colour (0xff7fbf7a));
            g.fillRect (r.withTop (r.getBottom() - h));
            text (g, String (6 - i), r.getCentreX(), 754, 10, kDim);
        }

        // Expression pedal
        const float v = (float) m_exp.getValue();
        g.setColour (kLine);
        g.fillRoundedRectangle (738, 690, 70, 62, 4);
        Path p;
        p.startNewSubPath (744, 746); p.lineTo (802, 746); p.lineTo (802, 740); p.closeSubPath();
        Path tread;
        tread.addRoundedRectangle (744, 712, 58, 9, 2);
        tread.applyTransform (AffineTransform::rotation (jmap (v, -0.38f, 0.30f), 773, 718));
        g.setColour (kKeyDown); g.fillRect (766, 720, 14, 26); g.fillRect (748, 743, 50, 4);
        g.setColour (kKey); g.fillPath (tread);
        text (g, String (roundToInt (v * 100)) + " %", 852, 704, 12, kText);
    }

    void paintClassic (Graphics& g)
    {
        // Display
        g.setColour (Colours::black);
        g.fillRect (150, 62, 550, 160);
        digits (g, 172, 108, 1);
        const char* names[3] = { "USER", "CARD", "PRESET" };
        for (int i = 0; i < 3; ++i)
        {
            const float y = 106 + 36.f * (float) i;
            g.setColour ((led (3) >> i & 1) ? kRed : kRedOff);
            arrow (g, { 304, y }, 6, 90);
            text (g, names[i], 316, y, 11.5f, kText, true, Justification::centredLeft, 50);
        }
        lcd (g);

        // Lines from the display to F1 to F6
        g.setColour (kText);
        for (int i = 0; i < 6; ++i)
        {
            const float x = (float) fx (i), y0 = i % 2 ? 228.f : 234.f;
            g.fillEllipse (x - 2.5f, y0 - 2.5f, 5, 5);
            g.drawLine (x, y0, x, i % 2 ? 260.f : 316.f, 1);
            text (g, "F" + String (i + 1), x, i % 2 ? 300.f : 356.f, 11, kText, true);
        }
        light (g, 320, 250, (led (3) & 0x40) != 0);
        text (g, "PAGE", 346, 250, 11, kText, true);
        text (g, "SYSTEM", 280, 308, 11, kText, true);
        g.setColour (kText);
        g.drawRect (186, 300, 44, 16);
        text (g, "PLAY", 208, 308, 11, kText, true);

        const std::pair<const char*, int> black[3] = { { "COMPARE", 768 }, { "COPY", 824 }, { "WRITE", 880 } };
        for (auto& b : black)
        {
            const float w = b.second == 768 ? 58.f : 42.f;
            g.setColour (kText);
            g.fillRect (Rectangle<float> ((float) b.second - w / 2, 243, w, 14));
            text (g, b.first, (float) b.second, 250, 10.5f, Colours::black, true);
        }
        light (g, 730, 250, (led (3) & 0x80) != 0);
        const std::pair<const char*, int> ed[4] = { { "COMMON", 740 }, { "INST", 796 }, { "EFFECT", 852 }, { "EQ/VOL", 908 } };
        for (auto& b : ed) text (g, b.first, (float) b.second, 308, 10.5f, kText, true);
        g.setColour (kText);
        g.drawLine (716, 360, 776, 360, 1); g.drawLine (872, 360, 932, 360, 1);
        text (g, "PATCH EDIT", 824, 360, 11, kText, true);

        text (g, "CURSOR", 800, 62, 11, kText, true);
        for (int i = 0; i < 4; ++i) arrow (g, Point<float> (800, 140).getPointOnCircumference (13, (float) i * MathConstants<float>::halfPi), 4, (float) i * 90);
        text (g, "VALUE", 966, 76, 11, kText, true);
        text (g, "VOLUME", 1074, 108, 11, kText, true);
        text (g, "MIN", 1054, 176, 9.5f, kText); text (g, "MAX", 1094, 176, 9.5f, kText);

        // Name
        g.setColour (kText);
        g.setFont (Font (FontOptions ("Times New Roman", 58, Font::bold | Font::italic)));
        g.drawText (VG8Processor::unitName (m_p.unit()), Rectangle<float> (930, 238, 220, 60), Justification::centred, false);
        text (g, "V-GUITAR SYSTEM", 1040, 308, 11.5f, kDim, true);
    }

    void paintMouse (Graphics& g)
    {
        // The mouse view
        g.setColour (Colours::black);
        g.fillRect (112, 36, 880, 268);
        digits (g, 136, 78, 1.25f);
        const char* names[3] = { "USER", "CARD", "PRESET" };
        for (int i = 0; i < 3; ++i)
        {
            const float y = 86 + 32.f * (float) i;
            const bool on = m_step.pending() ? i == (m_step.shown() < 64 ? 0 : 2) : (led (3) >> i & 1) != 0;
            g.setColour (on ? kRed : kRedOff);
            arrow (g, { 292, y }, 5, 90);
            text (g, names[i], 301, y, 9.5f, on ? kText : kDim, true, Justification::centredLeft, 44);
        }
        mouseHints (g);
        lcd (g);
        text (g, "VOLUME", 1059, 62, 11, kText, true);
        g.setColour (kText);
        g.setFont (Font (FontOptions ("Times New Roman", m_p.unit() == vg8::Model::ex ? 31.f : 42.f, Font::bold | Font::italic)));
        g.drawText (VG8Processor::unitName (m_p.unit()), Rectangle<float> (992, 146, 130, 50), Justification::centred, false);
    }

    void mouseHints (Graphics& g)
    {
        if (m_status == VG8Processor::Status::running && m_state.edited) text (g, "EDITED", 224, 266, 12, accent(), true);
        else text (g, "Right-click the number for all patches", 228, 238, 10, kDim, false, Justification::centred, 210);
        const auto kind = m_screen.over();
        using Hit = vg8::Pointer::Hit;
        text (g, kind == Hit::field ? "drag or wheel, Shift = fine, double-click = stored" : kind == Hit::key ? "click" : kind == Hit::patch ? "wheel or drag = next patch" : "right-click = PLAY", 224, 288, 9.5f, kDim, false, Justification::centred, 220);
    }

    void lcd (Graphics& g)
    {
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.drawImage (m_lcd, lcdArea());
        vg8skin::lcdGlass (g, lcdArea());
        if (m_status != VG8Processor::Status::running)
        {
            const auto l = lcdArea().reduced (8, 0).toNearestInt();
            const auto msg = m_status == VG8Processor::Status::starting ? String ("Starting...") : m_p.message().isNotEmpty() ? m_p.message() : "This needs the " + VG8Processor::versionName (m_p.unit()) + " system files:";
            g.setColour (kLcdOn);
            g.setFont (font (14, true));
            g.drawFittedText (msg, l.getX(), l.getY() + 6, l.getWidth(), m_status == VG8Processor::Status::starting ? l.getHeight() - 12 : l.getHeight() * 3 / 10, Justification::centred, 2);
            if (m_status == VG8Processor::Status::noSystem) { g.setFont (font (13)); g.drawFittedText ((m_p.unit() == vg8::Model::ex ? String ("VG1.MID to VG4.MID") : String ("VG1.MID, VG2.MID and VG3.MID")) + ", or the zip with them.\nDrop them here.", l.withTop (l.getY() + l.getHeight() * 34 / 100).withHeight (40), Justification::centred, 2); }
        }
    }

    // The pedal picture is the control
    void mouseDown (const MouseEvent& e) override { m_drag = Rectangle<int> (738, 690, 70, 62).contains (e.getPosition()); m_from = (float) m_exp.getValue(); }
    void mouseDrag (const MouseEvent& e) override
    {
        if (! m_drag) return;
        if (m_p.apvts.getRawParameterValue (ids::expOn)->load() < 0.5f) set (ids::expOn, 1);
        m_exp.setValue (m_from - (float) e.getDistanceFromDragStartY() / 120.f, sendNotificationSync);
    }

private:
    static int fx (int i) { return 410 + roundToInt (45.6f * (float) i); }
    static int pedalX (int i) { constexpr int x[6] = { 155, 333, 510, 689, 865, 1044 }; return x[i]; }
    float level (int i) const { return jlimit (0.f, 1.f, Decibels::gainToDecibels (m_p.engine.level (5 - i), -60.f) / 60 + 1); }
    void colours()
    {
        m_search.setColour (TextEditor::backgroundColourId, real() ? Colours::transparentBlack : kLine);
        m_search.setColour (TextEditor::outlineColourId, real() ? Colours::transparentBlack : Colour (0xff4b4f56));
        m_search.setColour (TextEditor::focusedOutlineColourId, accent());
        m_search.setColour (TextEditor::highlightColourId, accent().withAlpha (0.5f));
        m_search.setColour (CaretComponent::caretColourId, accent());
    }
    void placeGroupKeys() { for (auto* b : m_groupKeys) b->setTopLeftPosition (b->getX(), real() && m_mouse ? 605 : 382); }     // under the pedals there
    static void lampOn (Graphics& g, Point<float> c, float r, bool on)
    {
        Path p; p.addEllipse (Rectangle<float> (r * 2, r * 2).withCentre (c));
        if (on) vg8skin::glow (g, p, kRed); else { g.setColour (kRedOff); g.fillPath (p); }
    }
    uint8_t led (int i) const { return m_status == VG8Processor::Status::running ? m_state.led[(size_t) i] : 0; }

    static void arrow (Graphics& g, Point<float> c, float r, float degrees, Colour col)
    {
        g.setColour (col);
        arrow (g, c, r, degrees);
    }
    static void arrow (Graphics& g, Point<float> c, float r, float degrees)
    {
        Path p;
        p.addTriangle (0, -r, r, r * 0.8f, -r, r * 0.8f);
        g.fillPath (p, AffineTransform::rotation (degreesToRadians (degrees)).translated (c));
    }
    static void light (Graphics& g, float x, float y, bool on)
    {
        if (on) { g.setColour (kRed.withAlpha (0.3f)); g.fillEllipse (x - 8, y - 8, 16, 16); }
        g.setColour (on ? kRed : kRedOff);
        g.fillEllipse (x - 4.5f, y - 4.5f, 9, 9);
    }
    static void pedal (Graphics& g, Rectangle<float> r, bool down, int i)
    {
        g.setColour (Colour (0xff1d1e21));
        g.fillRect (r);
        g.setColour (Colour (0xff4b4f56));
        g.drawRect (r, 1.5f);
        const float w = r.getWidth(), y = r.getY() + (down ? 3.f : 0.f), mid = r.getY() + r.getHeight() * 0.33f + (down ? 2.f : 0.f);
        Path t;
        t.startNewSubPath (r.getX() + 3, y + 3); t.lineTo (r.getRight() - 3, y + 3); t.lineTo (r.getX() + w * 0.73f, mid); t.lineTo (r.getX() + w * 0.27f, mid); t.closeSubPath();
        g.setGradientFill (ColourGradient (kKey.withMultipliedBrightness (down ? 0.75f : 1.f), 0, y, kKey.withMultipliedBrightness (down ? 0.55f : 0.78f), 0, mid, false));
        g.fillPath (t);
        const Rectangle<float> tread (r.getX() + w * 0.25f, mid + 2, w * 0.5f, r.getBottom() - mid - (down ? 14.f : 18.f));
        g.setGradientFill (ColourGradient (Colour (0xff3c3f45), 0, tread.getY(), Colour (0xff26282c), 0, tread.getBottom(), false));
        g.fillRect (tread);
        g.setColour (Colour (0xff55595f));
        for (float ly = tread.getY() + 10; ly < tread.getBottom() - 4; ly += 9) g.drawLine (tread.getX() + 6, ly, tread.getRight() - 6, ly, 1);
        for (float sx : { r.getX() + w * 0.12f, r.getX() + w * 0.88f })
        {
            g.setColour (Colour (0xff8d929a)); g.fillEllipse (sx - 5, r.getY() + 58, 10, 10);
            g.setColour (kLine); g.drawLine (sx - 3, r.getY() + 63, sx + 3, r.getY() + 63, 1.2f); g.drawLine (sx, r.getY() + 60, sx, r.getY() + 66, 1.2f);
        }
        if (i < 4) text (g, String (i + 1), r.getCentreX(), y + 30, 30, Colours::black, true);
        else { text (g, "BANK", r.getCentreX(), y + 18, 15, Colours::black, true); arrow (g, { r.getCentreX(), y + 40 }, 8, i == 5 ? 0.f : 180.f, Colours::black); }
    }

    // Three seven segment digits: group, bank, number
    void digits (Graphics& g, float x0, float y0, float size)
    {
        static constexpr int row[3] = { 2, 0, 1 };
        const Graphics::ScopedSaveState keep (g);
        g.addTransform (AffineTransform::translation (-172, -108).scaled (size).translated (x0, y0));
        for (int d = 0; d < 3; ++d)
        {
            uint8_t s = led (row[d]);
            if (m_mouse && m_step.pending())    // the number runs ahead of the unit
            {
                static constexpr uint8_t letter[5] = { 0xaf, 0xb3, 0x96, 0xb9, 0x97 }, number[8] = { 0x28, 0x9d, 0x3d, 0x2b, 0x37, 0xb7, 0x2c, 0xbf };
                const int n = m_step.shown() < 64 ? m_step.shown() : m_step.shown() - 64;
                s = d == 0 ? letter[n / 32] : number[d == 1 ? n / 4 % 8 : n % 4];
            }
            const float x = 172 + 40.f * (float) d, y = 108, w = 25, h = 32, t = 5;
            const auto seg = [&] (int bit, float ax, float ay, float bx, float by)
            {
                Path p;
                const bool flat = ay == by;
                const float k = t / 2;
                if (flat) { p.startNewSubPath (ax + 1, ay); p.lineTo (ax + 1 + k, ay - k); p.lineTo (bx - 1 - k, ay - k); p.lineTo (bx - 1, ay); p.lineTo (bx - 1 - k, ay + k); p.lineTo (ax + 1 + k, ay + k); }
                else { p.startNewSubPath (ax, ay + 1); p.lineTo (ax + k, ay + 1 + k); p.lineTo (ax + k, by - 1 - k); p.lineTo (ax, by - 1); p.lineTo (ax - k, by - 1 - k); p.lineTo (ax - k, ay + 1 + k); }
                p.closeSubPath();
                p.applyTransform (AffineTransform::shear (-0.09f, 0).translated (y * 0.09f + 5, 0));
                if (real()) { if (s >> bit & 1) vg8skin::glow (g, p, kRed); else { g.setColour (Colour (0xff1c0706)); g.fillPath (p); } return; }
                g.setColour ((s >> bit & 1) ? kRed : kRedOff.withAlpha (0.7f));
                g.fillPath (p);
            };
            seg (2, x, y, x + w, y);                    // a
            seg (3, x + w, y, x + w, y + h);            // b
            seg (5, x + w, y + h, x + w, y + 2 * h);    // c
            seg (4, x, y + 2 * h, x + w, y + 2 * h);    // d
            seg (7, x, y + h, x, y + 2 * h);            // e
            seg (1, x, y, x, y + h);                    // f
            seg (0, x, y + h, x + w, y + h);            // g
            g.setColour ((s >> 6 & 1) ? kRed : real() ? Colour (0xff1c0706) : kRedOff.withAlpha (0.7f));
            g.fillEllipse (x + w + 5, y + 2 * h - 2, 5, 5);
        }
    }

    Rectangle<float> lcdArea() const { return m_mouse ? Rectangle<float> (344, 42, 640, 256) : Rectangle<float> (366, 78, 320, 128); }
    // S1 on the GK-2A held, and a pedal
    void withS1 (const char* id)
    {
        Component::SafePointer<Panel> me (this);
        const auto after = [me] (int ms, const char* p, float v) { Timer::callAfterDelay (ms, [me, p, v] { if (me) me->set (p, v); }); };
        set (ids::s1, 1);
        after (120, id, 1); after (260, id, 0); after (380, ids::s1, 0);
    }

    Press& add (int x, int y, int w, int h)
    {
        auto* b = m_buttons.add (new Press());
        addAndMakeVisible (b);
        b->setBounds (x, y, w, h);
        return *b;
    }
    Press& press (const char* id, int x, int y, int w, int h)
    {
        auto& b = add (x, y, w, h);
        b.onPress = [this, id] (bool on) { set (id, on ? 1.f : 0.f); };
        return b;
    }
    void key (int button, int x, int y, const String& tip)
    {
        auto& b = add (x - 17, y - 14, 34, 28);
        m_classic.push_back (&b);
        b.setTooltip (tip);
        b.rendered = m_keyDown;
        b.setComponentID ("key" + String (button));
        b.onPress = [this, button] (bool on) { m_p.engine.setButton (button, on); };
        b.draw = [] (Graphics& g, Rectangle<float> r, bool d)
        {
            g.setColour (kLine);
            g.fillRoundedRectangle (r, 3);
            r = r.reduced (2);
            g.setGradientFill (ColourGradient (d ? kKeyDown : kKey.brighter (0.2f), 0, r.getY(), d ? kKeyDown.darker (0.1f) : kKey.darker (0.12f), 0, r.getBottom(), false));
            g.fillRoundedRectangle (r, 2);
        };
    }
    void set (const char* id, float v) { if (auto* p = m_p.apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (v); p->endChangeGesture(); } }

    VG8Editor& m_ed;
    VG8Processor& m_p;
    SharedResourcePointer<vg8skin::Shared> m_skin;
    vg8skin::Plates m_plates { Vg8Art::getNamedResource };
    // a key of the rendered case: up it is in the picture already
    std::function<bool (Graphics&, const Press&)> m_keyDown = [this] (Graphics& g, const Press& b) { if (b.down()) m_plates.draw (g, true, (float) kW, b.getPosition()); return true; };
    vg8skin::Link m_sign { true }, m_link;
    std::vector<Press*> m_groupKeys;
    std::array<int, 6> m_bars {};
    float m_expDrawn = -1;
    bool m_newLook = true;
    OwnedArray<Press> m_buttons;
    Dial m_dial;
    Knob m_volume, m_gkVol, m_trim, m_exp;
   #if ! VG8_ROMPLER
    Selector m_mode;
   #else
    RomplerPicker m_picker;
    Press* m_name = nullptr;
    String m_nameDrawn;
   #endif
    Press* m_octave = nullptr;
    Press* m_chords = nullptr;
    int m_togglesDrawn = -1;
    int m_octaveDrawn = -1000;
    Selector m_sel, m_expOn, m_unit, m_match;
    Segments m_view, m_area, m_groups;
    PatchStepper m_step;
    PatchNames m_names;
    Screen m_screen;
    Number m_number;
    Browser m_browser;
    struct Arrows final : KeyListener
    {
        std::function<void (int)> move;
        bool keyPressed (const KeyPress& k, Component*) override
        {
            const int d = k == KeyPress::upKey ? -Browser::kCols : k == KeyPress::downKey ? Browser::kCols : 0;
            if (d) move (d);
            return d != 0;
        }
    } m_arrows;
    TextEditor m_search;
    std::vector<Component*> m_classic, m_mouseOnly, m_feet;
    Press* m_undo = nullptr;
    bool m_mouse = true, m_pedals = false, m_wasPending = false;
    int m_shown = 0;
    uint32 m_ticked = 0, m_named = 0;
    vg8::Model m_namesOf { vg8::Model::vg8 }, m_drawnUnit { vg8::Model::vg8 };
    TextButton m_load;
    Image m_lcd;
    vg8::Engine::Panel m_state;
    VG8Processor::Status m_status { VG8Processor::Status::starting };
    bool m_cardIn = false, m_cardProt = false, m_drag = false;
    float m_from = 0;
    String m_note;
    uint32 m_noteUntil = 0;
};

// ---------------------------------------------------------------------------------------------------------------------

VG8Editor::VG8Editor (VG8Processor& p) : AudioProcessorEditor (p), m_proc (p)
{
    m_look = std::make_unique<Look>();
    setLookAndFeel (m_look.get());
    m_panel = std::make_unique<Panel> (*this);
    addAndMakeVisible (*m_panel);
    addChildComponent (m_grain);
    m_skin->addChangeListener (this);
    const double s = (double) p.apvts.state.getProperty ("scale", 1.0);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) kW / kH);
    setResizeLimits (kW / 2, kH / 2, kW * 2, kH * 2);
    setSize (roundToInt (kW * s), roundToInt (kH * s));
    changeListenerCallback (nullptr);
    startTimerHz (30);
}

VG8Editor::~VG8Editor()
{
   #if VG8_ROMPLER
    m_proc.rompler.closeWindow();   // it belongs to this window
   #endif
    m_skin->removeChangeListener (this);
    setLookAndFeel (nullptr);
}
void VG8Editor::changeListenerCallback (ChangeBroadcaster*)
{
    m_panel->setBufferedToImage (film());       // the grain moves over a finished picture
    m_grain.run (film(), m_skin->grainMoves());
    m_panel->newLook();
}
void VG8Editor::paint (Graphics& g) { g.fillAll (Colour (0xff1b1c1f)); }

void VG8Editor::resized()
{
    const float s = (float) getWidth() / kW;
    m_panel->setBounds (0, 0, kW, kH);
    m_panel->setTransform (AffineTransform::scale (s));
    m_grain.setBounds (getLocalBounds());
    m_proc.apvts.state.setProperty ("scale", s, nullptr);
}

void VG8Editor::timerCallback() { m_panel->update(); m_panel->clearNote(); }
void VG8Editor::say (const String& s) { m_panel->say (s); }

bool VG8Editor::isInterestedInFileDrag (const StringArray& f)
{
    for (auto& s : f) if (File (s).hasFileExtension ("mid;syx;zip;vg8card")) return true;
    return false;
}

void VG8Editor::filesDropped (const StringArray& f, int, int)
{
    Array<File> a;
    for (auto& s : f) a.add (File (s));
    open (a);
}

void VG8Editor::open (const Array<File>& files)
{
    if (files.isEmpty()) return;
    if (files[0].hasFileExtension ("vg8card")) { say (m_proc.insertCard (files[0]) ? "Card inserted: " + files[0].getFileNameWithoutExtension() : "This is not a card file."); return; }
    if (m_proc.status() == VG8Processor::Status::noSystem || files[0].hasFileExtension ("zip"))
    {
        say (m_proc.installSystem (files).text);
        return;
    }
    int n = 0;
    for (auto& x : files) n += m_proc.sendDump (x) ? 1 : 0;
    say (n ? "Sent to MIDI IN: " + files[0].getFileName() : "There is no SysEx data in this file.");
}

void VG8Editor::chooseSystem()
{
    m_chooser = std::make_unique<FileChooser> ("System files of the VG-8 v1.04 or the VG-8EX v1.01 (the VG*.MID files, or the zip)", File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Downloads"), "*.mid;*.zip;*.syx");
    m_chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems, [this] (const FileChooser& c)
    {
        if (c.getResults().isEmpty()) return;
        say (m_proc.installSystem (c.getResults()).text);
    });
}

void VG8Editor::showMenu (Component* at)
{
    PopupMenu m;
    const bool on = m_proc.status() == VG8Processor::Status::running;
    m.addItem (1, "Send patch dump to MIDI IN (.syx, .mid)...", on);
    m.addSeparator();
    m.addItem (2, "Switch off and on", on);
    m.addItem (6, "Switch on holding F1 F3 F5: initialize memory", on);
    m.addItem (7, "Switch on holding F2 F4 F6: renumber program changes", on);
    m.addItem (3, "Start new instances with this memory", on);
    m.addSeparator();
    m.addItem (4, "Load system files...");
    m.addItem (5, "Open the VG-8 folder");
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (at), [this] (int r)
    {
        if (r == 1)
        {
            m_chooser = std::make_unique<FileChooser> ("Patch dump", m_proc.folder(), "*.syx;*.mid");
            m_chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& c)
            {
                if (c.getResult() != File()) say (m_proc.sendDump (c.getResult()) ? "Sent to MIDI IN: " + c.getResult().getFileName() : "There is no SysEx data in this file.");
            });
        }
        if (r == 2) m_proc.restart();
        if (r == 6) m_proc.restart (1u << vg8::kF1 | 1u << vg8::kF3 | 1u << vg8::kF5);
        if (r == 7) m_proc.restart (1u << vg8::kF2 | 1u << vg8::kF4 | 1u << vg8::kF6);
        if (r == 3) { m_proc.saveAsDefault(); say ("New instances start with these user patches and system settings."); }
        if (r == 4) chooseSystem();
        if (r == 5) { m_proc.folder().createDirectory(); m_proc.folder().revealToUser(); }
    });
}

void VG8Editor::showCardMenu (Component* at)
{
    PopupMenu m;
    auto& e = m_proc.engine;
    const bool in = e.cardIn();
    m.addItem (1, "Insert card file...", ! in);
    m.addItem (2, "Insert blank card", ! in);
    m.addItem (3, "Save card as...", in);
    m.addItem (4, "Write protect", in, e.cardProtected());
    m.addItem (5, "Eject", in);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (at), [this] (int r)
    {
        auto& e2 = m_proc.engine;
        const auto cards = m_proc.folder().getChildFile ("Cards");
        if (r == 1 || r == 3) cards.createDirectory();
        if (r == 1)
        {
            m_chooser = std::make_unique<FileChooser> ("Memory card", cards, "*.vg8card");
            m_chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& c)
            {
                if (c.getResult() != File() && ! m_proc.insertCard (c.getResult())) say ("This is not a card file.");
            });
        }
        if (r == 2) m_proc.newCard();
        if (r == 3)
        {
            m_chooser = std::make_unique<FileChooser> ("Save card", m_proc.cardFile != File() ? m_proc.cardFile : cards.getChildFile ("Card.vg8card"), "*.vg8card");
            m_chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& c)
            {
                if (c.getResult() == File()) return;
                const auto f = c.getResult().withFileExtension ("vg8card");
                const auto image = m_proc.engine.cardImage();
                if (f.replaceWithData (image.data(), image.size())) { m_proc.cardFile = f; say ("Card saved: " + f.getFileName()); }
                else say ("Could not write " + f.getFullPathName());
            });
        }
        if (r == 4) e2.protectCard (! e2.cardProtected());
        if (r == 5) e2.ejectCard();
    });
}
