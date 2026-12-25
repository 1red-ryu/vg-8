#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../../core/pointer.h"
#include "SystemFiles.h"

using namespace vg8;

namespace
{
    constexpr float kTrimBase = 0.25f;  // 0 dB: a track that peaks near full scale reaches the A/D like a hard played GK-2A
}

juce::String VG8Processor::patchNumber (int i, bool longForm)
{
    const bool user = i < 64;
    const int n = user ? i : i - 64;
    return (longForm ? user ? "USER " : "PRESET " : user ? "U" : "P") + juce::String::charToString ((juce::juce_wchar) ('A' + n / 32)) + juce::String (n / 4 % 8 + 1) + juce::String (n % 4 + 1);
}

juce::AudioProcessorValueTreeState::ParameterLayout VG8Processor::layout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    const auto id = [] (const char* s) { return ParameterID (s, 1); };
    const auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100)) + " %"; })
                                                    .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue() / 100; });
    const auto flt = [&] (const char* i, const char* n, float d) { l.add (std::make_unique<AudioParameterFloat> (id (i), n, NormalisableRange<float> (0, 1), d, pct)); };
    const auto sw = [&] (const char* i, const char* n, bool d = false) { l.add (std::make_unique<AudioParameterBool> (id (i), n, d)); };
    StringArray patches;
    for (int i = 0; i < Engine::patchCount (Model::ex); ++i) patches.add (patchNumber (i, true));   // the VG-8 has the first 128

    l.add (std::make_unique<AudioParameterChoice> (id (ids::patch), "Patch", patches, 0));
    flt (ids::volume, "Volume", 1);
   #if ! VG8_ROMPLER
    l.add (std::make_unique<AudioParameterChoice> (id (ids::mode), "Input", StringArray { "Hex pickup", "Guitar", "Guitar solo", "MIDI notes" }, 1));
   #endif
    l.add (std::make_unique<AudioParameterFloat> (id (ids::trim), "Input trim", NormalisableRange<float> (-24, 24, 0.1f), 0,
                                                 AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return String (v, 1); })));
    flt (ids::exp, "EXP pedal", 1);
    sw (ids::expOn, "EXP pedal connected");
    for (int i = 0; i < 4; ++i) sw (ids::foot[i], ("Pedal " + String (i + 1)).toRawUTF8());
    sw (ids::bankDown, "Bank down");
    sw (ids::bankUp, "Bank up");
    flt (ids::gkVol, "GK volume", 1);
    l.add (std::make_unique<AudioParameterChoice> (id (ids::gkSel), "GK select", StringArray { "Guitar", "Mix", "Synth" }, 2));
    sw (ids::s1, "GK S1 / DOWN");
    sw (ids::s2, "GK S2 / UP");
    sw (ids::ext1, "EXT switch 1");
    sw (ids::ext2, "EXT switch 2");
    l.add (std::make_unique<AudioParameterChoice> (id (ids::model), "Unit", StringArray { "VG-8", "VG-8EX" }, 0, AudioParameterChoiceAttributes().withAutomatable (false)));
    sw (ids::match, "Guitar tone match", true);
    l.add (std::make_unique<AudioParameterChoice> (id (ids::octave), "MIDI octave", StringArray { "Auto", "-2", "-1", "0", "+1" }, 0));
   #if ! VG8_ROMPLER
    sw (ids::chords, "Chords from audio");
   #endif
    sw (ids::pitch, "Roland pitch tracking");
    sw (ids::dirt, "Converter dirt");
    return l;
}

VG8Processor::VG8Processor()
    : AudioProcessor (BusesProperties()
                                      #if ! VG8_ROMPLER
                                       .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Strings 3/4", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Strings 5/6", juce::AudioChannelSet::stereo(), true)
                                      #endif
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      Thread ("VG-8 start"),
      apvts (*this, nullptr, "VG8", layout())
{
   #if VG8_ROMPLER
    splitter.listen = true;
   #else
    m_chords = apvts.getRawParameterValue (ids::chords);
    m_mode = apvts.getRawParameterValue (ids::mode);
   #endif
    m_trim = apvts.getRawParameterValue (ids::trim);
    m_patch = apvts.getRawParameterValue (ids::patch);
    for (auto* p : getParameters())
        apvts.addParameterListener (static_cast<juce::AudioProcessorParameterWithID*> (p)->paramID, this);
    pushAll();
    m_sysex.reserve (65536);
    boot();
    startTimerHz (30);
}

