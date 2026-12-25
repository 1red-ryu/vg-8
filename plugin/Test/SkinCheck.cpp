// SkinCheck : the memory of the looks and the counter of use, with two plugins side by side. Needs VG8_LOOK_FILE (a new file).
#include <juce_gui_basics/juce_gui_basics.h>
#include "../../gui/Skin.h"
static int fails = 0;
static void check (bool ok, const juce::String& t) { printf ("%s  %s\n", ok ? "PASS" : "FAIL", t.toRawUTF8()); fails += ! ok; }
int main()
{
    using namespace juce; using namespace vg8skin;
    ScopedJuceInitialiser_GUI init;
    const auto f = Shared::file();
    if (SystemStats::getEnvironmentVariable ("VG8_LOOK_FILE", {}).isEmpty() || f.exists()) { printf ("set VG8_LOOK_FILE to a file that is not there yet\n"); return 2; }
    const auto wait = [] (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    {
        Shared a, b;
        struct Heard : ChangeListener { int n = 0; void changeListenerCallback (ChangeBroadcaster*) override { ++n; } } heard;
        b.addChangeListener (&heard);
        check (a.look() == kFilm && ! a.classic() && a.age() == 0, "the first start: film, mouse view, as new");
        a.setLook (kLight); wait (1300);
        check (b.look() == kLight && heard.n == 1, "the other plugin follows within a second");
        b.setLook (kPlain); a.setWearMode (3); a.setClassic (true); wait (1300);
        check (a.look() == kPlain && b.age() == 1.f, "and back, together with the wear");
        b.removeChangeListener (&heard);
    }
    { Shared c; check (c.look() == kPlain && c.classic() && c.wearMode() == 3, "a plugin loaded later starts with the last look and view"); }

    // the counter
    StringPairArray s;
    Time t (2027, 0, 10, 12, 0, 0);
    int n = 0;
    for (int i = 0; i < 60; ++i) { n += Shared::addMinute (s, t + RelativeTime::minutes (i)); n += Shared::addMinute (s, t + RelativeTime::minutes (i) + RelativeTime::seconds (5)); }
    check (n == 60 && s["minutes"] == "60", "two plugins for an hour are one hour: " + s["minutes"] + " minutes");
    for (int i = 60; i < 600; ++i) Shared::addMinute (s, t + RelativeTime::minutes (i));
    check (s["minutes"] == "180", "ten hours in one day count three: " + s["minutes"]);
    double hours[] = { 7, 30, 90, 180, 365 }; String l;
    for (double h : hours) l << roundToInt (Shared::ageOf (h) * 100) << " ";
    check (Shared::ageOf (7) < 0.1f && Shared::ageOf (90) > 0.5f && Shared::ageOf (365) < 1.f, "an hour a day for a week, 1, 3, 6, 12 months: " + l + "%");
    StringArray k { "look=0", "wear=0", "minutes=5400", "something=else" };
    f.replaceWithText (k.joinIntoString ("\n"));
    { Shared d; check (std::abs (d.age() - Shared::ageOf (90)) < 1e-6f, "90 hours from the file"); d.setLook (kLight); }
    check (f.loadFileAsString().contains ("minutes=5400") && f.loadFileAsString().contains ("something=else"), "changing the look keeps the rest of the file");
    f.replaceWithText ("rubbish\n\nlook=99\nminutes=-x"); { Shared e; check (e.look() >= 0 && e.look() <= 2 && e.age() >= 0, "a damaged file does no harm"); }
    printf ("%d failed\n", fails);
    return fails;
}
