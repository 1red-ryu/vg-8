// chord_test <mix.f32> <rate> <notes.txt|-> <out.f32|-> [hop ahead slack high low strike] : six strings from a recording without MIDI.
// Prints the notes it found, and against known notes ("start length note string" a line) how many are right
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include "chords.h"
using namespace vg8;
static std::vector<float> slurp(const char* f) { std::ifstream i(f, std::ios::binary); std::vector<char> b((std::istreambuf_iterator<char>(i)), {}); std::vector<float> v(b.size() / 4); std::memcpy(v.data(), b.data(), v.size() * 4); return v; }
int main(int argc, char** argv)
{
	const auto x = slurp(argv[1]); const double rate = atof(argv[2]);
	const auto arg = [&](int i, double d) { return argc > i ? atof(argv[i]) : d; };
	std::vector<float> first; int fails = 0;
	struct Note { double t, d; int n; }; std::vector<Note> found;
	for (const int block : {480, 64})
	{
		auto c = std::make_unique<ChordSplitter>();
		auto& f = c->finder();
		f.hop = int(arg(5, f.hop)); f.ahead = int(arg(6, f.ahead)); c->slack = int(arg(7, c->slack)); f.high = float(arg(8, f.high)); f.low = float(arg(9, f.low)); f.strike = float(arg(10, f.strike)); c->follow = arg(11, 1) != 0;
		c->prepare(rate);
		found.clear();
		c->onEvent = [&](const ChordFinder::Event& e) { if (e.on) found.push_back({double(e.time) / rate, -1, e.note}); else for (auto& q : found) if (q.n == e.note && q.d < 0) q.d = double(e.time) / rate - q.t; };
		const int lat = c->latency(), len = int(x.size()), total = len + lat;
		std::vector<std::vector<float>> y(6, std::vector<float>(size_t(total)));
		double worst = 0, sum = 0;
		for (int at = 0; at < total; at += block)
		{
			const int n = std::min(block, total - at);
			std::vector<float> in(size_t(n), 0.f); for (int i = 0; i < n && at + i < len; ++i) in[size_t(i)] = x[size_t(at + i)];
			float* o[6]; for (int s = 0; s < 6; ++s) o[s] = &y[size_t(s)][size_t(at)];
			const auto t = std::chrono::steady_clock::now();
			c->process(in.data(), o, n);
			const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
			sum += ms; worst = std::max(worst, ms);
		}
		std::vector<float> out; double err = 0, all = 1e-20;
		for (int i = 0; i < len; ++i) { double q = 0; for (int s = 0; s < 6; ++s) { out.push_back(y[size_t(s)][size_t(i + lat)]); q += out.back(); } err += (q - x[size_t(i)]) * (q - x[size_t(i)]); all += x[size_t(i)] * x[size_t(i)]; }
		printf("block %d: latency %.0f ms, load %.1f %%, worst block %.2f of %.2f ms, adds up within %.0f dB, %zu notes, tuning %+.0f\n", block, lat / rate * 1000, sum / (total / rate * 10), worst, block / rate * 1000, 10 * std::log10(err / all + 1e-20), found.size(), f.tuning());
		if (getenv("VG8_TOP")) printf("top %.1f\n", f.net().top());
		if (first.empty()) first = out; else if (first != out) { printf("  differs from the other block size\n"); ++fails; }
	}
	for (auto& q : found) if (q.d < 0) q.d = x.size() / rate - q.t;
	if (strcmp(argv[3], "-"))
	{
		std::vector<Note> want; { std::ifstream f(argv[3]); Note q; int s; while (f >> q.t >> q.d >> q.n >> s) want.push_back(q); }
		double best = -1, bad = 0, len = 0; int starts = 0, oct = 0;
		for (auto& w : want) len += w.d;
		for (const int o : {0, -12, 12})
		{
			double c = 0, b = 0; int st = 0;
			for (auto& w : want) { double g = 0; bool s = false; for (auto& q : found) if (q.n == w.n + o) { g += std::max(0., std::min(q.t + q.d, w.t + w.d) - std::max(q.t, w.t)); s |= std::fabs(q.t - w.t) < 0.1; } c += std::min(g, w.d); st += s; }
			for (auto& q : found) { bool ok = false; for (auto& w : want) ok |= q.n == w.n + o && q.t < w.t + w.d + 0.4 && q.t + q.d > w.t; if (!ok) b += q.d; }
			if (c > best) { best = c; bad = b; starts = st; oct = o; }
		}
		printf("RESULT covered %.0f %%, starts found %d of %zu, wrong notes %.0f %% (octave %d)\n", 100 * best / len, starts, want.size(), 100 * bad / len, oct);
	}
	else for (auto& q : found) printf("%.2f %.2f %d\n", q.t, q.d, q.n);
	if (strcmp(argv[4], "-")) std::ofstream(argv[4], std::ios::binary).write(reinterpret_cast<const char*>(first.data()), std::streamsize(first.size() * 4));
	return fails;
}