VG8Processor::~VG8Processor()
{
    stopTimer();
    stopThread (20000);
}

juce::File VG8Processor::folder() { return systemfiles::folder(); }
juce::File VG8Processor::systemFolder() { return systemfiles::system(); }

// --- Starting -----------------------------------------------------------------------------------------------------

std::vector<std::vector<uint8_t>> VG8Processor::readSystem (const juce::Array<juce::File>& files) { return systemfiles::read (files); }

void VG8Processor::boot()
{
    stopThread (20000);
    startThread();
}

void VG8Processor::run()
{
    const Model unit = m_unit;
    {
        const juce::ScopedLock l (m_memoryLock);
        if (! engine.hasFirmware() || engine.model() != unit)
        {
            m_loaded = false;
            const auto files = readSystem (systemFolder().findChildFiles (juce::File::findFiles, true, "*.mid;*.syx;*.zip"));
            const auto err = files.empty() ? std::string ("none") : engine.loadFirmware (files, unit);
            if (! err.empty())
            {
                const juce::ScopedLock lm (m_messageLock);
                m_message = files.empty() ? juce::String() : juce::String (err);
                engine.off();
                m_noSystem = true;
                return;
            }
        }
        if (! m_loaded)
        {
            auto& mem = m_memory[(int) unit];
            juce::MemoryBlock mb;
            if (mem.empty() && defaultMemory (unit).loadFileAsData (mb)) mem.assign (static_cast<const uint8_t*> (mb.getData()), static_cast<const uint8_t*> (mb.getData()) + mb.getSize());
            if (mem.empty() || ! engine.setState (mem)) engine.clearState();
            mem.clear();
            m_loaded = true;
        }
    }
    m_noSystem = false;
    engine.boot();
}

std::vector<uint8_t> VG8Processor::memory (Model m)
{
    const juce::ScopedLock l (m_memoryLock);
    return m == m_unit && m_loaded ? engine.state() : m_memory[(int) m];
}

void VG8Processor::setUnit (Model m)
{
    auto* p = apvts.getParameter (ids::model);
    p->setValueNotifyingHost (p->convertTo0to1 ((float) (int) m));
    changeUnit (m);
}

void VG8Processor::changeUnit (Model m)
{
    if (m == m_unit) return;
    stopThread (20000);
    auto mem = memory (m_unit);
    m_memory[(int) m_unit.load()] = std::move (mem);
    m_loaded = false;
    m_unit = m;
    std::swap (cardFile, m_otherCard);
    m_patchWanted = -1;
    m_noSystem = false;
    engine.off();
    boot();
}

VG8Processor::Installed VG8Processor::installSystem (const juce::Array<juce::File>& files)
{
    const auto r = systemfiles::install (files);
    if (! r.any()) return { false, r.error };
    const auto& got = r.got;
    if (! got[(int) m_unit.load()] && m_noSystem) setUnit (got[0] ? Model::vg8 : Model::ex);
    else if (m_noSystem) { m_noSystem = false; boot(); }
    return { true, "System files loaded: " + (got[0] && got[1] ? "VG-8 v1.04 and VG-8EX v1.01" : versionName (got[0] ? Model::vg8 : Model::ex)) };
}

void VG8Processor::restart (uint32_t hold)
{
    stopThread (20000);
    engine.setState (engine.state());
    engine.holdAtBoot (hold);
    boot();
}

void VG8Processor::saveAsDefault()
{
    const auto s = memory (m_unit);
    folder().createDirectory();
    defaultMemory (m_unit).replaceWithData (s.data(), s.size());
}

bool VG8Processor::insertCard (const juce::File& f)
{
    juce::MemoryBlock m;
    if (! f.loadFileAsData (m) || m.getSize() != Board::kCardSize) return false;
    const std::vector<uint8_t> v (static_cast<const uint8_t*> (m.getData()), static_cast<const uint8_t*> (m.getData()) + m.getSize());
    engine.insertCard (&v);
    cardFile = f;
    return true;
}

void VG8Processor::newCard()
{
    engine.insertCard (nullptr);
    cardFile = juce::File();
}

