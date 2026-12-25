// mod_match <firmware dir> <type 1..6, EX also 8> <settings 0..3>: plays through the emulated unit and through ModCore, both from
// the same state, and compares the knob curves and every output sample of the modulation block.
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include "../../core/engine.h"
#include "../Source/ModCore.h"
using namespace vg8;
static std::vector<uint8_t> slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
int main(int argc, char** argv)
{
	if (argc < 4) return 2;
	const std::string d = argv[1];
	const int type = atoi(argv[2]), set = atoi(argv[3]);
	Engine eng; eng.prepare(48000);
	eng.loadFirmware({slurp(d + "/VG1.MID"), slurp(d + "/VG2.MID"), slurp(d + "/VG3.MID"), slurp(d + "/VG4.MID")});
	eng.boot();
	const bool ex = eng.model() == Model::ex;
	Board& b = eng.board(); b.setAdc(0, 255); b.setAdc(1, 255);
	float s[6] = {}, o[2];
	const auto run = [&](int ms) { for (int i = 0; i < ms * 32; ++i) b.process(s, o); };
	const auto key = [&](int k) { b.setSwitch(k, true); run(60); b.setSwitch(k, false); run(200); };
	key(kEffect); key(kF1); run(400);
	uint8_t* e = b.sram() + (ex ? 0x1786 : 0x3d02);
	if (ex)
	{
		// The value one below and a click of the dial: the OS does the rest as if it had been turned all the way
		e[0x2f] = uint8_t(type == vg8mod::kFlanger ? 3 : type == vg8mod::kAPhaser ? 8 : type - 1); b.turnDial(1); run(900);
		if (type == vg8mod::kDimCho) { for (int i = 0; i < 10 && e[0x2f] != type; ++i) { b.turnDial(-1); run(500); } }
		static const int kSet[4][8] = {{40, 40, 0, 47, 0, 1, 30, 0}, {63, 57, 23, 60, 31, 12, 17, 25}, {100, 100, 100, 100, 100, 91, 50, 76}, {0, 0, 0, 0, 31, 171, 0, 100}};
		uint8_t* sr = b.sram(); const uint32_t fl = 0x0e2d;
		const auto w = [&](uint32_t a) { return sr[a] | sr[a + 1] << 8; };
		const auto put = [&](uint32_t a, int x) { sr[a] = uint8_t(x); sr[a + 1] = uint8_t(x >> 8); };
		for (int page = 0; page < 2; ++page)
		{
			for (int i = page ? 0 : 1; i < w(fl + 6); ++i)
			{
				put(fl, w(fl) + (i - w(fl + 10)) * 19); put(fl + 10, i);
				const uint8_t* f = b.machine().bus().ptr(uint32_t(w(fl + 2) * 16 + w(fl)));
				const int a = (f[8] | f[9] << 8) + 16 * (f[10] | f[11] << 8) - 0x1786;
				static constexpr int kAt[8] = {0x30, 0x31, 0x32, 0x33, 0x34, -1, 0x37, 0x38};
				if (a == 0x2f) continue;
				int n = -1;
				for (int k = 0; k < 8; ++k) if (kAt[k] == a) n = kSet[set][k];
				if (a < 0 || a >= 188) { b.turnDial(kSet[set][5] - (e[0x35] + 128 * e[0x36])); run(900); continue; }	// RATE
				if (n < 0) continue;
				e[a] = uint8_t(n ? n - 1 : 1); b.turnDial(n ? 1 : -1); run(200);
			}
			if (page || !(b.led(3) & 0x40)) break;
			key(kPage);
		}
	}
	else
	for (int i = 0; i < 20 && e[0x2f] != type; ++i) { b.turnDial(type > e[0x2f] ? 1 : -1); run(200); }
	run(600);	// the OS loads the new type before it takes the next key
	// Move the knobs like a player: cursor along the page, dial by a different amount on every stop
	static const int kTurns[4][5] = {{0, 0, 0, 0, 0}, {17, 23, -13, 31, 11}, {70, 90, 40, 90, 60}, {-60, -60, -60, -60, 170}};
	int stop = 0;
	if (!ex) {
	const auto turn = [&] { const int n = kTurns[set][stop++]; for (int i = 0; i < std::abs(n); i += 10) { b.turnDial((n > 0 ? 1 : -1) * std::min(10, std::abs(n) - i)); run(150); } };
	const int upper = type == vg8mod::kTremolo ? 0 : type == vg8mod::kDimCho || type == vg8mod::kAPhaser ? 1 : 2;
	for (int i = 0; i < upper; ++i) { key(kRight); turn(); }
	if (type != vg8mod::kMPhaser) { key(kDown); for (int i = 0; i < 4; ++i) key(kLeft); for (int i = 0; i < 3; ++i) { turn(); if (i < 2) key(kRight); } }
	}
	run(700);

	vg8mod::Params p;
	p.type = e[0x2f]; p.choLevel = e[0x30]; p.depth = e[0x31]; p.feedback = e[0x32]; p.reso = e[0x33]; p.freq = e[0x34];
	p.rate = e[0x35] + 128 * e[0x36]; p.preDelay = e[0x37]; p.mPhase = e[0x38];
	p.ex = ex;
	const auto c = vg8mod::Coefs::from(p);
	auto& base = b.csp(1).base();
	auto& rt = b.csp(1).runtime();
	int bad = p.type == type ? 0 : 1;
	const auto coef = [&](int pc, int32_t want, const char* what) { if (base.coefs[pc] != want) { ++bad; std::printf("  %s: DSP %d, port %d\n", what, base.coefs[pc], want); } };
	const bool fla = type == vg8mod::kFlanger;
	if (type <= vg8mod::kStCho || fla)
	{
		coef(0x356, c.dry, "dry"); coef(0x31c, c.send, "send"); coef(type == vg8mod::kTwinCho || fla ? 0x31a : 0x31b, c.feedback, "feedback"); if (fla) coef(0x2fb, c.phase, "phase");
		coef(0x2fd, 30721 + c.delay, "delay"); coef(0x2fe, c.depth, "depth"); coef(0x343, c.rate, "rate");
	}
	else if (type == vg8mod::kTremolo) { coef(0x30d, c.rate, "rate"); coef(0x310, c.phase, "phase"); coef(0x312, c.trem, "depth"); coef(0x313, c.tremBase, "base"); }
	else { coef(0x311, c.centre, "centre"); coef(0x31a, c.reso, "reso"); coef(0x310, c.sweep, "sweep"); if (type == vg8mod::kAPhaser) { coef(0x30d, c.rate, "rate"); coef(0x30f, c.phase, "phase"); } }

	// Take over the state of the DSP
	const auto m = [&](int a) { return rt.iram[size_t((a + rt.iramPos) & IRAM_MASK)]; };
	auto core = std::make_unique<vg8mod::Core>();
	core->setPhase(m(0x55));
	core->tap1 = m(0x53); core->tap2 = m(0x51); core->tap3 = m(0x4b); core->tap4 = m(0x4e); core->lineIn = m(0x4a);
	for (int i = 0; i < 5; ++i) { core->chainA[size_t(i)] = m(0x4a + i); core->chainB[size_t(i)] = m(0x4f + i); }
	for (int i = 0; i < 2048; ++i)
	{
		core->m_line1[size_t(i)] = rt.eram[(30720 + rt.eramPos + uint32_t(i)) & 0x1ffff];
		core->m_line2[size_t(i)] = rt.eram[(28672 + rt.eramPos + uint32_t(i)) & 0x1ffff];
	}

	// Two seconds of plucked tones with noise at the start of each, up to the point where the DSP saturates
	std::mt19937 rng(5);
	std::uniform_real_distribution<float> noise(-1, 1);
	int64_t wrong = 0, first = -1; int32_t worst = 0, peak = 0;
	const int n = 64000;
	const std::vector<int16_t> before(base.coefs + 0x2fa, base.coefs + 0x363);
	for (int i = 0; i < n; ++i)
	{
		const int k = i % 8000; const float t = float(k) / 32000.f, f = 82.4f * float(1 + i / 8000);
		s[1] = 0.9f * std::exp(-6 * t) * (std::sin(6.2831853f * f * t) + 0.5f * std::sin(12.566371f * f * t)) * 0.6f + (k < 200 ? 0.3f * noise(rng) : 0.f);
		s[4] = 0.4f * std::exp(-3 * t) * std::sin(6.2831853f * 1.498f * f * t);
		b.process(s, o);
		const int32_t x = m(0x47), l = m(0x57), r = m(0x58);
		const auto y = core->process(type, c, x);
		const int32_t err = std::max(std::abs(y.l - l), std::abs(y.r - r));
		peak = std::max({peak, std::abs(l), std::abs(r)});
		if (err) { ++wrong; if (first < 0) { first = i; std::printf("  first at %d: x %d DSP %d %d port %d %d\n", i, x, l, r, y.l, y.r); } }
		worst = std::max(worst, err);
	}
	for (int i = 0x2fa; i < 0x363; ++i) if (base.coefs[i] != before[size_t(i - 0x2fa)]) std::printf("  the OS changed %03x: %d -> %d\n", i, before[size_t(i - 0x2fa)], base.coefs[i]);
	if (peak < 100000) { ++bad; std::printf("  too quiet: peak %d\n", peak); }
	std::printf("%s type %d set %d: level %d fb %d delay %d depth %d rate %d reso %d freq %d m-phase %d; %lld of %d samples differ, worst %d, peak %.2f\n", bad || wrong ? "FAIL" : "PASS",
		p.type, set, p.choLevel, p.feedback, p.preDelay, p.depth, p.rate, p.reso, p.freq, p.mPhase, static_cast<long long>(wrong), n, worst, peak / 8388608.);
	return bad || wrong ? 1 : 0;
}
