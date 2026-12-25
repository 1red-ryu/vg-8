#include "RomplerHost.h"
#if JUCE_WINDOWS
 #include <windows.h>
#endif
using namespace juce;

class RomplerHost::Window final : public DocumentWindow
{
public:
    Window (RomplerHost& h, AudioProcessor& p, Component* over) : DocumentWindow (p.getName(), Colour (0xff1b1c1f), DocumentWindow::closeButton, false), m_host (h)
    {
        setUsingNativeTitleBar (true);
        AudioProcessorEditor* e = p.createEditorIfNeeded();
        if (! e) e = new GenericAudioProcessorEditor (p);
        const bool sizes = e->isResizable();
        setContentOwned (e, true);
        setResizable (sizes, false);
        if (over) centreAroundComponent (over, getWidth(), getHeight()); else centreWithSize (getWidth(), getHeight());
        addToDesktop();
       #if JUCE_WINDOWS
        // stays above the window it was opened from, and not above everything else
        if (over && over->getPeer())
            SetWindowLongPtrW ((HWND) getWindowHandle(), GWLP_HWNDPARENT, (LONG_PTR) GetAncestor ((HWND) over->getWindowHandle(), GA_ROOT));
       #endif
        setVisible (true);
    }
    ~Window() override { clearContentComponent(); }
    void closeButtonPressed() override { MessageManager::callAsync ([w = Component::SafePointer<Window> (this)] { if (w) w->m_host.closeWindow(); }); }
private:
    RomplerHost& m_host;
};

RomplerHost::RomplerHost() = default;
RomplerHost::~RomplerHost() { unload(); }

// --- What there is ------------------------------------------------------------------------------------------------

File RomplerHost::binary (const File& f)
{
    if (! f.isDirectory()) return f;
    const auto dir = f.getChildFile ("Contents").getChildFile ("x86_64-win");
    const auto same = dir.getChildFile (f.getFileName());
    if (same.existsAsFile()) return same;
    const auto any = dir.findChildFiles (File::findFiles, false, "*.vst3");
    return any.isEmpty() ? f : any[0];
}

const std::vector<RomplerHost::Entry>& RomplerHost::instruments()
{
    static const std::vector<Entry> all = []
    {
        std::vector<Entry> v;
        const auto own = [] (const String& n) { return n.startsWith ("VG-8"); };
        const auto fl = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Image-Line/FL Studio/Presets/Plugin database/Installed/Generators/VST3");
        for (const auto& f : fl.findChildFiles (File::findFiles, true, "*.nfo"))
        {
            Entry e { f.getFileNameWithoutExtension(), {}, {} };
            for (const auto& l : StringArray::fromLines (f.loadFileAsString()))
            {
                if (l.startsWith ("ps_file_filename_0=")) { const auto path = l.fromFirstOccurrenceOf ("=", false, false).trim(); if (File::isAbsolutePath (path)) e.file = File (path); }
                if (l.startsWith ("ps_file_vendorname_0=")) e.vendor = l.fromFirstOccurrenceOf ("=", false, false).trim();
            }
            if (e.file.exists() && ! own (e.name)) v.push_back (e);
        }
        if (v.empty())
            for (const auto& f : File::getSpecialLocation (File::globalApplicationsDirectory).getChildFile ("Common Files/VST3").findChildFiles (File::findFiles, true, "*.vst3"))
                if (! own (f.getFileNameWithoutExtension())) v.push_back ({ f.getFileNameWithoutExtension(), {}, f });
        std::sort (v.begin(), v.end(), [] (const Entry& a, const Entry& b) { return a.name.compareIgnoreCase (b.name) < 0; });
        return v;
    }();
    return all;
}

// --- Loading ------------------------------------------------------------------------------------------------------