bool VG8Processor::sendDump (const juce::File& f)
{
    std::vector<uint8_t> out;
    if (f.hasFileExtension ("mid"))
    {
        juce::MidiFile mf;
        juce::FileInputStream in (f);
        if (! in.openedOk() || ! mf.readFrom (in)) return false;
        for (int t = 0; t < mf.getNumTracks(); ++t)
            for (auto* e : *mf.getTrack (t))
                if (e->message.isSysEx()) out.insert (out.end(), e->message.getRawData(), e->message.getRawData() + e->message.getRawDataSize());
    }
    else
    {
        juce::MemoryBlock m;
        if (! f.loadFileAsData (m) || m.isEmpty() || (uint8_t) m[0] != 0xf0) return false;
        out.assign (static_cast<const uint8_t*> (m.getData()), static_cast<const uint8_t*> (m.getData()) + m.getSize());
    }
    if (out.empty()) return false;
    engine.midiIn (out.data(), out.size());
    return true;
}

// --- Parameters ---------------------------------------------------------------------------------------------------

void VG8Processor::pushAll()
{
    for (auto* p : getParameters())
    {
        const auto& id = static_cast<juce::AudioProcessorParameterWithID*> (p)->paramID;
        if (id != ids::patch) parameterChanged (id, apvts.getRawParameterValue (id)->load());
    }
}

void VG8Processor::parameterChanged (const juce::String& id, float v)
{
    const bool on = v > 0.5f;
    static constexpr int feet[4] = { kFoot1, kFoot2, kFoot3, kFoot4 };
    for (int i = 0; i < 4; ++i)
        if (id == ids::foot[i]) return engine.setButton (feet[i], on);
    if (id == ids::bankDown) engine.setButton (kBankDown, on);
    else if (id == ids::bankUp) engine.setButton (kBankUp, on);
    else if (id == ids::s1) engine.setPort (kGkS1, on);
    else if (id == ids::s2) engine.setPort (kGkS2, on);
    else if (id == ids::ext1) engine.setPort (kExtSw1, on);
    else if (id == ids::ext2) engine.setPort (kExtSw2, on);
    else if (id == ids::expOn) engine.setPort (kPedalPlugged, on);
    else if (id == ids::exp) engine.setPedal (v);
    else if (id == ids::gkVol) engine.setGkVolume (v);
    else if (id == ids::volume) engine.setVolume (v);
    else if (id == ids::gkSel) engine.setGkSelect (v < 0.5f ? Engine::kGuitarOnly : v < 1.5f ? Engine::kMix : Engine::kSynth);
    else if (id == ids::mode || id == ids::trim || id == ids::chords) engine.setInput (notesIn() || chordsIn() ? Engine::kNotes : Engine::InputMode (juce::roundToInt (m_mode->load())), kTrimBase * juce::Decibels::decibelsToGain (m_trim->load()));
    else if (id == ids::match) engine.setToneMatch (on);
    else if (id == ids::pitch) engine.setPatentPitch (on);
    else if (id == ids::dirt) engine.setDirt (on);
    else if (id == ids::octave) splitter.setOctave (v < 0.5f ? NoteSplitter::kAuto : juce::roundToInt (v) - 3);
    else if (id == ids::patch && ! m_syncing)
    {
        m_patchWanted = juce::roundToInt (v);
        sendPatch();
    }
}

void VG8Processor::choosePatch (int n)
{
    auto* q = apvts.getParameter (ids::patch);
    m_syncing = true;
    q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 ((float) n)); q->endChangeGesture();
    m_syncing = false;
    m_patchForce = true;    // also when it is the current one: that brings back the stored sound
    m_patchWanted = n;
    sendPatch();
}

