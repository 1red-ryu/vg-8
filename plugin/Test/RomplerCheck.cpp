// RomplerCheck <instrument.vst3> <out folder> [quick] : VG-8 Rompler with a real instrument in it. Run it with hidden.py: it opens the instrument's window.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "RomplerPicker.h"
using namespace juce;
static int g_fail = 0;
static void check (bool ok, const String& t) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", t.toRawUTF8()); g_fail += ! ok; }
static void pump (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static double db (double p) { return 10 * std::log10 (p + 1e-20); }
struct Ev { double t; MidiMessage m; };
struct Take { double level = -200, load = 0, worst = 0; bool bad = false; std::vector<float> l; };
static Take play (VG8Processor& p, double sec, std::vector<Ev> ev = {}, bool paced = true)
{
    Take o; const int n = 512; const double rate = p.getSampleRate();
    AudioBuffer<float> b (2, n); double sum = 0, time = 0; int64 k = 0;
    for (int at = 0; at < sec * rate; at += n, ++k)
    {
        b.clear(); MidiBuffer m;
        for (auto& e : ev) if (const int a = (int) (e.t * rate) - at; a >= 0 && a < n) m.addEvent (e.m, a);
        const auto t = Time::getHighResolutionTicks();
        p.processBlock (b, m);
        const double x = Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t) / (n / rate); time += x; o.worst = std::max (o.worst, x);
        for (int i = 0; i < n; ++i) { const float v = b.getSample (0, i); o.l.push_back (v); sum += v * v; o.bad |= ! std::isfinite (v) || std::abs (v) > 4; }
        if (paced && k % 4 == 0) pump (1);
    }
    o.level = db (sum / (double) o.l.size()); o.load = time / (double) k;
    return o;
}
static std::vector<Ev> chord (double t, double d, std::vector<int> n) { std::vector<Ev> e; for (int x : n) { e.push_back ({ t, MidiMessage::noteOn (1, x, (uint8) 100) }); e.push_back ({ t + d, MidiMessage::noteOff (1, x) }); } return e; }
static void shot (Component& c, const File& f) { pump (60); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, 1.f), o); }

