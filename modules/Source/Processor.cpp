#include "Processor.h"
#include "Editor.h"
#include "../../plugin/Source/SystemFiles.h"
using namespace juce;
using namespace vg8m;

// 0 dB: a track that peaks near full scale drives the unit like a hard played pickup. The modules without distortion get
// less and give it back, so that nothing clips inside
static float gainIn (const Def& d) { return d.input == kStereo ? 0.0625f : d.id == "pickup" ? 0.125f : 0.25f; }
static float gainOut (const Def& d) { return d.input == kStereo || d.id == "pickup" ? 2.f : 1.f; }

AudioProcessorValueTreeState::ParameterLayout ModuleProcessor::layout (const Def& d)
{
    AudioProcessorValueTreeState::ParameterLayout l;
    for (const auto& p : d.params)
    {
        StringArray t;
        for (const auto& s : p.text) t.add (s);
        if (p.words) l.add (std::make_unique<AudioParameterChoice> (ParameterID (p.id, 1), p.name, t, p.def));
        else l.add (std::make_unique<AudioParameterInt> (ParameterID (p.id, 1), p.name, 0, t.size() - 1, p.def, AudioParameterIntAttributes()
                .withStringFromValueFunction ([t] (int v, int) { return t[jlimit (0, t.size() - 1, v)]; })
                .withValueFromStringFunction ([t] (const String& s)
                {
                    if (const int i = t.indexOf (s.trim(), true); i >= 0) return i;
                    int best = 0; double off = 1e30;    // the nearest number
                    for (int i = 0; i < t.size(); ++i) if (const double o = std::abs (t[i].getDoubleValue() - s.getDoubleValue()); o < off) { off = o; best = i; }
                    return best;
                })));
    }
    if (d.input == kStrings || d.input == kNotes) l.add (std::make_unique<AudioParameterChoice> (ParameterID ("input", 1), "Input", StringArray { "Guitar", "Solo", "GK 1-6" }, 0));
    const auto db = [&] (const char* id, const char* name) { l.add (std::make_unique<AudioParameterFloat> (ParameterID (id, 1), name, NormalisableRange<float> (-24, 24, 0.1f), 0.f,
            AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return (v > 0.04f ? "+" : "") + String (v, 1); }))); };
    db ("in", "In");
    db ("out", "Out");
    l.add (std::make_unique<AudioParameterBool> (ParameterID ("bypass", 1), "Bypass", false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID ("unit", 1), "Unit", StringArray { "VG-8", "VG-8EX" }, d.exOnly ? 1 : 0, AudioParameterChoiceAttributes().withAutomatable (false)));
    return l;
}

AudioProcessor::BusesProperties ModuleProcessor::buses (const Def& d)
{
    auto b = BusesProperties().withInput ("Input", AudioChannelSet::stereo()).withOutput ("Output", AudioChannelSet::stereo());
    if (d.input == kStrings || d.input == kNotes || d.id == "pitch") b = b.withInput ("Strings 3/4", AudioChannelSet::stereo()).withInput ("Strings 5/6", AudioChannelSet::stereo());
    return b;
}

ModuleProcessor::ModuleProcessor() : AudioProcessor (buses (make (VG8M_ID))), Thread ("VG-8 module"), def (make (VG8M_ID)), state (*this, nullptr, "VG8MODULE", layout (def))
{
    for (const auto& p : def.params) m_raw.push_back (state.getRawParameterValue (p.id));
    m_unitPar = state.getRawParameterValue ("unit");
    m_in = state.getRawParameterValue ("in");
    m_out = state.getRawParameterValue ("out");
    m_bypass = state.getRawParameterValue ("bypass");
    if (hasStrings()) m_input = state.getRawParameterValue ("input");
    m_engine.setToneMatch (true);
    startThread();
}
ModuleProcessor::~ModuleProcessor() { stopThread (20000); }

Now ModuleProcessor::now() const
{
    Now n;
    n.def = &def;
    n.unit = def.exOnly ? kE : unit();
    for (size_t i = 0; i < m_raw.size(); ++i) n.value[i] = roundToInt (m_raw[i]->load());
    return n;
}

void ModuleProcessor::set (int p, int v)
{
    auto& q = par (p);
    if (value (p) == v) return;
    q.beginChangeGesture(); q.setValueNotifyingHost (q.convertTo0to1 ((float) v)); q.endChangeGesture();
}

void ModuleProcessor::choose (int p, int v)
{
    const int was = value (p);
    // COSM: a body or a synthesizer takes the place of pickup and amplifier, and the other way round
    for (size_t g = 0; g < def.alone.size(); ++g)
        if (std::find (def.alone[g].begin(), def.alone[g].end(), p) != def.alone[g].end())
            for (size_t o = 1; o < def.alone.size(); ++o) if (o != g) set (def.alone[o][0], 0);
    if (p == def.model && v != was) for (const auto& e : def.examples) if (e.value == v) for (const auto& [q, w] : e.set) set (q, w);
    set (p, v);
}

