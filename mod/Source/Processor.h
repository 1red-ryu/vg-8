#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../../core/analog.h"
#include "ModCore.h"

class ModProcessor final : public juce::AudioProcessor
{
public:
    ModProcessor();
    const juce::String getName() const override { return "VG-8 Mod"; }
    void prepareToPlay (double rate, int block) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { run (b, true); }
    juce::AudioProcessorParameter* getBypassParameter() const override { return state.getParameter ("bypass"); }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    vg8mod::Params params() const;
    bool ex() const { return state.getRawParameterValue ("unit")->load() > 0.5f; }
    std::vector<int> types() const;                 // what this unit has, in the order of its TYPE list
    static const char* typeName (int type);
    void setType (int type);
    juce::AudioProcessorValueTreeState state;
    std::atomic<int> lfo { 0 };     // LFO position for the display, 24 bit

private:
    void run (juce::AudioBuffer<float>&, bool bypassed);
    void tick (float x, float* out);    // one 32 kHz sample

    vg8mod::Core m_core;
    vg8mod::Coefs m_target, m_now;
    vg8mod::Params m_params;
    std::array<float, 12> m_glide {};
    bool m_settled = false;
    int m_type = vg8mod::kStCho;
    float m_wet = 1, m_on = 1;      // fades: effect inside the 32 kHz part (type change), whole plugin (bypass)
    float m_onStep = 0.002f;

    vg8::SincReader<1> m_in;
    vg8::SincReader<2> m_out;
    double m_ratio = 1.5;           // host samples per 32 kHz sample
    int64_t m_t = 0, m_n = 0;
    int m_latency = 0;
    std::vector<float> m_dry;
    size_t m_dryPos = 0;
};
