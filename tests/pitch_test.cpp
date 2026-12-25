// pitch_test <stems.f32 at 32 kHz, 6 channels> <notes.txt> <octave> : both pitch detectors on single strings with known notes
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>
#include "pitchdsp.h"
struct N { double t, d; int n, s; };
template <class D> static void run(const char* name, const std::vector<float>& x, const std::vector<N>& notes, int oct)
{
	std::vector<double> off; int good = 0, half = 0, other = 0, none = 0, all = 0; std::vector<double> first;
	for (int s = 0; s < 6; ++s)
	{
		D d(s); double t2[2] = {}; int k = 0; typename D::Packet p;
		std::vector<std::pair<double, double>> per;	// time, cents against A4
		for (size_t i = 0; i < x.size() / 6; ++i)
			if (d.process(x[i * 6 + size_t(s)], p))
			{
				if (p.period == 0x8000) { k = 0; continue; }
				t2[k++ & 1] = p.period;
				if (k >= 2) per.push_back({i / 32000., 6900 + 1200 * std::log2(2048000. / (t2[0] + t2[1]) / 440)});
			}
		for (auto& n : notes) if (n.s == s)
		{
			bool yet = false;
			for (auto& q : per) if (q.first > n.t + 0.004 && q.first < n.t + n.d)
			{
				const double c = q.second - 100 * (n.n + oct);
				if (!yet && std::fabs(c) < 60) { yet = true; first.push_back(q.first - n.t); }
				if (q.first < n.t + 0.06) continue;
				++all; if (std::fabs(c) < 60) { ++good; off.push_back(c); } else if (std::fabs(c - 1200) < 90) ++half; else ++other;
			}
			none += !yet;
		}
	}
	if (off.empty() || first.empty()) { printf("%s: nothing\n", name); return; }
	std::sort(off.begin(), off.end()); std::sort(first.begin(), first.end());
	printf("%-8s right %3d %%, octave up %3d %%, other %3d %%; wobble +-%.1f cents (middle 80 %%); first right period after %.0f ms (half), %.0f ms (90 %%); %d of %zu notes never\n", name, 100 * good / all, 100 * half / all, 100 * other / all,
		(off[off.size() * 9 / 10] - off[off.size() / 10]) / 2, first[first.size() / 2] * 1000, first[first.size() * 9 / 10] * 1000, none, notes.size());
}
int main(int n_, char** v)
{
	if (n_ < 4) { printf("pitch_test <six strings, 32 kHz float> <notes: time length note string> <octave>\n"); return 2; }
	std::ifstream i(v[1], std::ios::binary); std::vector<char> b((std::istreambuf_iterator<char>(i)), {}); std::vector<float> x(b.size() / 4); std::memcpy(x.data(), b.data(), x.size() * 4);
	std::vector<N> n; { std::ifstream f(v[2]); N q; while (f >> q.t >> q.d >> q.n >> q.s) n.push_back(q); }
	run<vg8::PitchDsp>("ours", x, n, atoi(v[3])); run<vg8::PitchPatent>("patent", x, n, atoi(v[3]));
}
