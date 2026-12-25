// render <firmware dir> <in: 6 ch float32 32 kHz raw> <out: 2 ch float32 raw> [options]
//   -k index:ms:ms   hold a switch         -w ms   boot time before the audio starts
//   -d ms:steps      turn the dial         -o name screen + DSP + RAM dump at the end    -v   levels of every serial slot
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include "../core/board.h"
#include "../core/firmware.h"
using namespace vg8;
static std::vector<uint8_t> slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
int main(int argc, char** argv)
{
	if (argc < 4) return 1;
	const std::string dir = argv[1];
	auto fw = buildFirmware({slurp(dir + "/VG1.MID"), slurp(dir + "/VG2.MID"), slurp(dir + "/VG3.MID"), slurp(dir + "/VG4.MID")});
	if (!fw.ok()) { puts(fw.error.c_str()); return 1; }
	struct Ev { int ms, idx, v; };
	std::vector<Ev> ev;
	std::string out;
	int boot = 4000;
	bool verbose = false, interp = false;
	for (int i = 4; i < argc; ++i)
	{
		int a, b, c;
		if (!strcmp(argv[i], "-k") && sscanf(argv[++i], "%d:%d:%d", &a, &b, &c) == 3) { ev.push_back({b, a, 1}); ev.push_back({c, a, 0}); }
		else if (!strcmp(argv[i], "-d") && sscanf(argv[++i], "%d:%d", &a, &b) == 2) ev.push_back({a, -1, b});
		else if (!strcmp(argv[i], "-w")) boot = atoi(argv[++i]);
		else if (!strcmp(argv[i], "-o")) out = argv[++i];
		else if (!strcmp(argv[i], "-v")) verbose = true;
		else if (!strcmp(argv[i], "-i")) interp = true;	// bit-exact interpreter instead of the JIT
	}
	Board b;
	b.csp(0).forceNoJit = b.csp(1).forceNoJit = interp;
	b.loadFirmware(fw.image);
	b.setAdc(0, 0xff); b.setAdc(1, 0xff); b.setAdc(2, 0xa0); b.setAdc(3, 0xa0);
	b.reset();
	auto raw = slurp(argv[2]);
	const size_t n = raw.size() / 24;
	const float* in = reinterpret_cast<const float*>(raw.data());
	std::vector<float> o(n * 2);
	const float silence[6] = {};
	const size_t pre = size_t(boot) * 32;
	double pk[4][32] = {};
	const auto t0 = std::chrono::steady_clock::now();
	for (size_t i = 0; i < pre + n; ++i)
	{
		if (i % 32 == 0) for (auto& e : ev) if (e.ms == int(i / 32)) { if (e.idx < 0) b.turnDial(e.v); else b.setSwitch(e.idx, e.v != 0); }
		float s[2];
		b.process(i < pre ? silence : in + (i - pre) * 6, s);
		if (i >= pre) { o[(i - pre) * 2] = s[0]; o[(i - pre) * 2 + 1] = s[1]; }
		if (i >= pre && verbose) for (int k = 0; k < 32; ++k)
		{
			const int32_t v[4] = {b.csp(0).getSIOInput()[k], b.csp(0).getSIOOutput()[k], b.csp(1).getSIOInput()[k], b.csp(1).getSIOOutput()[k]};
			for (int q = 0; q < 4; ++q) pk[q][k] = std::max(pk[q][k], std::fabs(double(v[q])) / 8388608.);
		}
	}
	const double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	printf("%.2f s of audio in %.2f s (%.1fx), jit %d %d\n", double(pre + n) / 32000, el, double(pre + n) / 32000 / el, b.csp(0).jitActive(), b.csp(1).jitActive());
	if (verbose) for (int q = 0; q < 4; ++q) { printf("%s:", q == 0 ? "csp1 in" : q == 1 ? "csp1 out" : q == 2 ? "csp2 in" : "csp2 out"); for (int k = 0; k < 32; ++k) if (pk[q][k] > 0) printf(" %d=%.1fdB", k, 20 * std::log10(pk[q][k])); puts(""); }
	std::ofstream(argv[3], std::ios::binary).write((const char*)o.data(), long(o.size() * 4));
	if (!out.empty())
	{
		uint8_t px[160 * 64];
		b.lcd().render(px);
		std::ofstream f(out + ".pgm", std::ios::binary);
		f << "P5 160 64 255\n";
		for (auto v : px) f.put(char(v ? 20 : 200));
		std::ofstream(out + ".ram", std::ios::binary).write((const char*)b.sram(), 0x8000);
		std::ofstream d(out + ".csp", std::ios::binary);
		for (int c = 0; c < 2; ++c) for (int i = 0; i < 1024; ++i)
		{
			auto& k = b.csp(c).base();
			const uint8_t r[5] = {k.instr0[i], k.instr1[i], k.instr2[i], uint8_t(k.coefs[i] >> 8), uint8_t(k.coefs[i])};
			d.write((const char*)r, 5);
		}
	}
}
