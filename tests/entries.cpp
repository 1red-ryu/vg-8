// entries <fw> <out dir> <patch>[:byte=value...] ... : every edit page with the raw entries of the OS's table, and pictures
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include "../core/engine.h"
using namespace vg8;
static std::vector<uint8_t> slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
int main(int argc, char** v)
{
	std::string d = v[1];
	const bool ex = d.find("ex") != std::string::npos;
	const uint32_t ed = ex ? 0x1786 : 0x3d02, fl = ex ? 0x0e2d : 0x3540, size = ex ? 19 : 21;
	Engine e; e.prepare(48000);
	e.loadFirmware({slurp(d + "/VG1.MID"), slurp(d + "/VG2.MID"), slurp(d + "/VG3.MID"), slurp(d + "/VG4.MID")});
	e.boot();
	uint8_t* s = e.board().sram();
	const auto press = [&](int k) { e.setButton(k, true); e.setButton(k, false); e.idle(650); };
	for (int a = 3; a < argc; ++a)
	{
		const int patch = atoi(v[a]);
		std::set<uint32_t> seen;
		press(kPlay); e.selectPatch(patch); e.idle(900);
		printf("### patch %d type %d amp %d\n", patch, s[ed + 95], s[ed + 146]);
		const auto dump = [&](const std::string& name)
		{
			for (int pg = 0; pg < 6; ++pg)
			{
				const auto p = e.panel();
				if (!p.table) printf("no table on [%s] index %d count %d\n", p.title.data(), s[fl + 10], s[fl + 6]);
				if (!p.table || !seen.insert(p.table).second) return;
				std::string t = p.title.data(); while (!t.empty() && t.back() == ' ') t.pop_back();
				const std::string file = std::string(ex ? "e" : "v") + std::to_string(patch) + "-" + name + (pg ? "p" + std::to_string(pg) : "");
				FILE* f = fopen((std::string(v[2]) + "/" + file + ".pgm").c_str(), "wb"); fprintf(f, "P5 160 64 255\n"); for (auto x : p.lcd) fputc(x ? 20 : 200, f); fclose(f);
				printf("%s [%s]\n", file.c_str(), t.c_str());
				for (int i = 0; i < p.fields; ++i)
				{
					const uint32_t at = p.table + uint32_t(i) * size;
					const uint8_t* q = e.board().machine().bus().ptr(at);
					const int value = (q[8] | q[9] << 8) + 16 * (q[10] | q[11] << 8);
					printf("  %05x byte %4d now %3d |", at, value - int(ed), s[value & 0x7fff]);
					for (uint32_t k = 0; k < size; ++k) printf(" %02x", q[k]);
					printf("\n");
				}
				if (!(p.led[3] & 0x40)) return;
				press(kPage);
			}
		};
		static constexpr int F[6] = {kF1, kF2, kF3, kF4, kF5, kF6};
		for (int m = 0; m < 2; ++m) for (int k = 0; k < 6; ++k)
		{
			if (m && k % 2) continue;
			press(kPlay); press(m ? kEffect : kInst);
			for (int second = 0; second < (m ? 1 : 2); ++second)
			{
				if (second) { if (!(e.panel().led[3] & 0x40) || !strstr(e.panel().title.data(), "MENU")) break; press(kPlay); press(kInst); press(kPage); }
				press(F[k]);
				if (!strstr(e.panel().title.data(), "MENU")) { if (strstr(e.panel().title.data(), "SPEAKER")) { for (int q : {kF1, kF3, kF5}) { press(q); dump("sp" + std::to_string(q)); } } else dump(std::string(m ? "eff" : "inst") + std::to_string(k + 1) + (second ? "b" : "")); press(kPlay); press(m ? kEffect : kInst); }
			}
		}
		if (a == 3) { press(kPlay); press(kEqVol); dump("eq"); }
	}
}
