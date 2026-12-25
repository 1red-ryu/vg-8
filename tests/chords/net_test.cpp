// net_test <mono 22050 Hz f32> <notes.f32> <onsets.f32> : the network on one window of 43844 samples, 172 frames, against the original
#include <chrono>
#include <cstdio>
#include <fstream>
#include "notenet.h"
static std::vector<float> slurp(const char* f) { std::ifstream i(f, std::ios::binary); std::vector<char> b((std::istreambuf_iterator<char>(i)), {}); std::vector<float> v(b.size() / 4); std::memcpy(v.data(), b.data(), v.size() * 4); return v; }
int main(int, char** v)
{
	const auto x = slurp(v[1]), n = slurp(v[2]), o = slurp(v[3]);
	vg8::NoteNet net; net.prepare(172, 0, 0, 0, 87, false);
	for (float s : x) net.push(s);
	const auto t = std::chrono::steady_clock::now();
	net.start(); while (net.step()) {}
	const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
	float dn = 0, dk = 0;
	for (int f = 0; f < 172; ++f) for (int i = 0; i < 88; ++i) { dn = std::max(dn, std::fabs(net.notes(f)[i] - n[size_t(f * 88 + i)])); dk = std::max(dk, std::fabs(net.onsets(f)[i] - o[size_t(f * 88 + i)])); }
	printf("largest difference: notes %.6f, onsets %.6f; %.1f ms\n", dn, dk, ms);
	return dn > 1e-3f || dk > 1e-3f;
}