// The unit takes program changes only on its PLAY screen, so an edit screen is left first
void VG8Processor::sendPatch()
{
    int want = m_patchWanted;
    if (want < 0 || ! engine.ready()) return;   // later, when the unit is up
    const juce::SpinLock::ScopedTryLockType l (m_patchLock);
    if (! l.isLocked()) return;
    const double now = m_clock;
    if (want >= engine.patchCount() || m_playTries > 6 || (! m_patchForce && want == engine.listedPatch() && now - m_patchSent > 2000)) { m_patchWanted.compare_exchange_strong (want, -1); m_playTries = 0; return; }
    if (now - m_playPressed < 300) return;
    if (! Pointer::is (engine.panel(), "Play"))
    {
        engine.setButton (kPlay, true); engine.setButton (kPlay, false);
        m_playPressed = now;
        ++m_playTries;
        return;
    }
    m_playTries = 0;
    m_patchForce = false;
    m_patchSent = now;
    m_patchWanted.compare_exchange_strong (want, -1);
    engine.selectPatch (want);
}

void VG8Processor::timerCallback()
{
    changeUnit (Model (juce::roundToInt (apvts.getRawParameterValue (ids::model)->load())));
    sendPatch();
   #if VG8_ROMPLER
    rompler.tick();
   #endif
    latency();
    const auto now = juce::Time::getMillisecondCounter();
    // The unit keeps running while the host sends no audio, so that its panel works
    if (now - m_lastBlock > 200 && ! isNonRealtime())
    {
        const int ms = (int) juce::jlimit (1u, 40u, now - m_lastIdle);
        engine.idle (ms);
        if (engine.ready()) m_clock = m_clock + ms;
        m_lastIdle = now;
    }
    // Patch changes made on the unit show in the host, unless the host has just asked for one
    const int shown = engine.listedPatch();
    if (engine.ready() && m_patchWanted < 0 && shown >= 0 && m_clock - m_patchSent > 2000 && shown != juce::roundToInt (m_patch->load()))
    {
        m_syncing = true;
        auto* q = apvts.getParameter (ids::patch);
        q->setValueNotifyingHost (q->convertTo0to1 ((float) shown));
        m_syncing = false;
    }
}

// --- Audio --------------------------------------------------------------------------------------------------------

bool VG8Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    if (VG8_ROMPLER) return true;
    const int n = l.getMainInputChannels();
    if (n != 1 && n != 2 && n != 6) return false;
    for (int i = 1; i < l.inputBuses.size(); ++i)
        if (l.getNumChannels (true, i) > 2) return false;
    return true;
}

void VG8Processor::prepareToPlay (double rate, int block)
{
    engine.prepare (rate);
    m_silence.assign ((size_t) juce::jmax (block, 1), 0.f);
    m_mono.assign ((size_t) juce::jmax (block, 1), 0.f);
    m_spare = m_silence;
    for (auto& s : m_strings) s.assign (m_silence.size(), 0.f);
    splitter.prepare (rate);
   #if ! VG8_ROMPLER
    m_chordSplitter->prepare (rate);
   #endif
   #if VG8_ROMPLER
    rompler.prepare (rate, (int) m_silence.size(), isNonRealtime());
   #endif
    latency();
}

// MIDI mode sees a chord whole before it takes it apart, the host makes up for the time
void VG8Processor::latency()
{
    int n = engine.latency();
   #if VG8_ROMPLER
    n += rompler.latency();
   #else
    if (notesIn()) n += splitter.latency();
    else if (chordsIn()) n += m_chordSplitter->latency();
   #endif
    if (n != getLatencySamples()) setLatencySamples (n);
}

// MIDI goes to the unit, but what belongs to playing goes to the strings when they are played from MIDI
void VG8Processor::takeMidi (const juce::MidiBuffer& midi)
{
    const bool notes = notesIn();
    if (notes != m_wasNotes) { m_wasNotes = notes; splitter.reset(); }
    for (const auto x : midi)
    {
        const auto m = x.getMessage();
        const bool unit = ! notes || m.isSysEx() || m.isProgramChange() || (m.isController() && (m.getControllerNumber() == 0 || m.getControllerNumber() == 32));
        if (unit) { engine.midiIn (x.data, (size_t) x.numBytes); continue; }
        const int at = x.samplePosition;
        if (m.isNoteOn()) splitter.noteOn (m.getNoteNumber(), at);
        else if (m.isNoteOff()) splitter.noteOff (m.getNoteNumber(), at);
        else if (m.isController() && m.getControllerNumber() == 64) splitter.pedal (m.getControllerValue() >= 64, at);
        else if (m.isPitchWheel()) splitter.bend ((float) (m.getPitchWheelValue() - 8192) / 4096.f, at);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) splitter.allOff (at);
       #if VG8_ROMPLER
        rompler.midi (m, at, splitter.octave());
       #endif
    }
}

