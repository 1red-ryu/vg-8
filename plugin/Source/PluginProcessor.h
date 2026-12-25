#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "../../core/chords.h"
#include "../../core/engine.h"
#include "../../core/notesplit.h"
#ifndef VG8_ROMPLER
 #define VG8_ROMPLER 0      // 1: the instrument VG-8 Rompler, which plays another instrument plugin into the strings
#endif
#if VG8_ROMPLER
 #include "RomplerHost.h"
#endif

namespace ids
{
    inline constexpr const char *volume = "volume", *gkVol = "gkvol", *gkSel = "gksel", *s1 = "s1", *s2 = "s2", *exp = "exp",
        *expOn = "expon", *ext1 = "ext1", *ext2 = "ext2", *mode = "mode", *trim = "trim", *patch = "patch", *bankDown = "bankdown", *bankUp = "bankup",
        *model = "model", *match = "match", *octave = "octave", *chords = "chords", *pitch = "pitch", *dirt = "dirt";
    inline constexpr const char* foot[4] = {"foot1", "foot2", "foot3", "foot4"};
}

class VG8Processor final : public juce::AudioProcessor,
                           private juce::AudioProcessorValueTreeState::Listener,
                           private juce::Timer,
                           private juce::Thread
{
public:
    VG8Processor();
    ~VG8Processor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return VG8_ROMPLER ? "VG-8 Rompler" : "VG-8"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 10.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Files. Message thread.
    static juce::File folder();         // Documents\VG-8
    static juce::File systemFolder();   // where the system files are; those of the VG-8EX in a folder EX inside it
    struct Installed { bool ok; juce::String text; };
    Installed installSystem (const juce::Array<juce::File>&);    // of either unit or both: checks, copies, starts
    bool sendDump (const juce::File&);  // a .syx or .mid patch dump into MIDI IN
    void restart (uint32_t holdButtons = 0);    // power off and on, with buttons held down
    void saveAsDefault();
    bool insertCard (const juce::File&);
    void newCard();

    enum class Status { starting, running, noSystem };
    Status status() const { return m_noSystem ? Status::noSystem : engine.ready() ? Status::running : Status::starting; }
    juce::String message() const { const juce::ScopedLock l (m_messageLock); return m_message; }

    // MIDI input mode: the notes say which string each part of the sound belongs to. In VG-8 Rompler only the octave is taken from it
    static constexpr int kMidiInput = 3;    // of the Input parameter
    bool notesIn() const { return m_mode == nullptr || juce::roundToInt (m_mode->load()) == kMidiInput; }
    vg8::NoteSplitter splitter;
    // GUITAR with CHORDS on: the notes are found in the sound itself
    bool chordsIn() const { return m_mode != nullptr && juce::roundToInt (m_mode->load()) == vg8::Engine::kGuitar && m_chords->load() > 0.5f; }
   #if VG8_ROMPLER
    RomplerHost rompler;
   #endif

    vg8::Engine engine;
    juce::AudioProcessorValueTreeState apvts;
    juce::File cardFile;    // written on Save card

    // Which unit is on. Message thread. Each keeps its own memory.
    vg8::Model unit() const { return m_unit; }
    void setUnit (vg8::Model);
    static juce::String unitName (vg8::Model m) { return m == vg8::Model::ex ? "VG-8EX" : "VG-8"; }
    static juce::String versionName (vg8::Model m) { return m == vg8::Model::ex ? "VG-8EX v1.01" : "VG-8 v1.04"; }
    void choosePatch (int);     // leaves an edit screen first. Message thread
    static juce::String patchNumber (int, bool longForm = false);  // "UA34" or "USER A34"

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    static std::vector<std::vector<uint8_t>> readSystem (const juce::Array<juce::File>&);
    void parameterChanged (const juce::String&, float) override;
    void timerCallback() override;
    void run() override;
    void boot();
    void pushAll();
    void sendPatch();
    void takeMidi (const juce::MidiBuffer&);
    void latency();

    std::atomic<float>* m_mode = nullptr; std::atomic<float>* m_chords = nullptr; std::atomic<float>* m_trim; std::atomic<float>* m_patch;
    static juce::File defaultMemory (vg8::Model m) { return folder().getChildFile (m == vg8::Model::ex ? "Default memory EX.vg8" : "Default memory.vg8"); }
    std::vector<uint8_t> memory (vg8::Model);
    void changeUnit (vg8::Model);

    std::atomic<bool> m_noSystem { false };
    std::atomic<juce::uint32> m_lastBlock { 0 }, m_lastIdle { 0 };
    std::atomic<int> m_patchWanted { -1 };
    std::atomic<bool> m_patchForce { false };
    std::atomic<double> m_clock { 0 };      // milliseconds the unit has been running
    std::atomic<double> m_patchSent { -1e9 };
    double m_playPressed = -1e9;
    int m_playTries = 0;
    juce::SpinLock m_patchLock;
    std::atomic<vg8::Model> m_unit { vg8::Model::vg8 };
    juce::CriticalSection m_memoryLock;
    std::vector<uint8_t> m_memory[2];       // of the unit that is off, or that has not started yet
    bool m_loaded = false;                  // the engine has taken over m_memory[m_unit]
    juce::File m_otherCard;
    std::atomic<bool> m_syncing { false };
    juce::CriticalSection m_messageLock;
    juce::String m_message;
    std::vector<float> m_silence, m_mono, m_spare;
    std::array<std::vector<float>, 6> m_strings;
    const std::unique_ptr<vg8::ChordSplitter> m_chordSplitter = std::make_unique<vg8::ChordSplitter>();    // large
    bool m_wasNotes = false, m_wasChords = false;
    juce::MidiBuffer m_midi;
    std::vector<uint8_t> m_sysex;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VG8Processor)
};
