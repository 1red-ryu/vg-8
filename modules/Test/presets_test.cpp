// presets_test <fw> <part> <parts> : lets the unit load its factory patches and compares its memory with what Presets.h
// says each module gets. presets_test <fw> : counts and lists them only
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include "../Source/Presets.h"
using namespace vg8;
using namespace vg8m;
static std::vector<uint8_t> slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
int main(int argc, char** v)
{
	const std::string d = v[1];
	const bool ex = d.find("ex") != std::string::npos;
	const std::vector<std::vector<uint8_t>> files{slurp(d + "/VG1.MID"), slurp(d + "/VG2.MID"), slurp(d + "/VG3.MID"), slurp(d + "/VG4.MID")};
	const auto lib = factoryPatches(buildFirmware(files, ex ? Model::ex : Model::vg8));
	std::vector<Def> defs;
	std::vector<std::map<int, Preset>> all;
	for (const auto& id : vg8m::all())
	{
		defs.push_back(make(id));
		all.emplace_back();
		if (defs.back().exOnly && !ex) continue;
		for (auto& p : presets(defs.back(), ex, lib)) all.back()[p.number] = p;
		if (argc < 3)
		{
			printf("%-7s %3zu presets\n", id.c_str(), all.back().size());
			int k = 0;
			for (auto& [n, p] : all.back()) if (k++ % 9 == 0) printf("   %s %-8s | %-20s | %s | %zu values\n", p.place.c_str(), p.name.c_str(), p.comment.c_str(), p.what.c_str(), p.set.size());
		}
	}
	if (argc < 4) return 0;
	int fail = 0, values = 0, patches = 0, step = 0, patch = 0;
	Engine e; Engine::Places at{};
	const int part = atoi(v[2]), parts = atoi(v[3]);
	std::map<int, bool> outside;
	for (const auto& x : defs) for (const auto& c : x.controls) if (c.place[ex].entry && (c.place[ex].at < 0 || c.place[ex].at >= int(lib[0].data.size()))) outside[c.place[ex].at] = c.place[ex].word;
	e.onBoot = [&] { at = e.places(); if (part == 0) for (int i = 0; i < e.patchCount(); ++i) if (e.listedPatchData(i) != lib[size_t(i)].data) { printf("FAIL  patch %d differs from the unit's\n", i); ++fail; } };
	// what the OS does not fill in shows as unchanged
	e.onControls = [&] { if (step != 1) return; auto* q = e.board().sram() + int(at.edit); for (const auto& [a, w] : outside) { q[a] = 0xee; if (w) q[a + 1] = 0xee; } step = 2; e.selectPatch(patch); };
	e.prepare(32000);
	e.loadFirmware(files, ex ? Model::ex : Model::vg8);
	e.boot();
	std::map<std::string, int> unfilled;
	for (patch = part; patch < int(lib.size()); patch += parts)
	{
		step = 1; e.idle(450);
		const uint8_t* q = e.board().sram() + int(at.edit);
		++patches;
		for (size_t m = 0; m < defs.size(); ++m)
		{
			const auto it = all[m].find(patch);
			if (it == all[m].end()) continue;
			Now n; n.def = &defs[m]; n.unit = ex;
			for (size_t i = 0; i < defs[m].params.size(); ++i) n.value[i] = defs[m].params[i].def;
			if (defs[m].id == "pitch") n.value[size_t(defs[m].find("split"))] = 1;
			for (const auto& [p, i] : it->second.set) n.value[size_t(p)] = i;
			for (const auto& c : defs[m].controls)
			{
				const auto& pl = c.place[ex];
				if (c.param < 0 || !pl.entry || pl.at == 146) continue;
				const int want = wanted(c, n), is = pl.word ? q[pl.at] | q[pl.at + 1] << 8 : q[pl.at];
				if (want < 0) continue;
				if (is == (pl.word ? 0xeeee : 0xee)) { ++unfilled[defs[m].id + ":" + defs[m].params[size_t(c.param)].id]; continue; }
				++values;
				bool set = false; for (const auto& s : it->second.set) set |= s.first == c.param;
				if (want != is) { printf("FAIL  %s %s %s %s: preset %d, unit %d%s\n", defs[m].id.c_str(), it->second.place.c_str(), it->second.name.c_str(), defs[m].params[size_t(c.param)].id.c_str(), want, is, set ? "" : " (not in the preset)"); ++fail; }
			}
		}
	}
	printf("%s  %s part %d: %d patches, %d values as in the unit's memory, %d wrong;", fail ? "FAIL" : "PASS", ex ? "EX" : "VG-8", part, patches, values - fail, fail);
	for (const auto& [k, c] : unfilled) printf(" not filled in by the unit: %s x%d", k.c_str(), c);
	printf("\n");
	return fail != 0;
}