void VG8Processor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi)
{
    const juce::ScopedNoDenormals nd;
    m_lastBlock = juce::Time::getMillisecondCounter();
    // An export must not start before the unit is up
    if (isNonRealtime())
        for (int i = 0; i < 1500 && ! engine.ready() && ! m_noSystem; ++i) juce::Thread::sleep (10);
   #if VG8_ROMPLER
    if (isNonRealtime() && ! juce::MessageManager::existsAndIsCurrentThread())
        for (int i = 0; i < 6000 && rompler.busy(); ++i) juce::Thread::sleep (10);
    rompler.setPlayHead (getPlayHead());
   #endif

    sendPatch();
    const bool notes = notesIn(), chords = ! notes && chordsIn();
    if (chords != m_wasChords) { m_wasChords = chords; if (chords) m_chordSplitter->reset(); }

    const int total = buf.getNumSamples();
    auto main = getBusBuffer (buf, ! VG8_ROMPLER, 0);
    const bool hex = ! notes && juce::roundToInt (m_mode->load()) == Engine::kHex;
    for (int at = 0; at < total;)
    {
        const int n = juce::jmin (total - at, (int) m_silence.size());
        m_midi.clear();
        m_midi.addEvents (midi, at, n, -at);
        takeMidi (m_midi);
        const float* in[6];
        std::fill (in, in + 6, m_silence.data());
        if (! hex)
        {
            const int ch = VG8_ROMPLER ? 0 : juce::jmin (2, main.getNumChannels());
            std::fill (m_mono.begin(), m_mono.end(), 0.f);
            for (int c = 0; c < ch; ++c) juce::FloatVectorOperations::addWithMultiply (m_mono.data(), main.getReadPointer (c, at), 1.f / (float) juce::jmax (1, ch), n);
            in[0] = m_mono.data();
            if (notes || chords)
            {
                float* s[6];
                for (int c = 0; c < 6; ++c) in[c] = s[c] = m_strings[(size_t) c].data();
               #if VG8_ROMPLER
                rompler.process (s, n);
                for (int c = 0; c < 6; ++c) juce::FloatVectorOperations::add (m_mono.data(), s[c], n);
                float* none[6];
                std::fill (none, none + 6, m_spare.data());
                splitter.process (m_mono.data(), none, n);
               #else
                if (chords) m_chordSplitter->process (m_mono.data(), s, n); else splitter.process (m_mono.data(), s, n);
               #endif
            }
        }
        else if (main.getNumChannels() >= 6)
            for (int c = 0; c < 6; ++c) in[c] = main.getReadPointer (c, at);
        else
            for (int b = 0; b < juce::jmin (3, getBusCount (true)); ++b)
            {
                auto bus = getBusBuffer (buf, true, b);
                for (int c = 0; c < juce::jmin (2, bus.getNumChannels()); ++c) in[b * 2 + c] = bus.getReadPointer (c, at);
            }
        // The engine reads each input sample before it writes the output sample, but strings 1 and 2 share memory with the output
        float l[256], r[256];
        for (int k = 0; k < n; k += 256)
        {
            const int m = juce::jmin (256, n - k);
            const float* p[6];
            for (int c = 0; c < 6; ++c) p[c] = in[c] + k;
            engine.process (p, l, r, m);
            buf.copyFrom (0, at + k, l, m);
            if (buf.getNumChannels() > 1) buf.copyFrom (1, at + k, r, m);
        }
        at += n;
    }
    midi.clear();
    if (engine.ready()) m_clock = m_clock + total * 1000. / juce::jmax (1., getSampleRate());
    for (int c = 2; c < buf.getNumChannels(); ++c) buf.clear (c, 0, total);

    // MIDI OUT: whole messages only
    for (const uint8_t b : engine.takeMidiOut())
    {
        if (b >= 0xf8) { midi.addEvent (juce::MidiMessage (b), 0); continue; }
        if (b >= 0x80 && b != 0xf7) m_sysex.clear();
        if (m_sysex.empty() && b < 0x80) continue;
        m_sysex.push_back (b);
        const auto st = m_sysex[0];
        const bool done = st == 0xf0 ? b == 0xf7 : (int) m_sysex.size() == juce::MidiMessage::getMessageLengthFromFirstByte (st);
        if (done)
        {
            midi.addEvent (m_sysex.data(), (int) m_sysex.size(), juce::jmax (0, total - 1));
            if (st == 0xf0) m_sysex.clear(); else m_sysex.resize (1);   // running status
        }
    }
}

