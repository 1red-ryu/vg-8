// GuiCost <look 0 1 2> <classic 0|1> [scale] : processor time of the thread that draws, in percent of one core.
// At rest, and with a guitar playing (string lamps move). Needs VG8_LOOK_FILE.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <windows.h>
#include <thread>
static double cpu() { FILETIME c, e, k, u; GetThreadTimes (GetCurrentThread(), &c, &e, &k, &u); const auto s = [] (FILETIME t) { return (double) (((unsigned long long) t.dwHighDateTime << 32) | t.dwLowDateTime) * 1e-7; }; return s (k) + s (u); }
int main (int argc, char** argv)
{
    if (argc < 3) return 2;
    juce::ScopedJuceInitialiser_GUI init;
    VG8Processor p;
    p.prepareToPlay (48000, 512);
    p.apvts.state.setProperty ("view", atoi (argv[2]) ? "classic" : "mouse", nullptr);
    for (int i = 0; i < 500 && p.status() == VG8Processor::Status::starting; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
    std::atomic<bool> stop { false }, sound { true };
    std::thread audio ([&]     // in real time
    {
        juce::AudioBuffer<float> b (6, 512); juce::MidiBuffer m; int t = 0;
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        for (int n = 0; ! stop; ++n)
        {
            for (int i = 0; i < 512; ++i, ++t) for (int ch = 0; ch < 6; ++ch) b.setSample (ch, i, sound ? 0.4f * (float) (std::sin (t * 0.0259) * std::exp (-(t % 24000) / 9000.0)) : 0.f);
            p.processBlock (b, m); m.clear();
            juce::Thread::sleep (juce::jmax (1, (int) (t0 + n * 512 / 48.0 - juce::Time::getMillisecondCounterHiRes())));
        }
    });
    int drawn = 0;
    const auto run = [&] (double sec, bool on)
    {
        sound = on;
        juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
        const int d = vg8skin::g_drawn;
        const double c = cpu(), t0 = juce::Time::getMillisecondCounterHiRes();
        juce::MessageManager::getInstance()->runDispatchLoopUntil ((int) (sec * 1000));
        const double real = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000;
        drawn = juce::roundToInt ((vg8skin::g_drawn - d) / real);
        return (cpu() - c) / real * 100;
    };
    const double o0 = juce::Time::getMillisecondCounterHiRes();
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    const float s = argc > 3 ? (float) atof (argv[3]) : 1.f;
    ed->setSize ((int) (VG8Editor::kW * s), (int) (VG8Editor::kH * s));
    ed->addToDesktop (0); ed->setVisible (true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    const double open = juce::Time::getMillisecondCounterHiRes() - o0;
    run (1, true);
    const double c1 = run (8, true); const int d1 = drawn; const double c2 = run (8, false);
    printf ("look %s, %s, x%.1f: playing %.1f %% of a core (%d pictures a second), at rest %.1f %% (%d); opens in %.0f ms\n", argv[1], atoi (argv[2]) ? "classic" : "mouse", s, c1, d1, c2, drawn, open);
    stop = true; audio.join();
    ed.reset();
    return 0;
}