String RomplerHost::describe (const File& file, const String& id)
{
    const auto f = binary (file);
    if (! f.exists()) return file.getFileNameWithoutExtension() + " is not on this computer.";
    OwnedArray<PluginDescription> d;
    m_format.findAllTypesForFile (d, f.getFullPathName());
    const PluginDescription* pick = nullptr;
    for (auto* x : d) if (x->isInstrument && (id.isEmpty() ? pick == nullptr : x->createIdentifierString() == id)) pick = x;
    if (! pick) for (auto* x : d) if (x->isInstrument) { pick = x; break; }
    if (d.isEmpty()) return f.getFileNameWithoutExtension() + " could not be opened.";
    if (! pick) return d[0]->name + " is an effect, not an instrument.";
    m_what = *pick;
    return {};
}

std::unique_ptr<AudioPluginInstance> RomplerHost::make (String& error)
{
    auto p = m_format.createInstanceFromDescription (m_what, m_rate, m_block, error);
    if (! p) { if (error.isEmpty()) error = m_what.name + " did not start."; return nullptr; }
    // its extra outputs stay on although nobody listens: KORG's M1 crashes without them
    p->setNonRealtime (m_offline);
    p->prepareToPlay (m_rate, m_block);
    return p;
}

String RomplerHost::load (const File& file)
{
    unload();
    m_problem = describe (file, {});
    if (m_problem.isNotEmpty()) return m_problem;
    m_file = binary (file); m_id = m_what.createIdentifierString(); m_name = m_what.name;
    m_problem = first();
    return m_problem;
}

// The first copy, with the state of the project. The others come one by one from tick(), so that the window stays alive
String RomplerHost::first()
{
    String error;
    auto p = make (error);
    if (! p) { m_busy = false; return error; }
    if (m_state.getSize() > 0) p->setStateInformation (m_state.getData(), (int) m_state.getSize());
    else m_state = stateOf (*p);
    m_restless = stateOf (*p) != stateOf (*p);
    m_latency = p->getLatencySamples();
    p->addListener (this);
    {
        const ScopedLock l (m_slot[0].lock);
        m_slot[0].audio.setSize (jmax (2, p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()), m_block);
        m_slot[0].plugin = std::move (p); m_slot[0].idle = 0;
    }
    m_copies = 1;
    m_busy = true;
    return {};
}

void RomplerHost::next()
{
    const int i = m_copies;
    if (i < 1 || i >= kStrings) { m_busy = false; return; }
    String error;
    auto p = make (error);
    if (! p) { m_problem = error; m_busy = false; return; }
    p->setStateInformation (m_state.getData(), (int) m_state.getSize());
    {
        const ScopedLock l (m_slot[(size_t) i].lock);
        m_slot[(size_t) i].audio.setSize (jmax (2, p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()), m_block);
        m_slot[(size_t) i].plugin = std::move (p); m_slot[(size_t) i].idle = 0;
    }
    m_copies = i + 1;
    if (m_copies == kStrings) { m_busy = false; m_dirty = true; }   // it may have been worked on meanwhile
}

void RomplerHost::unload()
{
    closeWindow();
    if (m_slot[0].plugin) m_slot[0].plugin->removeListener (this);
    m_copies = 0;
    for (auto& s : m_slot)
    {
        std::unique_ptr<AudioPluginInstance> old;
        { const ScopedLock l (s.lock); old = std::move (s.plugin); }
        if (old) old->releaseResources();
    }
    m_latency = 0; m_busy = false; m_dirty = false; m_restless = false;
    m_state.reset(); m_name = {}; m_id = {}; m_problem = {}; m_file = File();
}

void RomplerHost::save (ValueTree& t)
{
    if (m_file == File()) return;
    if (m_copies > 0) m_state = stateOf (*m_slot[0].plugin);
    MemoryOutputStream packed;
    { GZIPCompressorOutputStream z (packed, 6); z.write (m_state.getData(), m_state.getSize()); }
    t.setProperty ("rompler", m_file.getFullPathName(), nullptr);
    t.setProperty ("romplerid", m_id, nullptr);
    t.setProperty ("romplername", m_name, nullptr);
    t.setProperty ("romplerstate", packed.getMemoryBlock(), nullptr);
}