// --- State --------------------------------------------------------------------------------------------------------

void VG8Processor::getStateInformation (juce::MemoryBlock& out)
{
    auto tree = apvts.copyState();
    const auto put = [&] (const char* name, const std::vector<uint8_t>& v)
    {
        if (v.empty()) { tree.removeProperty (name, nullptr); return; }
        juce::MemoryOutputStream packed;
        {
            juce::GZIPCompressorOutputStream z (packed, 6);
            z.write (v.data(), v.size());
        }
        tree.setProperty (name, packed.getMemoryBlock(), nullptr);
    };
    const Model u = m_unit;
    put ("unit", memory (u));
    put ("other", memory (u == Model::ex ? Model::vg8 : Model::ex));
    tree.setProperty ("othercard", m_otherCard.getFullPathName(), nullptr);
    tree.setProperty ("card", cardFile.getFullPathName(), nullptr);
    tree.setProperty ("found", splitter.found(), nullptr);     // the octave of the sound, so that the first chord is right next time
   #if VG8_ROMPLER
    rompler.save (tree);
   #endif
    juce::MemoryOutputStream o (out, false);
    tree.writeToStream (o);
}

void VG8Processor::setStateInformation (const void* d, int n)
{
    auto tree = juce::ValueTree::readFromData (d, (size_t) n);
    if (! tree.hasType ("VG8")) return;
    const auto get = [&] (const char* name)
    {
        std::vector<uint8_t> v;
        if (auto* m = tree[name].getBinaryData())
        {
            juce::MemoryInputStream in (*m, false);
            juce::GZIPDecompressorInputStream z (in);
            juce::MemoryBlock b;
            z.readIntoMemoryBlock (b, 1 << 20);
            v.assign (static_cast<const uint8_t*> (b.getData()), static_cast<const uint8_t*> (b.getData()) + b.getSize());
        }
        tree.removeProperty (name, nullptr);
        return v;
    };
    auto unit = get ("unit"), other = get ("other");
    const juce::String oc = tree["othercard"].toString();
    m_otherCard = oc.isEmpty() ? juce::File() : juce::File (oc);
    tree.removeProperty ("othercard", nullptr);
    const juce::String card = tree["card"].toString();
    cardFile = card.isEmpty() ? juce::File() : juce::File (card);
    tree.removeProperty ("card", nullptr);
    splitter.setFound ((int) tree.getProperty ("found", 0));
    tree.removeProperty ("found", nullptr);
   #if VG8_ROMPLER
    rompler.restore (tree);
   #endif
    m_syncing = true;   // the unit comes back on its patch by itself
    apvts.replaceState (tree);
    m_syncing = false;
    // A switch held down in the moment of saving must not stay down
    for (auto* id : { ids::foot[0], ids::foot[1], ids::foot[2], ids::foot[3], ids::bankDown, ids::bankUp, ids::s1, ids::s2 })
        if (auto* p = apvts.getParameter (id); p->getValue() > 0) p->setValueNotifyingHost (0);
    pushAll();
    m_patchWanted = -1;
    stopThread (20000);
    auto* mp = apvts.getParameter (ids::model);
    const Model u = ! unit.empty() ? Engine::stateModel (unit) : Model (juce::roundToInt (apvts.getRawParameterValue (ids::model)->load()));
    if (! unit.empty()) mp->setValueNotifyingHost (mp->convertTo0to1 ((float) (int) u));     // sets from before there were two units have no such parameter
    {
        const juce::ScopedLock l (m_memoryLock);
        if (unit.empty()) unit = memory (u);
        m_unit = u;
        m_memory[(int) u] = std::move (unit);
        m_memory[1 - (int) u] = std::move (other);
        m_loaded = false;
    }
    engine.off();
    m_noSystem = false;
    boot();
}

juce::AudioProcessorEditor* VG8Processor::createEditor() { return new VG8Editor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VG8Processor(); }
