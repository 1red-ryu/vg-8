// sweep <firmware dir> <in.f32: 6 ch 32 kHz> <out dir> [-i] [-from n] [-to n] [-j threads]
// Selects every patch over MIDI (0 USER A11.., 64 PRESET A11..; -to 224 for the VG-8EX), plays the file through it and reports level, silence tail and screen.
// -i runs the bit-exact interpreter as well and compares the two outputs sample by sample.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include "../core/board.h"
#include "../core/firmware.h"
using namespace vg8;
static std::vector<uint8_t> slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
struct Res { std::vector<float> o; double rms[2]{}, pk = 0, tail = 0; int clip = 0; uint64_t bad = 0; uint8_t px[160 * 64]{}; uint8_t led[4]{}; std::vector<uint8_t> csp; };

static Res run(const std::vector<uint8_t>& image, const std::vector<float>& in, int patch, bool interp)
{
	Res r;
	Board b;
	b.csp(0).forceNoJit = b.csp(1).forceNoJit = interp;
	b.loadFirmware(image);
	b.setAdc(0, 0xff); b.setAdc(1, 0xff); b.setAdc(2, 0xa0); b.setAdc(3, 0xa0);
	b.reset();
	const float silence[6] = {};
	float s[2];
	const auto idle = [&](int ms) { for (int i = 0; i < ms * 32; ++i) b.process(silence, s); };
	idle(2500);
	const uint8_t sel[] = {0xb0, 0, uint8_t(patch < 64 ? 0 : 1 + (patch - 64) / 128), 0xb0, 0x20, 0, 0xc0, uint8_t(patch < 64 ? patch : (patch - 64) % 128)};
	for (auto v : sel) { b.midiIn(v); idle(2); }
	idle(1500);
	const size_t n = in.size() / 6;
	r.o.resize(n * 2);
	for (size_t i = 0; i < n; ++i) b.process(&in[i * 6], &r.o[i * 2]);
	for (size_t i = 0; i < n * 2; ++i)
	{
		const double v = r.o[i];
		r.rms[i & 1] += v * v; r.pk = std::max(r.pk, std::fabs(v));
		if (std::fabs(v) > 0.9999) ++r.clip;
		if (i > n * 2 - 6400) r.tail = std::max(r.tail, std::fabs(v));
	}
	for (auto& v : r.rms) v = std::sqrt(v / double(n));
	r.bad = b.invalidOpcodes;
	b.lcd().render(r.px);
	for (int k = 0; k < 4; ++k) r.led[k] = b.led(k);
	for (int c = 0; c < 2; ++c) for (int i = 0; i < 1024; ++i)
	{
		auto& k = b.csp(c).base();
		r.csp.insert(r.csp.end(), {k.instr0[i], k.instr1[i], k.instr2[i], uint8_t(k.coefs[i] >> 8), uint8_t(k.coefs[i])});
	}
	return r;
}
int main(int argc, char** argv)
{
	if (argc < 4) return 1;
	const std::string dir = argv[1], out = argv[3];
	bool cmp = false; int from = 0, to = 128, jobs = 10;
	for (int i = 4; i < argc; ++i)
	{
		if (!strcmp(argv[i], "-i")) cmp = true;
		else if (!strcmp(argv[i], "-from")) from = atoi(argv[++i]);
		else if (!strcmp(argv[i], "-to")) to = atoi(argv[++i]);
		else if (!strcmp(argv[i], "-j")) jobs = atoi(argv[++i]);
	}
	const auto fw = buildFirmware({slurp(dir + "/VG1.MID"), slurp(dir + "/VG2.MID"), slurp(dir + "/VG3.MID"), slurp(dir + "/VG4.MID")});
	if (!fw.ok()) { puts(fw.error.c_str()); return 1; }
	const auto raw = slurp(argv[2]);
	std::vector<float> in(raw.size() / 4);
	std::memcpy(in.data(), raw.data(), in.size() * 4);
	std::atomic<int> next{from}, fails{0};
	std::mutex m;
	std::vector<std::thread> th;
	const auto db = [](double v) { return 20 * std::log10(v + 1e-9); };
	for (int t = 0; t < jobs; ++t) th.emplace_back([&]
	{
		for (int p; (p = next++) < to;)
		{
			auto r = run(fw.image, in, p, false);
			double diff = 0;
			if (cmp) { auto q = run(fw.image, in, p, true); for (size_t i = 0; i < r.o.size(); ++i) diff = std::max(diff, std::fabs(double(r.o[i]) - q.o[i])); }
			char n[32];
			std::snprintf(n, sizeof(n), "/p%03d", p);
			std::ofstream(out + n + ".f32", std::ios::binary).write((const char*)r.o.data(), long(r.o.size() * 4));
			std::ofstream(out + n + ".csp", std::ios::binary).write((const char*)r.csp.data(), long(r.csp.size()));
			std::ofstream f(out + n + ".pgm", std::ios::binary);
			f << "P5 160 64 255\n";
			for (auto v : r.px) f.put(char(v ? 20 : 200));
			const bool fail = r.bad || diff > 0 || r.rms[0] < 1e-4;
			if (fail) ++fails;
			std::lock_guard g(m);
			std::printf("%03d L %6.1f R %6.1f pk %6.1f tail %6.1f clip %d bad %llu led %02x%02x%02x%02x%s%s\n", p, db(r.rms[0]), db(r.rms[1]), db(r.pk), db(r.tail), r.clip,
				(unsigned long long)r.bad, r.led[0], r.led[1], r.led[2], r.led[3], cmp ? (diff > 0 ? " JIT DIFFERS" : " jit=int") : "", fail ? " <== FAIL" : "");
		}
	});
	for (auto& t : th) t.join();
	std::printf("%d failed\n", fails.load());
}
