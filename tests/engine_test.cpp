// engine_test <firmware dir> : checks the engine the way a host drives it. Every line says PASS or FAIL.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <thread>
#include "../core/engine.h"
using namespace vg8;
static std::vector<uint8_t> slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
static int g_fail = 0;
static void check(bool ok, const char* fmt, auto... a) { char b[256]; std::snprintf(b, sizeof b, fmt, a...); std::printf("%s  %s\n", ok ? "PASS" : "FAIL", b); g_fail += !ok; }
struct Out { std::vector<float> l, r; double worst = 0, mean = 0; };
// in: six channels of n samples
static Out drive(Engine& e, const std::vector<std::vector<float>>& in, double rate, const std::function<int(int)>& block, const std::function<void(int)>& at = {})
{
	const int n = int(in[0].size());
	Out o; o.l.resize(size_t(n)); o.r.resize(size_t(n));
	double total = 0;
	for (int i = 0, k = 0; i < n; ++k)
	{
		const int m = std::min(block(k), n - i);
		if (at) at(i);
		const float* p[6]; for (int c = 0; c < 6; ++c) p[c] = in[size_t(c)].data() + i;
		const auto t = std::chrono::steady_clock::now();
		e.process(p, o.l.data() + i, o.r.data() + i, m);
		const double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
		total += el;
		o.worst = std::max(o.worst, el / (m / rate));
		i += m;
	}
	o.mean = total / (n / rate);
	return o;
}
static std::vector<std::vector<float>> pluck(double rate, double sec, float amp = 0.4f)
{
	static constexpr double f[6] = {329.63, 246.94, 196, 146.83, 110, 82.41};
	std::vector<std::vector<float>> x(6, std::vector<float>(size_t(rate * sec)));
	for (int s = 0; s < 6; ++s) for (size_t i = 0; i < x[0].size(); ++i)
	{
		const double t = double(i) / rate - 0.02 * (5 - s); if (t < 0) continue;
		double v = 0; for (int k = 1; k * f[s] < 9000; ++k) v += std::sin(3.14159 * k * 0.13) / k * std::sin(6.283185307 * k * f[s] * t) * std::exp(-t * (1 + 0.0025 * k * f[s]));
		x[size_t(s)][i] = float(v * amp * std::min(1., t / 0.001));
	}
	return x;
}
static double rms(const std::vector<float>& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += double(v[i]) * v[i]; return std::sqrt(s / double(b - a)); }
int main(int argc, char** argv)
{
	const std::string d = argc > 1 ? argv[1] : "firmware";
	const std::vector<std::vector<uint8_t>> files{slurp(d + "/VG1.MID"), slurp(d + "/VG2.MID"), slurp(d + "/VG3.MID"), slurp(d + "/VG4.MID")};
	const bool ex = buildFirmware(files).model == Model::ex;
	const size_t kEdit = ex ? 0x1786 : 0x3d02, kStored = ex ? 0x16c6 : 0x3da2, kSize = ex ? 188 : 160;
	const int only = argc > 2 ? atoi(argv[2]) : 0;	// 1..6 runs one part, so that parts can run side by side
	const auto part = [&](int n) { return only == 0 || only == n; };
	// 1. analog + resampling chain: delay and response at each host rate
	if (part(1)) for (double rate : {44100., 48000., 88200., 96000., 192000.})
	{
		Engine e; e.testThrough = true; e.prepare(rate); e.setInput(Engine::kHex, 1);
		const int n = int(rate * 0.25);
		std::string line; bool ok = true; double dly = 0;
		for (double f : {50., 1000., 5000., 10000., 14000.})
		{
			std::vector<std::vector<float>> x(6, std::vector<float>(size_t(n)));
			for (int i = 0; i < n; ++i) x[0][size_t(i)] = float(0.5 * std::sin(6.283185307179586 * f * i / rate));
			e.prepare(rate);
			auto o = drive(e, x, rate, [](int) { return 256; });
			double c = 0, s = 0; for (int i = n / 2; i < n; ++i) { const double p = 6.283185307179586 * f * (i - e.latency()) / rate; c += o.l[size_t(i)] * std::cos(p); s += o.l[size_t(i)] * std::sin(p); }
			const double g = 2 * std::hypot(c, s) / (n / 2) / 0.5, ph = std::atan2(c, s);
			if (f == 1000) dly = -ph / (6.283185307 * f) * 1e6;
			char b[48]; std::snprintf(b, sizeof b, " %.0f:%+.1f", f, 20 * std::log10(g)); line += b;
			// expected: analog in, hold droop, analog out
			const double w = 6.283185307 * f, t = 18e3 * 560e-12, R = 5600, C1 = 2700e-12, C2 = .012e-6, C3 = 150e-12;
			const double hi = 1 / std::hypot(1 - w * w * t * t, w * t);
			const double ho = 1 / std::hypot(1 - w * w * R * R * 2 * C3 * (C1 + C2), w * R * (3 * C3 + C1) - w * w * w * R * R * R * C1 * C2 * C3);
			const double a = 3.14159265 * f / 32000, want = hi * ho * std::sin(a) / a;
			if (std::fabs(20 * std::log10(g / want)) > (f > 13000 ? 1.0 : 0.3)) { ok = false; std::snprintf(b, sizeof b, "(want %+.1f)", 20 * std::log10(want)); line += b; }
		}
		check(ok && std::fabs(dly) < 60, "%6.0f Hz host: latency %d, left over %.0f us, response dB%s", rate, e.latency(), dly, line.c_str());
	}
	const std::vector<std::vector<float>> quiet(6, std::vector<float>(size_t(48000 * 0.35)));
	const auto x = pluck(48000, 2);
	const auto press = [&](Engine& e, int k) { e.setButton(k, true); e.setButton(k, false); drive(e, quiet, 48000, [](int) { return 480; }); };
	// 2. boot, sound, block size independence, load
	if (part(2))
	{
	Engine a, b2;
	std::string err = a.loadFirmware(files); b2.loadFirmware(files);
	check(err.empty(), "firmware loads %s", err.c_str());
	const auto t0 = std::chrono::steady_clock::now();
	a.prepare(48000); a.boot();
	check(a.ready(), "boot takes %.2f s", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
	b2.prepare(48000); b2.boot();
	auto o1 = drive(a, x, 48000, [](int) { return 512; });
	auto o2 = drive(b2, x, 48000, [](int k) { return 1 + (k * 37) % 300; });
	double diff = 0; for (size_t i = 0; i < o1.l.size(); ++i) diff = std::max(diff, double(std::fabs(o1.l[i] - o2.l[i])));
	check(rms(o1.l, 0, 96000) > 0.01, "sound, %.1f dB RMS", 20 * std::log10(rms(o1.l, 0, 96000)));
	check(diff == 0, "same output for any block size (difference %g)", diff);
	check(o1.mean < 0.35, "load %.0f%% of one core, worst 512 block %.0f%%", o1.mean * 100, o1.worst * 100);
	// 3. patch changes while playing: how long is the longest block
	auto o3 = drive(a, pluck(48000, 4), 48000, [](int) { return 256; }, [&](int i) { if (i % 9600 == 0) a.turnDial(1); });
	check(o3.worst < 1, "20 patch changes while playing: worst 256 block %.0f%% of its time", o3.worst * 100);
	check(a.invalidOpcodes() == 0, "no unknown CPU instructions");
	}
	// 4. edit a patch, save, restore in a new engine
	int pn = 3;
	for (int want : {7, 128 + 10, ex ? 128 + 117 : 128 + 26}) if (part(pn++))
	{
		Engine s; s.loadFirmware(files); s.prepare(48000); s.boot();
		
		for (int k = 0; k < 4 && s.patch() != want; ++k)	// the OS itself may drop a click of a fast turn
		{
			if (want < 64) s.turnDial(want - s.patch()); else s.selectPatch(want - 64);
			for (int i = 0; i < 6; ++i) drive(s, quiet, 48000, [](int) { return 480; });
		}
		const int target = s.patch(); drive(s, quiet, 48000, [](int) { return 480; }); drive(s, quiet, 48000, [](int) { return 480; });
		press(s, kEqVol); press(s, kF1); s.turnDial(9); drive(s, quiet, 48000, [](int) { return 480; }); press(s, kPlay);
		const auto st = s.state();
		std::vector<uint8_t> edit(s.board().sram() + kEdit, s.board().sram() + kEdit + kSize), orig(s.board().sram() + kStored, s.board().sram() + kStored + kSize);
		check(edit != orig && target == want, "patch %d edited", s.patch());
		Engine r; r.loadFirmware(files); r.prepare(48000); check(r.setState(st), "state of %zu bytes loads", st.size());
		r.boot(); drive(r, quiet, 48000, [](int) { return 480; });
		check(r.patch() == target && !std::memcmp(r.board().sram() + kEdit, edit.data(), kSize), "patch %d and its edit are back", r.patch());
		for (size_t i = 0; i < kSize; ++i) if (r.board().sram()[kEdit + i] != edit[i]) std::printf("  byte %zu is %d, was %d, stored %d\n", i, r.board().sram()[kEdit + i], edit[i], orig[i]);
		check(!std::memcmp(r.board().sram() + kStored, orig.data(), kSize), "COMPARE still has the stored version");
		check(!std::memcmp(r.board().sram() + 0x5800, s.board().sram() + 0x5800, 64 * 160 > 0x2800 ? 0x2800 : 64 * 160), "user patches untouched");
		for (int c = 0; c < 2; ++c)
		{
			int prog = 0, coef = 0; std::string where;
			auto &p = s.board().csp(c).base(), &q = r.board().csp(c).base();
			for (int i = 0; i < 1018; ++i) { prog += p.instr0[i] != q.instr0[i] || p.instr1[i] != q.instr1[i] || p.instr2[i] != q.instr2[i]; if (p.coefs[i] != q.coefs[i]) { ++coef; char t[32]; std::snprintf(t, sizeof t, " %03x:%d/%d", i, p.coefs[i], q.coefs[i]); if (where.size() < 150) where += t; } }
			check(prog == 0 && coef < 40, "DSP %d: %d program and %d coefficient differences%s", c + 1, prog, coef, where.c_str());
		}
		// Free running LFOs and oscillators make no two passes alike: the new unit has to lie within what the old one does by itself
		double lo = 99, hi = -99, got = 0;
		const auto level = [](const Out& o) { return 10 * std::log10(std::pow(rms(o.l, 0, 96000), 2) + std::pow(rms(o.r, 0, 96000), 2)); };
		for (int k = 0; k < 4; ++k) { const double v = level(drive(s, x, 48000, [](int) { return 480; })); lo = std::min(lo, v); hi = std::max(hi, v); drive(s, quiet, 48000, [&](int) { return 480; }); }
		got = level(drive(r, x, 48000, [](int) { return 480; }));
		check(got > lo - 1 && got < hi + 1, "sounds the same: %.1f dB, before %.1f to %.1f dB", got, lo, hi);
	}
	// 5. card: insert blank, write, survives the state
	if (part(6))
	{
		Engine s; s.loadFirmware(files); s.prepare(48000); s.boot(); s.insertCard(nullptr);
		drive(s, quiet, 48000, [](int) { return 480; }); press(s, kWrite); s.turnDial(64); drive(s, quiet, 48000, [](int) { return 480; }); drive(s, quiet, 48000, [](int) { return 480; });
		press(s, kF1); press(s, kF1); for (int i = 0; i < (ex ? 24 : 12); ++i) drive(s, quiet, 48000, [](int) { return 480; });
		const auto c = s.cardImage();
		check(!std::memcmp(c.data(), "Roland VG-8", 11) && !std::memcmp(c.data() + (ex ? 0x4000 : 0x20), "V-INTAGE", 8), "blank card formats and takes patch CA11");
		Engine r; r.loadFirmware(files); r.prepare(48000); r.setState(s.state()); r.boot();
		check(r.cardImage() == s.cardImage() && r.patch() == s.patch(), "card and card patch %d are back", r.patch());
	}
	// 6. single notes in SOLO mode against the same notes on the right strings, through synth and guitar patches
	if (only == 0 || only >= 7)
	{
		struct N { int str; double f; };
		static constexpr N mel[] = {{5, 82.41}, {5, 98.0}, {4, 110.0}, {4, 130.81}, {3, 146.83}, {3, 164.81}, {2, 196.0}, {2, 220.0}, {1, 246.94}, {1, 293.66}, {0, 329.63}, {0, 392.0}, {0, 440.0}, {3, 164.81}, {5, 87.31}, {0, 349.23}};
		const double rate = 48000, len = 0.5;
		const size_t nn = std::size(mel), nl = size_t(rate * len);
		std::vector<std::vector<float>> hex(6, std::vector<float>(nn * nl)), one(6, std::vector<float>(nn * nl));
		for (size_t k = 0; k < nn; ++k) for (size_t i = 0; i < nl; ++i)
		{
			const double t = double(i) / rate; double v = 0;
			for (int h = 1; h * mel[k].f < 9000; ++h) v += std::sin(3.14159 * h * 0.13) / h * std::sin(6.283185307 * h * mel[k].f * t) * std::exp(-t * (1 + 0.0025 * h * mel[k].f));
			hex[size_t(mel[k].str)][k * nl + i] = one[0][k * nl + i] = float(v * 0.6 * std::min(1., t / 0.001) * std::min(1., (len - t) / 0.02));
		}
		// strength of the played pitch class (any octave) in each note's second half
		const auto tuned = [&](const std::vector<float>& x, size_t k, double f0)
		{
			double best = 0, all = 1e-12;
			const size_t a = k * nl + nl / 3, n = nl / 2;
			for (size_t i = 0; i < n; ++i) all += double(x[a + i]) * x[a + i];
			for (double o : {0.5, 1., 2., 3., 4.}) { double c = 0, q = 0; for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos(6.283185307 * double(i) / double(n)), p = 6.283185307 * f0 * o * double(i) / rate; c += x[a + i] * w * std::cos(p); q += x[a + i] * w * std::sin(p); } best += 8 * (c * c + q * q) / double(n) / 3; }
			return best / all;
		};
		int pm = 7;
		for (int pt : {0, 7, 46, 58}) if (part(pm++))
		{
			Engine h, m, g;
			for (auto* e : {&h, &m, &g}) { e->loadFirmware(files); e->prepare(rate); e->boot(); e->turnDial(pt); for (int i = 0; i < 6; ++i) drive(*e, quiet, rate, [](int) { return 480; }); }
			m.setInput(Engine::kSolo, 0.25f); g.setInput(Engine::kGuitar, 0.25f);
			auto oh = drive(h, hex, rate, [](int) { return 480; }), om = drive(m, one, rate, [](int) { return 480; }), og = drive(g, one, rate, [](int) { return 480; });
			int ok[3] = {};
			for (size_t k = 0; k < nn; ++k) { ok[0] += tuned(oh.l, k, mel[k].f) > 0.1; ok[1] += tuned(om.l, k, mel[k].f) > 0.1; ok[2] += tuned(og.l, k, mel[k].f) > 0.1; }
			const double lh = 20 * std::log10(rms(oh.l, 0, oh.l.size())), lm = 20 * std::log10(rms(om.l, 0, om.l.size())), lg = 20 * std::log10(rms(og.l, 0, og.l.size()));
			check(ok[1] >= ok[0] - 2 && std::fabs(lh - lm) < 6, "patch %d of %d notes in tune: six strings %d, SOLO %d, GUITAR %d; level %.1f / %.1f / %.1f dB", h.patch(), int(nn), ok[0], ok[1], ok[2], lh, lm, lg);
		}
	}
	// 7. volume control on the GK-2A (assigned to Pickup Level here: in front of the driven amp, so half is only a little quieter) and the pedal
	if (part(11))
	{
		Engine e; e.loadFirmware(files); e.prepare(48000); e.boot();
		const auto level = [&] { drive(e, quiet, 48000, [](int) { return 480; }); auto o = drive(e, x, 48000, [](int) { return 480; }); return 20 * std::log10(rms(o.l, 0, o.l.size()) + 1e-9); };
		std::string line; char b[64]; double g[3], p[3];
		for (int i = 0; i < 3; ++i) { e.setGkVolume(float(i) / 2); g[i] = level(); }
		for (int i = 0; i < 3; ++i) { e.setPedal(float(i) / 2); p[i] = level(); }
		std::snprintf(b, sizeof b, "unplugged pedal %.1f %.1f %.1f, ", p[0], p[1], p[2]); line += b;
		check(g[0] < g[2] - 30 && g[1] < g[2] - 1, "GK volume 0, 50, 100 %%: %.1f, %.1f, %.1f dB", g[0], g[1], g[2]);
		check(std::fabs(p[0] - p[2]) < 1, "%sdoes nothing", line.c_str());
		e.setPort(kPedalPlugged, true);
		for (int i = 0; i < 3; ++i) { e.setPedal(float(i) / 2); p[i] = level(); }
		check(std::fabs(p[0] - p[2]) > 1, "plugged pedal 0, 50, 100 %%: %.1f, %.1f, %.1f dB", p[0], p[1], p[2]);
	}
	std::printf("%d failed\n", g_fail);
	return g_fail;
}
