// sound_test <fw> <module> <guitar 32k f32> [part of parts] : judges by the sound, not by the memory of the unit.
//  - every knob and list has to change what comes out between its ends, for every model that shows it
//  - a value turned to has to sound like the same value in a freshly loaded program
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include "../Source/Defs.h"
using namespace vg8;
using namespace vg8m;
static std::vector<uint8_t> slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
using Print = std::vector<double>;	// energy in 12 bands of a spectrum, for each eighth of the time, left and right
static double apart(const Print& a, const Print& b, double floor)
{
	double w = 0, n = 0;
	for (size_t i = 0; i < a.size(); ++i) { const double e = std::max(a[i], b[i]); if (e < floor) continue; const double d = std::fabs(10 * std::log10((a[i] + floor) / (b[i] + floor))); w += d; ++n; }
	return n ? w / n : 0;
}
int main(int argc, char** v)
{
	const std::string d = v[1];
	const bool ex = d.find("ex") != std::string::npos;
	const Def def = make(v[2]);
	const int part = argc > 5 ? atoi(v[4]) : 0, parts = argc > 5 ? atoi(v[5]) : 1;
	if (def.exOnly && !ex) { printf("PASS %s VG-8: not there\n", v[2]); return 0; }
	const auto raw = slurp(v[3]);
	std::vector<float> x(raw.size() / 4);
	std::memcpy(x.data(), raw.data(), x.size() * 4);
	x.assign(x.begin() + 8000, x.begin() + 8000 + 32000);
	Engine e;
	Remote r(e);
	r.setup(values(def, ex), def.bases);
	e.prepare(32000);
	e.loadFirmware({slurp(d + "/VG1.MID"), slurp(d + "/VG2.MID"), slurp(d + "/VG3.MID"), slurp(d + "/VG4.MID")}, ex ? Model::ex : Model::vg8);
	e.boot();
	e.setToneMatch(true);
	Now n;
	n.def = &def; n.unit = ex;
	for (size_t i = 0; i < def.params.size(); ++i) n.value[i] = def.params[i].def;
	const auto settle = [&] { for (int ms = 0; ms < 4000 && (!r.settled() || ms < 3); ++ms) e.idle(1); };
	const auto set = [&](bool fresh)
	{
		for (size_t i = 0; i < def.controls.size(); ++i) r.want[i] = wanted(def.controls[i], n);
		const auto p = def.program(n);
		if (fresh) { auto q = p; q.type = 30; q.amp = 20; q.base = 11; q.fx = uint8_t(p.fx ^ 7); for (size_t i = 0; i < def.controls.size(); ++i) r.want[i] = -1; r.program = q.key(); settle(); for (size_t i = 0; i < def.controls.size(); ++i) r.want[i] = wanted(def.controls[i], n); }
		r.program = p.key();
		settle();
		if (fresh) e.idle(1500);	// the OS fades some levels in for about a second after a program change
	};
	const auto listen = [&]
	{
		const bool strings = def.strings && def.strings(n), stereo = def.input == kStereo;
		e.setInput(strings ? stereo ? Engine::kDirectHex : Engine::kGuitar : Engine::kDirect, stereo ? 0.0625f : 0.25f);
		std::vector<float> l(x.size()), q(x.size()), z(x.size(), 0.f);
		const float* quiet[6] = {z.data(), z.data(), z.data(), z.data(), z.data(), z.data()};
		e.process(quiet, l.data(), q.data(), int(x.size()) / 2);	// tails die away, gates close
		const float* in[6] = {x.data(), stereo && !strings ? z.data() : x.data(), x.data(), x.data(), x.data(), x.data()};
		e.process(in, l.data(), q.data(), int(x.size()));
		Print out;
		for (const auto& y : {l, q})
		{
			std::array<std::vector<double>, 13> low;
			std::vector<double> s(y.begin(), y.end());
			// one pole low passes an octave apart, differences are the bands
			std::vector<std::vector<double>> lp;
			for (int b = 0; b < 12; ++b) { const double k = 1 - std::exp(-6.2831853 * 40 * std::pow(2., b * 0.72) / 32000); double a1 = 0, a2 = 0; std::vector<double> t(s.size()); for (size_t i = 0; i < s.size(); ++i) { a1 += k * (s[i] - a1); a2 += k * (a1 - a2); t[i] = a2; } lp.push_back(std::move(t)); }
			for (int b = 0; b < 12; ++b) for (int t = 0; t < 8; ++t) { double w = 0; for (size_t i = size_t(t) * 4000; i < size_t(t + 1) * 4000; ++i) { const double u = lp[size_t(b)][i] - (b ? lp[size_t(b - 1)][i] : 0); w += u * u; } out.push_back(w / 4000); }
		}
		return out;
	};
	int fail = 0, tests = 0, item = 0;
	std::string weak;
	std::set<std::pair<int, int>> done;
	const auto floorOf = [](const Print& p) { double m = 0; for (double q : p) m = std::max(m, q); return std::max(m * 1e-4, 1e-10); };
	const auto knobs = [&](const std::string& model)
	{
		for (size_t c = 0; c < def.controls.size(); ++c)
		{
			const auto& k = def.controls[c];
			if (k.param < 0 || k.param == def.model || !shown(k, n) || !done.insert({int(c), 0}).second) continue;
			if (item++ % parts != part) continue;
			const auto& p = def.params[size_t(k.param)];
			const auto keep = n.value;
			int a = 0, b = int(p.text.size()) - 1;
			while (!p.has(ex, a)) ++a;
			while (!p.has(ex, b)) --b;
			const auto power = [](const Print& q) { double w = 0; for (double z : q) w += z; return 10 * std::log10(w + 1e-12); };
			double change = 0, same = 0, repeat = 0;
			std::string levels;
			for (int go = 0; go < 2 && change <= 0.05; ++go)
			{
				// Some do nothing alone, like the frequency of a flat EQ band: once more with all other knobs up
				if (go) for (const auto& o : def.controls) if (o.param >= 0 && o.param != k.param && !def.params[size_t(o.param)].words && shown(o, n)) { const int m = int(def.params[size_t(o.param)].text.size()) - 1; n.value[size_t(o.param)] = def.params[size_t(o.param)].id == "balance" ? m / 2 : m * 3 / 4; }
				n.value[size_t(k.param)] = a; set(false); const auto lo = listen();
				n.value[size_t(k.param)] = b; set(false); const auto hi = listen();
				const auto hi2 = listen();
				change = apart(lo, hi, std::max(floorOf(lo), floorOf(hi)));
				set(true); const auto again = listen();
				repeat = apart(hi, hi2, floorOf(hi));		// synthesizers and LFOs never play the same twice
				same = std::min(apart(hi, again, floorOf(hi)), apart(hi2, again, floorOf(hi)));
				char t[64]; std::snprintf(t, sizeof t, " | %.1f %.1f %.1f %.1f", power(lo), power(hi), power(hi2), power(again)); levels = t;
			}
			++tests;
			const bool ok = change > 0.05 && same < std::max(1.0, repeat * 2);
			fail += !ok;
			printf("%s %-7s %-5s %-12s %-10s changes %5.2f, dial against load %5.2f, twice the same %5.2f%s\n", ok ? "ok  " : "LOOK", v[2], ex ? "EX" : "VG-8", model.c_str(), p.id.c_str(), change, same, repeat, levels.c_str());
			n.value = keep;
		}
	};
	knobs("");
	for (size_t w = 0; w < def.params.size(); ++w)
	{
		if (!def.params[w].words) continue;
		const auto keep = n.value;
		for (int i = 0; i < int(def.params[w].text.size()); ++i)
		{
			if (!def.params[w].has(ex, i)) continue;
			n.value[w] = i;
			if (int(w) == def.model) for (const auto& q : def.examples) if (q.value == i) for (const auto& [k, z] : q.set) n.value[size_t(k)] = z;
			knobs(def.params[w].text[size_t(i)]);
		}
		n.value = keep;
	}
	printf("%s %s %s part %d: %d of %d to look at, invalid opcodes %d\n", fail ? "FAIL" : "PASS", v[2], ex ? "EX" : "VG-8", part, fail, tests, int(e.invalidOpcodes()));
	return fail != 0;
}