void RomplerHost::restore (ValueTree& t)
{
    Want w { true, t["rompler"].toString(), t["romplerid"].toString(), t["romplername"].toString(), {} };
    if (auto* m = t["romplerstate"].getBinaryData())
    {
        MemoryInputStream in (*m, false);
        GZIPDecompressorInputStream z (in);
        z.readIntoMemoryBlock (w.state);
    }
    for (auto* p : { "rompler", "romplerid", "romplername", "romplerstate" }) t.removeProperty (p, nullptr);
    { const ScopedLock l (m_wantLock); m_want = std::move (w); m_busy = true; }
    if (MessageManager::existsAndIsCurrentThread())
        do tick(); while (m_busy);      // a render may start right after this
}

void RomplerHost::tick()
{
    Want w;
    { const ScopedLock l (m_wantLock); std::swap (w, m_want); }
    if (w.yes)
    {
        unload();
        if (w.file.isEmpty() || ! File::isAbsolutePath (w.file)) return;
        m_file = File (w.file); m_id = w.id; m_name = w.name;
        m_state = w.state;      // stays with the project even when the plugin is missing here
        m_busy = true;
        m_problem = describe (m_file, w.id);
        if (m_problem.isEmpty()) m_problem = first(); else m_busy = false;
        return;
    }
    if (m_busy) { next(); return; }
    if (m_copies < kStrings) return;
    const auto now = Time::getMillisecondCounter();
    if (m_dirty ? now - m_changed > 400 : m_window && ! m_restless && now - m_compared > (uint32) m_pause) compare();
}

// Knobs are passed on as they move. Everything else, presets above all, shows only in the state
void RomplerHost::compare()
{
    m_dirty = false;
    const auto t = Time::getMillisecondCounter();
    auto now = stateOf (*m_slot[0].plugin);
    if (now != m_state)
    {
        if (stateOf (*m_slot[1].plugin) != now)
            for (size_t i = 1; i < kStrings; ++i)
            {
                const ScopedLock l (m_slot[i].lock);
                m_slot[i].plugin->setStateInformation (now.getData(), (int) now.getSize());
            }
        m_state = std::move (now);
        m_wake = true;
    }
    m_latency = m_slot[0].plugin->getLatencySamples();
    m_compared = Time::getMillisecondCounter();
    m_pause = jlimit (1000, 20000, (int) (m_compared - t) * 40);    // a slow one is looked at less often
}

void RomplerHost::audioProcessorParameterChanged (AudioProcessor*, int index, float v)
{
    for (int i = 1; i < m_copies; ++i)
        if (auto* p = m_slot[(size_t) i].plugin->getParameters()[index]) p->setValue (v);
    m_dirty = true; m_wake = true;
    m_changed = Time::getMillisecondCounter();
}

void RomplerHost::openWindow (Component* over)
{
    if (! loaded()) return;
    if (m_window) { m_window->toFront (true); return; }
    m_open = true;
    m_window = std::make_unique<Window> (*this, *m_slot[0].plugin, over);
}

void RomplerHost::closeWindow()
{
    if (! m_window) return;
    m_window.reset();
    m_open = false;
    m_dirty = true;
}

// --- Audio --------------------------------------------------------------------------------------------------------

void RomplerHost::prepare (double rate, int block, bool offline)
{
    m_rate = rate; m_block = jmax (1, block); m_offline = offline;
    for (auto& s : m_slot)
    {
        const ScopedLock l (s.lock);
        s.midi.ensureSize (4096);
        s.audio.setSize (2, m_block); s.idle = 0;
        if (s.plugin) { s.plugin->releaseResources(); s.plugin->setNonRealtime (offline); s.plugin->setRateAndBufferSizeDetails (m_rate, m_block); s.plugin->prepareToPlay (m_rate, m_block); }
    }
    m_player.reset(); m_notes = 0;
    if (m_slot[0].plugin) m_latency = m_slot[0].plugin->getLatencySamples();
}

