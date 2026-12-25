// modscan <firmware dir> <type 1..7> <byte offset|-> : asks the OS for the modulation settings of the effect DSP, value by value.
// Prints one line per value: the changed program steps with their coefficients.
// modscan <firmware dir> <type> knob <cursor keys, e.g. RR or DR>: turns that knob from its lowest to its highest value.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include "../core/board.h"
#include "../core/firmware.h"
using namespace vg8;
static std::vector<uint8_t> slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
struct Prog { uint32_t w[1018]; int c[1018]; };
int main(int argc, char** argv)
{
	const std::string d = argv[1];
	auto fw = buildFirmware({slurp(d + "/VG1.MID"), slurp(d + "/VG2.MID"), slurp(d + "/VG3.MID"), slurp(d + "/VG4.MID")});
	Board b; b.loadFirmware(fw.image); b.setAdc(0, 255); b.setAdc(1, 255); b.setAdc(2, 0xa0); b.setAdc(3, 0xa0); b.reset();
	const float s[6] = {}; float o[2];
	const auto run = [&](int ms) { for (int i = 0; i < ms * 32; ++i) b.process(s, o); };
	const auto key = [&](int k) { b.setSwitch(k, true); run(60); b.setSwitch(k, false); run(250); };
	run(2700); key(kEffect); key(kF1);
	uint8_t* e = b.sram() + 0x3d02;
	const int type = atoi(argv[2]);
	const auto grab = [&] { Prog p; auto& c = b.csp(1).base(); for (int i = 0; i < 1018; ++i) { p.w[i] = uint32_t(c.instr0[i]) << 16 | uint32_t(c.instr1[i]) << 8 | c.instr2[i]; p.c[i] = c.coefs[i]; } return p; };
	// leave the type and come back: the OS loads everything again from the edit buffer
	const auto load = [&] { const int away = type == 1 ? 1 : -1; b.turnDial(away); for (int i = 0; i < 100 && e[0x2f] != type + away; ++i) run(5); run(300); b.turnDial(-away); for (int i = 0; i < 100 && e[0x2f] != type; ++i) run(5); run(400); return grab(); };
	run(600);
	for (int i = 0; i < 20 && e[0x2f] != type; ++i) { b.turnDial(type > e[0x2f] ? 1 : -1); run(200); }
	std::fprintf(stderr, "type %d\n", e[0x2f]); run(600);
	for (int i = 4; i + 1 < argc; i += 2) e[strtol(argv[i], nullptr, 16)] = uint8_t(atoi(argv[i + 1]));
	if (std::string(argv[3]) == "knob")
	{
		for (const char* k = argv[4]; *k; ++k) key(*k == 'R' ? kRight : *k == 'L' ? kLeft : *k == 'U' ? kUp : kDown);
		for (int i = 0; i < 13; ++i) { b.turnDial(-20); run(400); }
		Prog z = grab(); std::vector<uint8_t> e0(e, e + 160), last;
		for (int v = 0; v < 260; ++v)
		{
			const auto p = grab(); std::vector<uint8_t> now(e, e + 160);
			if (now == last) break;
			last = now;
			std::printf("%d:", v);
			for (int i = 0; i < 160; ++i) if (now[size_t(i)] != e0[size_t(i)]) std::printf(" [%02x]=%d(%d)", i, now[size_t(i)], e0[size_t(i)]);
			for (int i = 0x2f8; i < 0x366; ++i) if (p.w[i] != z.w[i] || p.c[i] != z.c[i]) std::printf(" %03x=%06x/%d(%d)", i, p.w[i], p.c[i], z.c[i]);
			std::printf("\n");
			b.turnDial(1); for (int i = 0; i < 80 && !std::memcmp(e, now.data(), 0x2e) && !std::memcmp(e + 0x2e, now.data() + 0x2e, 114); ++i) run(5);
			run(60);
		}
		return 0;
	}
	if (argv[3][0] == '-') { const auto p = load(); for (int i = 0x2f8; i < 0x366; ++i) std::printf("%03x %06x %d\n", i, p.w[i], p.c[i]); return 0; }
	const int off = int(strtol(argv[3], nullptr, 16));
	const uint8_t keep = e[off];
	Prog z{};
	for (int v = 0; v <= 100; ++v)
	{
		e[off] = uint8_t(v);
		const auto p = load();
		if (v == 0) { z = p; }
		std::printf("%d:", v);
		for (int i = 0; i < 1018; ++i) if (p.w[i] != z.w[i] || p.c[i] != z.c[i]) std::printf(" %03x=%06x/%d(%d)", i, p.w[i], p.c[i], z.c[i]);
		std::printf("\n");
	}
	e[off] = keep;
}
