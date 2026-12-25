// pointer_test <firmware dir> <first patch> <last patch> : on the screens of these patches the mouse is pressed on every
// field; the cursor must arrive there, and a turn must change that value and no other, and a double click bring it back.
#include <chrono>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iterator>
#include <set>
#include "../core/pointer.h"
using namespace vg8;
static std::vector<uint8_t> slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
int main(int argc, char** a)
{
	if (argc < 4) return 2;
	Engine e; e.prepare(44100); const std::string d = a[1];
	e.loadFirmware({slurp(d + "/VG1.MID"), slurp(d + "/VG2.MID"), slurp(d + "/VG3.MID"), slurp(d + "/VG4.MID")}); e.boot(); e.idle(300);
	Pointer m;
	int bad = 0, tested = 0, slowest = 0;
	std::set<std::string> screens;
	const auto start = std::chrono::steady_clock::now();
	const auto wait = [&](int ms) { for (; ms > 0; ms -= 33) { m.tick(e, e.panel(), 33); e.idle(33); } };
	const auto press = [&](int k) { e.setButton(k, true); e.setButton(k, false); e.idle(420); for (int same = 0, i = 0; same < 3 && i < 20; ++i) { const auto a = e.panel(); e.idle(60); const auto b = e.panel(); same = a.table == b.table && a.fields == b.fields ? same + 1 : 0; } };
	const auto fail = [&](const char* what, int i, float x, float y) { ++bad; const auto p = e.panel(); std::printf("FAIL patch %d '%s' field %d of %d at %.0f,%.0f: %s (cursor %d)\n", e.patch(), p.title.data(), i, p.fields, double(x), double(y), what, p.index); };
	const std::function<void()> screen = [&]
	{
		auto p = e.panel();
		if (std::strstr(p.title.data(), "MENU") || Pointer::is(p, "Play")) return;
		screens.insert(p.title.data());
		const auto table = p.table;
		const int count = p.fields;
		for (int i = p.fields - 1; i >= 0; --i)
		{
			p = e.panel();
			if (p.table != table || p.fields != count) return;	// the last value changed the page
			const auto f = p.field[size_t(i)];
			if (!f.w) continue;
			// on the number, and for knobs on the knob
			for (int part = 0; part < (f.knob ? 2 : 1); ++part)
			{
				const float x = f.x + (part ? -9.f : f.w / 2.f), y = f.y + 4.f;
				const auto h = Pointer::hit(p, x, y);
				if (h.kind != Pointer::Hit::field || h.index != i) { fail("the mouse sees something else", i, x, y); continue; }
				m.press(e, p, x, y); 
				int ms = 0;
				while (e.panel().index != i && ms < 4000) { wait(33); ms += 33; }
				slowest = std::max(slowest, ms);
				++tested;
				if (e.panel().index != i) { fail("the cursor does not arrive", i, x, y); std::printf("  table %05x, wanted %05x, held on %d\n", e.panel().table, table, m.target()); m.stop(); continue; }
				if (part || !f.inPatch) { m.release(); wait(33); continue; }
				const auto before = e.panel();
				const int now = before.field[size_t(i)].now;
				m.turn(1); wait(240);
				if (e.panel().table == table && e.panel().field[size_t(i)].now == now && e.panel().lcd == before.lcd) { m.turn(-1); wait(240); }	// it was at its end
				const auto after = e.panel();
				if (after.table == table)
				{
					if (after.field[size_t(i)].now == now && after.lcd == before.lcd) { fail("turning does nothing", i, x, y); }
					m.restore(e.panel()); m.release(); wait(300);
					if (std::abs(int(after.field[size_t(i)].now) - now) == 1 && f.now == f.stored && e.panel().table == table && e.panel().field[size_t(i)].now != now) fail("double click does not bring it back", i, x, y);
				}
				m.stop();
			}
		}
		// the knobs under TYPE on the VG-8
		p = e.panel();
		if (p.fields == 1 && p.outside) { press(kDown); if (e.panel().table != p.table) screen(); }
	};
	for (int n = atoi(a[2]); n <= atoi(a[3]); n += argc > 4 ? atoi(a[4]) : 1)
	{
		press(kPlay); e.selectPatch(n); e.idle(900);
		for (int menu : {kInst, kEffect, kEqVol, kCommon, kSystem})
		{
			if (menu >= kCommon && n != atoi(a[2]) && (menu == kCommon || menu == kSystem)) continue;	// the same for all patches
			press(menu);
			const std::string menuTitle = e.panel().title.data();
			if (menu == kEqVol) { screen(); press(kPage); screen(); press(kPlay); continue; }
			for (int f = 0; f < 6; ++f)
			{
				static constexpr int keys[6] = {kF1, kF2, kF3, kF4, kF5, kF6};
				if (menu == kEffect && f % 2) continue;		// on/off
				press(menu); press(menu); press(keys[f]);
				if (menuTitle == e.panel().title.data()) continue;
				screen();
				if (e.panel().led[3] & 0x40) { const auto was = e.panel().table; press(kPage); for (int i = 0; i < 20 && e.panel().table == was; ++i) e.idle(100); screen(); }
			}
			press(kPlay);
		}
	}
	std::printf("%.0f s  ", std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
	std::printf("%s  %d fields pressed on %zu screens, %d wrong, the longest way took %d ms\n  ", bad ? "FAIL" : "PASS", tested, screens.size(), bad, slowest);
	for (auto& s : screens) std::printf("[%s] ", s.c_str());
	std::puts("");
	return bad != 0;
}
