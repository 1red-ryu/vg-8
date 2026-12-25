// level_test <fw> <module> <guitar 32k f32> [param=index ...] : gain, response and stereo of a module with its settings
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include "../Source/Defs.h"
using namespace vg8;
using namespace vg8m;
static std::vector<uint8_t> slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
int main(int argc, char** v)
{
	const std::string d = v[1];
	const bool ex = d.find("ex") != std::string::npos;
	const Def def = make(v[2]);
	const auto raw = slurp(v[3]);
	std::vector<float> x(raw.size() / 4);
	std::memcpy(x.data(), raw.data(), x.size() * 4);
	x.resize(std::min(x.size(), size_t(32000 * 4)));
	Engine e;
	Remote r(e);
	r.setup(values(def, ex), def.bases);
	e.prepare(32000);
	e.loadFirmware({slurp(d + "/VG1.MID"), slurp(d + "/VG2.MID"), slurp(d + "/VG3.MID"), slurp(d + "/VG4.MID")}, ex ? Model::ex : Model::vg8);
	e.boot();
	Now n;
	n.def = &def; n.unit = ex;
	for (size_t i = 0; i < def.params.size(); ++i) n.value[i] = def.params[i].def;
	float gain = 0.25f, loud = 1;
	std::string save;
	const auto set = [&]
	{
		for (size_t i = 0; i < def.controls.size(); ++i) r.want[i] = wanted(def.controls[i], n);
		r.program = def.program(n).key();
		for (int ms = 0; ms < 4000 && (!r.settled() || ms < 3); ++ms) e.idle(1);
	};
	const auto run = [&](const std::string& what)
	{
		set();
		const bool strings = def.strings && def.strings(n);
		e.setInput(strings ? Engine::kGuitar : Engine::kDirect, gain * loud);
		e.setToneMatch(true);
		std::vector<float> l(x.size()), rr(x.size());
		const float* in[6] = {x.data(), x.data(), x.data(), x.data(), x.data(), x.data()};
		e.process(in, l.data(), rr.data(), int(x.size()));
		if (!save.empty()) { std::ofstream f(save + "-" + what + ".f32", std::ios::binary); for (size_t i = 0; i < x.size(); ++i) { f.write(reinterpret_cast<const char*>(&l[i]), 4); f.write(reinterpret_cast<const char*>(&rr[i]), 4); } }
		double a = 0, b = 0, c = 0; float pk = 0;
		double hi = 0;
		for (size_t i = 8000; i < x.size(); ++i) { hi += double(l[i] - l[i - 1]) * (l[i] - l[i - 1]); a += double(x[i]) * x[i]; b += double(l[i]) * l[i]; c += double(rr[i]) * rr[i]; pk = std::max(pk, std::max(std::fabs(l[i]), std::fabs(rr[i]))); }
		printf("%-8s %-5s %-28s L %6.1f dB  R %6.1f dB  peak %.2f  centre %5.0f Hz%s\n", v[2], ex ? "EX" : "VG-8", what.c_str(), 10 * std::log10(b / a + 1e-12), 10 * std::log10(c / a + 1e-12), pk, std::asin(std::min(1., std::sqrt(hi / (b + 1e-12)) / 2)) * 32000 / 3.14159265, r.settled() ? "" : "  NOT SETTLED");
	};
	run("default");
	for (int a = 4; a < argc; ++a)
	{
		const char* eq = std::strchr(v[a], '=');
		const int p = eq ? def.find(std::string(v[a], size_t(eq - v[a]))) : -1;
		if (v[a][0] == '@')
		{
			const float f = eq ? float(std::atof(eq + 1)) : 0;
			const std::string k(v[a] + 1, eq ? size_t(eq - v[a] - 1) : std::strlen(v[a] + 1));
			if (k == "pedal") { e.setPort(kPedalPlugged, true); e.setPedal(f); } else if (k == "in") gain = f; else if (k == "loud") loud = f; else if (k == "save") save = eq + 1;
			else if (k == "sine") for (size_t i = 0; i < x.size(); ++i) x[i] = 0.3f * std::sin(6.2831853f * f * float(i) / 32000.f);
			else run(k);
			continue;
		}
		if (std::string(eq + 1) == "all") { const int was = n.value[size_t(p)]; for (int i = 0; i < int(def.params[size_t(p)].text.size()); ++i) if (def.params[size_t(p)].has(ex, i)) { n.value[size_t(p)] = i; if (p == def.model) for (const auto& q : def.examples) if (q.value == i) for (const auto& [k, w] : q.set) n.value[size_t(k)] = w; run(def.params[size_t(p)].text[size_t(i)]); } n.value[size_t(p)] = was; }
		else { n.value[size_t(p)] = std::atoi(eq + 1); if (a == argc - 1 || !std::strchr(v[a + 1], '=')) run(v[a]); }
	}
}
