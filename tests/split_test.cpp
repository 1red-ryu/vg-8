// split_test <stems.f32> <mix.f32> <notes.txt> <rate> <shift> <octave|auto> [<out.f32>] : the note splitter against separately rendered strings.
// stems: 6 channels, interleaved, string 1 first. notes: "start length note string" a line, seconds. shift: what was added to the notes when they were played
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include "notesplit.h"
using namespace vg8;
static std::vector<float> slurp(const char* f) { std::ifstream i(f, std::ios::binary); std::vector<char> b((std::istreambuf_iterator<char>(i)), {}); std::vector<float> v(b.size() / 4); std::memcpy(v.data(), b.data(), v.size() * 4); return v; }
int main(int argc, char** argv)
{
	if (argc < 7) return 2;
	const auto st = slurp(argv[1]), mix = slurp(argv[2]);
	const double rate = atof(argv[4]); const int shift = atoi(argv[5]), len = int(mix.size());
	struct N { double t, d; int n, s; }; std::vector<N> notes;
	{ std::ifstream f(argv[3]); N x; while (f >> x.t >> x.d >> x.n >> x.s) notes.push_back(x); }
	auto sp = std::make_unique<NoteSplitter>();
	sp->setOctave(strcmp(argv[6], "auto") ? atoi(argv[6]) : NoteSplitter::kAuto);
	double worst = 0, sum = 0; int fails = 0;
	std::vector<float> first;
	for (const int block : {512, 64, 333})
	{
		sp->setFound(0);
		sp->prepare(rate);
		const int lat = sp->latency(), total = len + lat;
		std::vector<std::vector<float>> y(6, std::vector<float>(size_t(total)));
		std::map<std::pair<int64_t, int>, int> got;
		sp->onString = [&](int note, int string, int64_t time) { got[{time, note}] = string; };
		for (int at = 0; at < total; at += block)
		{
			const int n = std::min(block, total - at);
			struct E { int at; bool on; int note, string; }; std::vector<E> ev;
			for (auto& x : notes) { const int a = int(x.t * rate), b = int((x.t + x.d) * rate); if (a >= at && a < at + n) ev.push_back({a - at, true, x.n + shift, x.s}); if (b >= at && b < at + n) ev.push_back({b - at, false, x.n + shift, x.s}); }
			std::stable_sort(ev.begin(), ev.end(), [](auto& a, auto& b) { return a.at != b.at ? a.at < b.at : a.on < b.on; });
			for (auto& e : ev) if (e.on) sp->noteOn(e.note, e.at); else sp->noteOff(e.note, e.at);
			std::vector<float> in(size_t(n), 0.f); for (int i = 0; i < n && at + i < len; ++i) in[size_t(i)] = mix[size_t(at + i)];
			float* o[6]; for (int s = 0; s < 6; ++s) o[s] = &y[size_t(s)][size_t(at)];
			const auto t = std::chrono::steady_clock::now();
			sp->process(in.data(), o, n);
			const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
			sum += block == 64 ? ms : 0; if (block == 64) worst = std::max(worst, ms);
		}
		int wrong = 0; std::string which;
		for (auto& x : notes) if (const auto g = got.find({int64_t(x.t * rate), x.n + shift}); g == got.end() || g->second != x.s) { ++wrong; if (g != got.end()) which += " " + std::to_string(x.n) + ":" + std::to_string(x.s) + ">" + std::to_string(g->second); else which += " lost"; }
		double err = 0, all = 0, mean = 0; std::string per;
		std::vector<float> out;
		for (int i = 0; i < len; ++i) { double q = 0; for (int s = 0; s < 6; ++s) { q += y[size_t(s)][size_t(i + lat)]; out.push_back(y[size_t(s)][size_t(i + lat)]); } err += (q - mix[size_t(i)]) * (q - mix[size_t(i)]); all += mix[size_t(i)] * mix[size_t(i)]; }
		for (int s = 0; s < 6; ++s) { double a = 1e-15, b = 1e-15; for (int i = 0; i < len; ++i) { const double r = st[size_t(i * 6 + s)], d = y[size_t(s)][size_t(i + lat)] - r; a += r * r; b += d * d; } const double v = 10 * std::log10(a / b); mean += v / 6; char c[16]; snprintf(c, 16, " %5.1f", v); per += c; }
		const auto sc = sp->finder().scores();
		printf("block %3d: signal to leak%s | mean %.1f dB; strings add up to the mix within %.0f dB; %d of %zu notes on another string%s; octave %d (%.2f %.2f %.2f)\n", block, per.c_str(), mean, 10 * std::log10(err / all + 1e-20), wrong, notes.size(), which.c_str(), sp->octave(), sc[0], sc[1], sc[2]);
		if (10 * std::log10(err / all + 1e-20) > -24) ++fails;	// not exact where an attack is held back
		if (first.empty()) first = out; else if (first != out) { double d = 0; for (size_t i = 0; i < out.size(); ++i) d = std::max(d, double(std::fabs(out[i] - first[i]))); printf("  differs from block 512 by %.2g\n", d); if (d > 1e-5) ++fails; }
	}
	printf("load at block 64: %.1f %% of real time, worst block %.2f ms of %.2f\n", sum / (len / rate * 10), worst, 64000 / rate);
	if (argc > 7) std::ofstream(argv[7], std::ios::binary).write(reinterpret_cast<const char*>(first.data()), std::streamsize(first.size() * 4));
	return fails;
}
