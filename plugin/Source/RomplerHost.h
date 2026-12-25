#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "../../core/strings.h"

// An instrument plugin loaded six times, a copy for each string. The user sees the first one; the others follow it.
class RomplerHost final : private juce::AudioProcessorListener
{
public:
    static constexpr int kStrings = 6;
    struct Entry { juce::String name, vendor; juce::File file; };

    RomplerHost();
    ~RomplerHost() override;

    // Message thread
    static const std::vector<Entry>& instruments();     // what FL Studio's plugin database lists, otherwise all VST3 files
    juce::String load (const juce::File&);              // returns an error text or nothing
    void unload();
    bool loaded() const { return m_copies > 0; }
    juce::String name() const { return m_name; }        // also of one that could not be found
    juce::String problem() const { return m_problem; }
    int copies() const { return m_copies; }
    void openWindow (juce::Component* over);
    void closeWindow();
    bool windowOpen() const { return m_window != nullptr; }
    void tick();                                        // 30 times a second: loads the copies, keeps them alike
    juce::AudioPluginInstance* copy (int i) const { return m_slot[(size_t) i].plugin.get(); }

    // With the project
    void save (juce::ValueTree&);
    void restore (juce::ValueTree&);                    // any thread; takes the properties out
    bool busy() const { return m_busy; }                // still loading

    // Audio
    void prepare (double rate, int block, bool offline);
    void setPlayHead (juce::AudioPlayHead*);
    int latency() const { return m_latency; }
    void midi (const juce::MidiMessage&, int at, int octave);   // in order, before process()
    void process (float* const* strings, int n);        // a whole block: at most what prepare() said

private:
    class Window;
    struct Slot
    {
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        juce::CriticalSection lock;                     // the audio thread only tries it, the string is silent meanwhile
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> audio;
        int idle = 0;                                   // samples without a sound or an event; it is left out after a while
    };
    static juce::File binary (const juce::File&);
    juce::String describe (const juce::File&, const juce::String& id);
    std::unique_ptr<juce::AudioPluginInstance> make (juce::String& error);
    juce::String first();
    void next();
    void compare();
    void flush();
    static juce::MemoryBlock stateOf (juce::AudioProcessor& p) { juce::MemoryBlock b; p.getStateInformation (b); return b; }
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override;
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override { m_dirty = true; m_changed = juce::Time::getMillisecondCounter(); }

    juce::VST3PluginFormat m_format;
    juce::PluginDescription m_what;
    juce::String m_name, m_id, m_problem;
    juce::File m_file;
    juce::MemoryBlock m_state;                          // what the copies were last given
    std::array<Slot, kStrings> m_slot;
    std::atomic<int> m_copies { 0 }, m_latency { 0 };
    std::atomic<bool> m_busy { false }, m_dirty { false }, m_wake { false }, m_open { false };
    std::atomic<juce::uint32> m_changed { 0 };
    juce::uint32 m_compared = 0;
    int m_pause = 1500;                                 // between looks at the state while its window is open
    bool m_restless = false;                            // its state is never the same twice
    double m_rate = 48000;
    int m_block = 512;
    bool m_offline = false;

    juce::CriticalSection m_wantLock;
    struct Want { bool yes = false; juce::String file, id, name; juce::MemoryBlock state; } m_want;

    vg8::StringPlayer m_player;
    vg8::StringPlayer::Note m_chord[vg8::StringPlayer::kMaxBatch];
    int m_notes = 0;
    juce::uint8 m_channel[kStrings][128] {};
    std::unique_ptr<Window> m_window;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RomplerHost)
};
