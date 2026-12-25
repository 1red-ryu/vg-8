// HostCheck <VG-8.vst3> <part>|all : loads the built plugin the way a DAW does. Needs the system files in Documents\VG-8\System.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdio>
using namespace juce;
static int g_fail = 0;
static void check (bool ok, const String& s) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", s.toRawUTF8()); g_fail += ! ok; }
static void pump (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }

struct Host
{
    AudioPluginFormatManager fm;
    OwnedArray<PluginDescription> found;
    explicit Host (const String& f) { fm.addFormat (std::make_unique<VST3PluginFormat>()); KnownPluginList l; l.scanAndAddFile (f, true, found, *fm.getFormat (0)); }
    std::unique_ptr<AudioPluginInstance> make (double rate, int block, bool offline = false)
    {
        String err;
        auto p = fm.createPluginInstance (*found[0], rate, block, err);
        if (! p) { check (false, "create: " + err); std::exit (1); }
        p->enableAllBuses();
        p->setNonRealtime (offline);
        p->prepareToPlay (rate, block);
        return p;
    }
};
static AudioProcessorParameter* param (AudioProcessor& p, const String& n) { for (auto* q : p.getParameters()) if (q->getName (64) == n) return q; check (false, "no parameter " + n); return nullptr; }
static void choice (AudioProcessor& p, const String& n, int i, int count) { param (p, n)->setValueNotifyingHost ((float) i / (float) (count - 1)); }

struct Take { std::vector<float> l, r; double worst = 0, mean = 0; int midiOut = 0; bool bad = false; };
// Six plucked strings, on six channels or mixed
static float str (int s, double t)
{
    static constexpr double f[6] = { 329.63, 246.94, 196, 146.83, 110, 82.41 };
    t -= 0.02 * (5 - s);
    if (t < 0) return 0;
    t = std::fmod (t, 1.5);
    double v = 0;
    for (int k = 1; k <= 24; ++k) v += std::sin (3.14159 * k * 0.13) / k * std::sin (6.283185307 * k * f[s] * t) * std::exp (-t * (1 + 0.0025 * k * f[s]));
    return (float) (v * 0.4 * std::min (1., t / 0.001));
}
static Take play (AudioPluginInstance& p, double rate, int block, double sec, bool hex, MidiBuffer in = {}, bool silent = false, bool paced = false)
{
    Take o;
    const int ch = jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), n = (int) (sec * rate);
    AudioBuffer<float> b (ch, block);
    double total = 0; int64 blocks = 0;
    for (int at = 0; at < n; at += block, ++blocks)
    {
        b.clear();
        if (! silent)
            for (int i = 0; i < block; ++i)
            {
                if (hex) for (int c = 0; c < jmin (6, ch); ++c) b.setSample (c, i, str (c, (at + i) / rate));
                else { float m = 0; for (int s = 0; s < 6; ++s) m += str (s, (at + i) / rate); b.setSample (0, i, m * 0.4f); b.setSample (1, i, m * 0.4f); }
            }
        MidiBuffer m;
        if (at == 0) m = in;
        const auto t = Time::getHighResolutionTicks();
        p.processBlock (b, m);
        const double e = Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t) / (block / rate);
        total += e; o.worst = std::max (o.worst, e);
        for (const auto x : m) { ignoreUnused (x); ++o.midiOut; }
        for (int i = 0; i < block; ++i) { const float l = b.getSample (0, i), r = b.getSample (1, i); o.l.push_back (l); o.r.push_back (r); o.bad |= ! std::isfinite (l) || ! std::isfinite (r) || std::abs (l) > 4; }
        if (paced && blocks % 4 == 0) pump (1);
    }
    o.mean = total / (double) blocks;
    return o;
}
static double db (const std::vector<float>& v, size_t from = 0) { double s = 0; for (size_t i = from; i < v.size(); ++i) s += (double) v[i] * v[i]; return 10 * std::log10 (s / (double) (v.size() - from) + 1e-20); }
static void up (AudioPluginInstance& p) { for (int i = 0; i < 250; ++i) { pump (10); } play (p, p.getSampleRate(), p.getBlockSize(), 0.2, false, {}, true); }

