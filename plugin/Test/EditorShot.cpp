// EditorShot <out.png> [scale [slow]] : the editor as a picture, after pressing some of its buttons. Opens no window.
// EditorShot <out.png> mouse <0|1> : the mouse view of the VG-8 or the VG-8EX, worked with made-up mouse events.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../../gui/LinkCheck.h"
#include "MouseParts.h"
static int g_fail = 0;
static void check (bool ok, const juce::String& t) { printf ("%s  %s\n", ok ? "PASS" : "FAIL", t.toRawUTF8()); g_fail += ! ok; }
template <class T> static T* find (juce::Component* c)
{
    if (auto* t = dynamic_cast<T*> (c)) return t;
    for (auto* k : c->getChildren()) if (auto* t = find<T> (k)) return t;
    return nullptr;
}
static juce::MouseEvent event (juce::Component& c, juce::Point<float> at, juce::Point<float> from, int mods = juce::ModifierKeys::leftButtonModifier)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (mods), 0, 0, 0, 0, 0, &c, &c, now, from, now, 1, at != from };
}
static void wheel (juce::Component& c, juce::Point<float> at, int n) { juce::MouseWheelDetails w {}; w.deltaY = 0.234375f * (float) n; c.mouseWheelMove (event (c, at, at, 0), w); }
int main (int argc, char** argv)
{
    if (argc < 2) return 2;
    juce::ScopedJuceInitialiser_GUI init;
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    const bool mouse = argc > 3 && juce::String (argv[2]) == "mouse";
    VG8Processor p;
    p.prepareToPlay (48000, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    if (argc > 2 && ! mouse && atof (argv[2]) > 0) ed->setSize ((int) (VG8Editor::kW * atof (argv[2])), (int) (VG8Editor::kH * atof (argv[2])));
    juce::AudioBuffer<float> b (6, 512);
    juce::MidiBuffer m;
    int t = 0, sysex = 0, other = 0;
    const auto play = [&] (double sec)
    {
        for (int n = 0; n < sec * 48000 / 512; ++n)
        {
            for (int i = 0; i < 512; ++i, ++t) for (int c = 0; c < 2; ++c) b.setSample (c, i, 0.4f * (float) (std::sin (t * 0.0259) * std::exp (-(t % 24000) / 12000.0)));
            p.processBlock (b, m);
            for (const auto x : m) { const auto msg = x.getMessage(); ++(msg.isSysEx() ? sysex : other); }
            m.clear();
            if (n % 8 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (2);
        }
    };
    const auto shot = [&] (const juce::String& f)
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.f);
        juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (f));
        out.deleteFile();
        juce::FileOutputStream o (out);
        juce::PNGImageFormat().writeImageToStream (img, o);
    };
    for (int i = 0; i < 300 && p.status() == VG8Processor::Status::starting; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
    play (1);
    const juce::String base (juce::String (argv[1]).upToLastOccurrenceOf (".", false, false));
    if (mouse)
    {
        using namespace vg8ui;
        const auto wait = [&] (double sec) { const int until = t + (int) (sec * 48000);     // on a busy computer the unit falls behind the clock
            const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) (sec * 1000); while (juce::Time::getMillisecondCounter() < end || t < until) { play (0.02); juce::MessageManager::getInstance()->runDispatchLoopUntil (18); } };
        const auto title = [&] { return juce::String (p.engine.panel().title.data()).trim(); };
        if (atoi (argv[3])) { p.setUnit (vg8::Model::ex); for (int i = 0; i < 400 && (p.status() != VG8Processor::Status::running || p.engine.model() != p.unit()); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (10); }
        const bool ex = p.unit() == vg8::Model::ex;
        check (p.status() == VG8Processor::Status::running && p.engine.model() == p.unit() && p.engine.patchCount() == (ex ? 224 : 128), VG8Processor::unitName (p.unit()) + " runs, " + juce::String (p.engine.patchCount()) + " patches");
        wait (2.3);
        auto* number = find<Number> (ed.get()); auto* screen = find<Screen> (ed.get()); auto* list = find<Browser> (ed.get()); auto* search = find<juce::TextEditor> (ed.get());
        check (number && screen && list && search && screen->isVisible() && list->isVisible(), "the mouse view shows");
        shot (base + ".png");
        g_fail += checkLinks (*ed);
        const auto at = [&] (float x, float y) { return juce::Point<float> (x * 4 + 2, y * 4 + 2); };
        const auto click = [&] (juce::Point<float> q, int mods = juce::ModifierKeys::leftButtonModifier) { const auto e = event (*screen, q, q, mods); screen->mouseDown (e); wait (0.1); screen->mouseUp (e); wait (0.5); };
        wheel (*number, { 50, 50 }, 1); wheel (*number, { 50, 50 }, 1); wheel (*number, { 50, 50 }, 1);
        wait (1.2);
        check (p.engine.listedPatch() == 3, "three notches on the number: patch " + VG8Processor::patchNumber (p.engine.listedPatch()));
        number->mouseDown (event (*number, { 50, 60 }, { 50, 60 })); number->mouseDrag (event (*number, { 50, 90 }, { 50, 60 })); number->mouseUp (event (*number, { 50, 90 }, { 50, 60 }));
        wait (1.2);
        check (p.engine.listedPatch() == 1, "dragged down by two: patch " + VG8Processor::patchNumber (p.engine.listedPatch()));
        wheel (*screen, at (80, 30), -1); wheel (*screen, at (80, 30), -1);
        wait (1.2);
        check (p.engine.listedPatch() == p.engine.patchCount() - 1, "wheel on the name, past the first one: patch " + VG8Processor::patchNumber (p.engine.listedPatch()));
        search->setText ("cello", true); wait (0.3);
        const int found = list->found();
        shot (base + "-search.png");
        search->onReturnKey(); wait (1.2);
        check (found > 0 && found < 20 && p.engine.listedPatch() == 7, juce::String (found) + " found for \"cello\", Return takes " + VG8Processor::patchNumber (p.engine.listedPatch()));
        search->setText ("no such thing", true); wait (0.1);
        check (list->found() == 0, "nothing found for nonsense");
        search->onEscapeKey(); wait (0.1);
        check (list->found() == 32, "Escape shows the group again");
        list->mouseDown (event (*list, { 140, 70 }, { 140, 70 })); wait (1.2);
        check (p.engine.listedPatch() == 9, "click on the second tile of the second row: patch " + VG8Processor::patchNumber (p.engine.listedPatch()));
        // Into the effects and on to a knob
        p.engine.setButton (vg8::kEffect, true); p.engine.setButton (vg8::kEffect, false); wait (0.6);
        shot (base + "-effect.png");
        click (at (22, 28));
        check (title().startsWith ("MODULATION") || title().startsWith ("MOD"), "click on the icon opens \"" + title() + "\"");
        if (p.engine.panel().fields == 1) { click (at (138, 18)); check (p.engine.panel().fields > 1, "click on a knob while the cursor is on TYPE"); }
        int knob = -1; auto q = p.engine.panel();
        for (int i = 0; i < q.fields; ++i) if (q.field[(size_t) i].knob && q.field[(size_t) i].inPatch && i != q.index && q.field[(size_t) i].now < 80) knob = i;
        if (knob >= 0)
        {
            const auto f = q.field[(size_t) knob]; const auto a = at (f.x - 10.f, f.y + 6.f);
            screen->mouseMove (event (*screen, a, a, 0)); screen->mouseDown (event (*screen, a, a));
            for (int i = 1; i <= 15; ++i) { screen->mouseDrag (event (*screen, a.translated (0, (float) -i * 3), a)); wait (0.02); }
            wait (0.7); shot (base + "-knob.png");
            q = p.engine.panel();
            check (q.index == knob && q.field[(size_t) knob].now == f.now + 15, "drag by 45 dots: knob " + juce::String (knob) + " from " + juce::String (f.now) + " to " + juce::String (q.field[(size_t) knob].now) + (q.edited ? ", edited" : ", NOT edited"));
            screen->mouseUp (event (*screen, a, a));
            wheel (*screen, a, 1); wheel (*screen, a, 1); wait (0.8);
            check (p.engine.panel().field[(size_t) knob].now == f.now + 17, "wheel on it: " + juce::String (p.engine.panel().field[(size_t) knob].now));
            screen->mouseDown (event (*screen, a, a)); screen->mouseUp (event (*screen, a, a)); screen->mouseDown (event (*screen, a, a)); screen->mouseDoubleClick (event (*screen, a, a)); wait (0.3); screen->mouseUp (event (*screen, a, a)); wait (0.6);
            check (p.engine.panel().field[(size_t) knob].now == f.now && ! p.engine.panel().edited, "double click: " + juce::String (p.engine.panel().field[(size_t) knob].now));
        }
        else check (false, "no knob on the page");
        list->mouseDown (event (*list, { 10, 10 }, { 10, 10 })); wait (1.6);
        check (p.engine.listedPatch() == 0 && title().startsWith ("Play"), "a tile leaves the edit screen: patch " + VG8Processor::patchNumber (p.engine.listedPatch()) + ", " + title());
        p.engine.setButton (vg8::kInst, true); p.engine.setButton (vg8::kInst, false); wait (0.5);
        const auto was = title();
        click (at (80, 30), juce::ModifierKeys::rightButtonModifier);
        check (was != title() && title().startsWith ("Play"), "right-click: from " + was + " to " + title());
        // Both units in one set
        p.choosePatch (5); wait (1.2);
        p.setUnit (ex ? vg8::Model::vg8 : vg8::Model::ex);
        for (int i = 0; i < 400 && p.status() != VG8Processor::Status::running; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        wait (1.2); p.choosePatch (100); wait (1.5);
        check (p.engine.model() != (ex ? vg8::Model::ex : vg8::Model::vg8) && p.engine.listedPatch() == 100, "the other unit on patch " + VG8Processor::patchNumber (p.engine.listedPatch()));
        juce::MemoryBlock st; p.getStateInformation (st);
        VG8Processor p2; p2.prepareToPlay (48000, 512);
        p2.setStateInformation (st.getData(), (int) st.getSize());
        for (int i = 0; i < 400 && p2.status() != VG8Processor::Status::running; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        check (p2.unit() == p.unit() && p2.engine.listedPatch() == 100, "saved and loaded: " + VG8Processor::unitName (p2.unit()) + ", patch " + VG8Processor::patchNumber (p2.engine.listedPatch()) + ", " + juce::String (st.getSize()) + " bytes");
        p2.setUnit (ex ? vg8::Model::ex : vg8::Model::vg8);
        for (int i = 0; i < 400 && p2.status() != VG8Processor::Status::running; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        check (p2.engine.listedPatch() == 5, "and the first unit still has its patch: " + VG8Processor::patchNumber (p2.engine.listedPatch()));
        printf ("%d failed\n", g_fail);
        return g_fail;
    }
    shot (base + ".png");
    if (argc > 2 && juce::String (argv[2]) == "views")      // the pedals of the mouse view and the classic view of both units
    {
        std::function<vg8ui::Segments* (juce::Component&)> area = [&] (juce::Component& c) -> vg8ui::Segments*
        {
            if (auto* q = dynamic_cast<vg8ui::Segments*> (&c)) if (q->getPosition() == juce::Point<int> (84, 368)) return q;
            for (auto* k : c.getChildren()) if (auto* q = area (*k)) return q;
            return nullptr;
        };
        if (auto* c = area (*ed))
        {
            const auto q = juce::Point<float> (c->getWidth() * 0.75f, 12.f);
            const auto now = juce::Time::getCurrentTime();
            c->mouseDown (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), q, juce::ModifierKeys::leftButtonModifier, 0.f, 0.f, 0.f, 0.f, 0.f, c, c, now, q, now, 1, false));
            printf ("%s  a click on PEDALS shows them\n", c->value() == 1 ? "PASS" : "FAIL");
        }
        else printf ("FAIL  no PEDALS switch\n");
        {   // the words with a lamp above the input controls
            std::function<juce::Component* (juce::Component&, juce::Point<int>)> at = [&] (juce::Component& c, juce::Point<int> q) -> juce::Component*
            {
                if (c.getPosition() == q && c.getHeight() == 20) return &c;
                for (auto* k : c.getChildren()) if (auto* r = at (*k, q)) return r;
                return nullptr;
            };
            const std::pair<int, const char*> words[] = { { 136, "chords" }, { 276, "pitch" }, { 384, "dirt" } };
            for (auto& w : words)
            {
                auto* c = at (*ed, { w.first, 662 });
                const auto now = juce::Time::getCurrentTime();
                const auto e = [&] { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), juce::Point<float> (10, 10), juce::ModifierKeys::leftButtonModifier, 0.f, 0.f, 0.f, 0.f, 0.f, c, c, now, juce::Point<float> (10, 10), now, 1, false); };
                if (c) { c->mouseDown (e()); c->mouseUp (e()); }
                printf ("%s  a click switches %s on\n", c && c->isVisible() && p.apvts.getRawParameterValue (w.second)->load() > 0.5f ? "PASS" : "FAIL", w.second);
            }
        }
        play (0.5); shot (base + "-pedals.png"); checkLinks (*ed);
        ed.reset(); p.apvts.state.setProperty ("view", "classic", nullptr); ed.reset (p.createEditor()); play (0.5); shot (base + "-classic.png"); checkLinks (*ed, true);
        p.setUnit (vg8::Model::ex); play (2);
        for (int i = 0; i < 400 && p.status() != VG8Processor::Status::running; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        play (2); shot (base + "-classic-ex.png");
        return 0;
    }
    auto* key = ed->getChildComponent (0)->findChildWithID ("key" + juce::String (vg8::kEffect));
    printf ("effect key %s, patch %d, solo string %d\n", key ? "found" : "MISSING", p.engine.patch(), p.engine.soloString());
    p.engine.setButton (vg8::kEffect, true); p.engine.setButton (vg8::kEffect, false);
    play (1);
    shot (base + "-effect.png");
    const auto press = [&] (int k) { p.engine.setButton (k, true); p.engine.setButton (k, false); play (0.3); };
    if (argc < 4) return 0;    // a third argument: the slow checks too
    press (vg8::kPlay);
    for (int k : { vg8::kSystem, vg8::kF3, vg8::kF1, vg8::kF1 }) press (k);     // bulk dump
    play (32);
    printf ("%s  bulk dump leaves the plugin: %d SysEx messages, %d others\n", sysex == 64 ? "PASS" : "FAIL", sysex, other);
    shot (base + "-dump.png");
    p.restart (1u << vg8::kF1 | 1u << vg8::kF3 | 1u << vg8::kF5);
    for (int i = 0; i < 300 && p.status() != VG8Processor::Status::running; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
    play (0.3);
    shot (base + "-init.png");
    return 0;
}
