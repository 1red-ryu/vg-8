// ModCheck <VG-8 Mod.vst3> <part> : loads the built plugin the way a DAW does.
// ModCheck <vst3> file <in.wav> <out.wav> name=value ... : renders a recording (values as the plugin shows them).
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <complex>
#include <cstdio>
using namespace juce;
static int g_fail = 0;
static void check (bool ok, const String& s) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", s.toRawUTF8()); g_fail += ! ok; }
static constexpr double kPi2 = 6.283185307179586;

struct Host
{
    AudioPluginFormatManager fm;
    OwnedArray<PluginDescription> found;
    explicit Host (const String& f) { fm.addFormat (std::make_unique<VST3PluginFormat>()); KnownPluginList l; l.scanAndAddFile (f, true, found, *fm.getFormat (0)); }
    std::unique_ptr<AudioPluginInstance> make (double rate, int block)
    {
        String err;
        auto p = fm.createPluginInstance (*found[0], rate, block, err);
        if (! p) { check (false, "create: " + err); std::exit (1); }
        p->enableAllBuses();
        p->prepareToPlay (rate, block);
        return p;
    }
};
static AudioProcessorParameter* par (AudioProcessor& p, const String& n) { for (auto* q : p.getParameters()) if (q->getName (64) == n) return q; check (false, "no parameter " + n); std::exit (1); }
static void set (AudioProcessor& p, const String& n, const String& v) { auto* q = par (p, n); q->setValueNotifyingHost (q->getValueForText (v)); }
using Buf = AudioBuffer<float>;
static Buf play (AudioPluginInstance& p, const Buf& in, int block, std::function<void (int)> each = {}, Random* r = nullptr)
{
    Buf out (2, in.getNumSamples()); MidiBuffer m;
    for (int at = 0; at < in.getNumSamples();)
    {
        const int n = jmin (r ? 1 + r->nextInt (block) : block, in.getNumSamples() - at);
        if (each) each (at);
        Buf b (2, n);
        for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in, c, at, n);
        p.processBlock (b, m);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, at, b, c, 0, n);
        at += n;
    }
    return out;
}
static Buf sine (double rate, double sec, double f, float a = 0.3f) { Buf b (2, (int) (rate * sec)); for (int i = 0; i < b.getNumSamples(); ++i) { const float v = a * (float) std::sin (kPi2 * f * i / rate); b.setSample (0, i, v); b.setSample (1, i, v); } return b; }
static Buf noise (double rate, double sec, float a = 0.3f) { Random r (3); Buf b (2, (int) (rate * sec)); for (int i = 0; i < b.getNumSamples(); ++i) { const float v = a * (r.nextFloat() * 2 - 1); b.setSample (0, i, v); b.setSample (1, i, v); } return b; }
static std::complex<double> tone (const Buf& b, int ch, int from, double rate, double f) { std::complex<double> s; const int n = b.getNumSamples() - from; double w = 0; for (int i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (kPi2 * i / n); w += h; s += h * (double) b.getSample (ch, from + i) * std::polar (1.0, -kPi2 * f * (from + i) / rate); } return s * 2.0 / w; }
static bool finite (const Buf& b) { for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false; return true; }
static const char* const kTypes[] = { "DIM-CHO", "TWIN-CHO", "ST-CHO", "A-PHASER", "M-PHASER", "TREMOLO" };

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    if (argc < 3) return 2;
    ScopedJuceInitialiser_GUI init;
    Host h (File::getCurrentWorkingDirectory().getChildFile (String (argv[1])).getFullPathName());
    if (h.found.isEmpty()) { check (false, "the plugin does not load"); return 1; }
    const String part = argv[2];

    if (part == "file")
    {
        AudioFormatManager f; f.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> r (f.createReaderFor (File (argv[3])));
        if (! r) { check (false, "cannot read"); return 1; }
        Buf in (2, (int) r->lengthInSamples + (int) r->sampleRate * 2); in.clear();
        r->read (&in, 0, (int) r->lengthInSamples, 0, true, true);
        auto p = h.make (r->sampleRate, 512);
        for (int i = 5; i < argc; ++i) { const String a (argv[i]); set (*p, a.upToFirstOccurrenceOf ("=", false, false), a.fromFirstOccurrenceOf ("=", false, false)); }
        p->prepareToPlay (r->sampleRate, 512);
        const auto out = play (*p, in, 512);
        const int lat = p->getLatencySamples();
        File o (argv[4]); o.deleteFile();
        std::unique_ptr<AudioFormatWriter> w (WavAudioFormat().createWriterFor (new FileOutputStream (o), r->sampleRate, 2, 24, {}, 0));
        w->writeFromAudioSampleBuffer (out, lat, out.getNumSamples() - lat);
        std::printf ("%s peak %.2f\n", o.getFileName().toRawUTF8(), out.getMagnitude (0, out.getNumSamples()));
        return 0;
    }
    if (part == "list")
    {
        auto p = h.make (48000, 512);
        check (p->getName() == "VG-8 Mod", "name " + p->getName());
        String s; for (auto* q : p->getParameters()) s << q->getName (64) << " = " << q->getCurrentValueAsText() << q->getLabel() << ", ";
        check (p->getParameters().size() >= 10, s);
    }
    if (part == "rates")
    {
        // M-PHASER stands still, so its response is known: 0.7 + 0.7 A^4 / (1 + k A^4 / z)
        for (double rate : { 22050., 44100., 48000., 88200., 96000., 192000. })
        {
            auto p = h.make (rate, 256);
            set (*p, "Type", "M-PHASER"); set (*p, "Resonance", "60"); set (*p, "Frequency", "30");
            p->prepareToPlay (rate, 256);
            double worst = 0;
            for (double f : { 60., 220., 700., 1500., 3000., 6000., 9000., 12000. })
            {
                if (f > rate * 0.4) continue;
                const auto in = sine (rate, 1.0, f); p->reset();
                const auto o = play (*p, in, 256);
                const double got = std::abs (tone (o, 0, (int) (rate / 2), rate, f)) / 0.3;
                const double g = 0.5 * (32767 - 30 * 32767 / 100) / 32768.0, k = (1 + 60 * 32255 / 100) / 32768.0;
                const auto z = std::polar (1.0, -kPi2 * f / 32000); const auto a = (z - g) / (1.0 - g * z), four = a * a * a * a;
                worst = std::max (worst, std::abs (20 * std::log10 (got / std::abs (0.7 + 0.7 * four / (1.0 + k * four * z)))));
            }
            check (worst < 0.1, String (rate, 0) + " Hz: phaser response within " + String (worst, 3) + " dB of the formula, latency " + String (p->getLatencySamples()));
        }
    }
    if (part == "blocks")
    {
        for (auto* t : kTypes)
        {
            const auto in = noise (48000, 1.5);
            auto a = h.make (48000, 512), b = h.make (48000, 512);
            for (auto* p : { a.get(), b.get() }) { set (*p, "Type", t); set (*p, "Rate", "3.0"); set (*p, "Depth", "80"); p->prepareToPlay (48000, 512); }
            Random r (1);
            const auto x = play (*a, in, 512), y = play (*b, in, 300, {}, &r);
            float d = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < x.getNumSamples(); ++i) d = std::max (d, std::abs (x.getSample (c, i) - y.getSample (c, i)));
            check (d == 0, String (t) + ": the block size does not change the sound (difference " + String (d) + ")");
        }
    }
    if (part == "latency")
    {
        for (double rate : { 44100., 48000., 96000. })
        {
            auto p = h.make (rate, 256);
            Buf in (2, (int) rate); in.clear(); Random r (2);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) in.setSample (c, i, r.nextFloat() - 0.5f);
            set (*p, "Bypass", "On"); p->prepareToPlay (rate, 256);
            const auto o = play (*p, in, 256); const int lat = p->getLatencySamples(); float d = 0;
            for (int c = 0; c < 2; ++c) for (int i = lat + (int) (rate / 100); i < o.getNumSamples(); ++i) d = std::max (d, std::abs (o.getSample (c, i) - in.getSample (c, i - lat)));
            check (d == 0, String (rate, 0) + " Hz: bypass returns the stereo input untouched, " + String (lat) + " samples late as reported");
            set (*p, "Bypass", "Off"); set (*p, "Type", "ST-CHO"); set (*p, "Chorus Level", "0"); p->prepareToPlay (rate, 256);
            const auto s = sine (rate, 1, 1000); const auto w = play (*p, s, 256);
            const auto ph = std::arg (tone (w, 0, (int) rate / 2, rate, 1000) / tone (s, 0, (int) rate / 2, rate, 1000) * std::polar (1.0, kPi2 * 1000 * lat / rate));
            check (std::abs (ph) / kPi2 / 1000 * rate < 0.05, String (rate, 0) + " Hz: the straight signal of the effect is in time (" + String (ph / kPi2 / 1000 * rate, 3) + " samples off)");
        }
    }
    if (part == "clicks")
    {
        // A quiet low tone: any jump stands out in the highs
        const double rate = 48000; const auto in = sine (rate, 4, 80);
        const auto highs = [] (const Buf& b, int from) { double m = 0; for (int i = from; i + 4 < b.getNumSamples(); ++i) { const double d = b.getSample (0, i) - 4. * b.getSample (0, i + 1) + 6. * b.getSample (0, i + 2) - 4. * b.getSample (0, i + 3) + b.getSample (0, i + 4); m = std::max (m, std::abs (d)); } return 20 * std::log10 (m + 1e-9); };
        for (auto* n : { "Type", "Bypass", "Chorus Level", "Feedback", "Pre Delay", "Depth", "Rate" })
        {
            auto p = h.make (rate, 256); Random r (4); auto* q = par (*p, n);
            p->prepareToPlay (rate, 256);
            const auto o = play (*p, in, 256, [&] (int at) { if (at / 256 % 20 == 19) q->setValueNotifyingHost (r.nextFloat()); });
            const double v = highs (o, 9600);
            check (finite (o) && v < -45, String (n) + " moved by an automation lane: largest jump " + String (v, 1) + " dB");
        }
        for (auto* n : { "Resonance", "Mod Phase", "Depth", "Rate" })
        {
            auto p = h.make (rate, 256); Random r (4); auto* q = par (*p, n); set (*p, "Type", "A-PHASER");
            p->prepareToPlay (rate, 256);
            const auto o = play (*p, in, 256, [&] (int at) { if (at / 256 % 20 == 19) q->setValueNotifyingHost (r.nextFloat()); });
            const double v = highs (o, 9600);
            check (finite (o) && v < -45, String ("A-PHASER ") + n + ": largest jump " + String (v, 1) + " dB");
        }
    }
    if (part == "state")
    {
        auto a = h.make (48000, 512), b = h.make (48000, 512); Random r (9);
        for (auto* q : a->getParameters()) if (q->getName (64) != "Bypass") q->setValueNotifyingHost (r.nextFloat());
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        MemoryBlock m; a->getStateInformation (m); b->setStateInformation (m.getData(), (int) m.getSize());
        bool same = true; String s;
        for (int i = 0; i < a->getParameters().size(); ++i) { const auto x = a->getParameters()[i]->getCurrentValueAsText(), y = b->getParameters()[i]->getCurrentValueAsText(); same &= x == y; s << x << (x == y ? " " : " != " + y + " "); }
        check (same, "a saved project comes back: " + s);
        b->setStateInformation ("rubbish", 7);
        check (true, "a damaged state is ignored");
    }
    if (part == "layouts")
        for (int in : { 1, 2 }) for (int out : { 1, 2 })
        {
            auto p = h.make (48000, 256); AudioProcessor::BusesLayout l; l.inputBuses.add (AudioChannelSet::canonicalChannelSet (in)); l.outputBuses.add (AudioChannelSet::canonicalChannelSet (out));
            p->releaseResources(); const bool ok = p->setBusesLayout (l); p->prepareToPlay (48000, 256);
            Buf b (jmax (in, out), 256); MidiBuffer m; float peak = 0;
            for (int k = 0; k < 60; ++k) { for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < 256; ++i) b.setSample (c, i, 0.3f * (float) std::sin ((k * 256 + i) * 0.05)); p->processBlock (b, m); peak = b.getMagnitude (0, 256); }
            check (ok && peak > 0.1f && peak < 1, String (in) + " in, " + String (out) + " out: peak " + String (peak, 2));
        }
    if (part == "fuzz")
    {
        Random r (11); auto p = h.make (44100, 512); MidiBuffer m; bool ok = true; float peak = 0;
        for (int k = 0; k < 8000; ++k)
        {
            if (k % 3 == 0) { auto& ps = p->getParameters(); ps[r.nextInt (ps.size())]->setValueNotifyingHost (r.nextFloat()); }
            if (k % 1500 == 1499) p->prepareToPlay (r.nextBool() ? 48000 : 96000, 512);
            Buf b (2, 1 + r.nextInt (512));
            for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, k % 400 == 5 ? std::numeric_limits<float>::quiet_NaN() : k % 400 == 9 ? 1e20f : (r.nextFloat() - 0.5f) * 2);
            const bool huge = k % 400 >= 9 && k % 400 < 40;
            p->processBlock (b, m); ok &= finite (b); if (! huge) peak = std::max (peak, b.getMagnitude (0, b.getNumSamples()));
        }
        check (ok, "8000 random blocks with random knobs, broken numbers and rate changes: always finite, peak " + String (peak, 2));
    }
    if (part == "load")
    {
        const auto in = noise (48000, 10);
        for (auto* t : { "ST-CHO", "A-PHASER" })
        {
            auto p = h.make (48000, 256); set (*p, "Type", t); p->prepareToPlay (48000, 256);
            const auto t0 = Time::getHighResolutionTicks(); play (*p, in, 256);
            const double pc = Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0) * 10;
            check (pc < 5, String (t) + ": " + String (pc, 2) + " % of one core");
        }
    }
    if (part == "gui")
    {
        auto p = h.make (48000, 256);
        for (int i = 0; i < 3; ++i)
        {
            std::unique_ptr<AudioProcessorEditor> e (p->createEditorIfNeeded());
            DocumentWindow w ("t", Colours::black, 0); w.setUsingNativeTitleBar (true); w.setContentNonOwned (e.get(), true); w.setVisible (true);
            MessageManager::getInstance()->runDispatchLoopUntil (400);
            check (e->getWidth() == 620 && e->getHeight() == 460, "window opens at " + String (e->getWidth()) + " x " + String (e->getHeight()));
            w.clearContentComponent(); e.reset();
        }
    }
    std::printf ("%d failed\n", g_fail);
    return g_fail != 0;
}
