// Shot <folder> : pictures of the editor in both views, and a check that its controls work. Opens no window. One per module.
#include "Processor.h"
#include "Editor.h"
#include "Lcd.h"
#include "PresetBrowser.h"
#include "../../gui/LinkCheck.h"
int main (int argc, char** argv)
{
    if (argc < 2) return 2;
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File dir (juce::String (argv[1]).replaceCharacter ('/', '\\'));
    ModuleProcessor p;
    const auto& def = p.def;
    p.prepareToPlay (48000, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto* own = dynamic_cast<ModuleEditor*> (ed.get());
    int fail = 0;
    const auto wait = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    const auto check = [&] (bool ok, const juce::String& s) { if (! ok) printf ("FAIL  %s: %s\n", def.id.c_str(), s.toRawUTF8()); fail += ! ok; };
    const auto shot = [&] (const juce::String& n) { own->refresh(); const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.f); auto f = dir.getChildFile (juce::String (def.id) + "-" + n + ".png"); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (img, o); };
    for (int i = 0; i < 100 && p.status() != ModuleProcessor::kRunning; ++i) wait (50);
    check (p.status() == ModuleProcessor::kRunning, "does not start");
    ModuleLcd* lcd = nullptr;
    for (auto* c : ed->getChildren()) if (auto* x = dynamic_cast<ModuleLcd*> (c)) lcd = x;
    int tried = 0, presets = 0;
    for (int unit = def.exOnly ? 1 : 0; unit < 2; ++unit)
    {
        p.setUnit (unit);
        wait (300);
        // Every word of every list with the mouse
        p.state.state.setProperty ("view", 0, nullptr);
        own->refresh();
        shot (juce::String (unit ? "ex" : "v"));
        fail += checkLinks (*ed);
        // The presets: every one must bring its values, the search must find by name and by sound
        {
            const auto l = p.presets();
            check (! l->empty(), "no presets");
            int wrong = 0;
            for (int i = 0; i < (int) l->size(); ++i) { p.choosePreset (i); wrong += p.preset() != i || p.edited(); }
            check (wrong == 0, juce::String (wrong) + " presets do not arrive");
            presets += (int) l->size();
            own->browse (true);
            wait (60);
            auto& b = own->browser();
            const auto& some = (*l)[l->size() / 2];
            b.search (some.name);
            check (b.found() >= 1 && b.found() < 6, "search by name finds " + juce::String (b.found()));
            const auto now = juce::Time::getCurrentTime();
            const auto at = b.row (0).getCentre().toFloat();
            const juce::MouseEvent ev (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &b, &b, now, at, now, 1, false);
            p.choosePreset (0);
            b.mouseDown (ev);
            check ((*l)[(size_t) juce::jmax (0, p.preset())].name.find (some.name) != std::string::npos, "click in the list");
            b.search ("nothing like this");
            check (b.found() == 0, "search finds what is not there");
            b.search ({});
            check (b.found() == (int) l->size(), "the whole list");
            shot (juce::String ("browser-") + (unit ? "ex" : "v"));
            own->stepPreset (1);
            const int k = p.preset();
            own->stepPreset (-1);
            check (p.preset() == k - 1, "the arrows");
            // what is saved comes back
            juce::MemoryBlock m;
            p.getStateInformation (m);
            const int was = p.preset();
            p.choosePreset (0);
            p.setStateInformation (m.getData(), (int) m.getSize());
            check (p.preset() == was && ! p.edited(), "state with a preset");
            own->browse (false);
        }
        const int list = def.model >= 0 ? def.model : def.find ("type") >= 0 ? def.find ("type") : def.find ("model");
        const int kinds = list >= 0 ? (int) def.params[(size_t) list].text.size() : 1;
        for (int t = 0; t < kinds; ++t)
        {
            if (list >= 0) { if (! def.params[(size_t) list].has (unit, t)) continue; p.choose (list, t); }
            p.state.state.setProperty ("view", 0, nullptr);
            own->refresh();
            int over = 0;
            for (auto* c : ed->getChildren()) if (c->isVisible() && c->getBounds().getBottom() > ed->getHeight() + 1) ++over;
            check (over == 0, "controls below the window for " + juce::String (t));
            if (unit == 1 && kinds > 1 && kinds < 15) shot ("ex-" + juce::String (t));
            p.state.state.setProperty ("view", 1, nullptr);
            own->refresh();
            for (int page = 0; page < juce::jmax (1, lcd->pages()); ++page)
            {
                if (page) lcd->turnPage();
                own->refresh();
                if (unit == 1 && (t < 3 || kinds < 9)) shot ("classic-" + juce::String (t) + "-" + juce::String (page));
                const auto items = lcd->items();
                for (const auto& i : items)
                {
                    const auto& q = def.params[(size_t) i.param];
                    if (q.words) continue;
                    const auto at = lcd->middle (i);
                    const auto now = juce::Time::getCurrentTime();
                    const auto ev = [&] (juce::Point<float> to, int clicks = 1) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), to, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, lcd, lcd, now, at, now, clicks, to != at); };
                    const int last = (int) q.text.size() - 1;
                    p.set (i.param, last / 3);
                    lcd->mouseDown (ev (at)); lcd->mouseDrag (ev (at.translated (0, -40))); lcd->mouseUp (ev (at));
                    const int up = p.value (i.param);
                    lcd->mouseWheelMove (ev (at), { 0, -0.2f, false, false, false });
                    const int down = p.value (i.param);
                    lcd->mouseDoubleClick (ev (at, 2));
                    check (up > last / 3 && down == up - 1 && p.value (i.param) == q.def, juce::String (q.id) + " with the mouse on the display: " + juce::String (up) + " " + juce::String (down) + " " + juce::String (p.value (i.param)));
                    ++tried;
                }
            }
        }
    }
    printf ("%s  %s: %d knobs worked with the mouse, %d presets, window %d x %d\n", fail ? "FAIL" : "PASS", def.id.c_str(), tried, presets, ed->getWidth(), ed->getHeight());
    return fail != 0;
}
