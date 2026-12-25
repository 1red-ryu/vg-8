// defs_test <fw> <module> : every value of every control of a module is set through the remote and read back from the unit's
// memory; the field entry has to point at the place the table says. No sound here.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include "../Source/Defs.h"
using namespace vg8;
using namespace vg8m;
static std::vector<uint8_t> slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
int main(int argc, char** v)
{
	if (argc < 3) return 2;
	const std::string d = v[1];
	const bool ex = d.find("ex") != std::string::npos;
	const Def def = make(v[2]);
	if (def.exOnly && !ex) { printf("PASS %s: VG-8EX only\n", v[2]); return 0; }
	int fail = 0, sets = 0;
	const auto check = [&](bool ok, const std::string& s) { if (!ok) { ++fail; printf("FAIL %s %s: %s\n", v[2], ex ? "EX" : "VG-8", s.c_str()); } };
	if (int(def.controls.size()) > Remote::kMax || def.params.size() > 96) { check(false, "too many controls " + std::to_string(def.controls.size())); return 1; }
	std::set<std::string> ids;
	for (const auto& p : def.params) { check(ids.insert(p.id).second, "id twice: " + p.id); check(p.def >= 0 && p.def < int(p.text.size()), "default of " + p.id); }

	Engine e;
	Remote r(e);
	r.setup(values(def, ex), def.bases);
	e.prepare(48000);
	const auto err = e.loadFirmware({slurp(d + "/VG1.MID"), slurp(d + "/VG2.MID"), slurp(d + "/VG3.MID"), slurp(d + "/VG4.MID")}, ex ? Model::ex : Model::vg8);
	if (!err.empty()) { printf("FAIL %s\n", err.c_str()); return 1; }
	e.boot();
	const auto at = e.places();
	Now n;
	n.def = &def; n.unit = ex;
	for (size_t i = 0; i < def.params.size(); ++i) n.value[i] = def.params[i].def;
	int worst = 0;
	const auto apply = [&](const std::string& what)
	{
		for (size_t i = 0; i < def.controls.size(); ++i) r.want[i] = wanted(def.controls[i], n);
		r.program = def.program(n).key();
		int ms = 0;
		const int before = r.failures();
		do { e.idle(1); ++ms; } while ((!r.settled() || ms < 3) && ms < 6000);
		worst = std::max(worst, ms);
		++sets;
		check(r.settled() && r.failures() == before, what + (r.settled() ? ": the unit did not take a value" : ": never settled"));
		const uint8_t* ram = e.board().sram();
		check(ram[at.edit + 95] == def.program(n).type, what + ": instrument");
		if (def.program(n).direct) check(e.board().directNow(), what + ": direct input");
		for (const auto& c : def.controls)
		{
			const int w = wanted(c, n);
			const auto& p = c.place[ex];
			if (w < 0 || !p.entry) continue;
			const uint8_t* q = e.board().machine().bus().ptr(p.entry);
			const int ad = (q[8] | q[9] << 8) + 16 * (q[10] | q[11] << 8);
			check(ad == int(at.edit) + p.at, what + ": entry of " + (c.param >= 0 ? def.params[size_t(c.param)].id : "fixed") + " points at " + std::to_string(ad - int(at.edit)) + ", not " + std::to_string(p.at));
			const int has = p.word ? ram[ad] | ram[ad + 1] << 8 : ram[ad];
			check(has == w, what + ": " + (c.param >= 0 ? def.params[size_t(c.param)].id : "fixed " + std::to_string(p.at)) + " is " + std::to_string(has) + ", not " + std::to_string(w));
		}
	};
	apply("start");
	// Lists of words first: they decide which controls there are. For each, both ends and some values of everything shown
	std::vector<int> words;
	for (size_t i = 0; i < def.params.size(); ++i) if (def.params[i].words) words.push_back(int(i));
	std::set<int> tried;
	const auto knobs = [&]
	{
		for (const auto& c : def.controls)
		{
			if (c.param < 0 || def.params[size_t(c.param)].words || (c.when && !c.when(n)) || !def.params[size_t(c.param)].on(ex)) continue;
			const int count = int(def.params[size_t(c.param)].text.size());
			const int key = c.param + 1000 * int(&c - def.controls.data());
			if (!tried.insert(key).second) continue;
			const int was = n.value[size_t(c.param)];
			for (int x : {0, 1, count / 3, count / 2 + 1, count - 2, count - 1}) { n.value[size_t(c.param)] = std::clamp(x, 0, count - 1); apply(def.params[size_t(c.param)].id + " = " + def.params[size_t(c.param)].text[size_t(n.value[size_t(c.param)])]); if (fail > 25) return; }
			n.value[size_t(c.param)] = was;
		}
	};
	knobs();
	for (int w : words)
	{
		const int was = n.value[size_t(w)];
		for (int i = 0; i < int(def.params[size_t(w)].text.size()) && fail <= 25; ++i)
		{
			if (!def.params[size_t(w)].has(ex, i)) continue;
			n.value[size_t(w)] = i;
			apply(def.params[size_t(w)].id + " = " + def.params[size_t(w)].text[size_t(i)]);
			knobs();
		}
		n.value[size_t(w)] = was;
	}
	apply("back");
	check(e.invalidOpcodes() == 0, "invalid opcodes");
	printf("%s %s %s: %d settings, %d controls, longest %d ms, %d program loads\n", fail ? "FAIL" : "PASS", v[2], ex ? "EX" : "VG-8", sets, int(def.controls.size()), worst, r.loads());
	return fail != 0;
}
