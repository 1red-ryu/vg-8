// The processor of all module plugins. VG8M_ID says which one; everything about it is in Defs.h.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Presets.h"

class ModuleProcessor final : public juce::AudioProcessor, private juce::Thread
{
public:
    ModuleProcessor();
    ~ModuleProcessor() override;
    const juce::String getName() const override { return JucePlugin_Name; }
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { render (b, true); }
    juce::AudioProcessorParameter* getBypassParameter() const override { return state.getParameter ("bypass"); }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    const vg8m::Def def;
    juce::AudioProcessorValueTreeState state;

    vg8m::Now now() const;                          // what the parameters say
    int value (int p) const { return juce::roundToInt (m_raw[(size_t) p]->load()); }
    juce::RangedAudioParameter& par (int p) const { return *state.getParameter (def.params[(size_t) p].id); }
    void set (int p, int v);                        // message thread, as one gesture
    void choose (int p, int v);                     // the same from the panel: brings the example settings of a model along
    void setUnit (int u);
    // The factory patches of the unit in use, as far as they have something for this module. Message thread
    using PresetList = std::shared_ptr<const std::vector<vg8m::Preset>>;
    PresetList presets() const { const juce::ScopedLock l (m_messageLock); return m_presets[(size_t) now().unit]; }
    int preset() const;                             // the one chosen last on this unit, -1: none
    bool edited() const;                            // it is not as it was any more
    void choosePreset (int index);
    int unit() const { return juce::roundToInt (m_unitPar->load()); }
    bool hasStrings() const { return def.input == vg8m::kStrings || def.input == vg8m::kNotes; }
    enum Status { kRunning, kStarting, kNoFiles };
    Status status() const { return m_status; }
    juce::String message() const { const juce::ScopedLock l (m_messageLock); return m_message; }
    juce::String install (const juce::Array<juce::File>&);      // an error or nothing
    vg8::Remote& remote() { return m_remote; }
    vg8::Engine& engine() { return m_engine; }

private:
    void run() override;
    void start (int unit);
    void readPresets (const std::vector<std::vector<uint8_t>>& files);
    void push();
    int inputMode (const vg8m::Now&) const;
    void render (juce::AudioBuffer<float>&, bool bypassed);
    static juce::AudioProcessorValueTreeState::ParameterLayout layout (const vg8m::Def&);
    static BusesProperties buses (const vg8m::Def&);

    vg8::Engine m_engine;
    vg8::Remote m_remote { m_engine };
    std::vector<std::atomic<float>*> m_raw;
    std::atomic<float>*m_unitPar, *m_in, *m_out, *m_bypass, *m_input = nullptr;
    std::atomic<int> m_modeWanted { vg8::Engine::kDirect };
    std::atomic<int> m_mode { -1 };
    std::atomic<Status> m_status { kStarting };
    std::atomic<bool> m_again { false }, m_silent { true };
    std::atomic<juce::uint32> m_lastBlock { 0 };
    juce::CriticalSection m_messageLock;
    juce::String m_message;
    std::array<PresetList, 2> m_presets { std::make_shared<const std::vector<vg8m::Preset>>(), std::make_shared<const std::vector<vg8m::Preset>>() };

    float m_gate = 0, m_on = 1, m_inNow = 1, m_outNow = 1;
    std::vector<float> m_dry;
    size_t m_dryPos = 0;
    int m_latency = 0;
};