int main (int argc, char** argv)
{
    if (argc < 3) return 2;
    ScopedJuceInitialiser_GUI init; std::setvbuf (stdout, nullptr, _IONBF, 0);
    const File out (argv[2]); out.createDirectory();
    auto p = std::make_unique<VG8Processor>();
    p->setRateAndBufferSizeDetails (48000, 512); p->prepareToPlay (48000, 512);
    for (int i = 0; i < 500 && p->status() != VG8Processor::Status::running; ++i) pump (10);
    check (p->status() == VG8Processor::Status::running && p->getTotalNumInputChannels() == 0, "runs, no audio input");
    check (RomplerHost::instruments().size() > 20, String (RomplerHost::instruments().size()) + " instruments listed");
    check (play (*p, 0.3).level < -60, "silent without an instrument");
    std::unique_ptr<AudioProcessorEditor> ed (p->createEditor());
    pump (300); shot (*ed, out.getChildFile ("empty.png"));
    std::function<RomplerPicker* (Component&)> find = [&] (Component& c) -> RomplerPicker* { if (auto* x = dynamic_cast<RomplerPicker*> (&c)) return x; for (auto* k : c.getChildren()) if (auto* x = find (*k)) return x; return nullptr; };
    if (auto* pick = find (*ed)) { pick->open(); const int all = pick->found(); pick->search ("korg"); pump (50); check (pick->found() > 0 && pick->found() < all, String (pick->found()) + " of " + String (all) + " match \"korg\""); shot (*ed, out.getChildFile ("picker.png")); pick->setVisible (false); }

    if (argc > 3 && String (argv[3]) == "raw")      // the instrument alone, to see whose fault something is
    {
        VST3PluginFormat f; OwnedArray<PluginDescription> d; f.findAllTypesForFile (d, File (argv[1]).getFullPathName()); String e;
        const int how = argc > 4 ? atoi (argv[4]) : 0, count = argc > 5 ? atoi (argv[5]) : 1;
        std::vector<std::unique_ptr<AudioPluginInstance>> v;
        for (int i = 0; i < count; ++i)
        {
            auto x = f.createInstanceFromDescription (*d[0], 48000, 512, e);
            if (i == 0) for (int k = 0; k < 2; ++k) for (int b = 0; b < x->getBusCount (k == 0); ++b) std::printf ("%s bus %s %d channels %s\n", k ? "out" : "in", x->getBus (k == 0, b)->getName().toRawUTF8(), x->getBus (k == 0, b)->getNumberOfChannels(), x->getBus (k == 0, b)->isEnabled() ? "on" : "off");
            if (how & 1) for (int b = 1; b < x->getBusCount (false); ++b) x->getBus (false, b)->enable (false);
            if (how & 2) for (int b = 0; b < x->getBusCount (true); ++b) x->getBus (true, b)->enable (false);
            x->prepareToPlay (48000, 512); v.push_back (std::move (x));
        }
        if (how & 4) for (size_t i = 1; i < v.size(); ++i) { MemoryBlock b; v[0]->getStateInformation (b); v[i]->setStateInformation (b.getData(), (int) b.getSize()); }
        pump (500);
        for (int i = 0; i < 100; ++i) for (auto& x : v) { AudioBuffer<float> b (jmax (1, x->getTotalNumInputChannels(), x->getTotalNumOutputChannels()), 512); b.clear(); MidiBuffer m; if (i == 5) m.addEvent (MidiMessage::noteOn (1, 60, 1.f), 0); x->processBlock (b, m); if (i == 60) std::printf ("level %.3f\n", b.getRMSLevel (0, 0, 512)); }
        std::printf ("raw fine\n"); std::fflush (stdout); _exit (0);
    }
    const auto t0 = Time::getMillisecondCounter();
    const auto err = p->rompler.load (File (argv[1]));
    check (err.isEmpty(), "load " + File (argv[1]).getFileNameWithoutExtension() + ": " + (err.isEmpty() ? p->rompler.name() : err));
    if (err.isNotEmpty()) return 1;
    for (int i = 0; i < 3000 && p->rompler.busy(); ++i) pump (10);
    std::printf ("      six copies after %.1f s\n", (Time::getMillisecondCounter() - t0) / 1000.);
    check (p->rompler.copies() == 6, String (p->rompler.copies()) + " copies " + p->rompler.problem());
    play (*p, 2);     // samples load in the background
    pump (1500);
    const auto c1 = play (*p, 3, chord (0.1, 2.5, { 45, 52, 55, 59, 64 }));
    check (! c1.bad && c1.level > -60, "a chord sounds: " + String (c1.level, 1) + " dB, load " + String (c1.load * 100, 0) + " %, worst block " + String (c1.worst * 100, 0) + " %");
    float lv[6]; play (*p, 0.6, chord (0.05, 2, { 45, 52, 55, 59, 64 })); String s; int on = 0;
    for (int i = 0; i < 6; ++i) { lv[i] = Decibels::gainToDecibels (p->engine.level (i)); on += lv[i] > -60; s << String (lv[i], 0) << " "; }
    check (on == 5 && (lv[5] < -60 || lv[0] < -60), "five notes on five strings: " + s + "dB, octave " + String (p->splitter.octave()));
    play (*p, 0.1, { { 0, MidiMessage::allNotesOff (1) } }); play (*p, 4);
    pump (300); shot (*ed, out.getChildFile ("loaded.png"));

    // one copy is worked on, the others follow
    auto& a = *p->rompler.copy (0);
    const auto state = [] (AudioProcessor& q) { MemoryBlock b; q.getStateInformation (b); return b; };
    AudioProcessorParameter* moved = nullptr;
    for (auto* q : a.getParameters()) if (q->isAutomatable() && ! q->isDiscrete() && ! q->getName (40).startsWithIgnoreCase ("MIDI CC")) { moved = q; break; }
    if (moved)
    {
        const float to = moved->getValue() > 0.5f ? 0.2f : 0.8f;
        moved->beginChangeGesture(); moved->setValueNotifyingHost (to); moved->endChangeGesture();
        play (*p, 0.3); pump (900);
        bool same = true; for (int i = 1; i < 6; ++i) same &= std::abs (p->rompler.copy (i)->getParameters()[moved->getParameterIndex()]->getValue() - moved->getValue()) < 0.02f;
        check (same, "\"" + moved->getName (40) + "\" moved on the first copy moves on all six");
    }
    const auto c3 = play (*p, 3, chord (0.1, 2.5, { 45, 52, 55, 59, 64 })); play (*p, 6);
    const auto idle = play (*p, 1); std::printf ("      load playing %.0f %%, at rest %.0f %%\n", c3.load * 100, idle.load * 100);
    MemoryBlock st; p->getStateInformation (st);
    if (argc < 4)
    {
        // its window
        p->rompler.openWindow (nullptr); pump (800);
        check (p->rompler.windowOpen(), "its window opens"); play (*p, 0.5); p->rompler.closeWindow(); pump (300);
        check (! p->rompler.windowOpen() && ! play (*p, 0.5).bad, "and closes");
    }
    const auto want = state (a);
    ed.reset(); p.reset();
    // the project comes back in a render that starts at once
    auto q = std::make_unique<VG8Processor>();
    q->setNonRealtime (true); q->setRateAndBufferSizeDetails (48000, 512); q->prepareToPlay (48000, 512);
    q->setStateInformation (st.getData(), (int) st.getSize());
    check (q->rompler.copies() == 6, "a saved project comes back with " + String (q->rompler.copies()) + " copies of " + q->rompler.name() + ", " + String (st.getSize() / 1024) + " KB");
    if (state (*q->rompler.copy (0)) == want) std::printf ("      state identical\n"); else std::printf ("      state differs in some bytes (%d / %d)\n", (int) state (*q->rompler.copy (0)).getSize(), (int) want.getSize());
    pump (1500);
    const auto c2 = play (*q, 3, chord (0.1, 2.5, { 45, 52, 55, 59, 64 }), false);
    check (! c2.bad && std::abs (c2.level - c3.level) < 5, "and sounds the same: " + String (c2.level, 1) + ", before " + String (c3.level, 1) + " dB");
    // no hanging notes after a flood, the pedal and a change of sound in the middle
    Random r (3); std::vector<Ev> e;
    for (int i = 0; i < 120; ++i) { const int k = 36 + r.nextInt (50); const double t = r.nextDouble() * 3; e.push_back ({ t, MidiMessage::noteOn (1, k, (uint8) 90) }); e.push_back ({ t + 0.05 + r.nextDouble(), MidiMessage::noteOff (1, k) }); }
    e.push_back ({ 1, MidiMessage::controllerEvent (1, 64, 127) }); e.push_back ({ 2.5, MidiMessage::controllerEvent (1, 64, 0) });
    std::stable_sort (e.begin(), e.end(), [] (auto& x, auto& y) { return x.t < y.t; });
    q->setNonRealtime (false);
    const auto f = play (*q, 5, e); check (! f.bad, "120 random notes and the pedal, load " + String (f.load * 100, 0) + " %");
    double tail = 0; for (int i = 0; i < 12 && (tail = play (*q, 1, {}, false).level) > -65; ++i) {}
    check (tail < -60, "nothing hangs: " + String (tail, 1) + " dB");
    q->setStateInformation (st.getData(), (int) st.getSize()); q->setStateInformation (st.getData(), (int) st.getSize());
    const bool six = q->rompler.copies() == 6;
    check (six && q->rompler.load (File ("C:\\nothing\\There.vst3")).isNotEmpty() && ! q->rompler.loaded(), "loads again twice, and says so when a file is missing");
    q.reset();
    std::printf ("%d failed\n", g_fail);
    std::fflush (stdout); _exit (g_fail);
}