void RomplerHost::setPlayHead (AudioPlayHead* h)
{
    for (auto& s : m_slot) { const ScopedTryLock l (s.lock); if (l.isLocked() && s.plugin) s.plugin->setPlayHead (h); }
}

void RomplerHost::flush()
{
    if (! m_notes) return;
    m_player.on (m_chord, m_notes, [this] (const vg8::StringPlayer::Note& n)
    {
        m_channel[n.string][n.note] = (uint8) n.channel;
        m_slot[(size_t) n.string].midi.addEvent (MidiMessage::noteOn (n.channel, n.note, (uint8) n.velocity), (int) n.time);
    },
    [this] (int s, int note, int64_t at) { m_slot[(size_t) s].midi.addEvent (MidiMessage::noteOff (jmax (1, (int) m_channel[s][note]), note), (int) at); });
    m_notes = 0;
}

void RomplerHost::midi (const MidiMessage& m, int at, int octave)
{
    const auto stop = [this] (int s, int note, int64_t t) { m_slot[(size_t) s].midi.addEvent (MidiMessage::noteOff (jmax (1, (int) m_channel[s][note]), note), (int) t); };
    m_player.shift = 12 * octave;
    if (m.isNoteOn())
    {
        // the notes of a chord get their strings together
        bool twice = false;
        for (int i = 0; i < m_notes; ++i) twice |= m_chord[i].note == m.getNoteNumber();
        if (m_notes && (twice || at - m_chord[0].time > (int) (0.005 * m_rate) || m_notes == vg8::StringPlayer::kMaxBatch)) flush();
        m_chord[m_notes++] = { m.getNoteNumber(), m.getVelocity(), at, 0, m.getChannel() };
        return;
    }
    flush();
    if (m.isNoteOff()) m_player.off (m.getNoteNumber(), at, stop);
    else if (m.isController() && m.getControllerNumber() == 64) m_player.pedal (m.getControllerValue() >= 64, at, stop);
    else
    {
        if (m.isAllNotesOff() || m.isAllSoundOff()) m_player.allOff (at, stop);
        for (auto& s : m_slot) s.midi.addEvent (m, at);
    }
}

void RomplerHost::process (float* const* strings, int n)
{
    flush();
    const bool wake = m_wake.exchange (false) || m_open;
    for (int i = 0; i < kStrings; ++i)
    {
        auto& s = m_slot[(size_t) i];
        if (wake || ! s.midi.isEmpty()) s.idle = 0;
        if (s.idle > (int) (3 * m_rate)) { FloatVectorOperations::clear (strings[i], n); continue; }
        FloatVectorOperations::clear (strings[i], n);
        const ScopedTryLock l (s.lock);
        if (l.isLocked() && s.plugin)
        {
            const int out = s.plugin->getMainBusNumOutputChannels(), ch = jmax (1, s.plugin->getTotalNumInputChannels(), s.plugin->getTotalNumOutputChannels());
            s.audio.setSize (ch, m_block, false, false, true);
            AudioBuffer<float> b (s.audio.getArrayOfWritePointers(), ch, n);
            b.clear();
            s.plugin->processBlock (b, s.midi);
            const int use = jlimit (0, 2, out);
            for (int c = 0; c < use; ++c) FloatVectorOperations::addWithMultiply (strings[i], b.getReadPointer (c), 1.f / (float) use, n);
            s.midi.clear();
            const auto r = FloatVectorOperations::findMinAndMax (strings[i], n);
            s.idle = jmax (-r.getStart(), r.getEnd()) > 1e-5f || m_player.holds (i) ? 0 : s.idle + n;
        }
        else if (! s.midi.isEmpty())
        {
            // busy taking a new sound: notes that begin now are lost, but none may hang
            MidiBuffer keep;
            for (const auto x : s.midi) if (const auto m = x.getMessage(); ! m.isNoteOn()) keep.addEvent (m, 0);
            s.midi.swapWith (keep);
        }
    }
}