void ModuleProcessor::setUnit (int u)
{
    auto& q = *state.getParameter ("unit");
    q.beginChangeGesture(); q.setValueNotifyingHost ((float) u); q.endChangeGesture();
}

int ModuleProcessor::preset() const
{
    const int number = state.state.getProperty (now().unit ? "presetEX" : "preset", -1);
    const auto l = presets();
    for (size_t i = 0; number >= 0 && i < l->size(); ++i) if ((*l)[i].number == number) return (int) i;
    return -1;
}
bool ModuleProcessor::edited() const
{
    const int i = preset();
    if (i < 0) return false;
    const auto l = presets();
    for (const auto& [p, v] : (*l)[(size_t) i].set) if (value (p) != v) return true;
    return false;
}
void ModuleProcessor::choosePreset (int i)
{
    const auto l = presets();
    if (i < 0 || i >= (int) l->size()) return;
    const auto& q = (*l)[(size_t) i];
    state.state.setProperty (now().unit ? "presetEX" : "preset", q.number, nullptr);
    for (const auto& [p, v] : q.set) set (p, v);
}
void ModuleProcessor::readPresets (const std::vector<std::vector<uint8_t>>& files)
{
    for (int u = 0; u < 2; ++u)
    {
        PresetList l = std::make_shared<const std::vector<Preset>> (def.exOnly && u == 0 ? std::vector<Preset>() : vg8m::presets (def, u, vg8::factoryPatches (vg8::buildFirmware (files, vg8::Model (u)))));
        const ScopedLock k (m_messageLock);
        m_presets[(size_t) u] = l;
    }
}

String ModuleProcessor::install (const Array<File>& files)
{
    const auto r = systemfiles::install (files);
    if (! r.any()) return r.error;
    if (m_status == kNoFiles && ! r.got[unit()] && ! def.exOnly) setUnit (r.got[0] ? 0 : 1);
    m_again = true;
    return {};
}

// --- The thread: starts the unit, and lets it run faster than the music while it loads something ---------------------

void ModuleProcessor::start (int u)
{
    m_status = kStarting;
    m_engine.off();
    const auto files = systemfiles::installed();
    readPresets (files);
    const auto err = files.empty() ? std::string ("none") : m_engine.loadFirmware (files, vg8::Model (u));
    if (! err.empty())
    {
        const ScopedLock l (m_messageLock);
        m_message = files.empty() ? String() : String (err);
        m_status = kNoFiles;
        return;
    }
    m_remote.setup (values (def, u), def.bases);
    push();
    m_engine.boot();
    m_status = kRunning;
}

void ModuleProcessor::run()
{
    int running = -1;
    while (! threadShouldExit())
    {
        const int want = def.exOnly ? (int) kE : unit();
        if (want != running || m_again.exchange (false)) { running = want; start (want); continue; }
        if (m_status != kRunning) { wait (50); continue; }
        const bool audio = Time::getMillisecondCounter() - m_lastBlock < 200;
        push();
        if (! audio) m_silent = true;
        if ((! m_remote.sounding() && m_silent) || (! m_remote.settled() && ! audio)) m_engine.idle (5);
        else wait (5);
    }
}

int ModuleProcessor::inputMode (const Now& n) const
{
    const int in = m_input != nullptr ? roundToInt (m_input->load()) : 0;
    if (def.id == "pitch") return def.strings (n) ? vg8::Engine::kDirectHex : vg8::Engine::kDirect;
    if (! def.strings || ! def.strings (n)) return in == 2 ? vg8::Engine::kDirectHex : vg8::Engine::kDirect;
    return in == 2 ? vg8::Engine::kHex : in == 1 ? vg8::Engine::kSolo : vg8::Engine::kGuitar;
}

// From the audio thread and from ours. Everything is written every time, so it does not matter who was last
void ModuleProcessor::push()
{
    const auto n = now();
    m_remote.program = def.program (n).key();       // first: the values belong to it
    for (size_t i = 0; i < def.controls.size(); ++i) m_remote.want[i] = wanted (def.controls[i], n);
    m_modeWanted = inputMode (n);
}

// --- Audio ------------------------------------------------------------------------------------------------------------

bool ModuleProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannels(), i = l.getMainInputChannels();
    if (o < 1 || o > 2 || (i != 1 && i != 2)) return false;
    for (int b = 1; b < l.inputBuses.size(); ++b) if (l.getNumChannels (true, b) > 2) return false;
    return true;
}

void ModuleProcessor::prepareToPlay (double rate, int)
{
    m_engine.prepare (rate);
    m_latency = m_engine.latency();
    m_dry.assign ((size_t) m_latency * 2, 0.f);
    m_dryPos = 0;
    m_gate = 0;
    m_on = m_bypass->load() > 0.5f ? 0.f : 1.f;
    m_inNow = Decibels::decibelsToGain (m_in->load());
    m_outNow = Decibels::decibelsToGain (m_out->load());
    setLatencySamples (m_latency);
}

void ModuleProcessor::processBlock (AudioBuffer<float>& b, MidiBuffer&) { render (b, m_bypass->load() > 0.5f); }

