// Check <plugin.vst3> <part> <guitar.wav> : loads a built module plugin the way a DAW does. Parts: basics, sound, state, fuzz, gui, load
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdio>
using namespace juce;
static int g_fail = 0;
static String g_name;
static void check (bool ok, const String& s) { std::printf ("%s  %s: %s\n", ok ? "PASS" : "FAIL", g_name.toRawUTF8(), s.toRawUTF8()); g_fail += ! ok; }
using Buf = AudioBuffer<float>;
struct Host
{
    AudioPluginFormatManager fm;
    OwnedArray<PluginDescription> found;
    explicit Host (const String& f) { fm.addFormat (std::make_unique<VST3PluginFormat>()); KnownPluginList l; l.scanAndAddFile (f, true, found, *fm.getFormat (0)); }
    std::unique_ptr<AudioPluginInstance> make (double rate, int block, bool offline = true)
    {
        String err;
        auto p = fm.createPluginInstance (*found[0], rate, block, err);
        if (! p) { check (false, "create: " + err); std::exit (1); }
        p->setNonRealtime (offline);
        p->prepareToPlay (rate, block);
        return p;
    }
};
static AudioProcessorParameter* par (AudioProcessor& p, const String& n) { for (auto* q : p.getParameters()) if (q->getName (64) == n) return q; return nullptr; }
static void set (AudioProcessor& p, const String& n, const String& v) { if (auto* q = par (p, n)) q->setValueNotifyingHost (q->getValueForText (v)); else check (false, "no parameter " + n); }
static void pump (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static Buf play (AudioPluginInstance& p, const Buf& in, int block, std::function<void (int)> each = {}, Random* r = nullptr)
{
    Buf out (2, in.getNumSamples()); MidiBuffer m;
    const int chans = jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    for (int at = 0; at < in.getNumSamples();)
    {
        const int n = jmin (r ? 1 + r->nextInt (block) : block, in.getNumSamples() - at);
        if (each) each (at);
        Buf b (chans, n); b.clear();
        for (int c = 0; c < jmin (2, chans); ++c) b.copyFrom (c, 0, in, c, at, n);
        p.processBlock (b, m);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, at, b, jmin (c, chans - 1), 0, n);
        at += n;
    }
    return out;
}
static bool finite (const Buf& b) { for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false; return true; }
static double db (const Buf& b, int from = 0) { return Decibels::gainToDecibels ((double) b.getRMSLevel (0, from, b.getNumSamples() - from), -200.0); }

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    if (argc < 4) return 2;
    ScopedJuceInitialiser_GUI init;
    const File file = File::getCurrentWorkingDirectory().getChildFile (String (argv[1]));
    g_name = file.getFileNameWithoutExtension();
    Host h (file.getFullPathName());
    if (h.found.isEmpty()) { check (false, "the plugin does not load"); return 1; }
    const String part = argv[2];
    AudioFormatManager f; f.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (f.createReaderFor (File (String (argv[3]))));
    if (! r) { check (false, "no guitar"); return 1; }
    Buf guitar (2, (int) r->sampleRate * 3);
    r->read (&guitar, 0, guitar.getNumSamples(), 0, true, true);
    const double rate = r->sampleRate;

    if (part == "basics")
    {
        for (double q : { 44100., 96000. })
        {
            auto p = h.make (q, 256);
            check (p->getName() == g_name, "name, " + String (p->getParameters().size()) + " parameters, latency " + String (p->getLatencySamples()) + " at " + String (q, 0));
            Buf in (2, (int) q); Random x (2);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) in.setSample (c, i, x.nextFloat() - 0.5f);
            set (*p, "Bypass", "On"); p->prepareToPlay (q, 256);
            const auto o = play (*p, in, 256); const int lat = p->getLatencySamples(); float d = 0;
            for (int c = 0; c < 2; ++c) for (int i = lat + (int) (q / 50); i < o.getNumSamples(); ++i) d = jmax (d, std::abs (o.getSample (c, i) - in.getSample (c, i - lat)));
            check (d == 0, "bypass gives the input back, late as reported");
        }
        for (int in : { 1, 2 }) for (int out : { 1, 2 })
        {
            auto p = h.make (rate, 256); auto l = p->getBusesLayout();
            l.inputBuses.getReference (0) = AudioChannelSet::canonicalChannelSet (in); l.outputBuses.getReference (0) = AudioChannelSet::canonicalChannelSet (out);
            for (int b = 1; b < l.inputBuses.size(); ++b) l.inputBuses.getReference (b) = AudioChannelSet::disabled();
            p->releaseResources(); const bool ok = p->setBusesLayout (l); p->prepareToPlay (rate, 256);
            const auto o = play (*p, guitar, 256);
            check (ok && finite (o) && db (o) > -45, String (in) + " in, " + String (out) + " out: " + String (db (o), 1) + " dB");
        }
    }
    if (part == "sound")     // every entry of every list on both units plays, and nothing gets out of hand
    {
        auto p = h.make (rate, 512);
        const bool one = ! g_name.contains ("Body");
        for (int u = one ? 0 : 1; u < 2; ++u)
        {
            set (*p, "Unit", u ? "VG-8EX" : "VG-8");
            pump (100); play (*p, guitar, 512);
            int n = 0; String quiet; float peak = 0;
            for (auto* q : p->getParameters())
            {
                const auto name = q->getName (64);
                const int steps = q->getNumSteps();
                if (name == "Unit" || name == "Bypass" || name == "Input" || steps > 20 || steps < 3) continue;
                const float was = q->getValue();
                for (int i = 0; i < steps; ++i)
                {
                    q->setValueNotifyingHost ((float) i / (float) (steps - 1));
                    Buf in (2, (int) rate); for (int c = 0; c < 2; ++c) in.copyFrom (c, 0, guitar, c, 0, in.getNumSamples());
                    const auto o = play (*p, in, 512);
                    ++n; peak = jmax (peak, o.getMagnitude (0, o.getNumSamples()));
                    if (! finite (o) || db (o) < -50) quiet << name << " " << q->getCurrentValueAsText() << " (" << String (db (o), 1) << ") ";
                }
                q->setValueNotifyingHost (was);
            }
            check (quiet.isEmpty() && peak < 4.f, String (u ? "VG-8EX" : "VG-8") + ": " + String (n) + " choices play, peak " + String (peak, 2) + (quiet.isEmpty() ? "" : ", too quiet: " + quiet));
        }
    }
    if (part == "state")
    {
        auto a = h.make (rate, 512), b = h.make (rate, 512); Random x (9);
        for (auto* q : a->getParameters()) if (q->getName (64) != "Bypass") q->setValueNotifyingHost (x.nextFloat());
        pump (50);
        MemoryBlock m; a->getStateInformation (m); b->setStateInformation (m.getData(), (int) m.getSize());
        int bad = 0;
        for (int i = 0; i < a->getParameters().size(); ++i) bad += a->getParameters()[i]->getCurrentValueAsText() != b->getParameters()[i]->getCurrentValueAsText();
        const auto p = play (*a, guitar, 512), q = play (*b, guitar, 512);
        check (bad == 0, "a saved project comes back");
        check (std::abs (db (p) - db (q)) < 3 || (db (p) < -60 && db (q) < -60), "and sounds the same (" + String (db (p), 1) + " and " + String (db (q), 1) + " dB)");
        b->setStateInformation ("rubbish", 7);
        // Real time: the first sound after opening, without waiting for it
        auto c = h.make (rate, 512, false);
        int first = -1; Buf blk (jmax (c->getTotalNumInputChannels(), 2), 512); MidiBuffer mm; const auto t0 = Time::getMillisecondCounter();
        for (int k = 0; first < 0 && Time::getMillisecondCounter() - t0 < 8000; ++k)
        {
            blk.clear(); for (int ch = 0; ch < 2; ++ch) blk.copyFrom (ch, 0, guitar, ch, (k % 200) * 512, 512);
            c->processBlock (blk, mm);
            if (blk.getMagnitude (0, 512) > 0.003f) first = (int) (Time::getMillisecondCounter() - t0);
            Thread::sleep (8);
        }
        check (first >= 0 && first < 5000, "plays " + String (first) + " ms after it was opened");
    }
    if (part == "fuzz")
    {
        Random x (11); auto p = h.make (44100, 512, false); MidiBuffer m; bool ok = true; float peak = 0;
        const int chans = jmax (2, p->getTotalNumInputChannels());
        for (int k = 0; k < 2500; ++k)
        {
            if (k % 7 == 0) { auto& ps = p->getParameters(); ps[x.nextInt (ps.size())]->setValueNotifyingHost (x.nextFloat()); }
            if (k % 600 == 599) p->prepareToPlay (x.nextBool() ? 48000 : 96000, 512);
            Buf b (chans, 1 + x.nextInt (512));
            for (int c = 0; c < chans; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, k % 400 == 5 ? std::numeric_limits<float>::quiet_NaN() : k % 400 == 9 ? 1e20f : (x.nextFloat() - 0.5f));
            p->processBlock (b, m);
            Buf out (b.getArrayOfWritePointers(), 2, b.getNumSamples());     // the others are inputs only
            ok &= finite (out); peak = jmax (peak, out.getMagnitude (0, b.getNumSamples()));
            if (k % 10 == 0) Thread::sleep (2);
        }
        check (ok, "2500 random blocks with random knobs and broken numbers: always finite, peak " + String (peak, 2));
        for (auto* q : p->getParameters()) q->setValueNotifyingHost (q->getDefaultValue());
        p->setNonRealtime (true); p->prepareToPlay (rate, 512); play (*p, guitar, 512);
        const auto o = play (*p, guitar, 512);
        check (db (o) > -45, "still plays afterwards (" + String (db (o), 1) + " dB)");
    }
    if (part == "gui")
    {
        auto p = h.make (rate, 256, false);
        for (int i = 0; i < 2; ++i)
        {
            std::unique_ptr<AudioProcessorEditor> e (p->createEditorIfNeeded());
            DocumentWindow w ("t", Colours::black, 0); w.setUsingNativeTitleBar (true); w.setContentNonOwned (e.get(), true); w.setVisible (true);
            pump (400);
            check (e->getWidth() == 640 && e->getHeight() >= 300, "window opens at " + String (e->getWidth()) + " x " + String (e->getHeight()));
            w.clearContentComponent(); e.reset();
        }
    }
    if (part == "load")
    {
        auto p = h.make (rate, 256); play (*p, guitar, 256); p->setNonRealtime (false);
        const auto t0 = Time::getHighResolutionTicks(); play (*p, guitar, 256); play (*p, guitar, 256);
        const double pc = Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0) / 6 * 100;
        check (pc < 40, String (pc, 1) + " % of one core");
    }
    return g_fail != 0;
}
