// ModShot <folder> : pictures of the editor for every type, and a check that its controls work. Opens no window.
#include "Processor.h"
#include "Editor.h"
#include "Lcd.h"
#include "../../gui/LinkCheck.h"
int main (int argc, char** argv)
{
    if (argc < 2) return 2;
    juce::ScopedJuceInitialiser_GUI init;
    ModProcessor p;
    p.prepareToPlay (48000, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
    static const char* const names[] = { "DIM-CHO", "TWIN-CHO", "ST-CHO", "A-PHASER", "M-PHASER", "TREMOLO", "FLANGER" };
    int fail = 0;
    for (int t = 0; t < 7; ++t)
    {
        if (t == 6) p.state.getParameter ("unit")->setValueNotifyingHost (1);
        juce::Button* w = nullptr;
        for (auto* c : ed->getChildren()) if (auto* x = dynamic_cast<juce::Button*> (c)) if (x->getName() == names[t]) w = x;
        if (w == nullptr) { printf ("FAIL no button %s\n", names[t]); return 1; }
        w->onClick();
        for (auto [id, v] : { std::pair { "mphase", 50.f }, { "freq", 35.f }, { "level", 70.f }, { "reso", 70.f }, { "depth", 60.f } }) { auto* q = p.state.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
        for (int n = 0; n < 120; ++n) { b.clear(); p.processBlock (b, m); }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
        int rows = 0; for (auto* c : ed->getChildren()) rows += dynamic_cast<juce::Slider*> (c) != nullptr && c->isVisible();
        const bool ok = p.params().type == (t == 6 ? 8 : t + 1); fail += ! ok;
        printf ("%s  %s, %d knobs\n", ok ? "PASS" : "FAIL", names[t], rows);
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.f);
        juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1])).getChildFile ("mod-" + juce::String (names[t]).toLowerCase() + ".png"));
        out.deleteFile(); juce::FileOutputStream o (out); juce::PNGImageFormat().writeImageToStream (img, o);
    }
    fail += checkLinks (*ed);
    // The classic view on both units
    p.state.state.setProperty ("view", 1, nullptr);
    LcdPage* lcd = nullptr;
    for (auto* c : ed->getChildren()) if (auto* x = dynamic_cast<LcdPage*> (c)) lcd = x;
    const auto mouse = [&] (juce::Point<float> at, juce::Point<float> to, int clicks = 1) { const auto now = juce::Time::getCurrentTime(); const auto src = juce::Desktop::getInstance().getMainMouseSource();
        return juce::MouseEvent (src, to, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, lcd, lcd, now, at, now, clicks, at != to); };
    for (int unit = 0; unit < 2; ++unit)
    {
        p.state.getParameter ("unit")->setValueNotifyingHost ((float) unit);
        for (int t : p.types())
        {
            p.setType (t);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (80);
            int bad = ! lcd->isVisible(), n = 0;
            for (int page = 0; page < (lcd->pages() ? 2 : 1); ++page)
            {
                if (page) lcd->turnPage();
                for (const auto& k : LcdPage::knobs (t, unit != 0, page))
                {
                    auto& q = *p.state.getParameter (k.id);
                    q.setValueNotifyingHost (0.3f);
                    const float was = q.getValue();
                    const auto a = lcd->place (k.id);
                    lcd->mouseDown (mouse (a, a)); lcd->mouseDrag (mouse (a, a.translated (0, -20))); lcd->mouseUp (mouse (a, a));
                    const float up = q.getValue();
                    juce::MouseWheelDetails w { 0, -0.2f, false, false, false };
                    lcd->mouseWheelMove (mouse (a, a), w);
                    const float down = q.getValue();
                    lcd->mouseDoubleClick (mouse (a, a, 2));
                    const bool ok = up > was + 0.05f && down < up && down > was && std::abs (q.getValue() - q.getDefaultValue()) < 1e-4f;
                    if (! ok) printf ("  %s: %.3f, dragged %.3f, wheel %.3f, double click %.3f\n", k.id, was, up, down, q.getValue());
                    bad += ! ok; ++n;
                    q.setValueNotifyingHost (0.6f);
                }
                juce::MessageManager::getInstance()->runDispatchLoopUntil (80);
                const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.f);
                juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1])).getChildFile ("classic-" + juce::String (unit ? "ex-" : "") + juce::String (ModProcessor::typeName (t)).toLowerCase() + (page ? "2" : "") + ".png"));
                out.deleteFile(); juce::FileOutputStream o (out); juce::PNGImageFormat().writeImageToStream (img, o);
            }
            fail += bad;
            printf ("%s  classic %s %s: %d knobs\n", bad ? "FAIL" : "PASS", unit ? "VG-8EX" : "VG-8", ModProcessor::typeName (t), n);
        }
    }
    // A flanger set on the EX must not play on the VG-8, and comes back with the EX
    p.setType (vg8mod::kFlanger); p.state.getParameter ("unit")->setValueNotifyingHost (0);
    const bool a = p.params().type == vg8mod::kStCho; p.state.getParameter ("unit")->setValueNotifyingHost (1);
    const bool ok = a && p.params().type == vg8mod::kFlanger; fail += ! ok; printf ("%s  no FLANGER on the VG-8\n", ok ? "PASS" : "FAIL");
    return fail;
}