void ModuleProcessor::render (AudioBuffer<float>& buf, bool bypassed)
{
    const ScopedNoDenormals nd;
    m_lastBlock = Time::getMillisecondCounter();
    const int total = buf.getNumSamples();
    if (m_dry.empty() || total == 0) return;
    push();
    if (isNonRealtime())    // an export does not start before the unit plays
        for (int i = 0; i < 3000 && m_status != kNoFiles && ! (m_status == kRunning && m_remote.settled()); ++i)
        {
            if (m_status != kRunning) { Thread::sleep (10); continue; }
            m_engine.idle (5);
            push();
            m_lastBlock = Time::getMillisecondCounter();
        }

    const float rate = (float) jmax (1., getSampleRate());
    const float step = 1.f / (0.004f * rate), slow = 1.f - std::exp (-1.f / (0.01f * rate));
    const float inTo = Decibels::decibelsToGain (m_in->load()), outTo = Decibels::decibelsToGain (m_out->load()), onTo = bypassed ? 0.f : 1.f;
    const float gIn = gainIn (def), gOut = gainOut (def);
    auto main = getBusBuffer (buf, true, 0);
    const float* chan[6] {};
    for (int b = 0; b < jmin (3, getBusCount (true)); ++b)
    {
        auto bus = getBusBuffer (buf, true, b);
        for (int c = 0; c < jmin (2, bus.getNumChannels()); ++c) chan[b * 2 + c] = bus.getReadPointer (c);
    }
    const bool two = chan[1] != nullptr;
    const int outs = jmin (2, getTotalNumOutputChannels(), buf.getNumChannels());

    constexpr int kChunk = 32;
    float x[6][kChunk], l[kChunk], r[kChunk], dl[kChunk], dr[kChunk];
    const float* ins[6] = { x[0], x[1], x[2], x[3], x[4], x[5] };
    for (int at = 0; at < total; at += kChunk)
    {
        const int n = jmin (kChunk, total - at);
        const int wantMode = m_modeWanted;
        if (m_gate <= 0 && m_mode != wantMode) { m_mode = wantMode; m_engine.setInput ((vg8::Engine::InputMode) wantMode, gIn); }
        const int mode = m_mode;
        const bool open = m_remote.sounding() && mode == wantMode && m_status == kRunning;
        const bool hex = mode == vg8::Engine::kHex || mode == vg8::Engine::kDirectHex;
        for (int i = 0; i < n; ++i)
        {
            const auto clean = [&] (int c) { const float v = chan[c] != nullptr ? chan[c][at + i] : 0.f; return std::isfinite (v) ? jlimit (-16.f, 16.f, v) : 0.f; };
            const float a = clean (0), b = two ? clean (1) : a;
            dl[i] = a; dr[i] = b;
            m_inNow += (inTo - m_inNow) * slow;
            if (hex) for (int c = 0; c < 6; ++c) x[c][i] = clean (c) * m_inNow;
            else if (def.input == kStereo) { x[0][i] = a * m_inNow; x[1][i] = b * m_inNow; for (int c = 2; c < 6; ++c) x[c][i] = 0; }
            else { x[0][i] = x[1][i] = 0.5f * (a + b) * m_inNow; for (int c = 2; c < 6; ++c) x[c][i] = 0; }
        }
        m_engine.process (ins, l, r, n);
        for (int i = 0; i < n; ++i)
        {
            float* d = &m_dry[m_dryPos * 2];
            std::swap (dl[i], d[0]); std::swap (dr[i], d[1]);
            if (++m_dryPos == (size_t) m_latency) m_dryPos = 0;
            m_gate = open ? jmin (1.f, m_gate + step * 0.4f) : jmax (0.f, m_gate - step);
            m_on = m_on < onTo ? jmin (onTo, m_on + step) : jmax (onTo, m_on - step);
            m_outNow += (outTo - m_outNow) * slow;
            const float g = m_gate * m_outNow * gOut;
            l[i] = dl[i] + (l[i] * g - dl[i]) * m_on;
            r[i] = dr[i] + (r[i] * g - dr[i]) * m_on;
        }
        m_silent = m_gate <= 0;
        if (outs > 1) { buf.copyFrom (0, at, l, n); buf.copyFrom (1, at, r, n); }
        else for (int i = 0; i < n; ++i) buf.setSample (0, at + i, 0.5f * (l[i] + r[i]));
    }
    for (int c = outs; c < buf.getNumChannels(); ++c) buf.clear (c, 0, total);
}

// --- State ------------------------------------------------------------------------------------------------------------

void ModuleProcessor::getStateInformation (MemoryBlock& m) { if (auto x = state.copyState().createXml()) copyXmlToBinary (*x, m); }
void ModuleProcessor::setStateInformation (const void* d, int n)
{
    if (auto x = getXmlFromBinary (d, n); x != nullptr && x->hasTagName (state.state.getType())) state.replaceState (ValueTree::fromXml (*x));
}

AudioProcessorEditor* ModuleProcessor::createEditor() { return new ModuleEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ModuleProcessor(); }