int main (int argc, char** argv)
{
    if (argc < 3) return 2;
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    ScopedJuceInitialiser_GUI init;
    Host h (argv[1]);
    if (h.found.isEmpty()) { check (false, "no plugin in the file"); return 1; }
    const String part (argv[2]);
    const auto is = [&] (const char* s) { return part == s || part == "all"; };

    if (is ("list"))
    {
        auto& d = *h.found[0];
        check (d.name == "VG-8" && ! d.isInstrument, d.name + " by " + d.manufacturerName + ", " + d.category);
        auto p = h.make (48000, 512);
        String names; int n = 0;
        for (auto* q : p->getParameters()) if (! q->getName (64).startsWith ("MIDI CC")) { names << q->getName (64) << " = " << q->getCurrentValueAsText() << "; "; ++n; }
        check (n == 25, String (n) + " parameters: " + names);
        check (p->getBusCount (true) == 3 && p->getTotalNumInputChannels() == 6, String (p->getBusCount (true)) + " input buses, " + String (p->getTotalNumInputChannels()) + " channels");
        check (p->getLatencySamples() > 0, "latency " + String (p->getLatencySamples()));
    }
    if (is ("rates"))
        for (auto [rate, block] : { std::pair (44100., 64), std::pair (48000., 512), std::pair (96000., 1024), std::pair (44100., 1), std::pair (48000., 4096) })
        {
            auto p = h.make (rate, block); up (*p);
            auto t = play (*p, rate, block, block == 1 ? 0.5 : 2, false);
            check (! t.bad && db (t.l) > -45 && t.mean < 0.4, String (rate) + " Hz, block " + String (block) + ": " + String (db (t.l), 1) + " dB, load " + String (t.mean * 100, 0) + " %, worst block " + String (t.worst * 100, 0) + " %");
        }
    if (is ("modes"))
    {
        auto p = h.make (48000, 512); up (*p);
        for (int m = 0; m < 4; ++m)
        {
            choice (*p, "Input", m, 4);
            play (*p, 48000, 512, 0.3, m == 0, {}, true);
            auto t = play (*p, 48000, 512, 1.5, m == 0);
            check (! t.bad && db (t.l) > -45, "input " + param (*p, "Input")->getCurrentValueAsText() + ": " + String (db (t.l), 1) + " dB");
        }
        choice (*p, "Input", 1, 4);
        for (int s = 0; s < 3; ++s) { choice (*p, "GK select", s, 3); play (*p, 48000, 512, 0.2, false); auto t = play (*p, 48000, 512, 1, false); check (! t.bad && db (t.l) > -45, "GK select " + param (*p, "GK select")->getCurrentValueAsText() + ": " + String (db (t.l), 1) + " dB"); }
        choice (*p, "GK select", 2, 3);
        param (*p, "Volume")->setValueNotifyingHost (0); play (*p, 48000, 512, 0.3, false);
        check (db (play (*p, 48000, 512, 0.5, false).l) < -100, "volume 0 is silent");
        param (*p, "Volume")->setValueNotifyingHost (1); play (*p, 48000, 512, 1.5, false, {}, true);
        check (db (play (*p, 48000, 512, 1, false, {}, true).l) < -60, "quiet without input: " + String (db (play (*p, 48000, 512, 0.5, false, {}, true).l), 1) + " dB");
    }
    if (is ("notes"))    // MIDI input mode
    {
        std::vector<float> first;
        for (int k = 0; k < 2; ++k)
        {
            auto p = h.make (48000, 512, true); up (*p);
            const int before = p->getLatencySamples();
            choice (*p, "Input", 3, 4); pump (100);
            const int after = p->getLatencySamples();
            MidiBuffer m; for (int n : { 40, 45, 50, 55, 59, 64 }) m.addEvent (MidiMessage::noteOn (1, n, (uint8) 100), 0);
            auto t = play (*p, 48000, 512, 2, false, m, false, true);
            if (k == 0)
            {
                check (after - before == 9216, "latency goes from " + String (before) + " to " + String (after));
                check (! t.bad && db (t.l) > -45 && t.mean < 0.5, "a chord with its notes: " + String (db (t.l), 1) + " dB, load " + String (t.mean * 100, 0) + " %, worst block " + String (t.worst * 100, 0) + " %");
                float early = 0; for (int i = 0; i < 9000; ++i) early = std::max (early, std::abs (t.l[(size_t) i]));
                check (early < 0.01f, "nothing before the latency is over");
                first = t.l;
                auto u = play (*p, 48000, 512, 2, false); check (! u.bad && db (u.l) > -45, "sound without notes still passes: " + String (db (u.l), 1) + " dB");
                choice (*p, "Input", 1, 4); pump (100); check (p->getLatencySamples() == before, "latency back to " + String (p->getLatencySamples()));
            }
            else check (first == t.l, "two renders are identical");
        }
    }
    if (is ("switches"))    // chords from audio, the second pitch tracker, the dirt of the converters
    {
        std::vector<float> first;
        for (int k = 0; k < 2; ++k)
        {
            auto p = h.make (48000, 512, true); up (*p);
            const int before = p->getLatencySamples();
            const auto flip = [&] (const char* n, bool on) { param (*p, n)->setValueNotifyingHost (on ? 1.f : 0.f); pump (100); };
            if (k == 0)
            {
                bool off = true; for (auto* n : { "Chords from audio", "Roland pitch tracking", "Converter dirt" }) off &= param (*p, n)->getValue() < 0.5f;
                check (off, "all three are off in a new instance");
                play (*p, 48000, 512, 1, false, {}, true);
                const float still = db (play (*p, 48000, 512, 1, false, {}, true).l);
                flip ("Converter dirt", true);
                play (*p, 48000, 512, 0.5, false, {}, true);
                const float hiss = db (play (*p, 48000, 512, 1, false, {}, true).l);
                flip ("Converter dirt", false);
                check (hiss > -115 && hiss < -70 && hiss > still + 10, "hiss with DIRT " + String (hiss, 1) + " dB, without " + String (still, 1) + " dB");
                flip ("Roland pitch tracking", true);
                auto t = play (*p, 48000, 512, 1, false); check (! t.bad && db (t.l) > -45, "Roland pitch tracking: " + String (db (t.l), 1) + " dB");
                flip ("Roland pitch tracking", false);
            }
            flip ("Chords from audio", true);
            const int after = p->getLatencySamples();
            auto t = play (*p, 48000, 512, 3, false, {}, false, true);
            if (k == 0)
            {
                check (after - before > 12000 && after - before < 18000, "latency goes from " + String (before) + " to " + String (after));
                check (! t.bad && db (t.l) > -45 && t.mean < 0.6, "guitar with CHORDS: " + String (db (t.l), 1) + " dB, load " + String (t.mean * 100, 0) + " %, worst block " + String (t.worst * 100, 0) + " %");
                MemoryBlock st; p->getStateInformation (st);
                auto q = h.make (48000, 512); q->setStateInformation (st.getData(), (int) st.getSize()); up (*q); pump (200);
                check (param (*q, "Chords from audio")->getValue() > 0.5f && q->getLatencySamples() == after, "saved and loaded with CHORDS on");
                choice (*p, "Input", 2, 4); pump (100); check (p->getLatencySamples() == before, "SOLO has no use for it: latency " + String (p->getLatencySamples()));
                choice (*p, "Input", 1, 4); flip ("Chords from audio", false); check (p->getLatencySamples() == before, "latency back to " + String (p->getLatencySamples()));
                for (int i = 0; i < 12; ++i) { param (*p, "Chords from audio")->setValueNotifyingHost (float (i & 1)); auto u = play (*p, 48000, 512, 0.15, false); if (u.bad) check (false, "switching while it plays"); }
                check (true, "switched twelve times while it played");
            }
        }
        for (int k = 0; k < 2; ++k)
        {
            auto p = h.make (48000, 512, true); up (*p); param (*p, "Chords from audio")->setValueNotifyingHost (1); pump (100);
            auto t = play (*p, 48000, 512, 2, false, {}, false, true);
            if (k == 0) first = t.l; else check (first == t.l, "two renders are identical");
        }
    }
    if (is ("state"))
    {
        auto p = h.make (48000, 512); up (*p);
        auto* patch = param (*p, "Patch");
        patch->setValueNotifyingHost (75.f / 223);
        play (*p, 48000, 512, 1, false, {}, true, true);
        const auto name = patch->getCurrentValueAsText();
        auto a = play (*p, 48000, 512, 1.5, false, {}, false, true);
        MemoryBlock st; p->getStateInformation (st);
        auto q = h.make (48000, 512);
        q->setStateInformation (st.getData(), (int) st.getSize());
        up (*q);
        play (*q, 48000, 512, 0.5, false, {}, true, true);
        auto b = play (*q, 48000, 512, 1.5, false, {}, false, true);
        check (param (*q, "Patch")->getCurrentValueAsText() == name && name == "PRESET A34", "patch " + name + " comes back as " + param (*q, "Patch")->getCurrentValueAsText() + ", state " + String (st.getSize()) + " bytes");
        check (std::abs (db (a.l) - db (b.l)) < 1.5, "same level: " + String (db (a.l), 1) + " / " + String (db (b.l), 1) + " dB");
        // From the front panel to the host
        param (*q, "Pedal 1")->setValueNotifyingHost (1); play (*q, 48000, 512, 0.1, false, {}, true, true); param (*q, "Pedal 1")->setValueNotifyingHost (0);
        for (int i = 0; i < 25; ++i) { play (*q, 48000, 512, 0.1, false, {}, true, true); pump (100); }
        check (param (*q, "Patch")->getCurrentValueAsText() == "PRESET A31", "pedal 1 moves the Patch parameter to " + param (*q, "Patch")->getCurrentValueAsText());
    }
    if (is ("units"))
    {
        auto p = h.make (48000, 512); up (*p);
        const auto settle = [&] (AudioPluginInstance& q) { for (int i = 0; i < 20; ++i) { pump (60); play (q, 48000, 512, 0.06, false, {}, true, true); } };
        bool bad = false;
        for (int k = 0; k < 5; ++k)
        {
            choice (*p, "Unit", 1 - k % 2, 2);
            for (int i = 0; i < 4; ++i) { bad |= play (*p, 48000, 512, 0.03, false).bad; pump (15); }     // audio runs on while it changes
            settle (*p);
            auto t = play (*p, 48000, 512, 1.5, false);
            check (! t.bad && ! bad && db (t.l) > -45 && t.mean < 0.5, param (*p, "Unit")->getCurrentValueAsText() + ": " + String (db (t.l), 1) + " dB, load " + String (t.mean * 100, 0) + " %");
        }
        param (*p, "Patch")->setValueNotifyingHost (223.f / 223); settle (*p);
        auto t = play (*p, 48000, 512, 1.5, false);
        check (param (*p, "Unit")->getCurrentValueAsText() == "VG-8EX" && param (*p, "Patch")->getCurrentValueAsText() == "PRESET E84" && db (t.l) > -50, "last patch of the VG-8EX: " + param (*p, "Patch")->getCurrentValueAsText() + ", " + String (db (t.l), 1) + " dB");
        MemoryBlock st; p->getStateInformation (st);
        auto q = h.make (48000, 512, true);
        q->setStateInformation (st.getData(), (int) st.getSize());
        auto o = play (*q, 48000, 512, 2, false);   // an export right after loading
        check (! o.bad && db (o.l) > -50 && std::abs (db (o.l) - db (t.l)) < 6, "comes back in an export: " + String (db (o.l), 1) + " dB");
        choice (*q, "Guitar tone match", 0, 2);
        check (! play (*q, 48000, 512, 0.5, false).bad, "tone match off");
    }
    if (is ("offline"))
    {
        std::vector<float> first;
        for (int k = 0; k < 2; ++k)
        {
            auto p = h.make (44100, 512, true);     // straight into the render, nobody waits for the start
            auto t = play (*p, 44100, 512, 3, false);
            if (k == 0) first = t.l;
            check (! t.bad && db (std::vector<float> (t.l.begin(), t.l.begin() + 22050)) > -45, "render sounds from the start: " + String (db (t.l), 1) + " dB, " + String (1 / t.mean, 1) + " x real time");
            if (k == 1) check (first == t.l, "two renders are identical");
        }
    }
    if (is ("many"))
    {
        std::vector<std::unique_ptr<AudioPluginInstance>> v;
        for (int i = 0; i < 6; ++i) v.push_back (h.make (48000, 256));
        for (auto& p : v) up (*p);
        double load = 0; bool ok = true;
        for (auto& p : v) { auto t = play (*p, 48000, 256, 0.7, false); load += t.mean; ok &= ! t.bad && db (t.l) > -45; }
        check (ok, "six at once, " + String (load * 100, 0) + " % of a core together");
        v.clear();
        for (int i = 0; i < 10; ++i) { auto p = h.make (48000, 256); if (i % 2) pump (i * 20); play (*p, 48000, 256, 0.02, false); }
        check (true, "ten opened and closed while starting");
    }
    if (is ("layouts"))
        for (int mainIn : { 1, 2, 6 })
        {
            String err;
            auto p = h.fm.createPluginInstance (*h.found[0], 48000, 512, err);
            AudioProcessor::BusesLayout l;
            l.inputBuses.add (mainIn == 1 ? AudioChannelSet::mono() : mainIn == 2 ? AudioChannelSet::stereo() : AudioChannelSet::create5point1());
            l.inputBuses.add (AudioChannelSet::disabled()); l.inputBuses.add (AudioChannelSet::disabled());
            l.outputBuses.add (AudioChannelSet::stereo());
            const bool ok = p->setBusesLayout (l);
            if (mainIn == 6) choice (*p, "Input", 0, 4);
            p->prepareToPlay (48000, 512); up (*p);
            auto t = play (*p, 48000, 512, 1.5, mainIn == 6);
            check (ok && ! t.bad && db (t.l) > -45, String (mainIn) + " channel track, no side inputs: " + String (db (t.l), 1) + " dB");
        }
    if (is ("fuzz"))
    {
        Random r (1);
        auto p = h.make (48000, 512);
        double worst = 0; bool bad = false;
        for (int round = 0; round < 60; ++round)
        {
            const double rate[] = { 44100, 48000, 88200, 96000 };
            if (round % 6 == 0) { p->releaseResources(); p->prepareToPlay (rate[r.nextInt (4)], 512); }
            for (int k = 0; k < 6; ++k) p->getParameters()[r.nextInt (22)]->setValueNotifyingHost (r.nextFloat());
            auto t = play (*p, p->getSampleRate(), 1 + r.nextInt (512), 0.15, r.nextBool(), {}, false, true);
            bad |= t.bad; worst = std::max (worst, t.worst);
            if (round % 15 == 7) { MemoryBlock b; p->getStateInformation (b); p->setStateInformation (b.getData(), (int) b.getSize()); }
            if (round % 20 == 9) { MemoryBlock b (3000); r.fillBitsRandomly (b.getData(), b.getSize()); p->setStateInformation (b.getData(), (int) b.getSize()); }
        }
        check (! bad, "random controls, rates, block sizes and broken states: no crash, no bad samples, worst block " + String (roundToInt (worst * 100)) + " %");
        for (int i = 0; i < 22; ++i) p->getParameters()[i]->setValueNotifyingHost (p->getParameters()[i]->getDefaultValue());
        pump (2500);    // the last change may have been the unit
        play (*p, p->getSampleRate(), 512, 1.5, false, {}, true, true);
        auto t = play (*p, p->getSampleRate(), 512, 1.5, false);
        check (db (t.l) > -45, "still plays afterwards: " + String (db (t.l), 1) + " dB");
    }
    if (part == "wav" && argc > 3)  // a clip of each input mode through a clean, a driven and a synth patch
        for (int m = 0; m < 3; ++m)
            for (int pt : { 0, 7, 64 + 46 })
            {
                auto p = h.make (48000, 512); up (*p);
                choice (*p, "Input", m, 4);
                param (*p, "Patch")->setValueNotifyingHost ((float) pt / 223);
                play (*p, 48000, 512, 1, false, {}, true, true);
                auto t = play (*p, 48000, 512, 5, m == 0);
                const float* ch[2] = { t.l.data(), t.r.data() };
                File f = File (argv[3]).getChildFile ("mode" + String (m) + "_patch" + String (pt) + ".wav"); f.deleteFile();
                std::unique_ptr<OutputStream> os = f.createOutputStream();
                auto w = WavAudioFormat().createWriterFor (os, AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (2).withBitsPerSample (24));
                w->writeFromFloatArrays (ch, 2, (int) t.l.size());
                float peak = 0; for (float x : t.l) peak = std::max (peak, std::abs (x));
                std::printf ("%s  %.1f dB RMS, peak %.2f\n", f.getFileName().toRawUTF8(), db (t.l), peak);
            }
    if (part == "file" && argc > 5)  // file <in.wav> <out folder> <input mode> <patch number>... : a recording through the plugin
    {
        AudioFormatManager am; am.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> rd (am.createReaderFor (File (argv[3])));
        if (! rd) { check (false, "cannot read the file"); return 1; }
        const int len = (int) rd->lengthInSamples, n = len + (int) (rd->sampleRate * 2);
        AudioBuffer<float> in (2, n); in.clear();
        rd->read (&in, 0, len, 0, true, true);
        if (rd->numChannels == 1) in.copyFrom (1, 0, in, 0, 0, n);
        for (int a = 6; a < argc; ++a)
        {
            auto p = h.make (rd->sampleRate, 512); up (*p);
            choice (*p, "Input", atoi (argv[5]), 4);
            param (*p, "Patch")->setValueNotifyingHost ((float) atoi (argv[a]) / 223);
            play (*p, rd->sampleRate, 512, 1.5, false, {}, true, true);
            AudioBuffer<float> out (2, n), b (p->getTotalNumInputChannels(), 512);
            MidiBuffer m; float peak = 0;
            for (int at = 0; at + 512 <= n; at += 512)
            {
                b.clear();
                for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in, c, at, 512);
                p->processBlock (b, m); m.clear();
                for (int c = 0; c < 2; ++c) { out.copyFrom (c, at, b, c, 0, 512); peak = std::max (peak, b.getMagnitude (c, 0, 512)); }
            }
            const auto name = param (*p, "Patch")->getCurrentValueAsText();
            File f = File (argv[4]).getChildFile ("VG-8 " + name + ".wav"); f.deleteFile();
            std::unique_ptr<OutputStream> os = f.createOutputStream();
            auto w = WavAudioFormat().createWriterFor (os, AudioFormatWriterOptions().withSampleRate (rd->sampleRate).withNumChannels (2).withBitsPerSample (24));
            w->writeFromAudioSampleBuffer (out, 0, n / 512 * 512);
            std::printf ("%s: input peak %.2f, output peak %.2f, %.1f dB RMS\n", name.toRawUTF8(), in.getMagnitude (0, 0, len), peak, Decibels::gainToDecibels (out.getRMSLevel (0, 0, len)));
        }
    }
    if (part == "gui")  // opens windows: run it on a hidden desktop (hidden.py)
    {
        auto p = h.make (48000, 512); up (*p);
        for (int k = 0; k < 5; ++k)
        {
            std::unique_ptr<AudioProcessorEditor> e (p->createEditorIfNeeded());
            if (! e) { check (false, "no editor"); break; }
            e->addToDesktop (ComponentPeer::windowIsTemporary);
            e->setVisible (true);
            pump (300);
            const auto a = e->getBounds();
            e->setSize (900, 582); pump (150);
            check (a.getWidth() >= 600 && e->getWidth() == 900, "window opens at " + a.toString() + ", resizes to " + e->getBounds().toString());
            if (k == 2) play (*p, 48000, 512, 1, false, {}, false, true);
            p->editorBeingDeleted (e.get());
            e.reset();
            pump (50);
        }
        check (db (play (*p, 48000, 512, 1, false).l) > -45, "plays after closing the window");
    }
    if (is ("midi"))
    {
        auto p = h.make (48000, 512); up (*p);
        auto* patch = param (*p, "Patch");
        // SysEx in: a changed first user patch must be taken; tested by name in the engine tests, here only that it passes through
        const uint8 id[] = { 0x7e, 0x7f, 0x06, 0x01 };
        MidiBuffer m; m.addEvent (MidiMessage::createSysExMessage (id, 4), 0);
        auto t = play (*p, 48000, 512, 1, false, m, true, true);
        std::printf ("      MIDI out events after an identity request: %d\n", t.midiOut);
        // Program changes in, as raw MIDI (hosts that can send them), while the Patch parameter follows
        MidiBuffer pc; pc.addEvent (MidiMessage::programChange (1, 9), 0);
        play (*p, 48000, 512, 1, false, pc, true, true);
        for (int i = 0; i < 25; ++i) { play (*p, 48000, 512, 0.1, false, {}, true, true); pump (40); }
        std::printf ("      after program change 10: %s\n", patch->getCurrentValueAsText().toRawUTF8());
        patch->setValueNotifyingHost (20.f / 223);
        for (int i = 0; i < 25; ++i) { play (*p, 48000, 512, 0.1, false, {}, true, true); pump (100); }
        check (patch->getCurrentValueAsText() == "USER A61", "Patch parameter stays where the host put it: " + patch->getCurrentValueAsText());
    }
    std::printf ("%d failed\n", g_fail);
    return g_fail;
}
