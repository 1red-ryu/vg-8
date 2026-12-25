// The modulation block of the VG-8 and VG-8EX (EFFECT > MOD): ST-CHO, TWIN-CHO, DIM-CHO, A-PHASER, M-PHASER, TREMOLO
// and the FLANGER that only the EX has. The other six are the same program in both units, coefficient for coefficient.
// Own code, written from what the effect DSP does: same 24 bit words, 16 bit coefficients, truncation, LFO, delay
// interpolation and knob curves, at the unit's 32 kHz. Test/mod_match.cpp compares it with the emulated DSP sample
// by sample. HEX-PAN is left out: it needs the six separate strings.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>

namespace vg8mod
{
	enum Type : int { kDimCho = 1, kTwinCho, kStCho, kAPhaser, kMPhaser, kTremolo, kHexPan, kFlanger };	// numbers as in the patch memory

	struct Params
	{
		int type = kStCho;
		int choLevel = 40, feedback = 0, preDelay = 30, depth = 40;	// 0..100, 0..100, 0..50 (ms, FLANGER 0..20 ms), 0..100
		int rate = 1;		// 0..199 = 0.1..20.0 Hz
		int reso = 47, freq = 0, mPhase = 0;	// 0..100
		bool ex = false;	// the EX's A-PHASER has a FREQ knob, the VG-8's sits at one frequency
		bool operator==(const Params&) const = default;
	};

	struct Coefs
	{
		// chorus
		int32_t dry = 0, send = 0, feedback = 0, delay = 0, depth = 0;
		// phaser / tremolo
		int32_t reso = 0, sweep = 0, centre = 0, phase = 0, trem = 0, tremBase = 0;
		int32_t rate = 0;

		static int32_t percent(int v) { return v * 32767 / 100 + (v % 25 == 0 && v % 100 ? 1 : 0); }
		static Coefs from(const Params& p)
		{
			Coefs c;
			c.dry = 32767 - p.choLevel * 9830 / 100;
			c.send = p.choLevel * 22937 / 100;
			c.feedback = p.type == kDimCho ? 0 : p.feedback * 32512 / 100;
			c.delay = p.type == kFlanger ? p.preDelay * 639 / 50 : p.preDelay * 799 / 25;
			c.depth = 1 + p.depth * 1637 / 100;
			c.reso = -1 - p.reso * 32255 / 100;
			c.sweep = p.type == kMPhaser ? 0 : p.depth * 29491 / 100;
			c.centre = p.type == kMPhaser ? 32767 - percent(p.freq) + (p.freq % 25 == 0 && p.freq % 100 ? 1 : 0) : p.ex ? 32767 - p.freq * 32636 / 100 : 458;
			c.phase = p.type == kMPhaser ? 0 : percent(p.mPhase);
			c.trem = percent(p.depth);
			c.tremBase = 32767 - p.depth * 29491 / 100;
			const int n = p.rate + 1;
			c.rate = n * 512 / 10 - (n % 5 == 0 && n < 200 ? 1 : 0);
			return c;
		}
	};

	class Core
	{
	public:
		static constexpr int kRate = 32000;
		struct Out { int32_t l, r; };

		void clear() { *this = Core{}; }
		void setPhase(int32_t p) { m_phase = p; }
		int32_t phase() const { return m_phase; }

		// x and the outputs are 24 bit values
		Out process(int type, const Coefs& c, int32_t x)
		{
			m_pos = (m_pos - 1) & kMask;
			switch (type)
			{
			case kDimCho: case kTwinCho: case kStCho: case kFlanger: return chorus(type, c, x);
			case kAPhaser: case kMPhaser: return phaser(c, x);
			default: return tremolo(c, x);
			}
		}

		static constexpr int kLine = 4096, kMask = kLine - 1;
		// Memories. Public so that a test can start from the state of the real DSP.
		std::array<int32_t, kLine> m_line1{}, m_line2{};	// newest sample at m_pos, older ones above it
		int m_pos = 0;
		std::array<int32_t, 5> chainA{}, chainB{};	// input, then the four stages; values of the last sample
		int32_t tap1 = 0, tap2 = 0, tap3 = 0, tap4 = 0, lineIn = 0;

	private:
		static int32_t mul(int64_t a, int32_t c, int gain = 0) { return int32_t((a * c) >> (15 - gain)); }
		static int32_t mulAbs(int32_t a, int32_t c) { const int64_t p = std::llabs(int64_t(a) * c); return int32_t((a < 0 ? p - 1 : p) >> 15); }
		static int32_t sat(int32_t v) { return std::clamp(v, -0x800000, 0x7fffff); }
		static int32_t wrap(int32_t v) { return int32_t(uint32_t(v) << 8) >> 8; }

		// A tap: the LFO, offset by a fixed phase, folded to a triangle, moves the read position; linear interpolation
		int32_t tap(const std::array<int32_t, kLine>& line, const Coefs& c, int32_t offset) const
		{
			const int32_t t = wrap(m_phase + offset);
			const int32_t pos = (1 + c.delay) * 1024 + mulAbs(t, c.depth);	// in 1/1024 samples
			const int32_t f = (pos & 0x3ff) << 5;
			const int i = m_pos + (pos >> 10);
			return sat(mul(line[size_t(i & kMask)], 0x7fff - f) + mul(line[size_t((i + 1) & kMask)], f));
		}

		Out chorus(int type, const Coefs& c, int32_t x)
		{
			// ST-CHO and DIM-CHO: four LFO phases a quarter apart. TWIN-CHO: two, half a turn apart.
			// FLANGER: one tap a side, M-PHASE apart; feedback from its own side.
			const bool twin = type == kTwinCho, dim = type == kDimCho, fl = type == kFlanger, own = twin || fl;
			const int32_t in1 = lineIn;	// the first line gets its input one sample late
			const int32_t t1 = tap(m_line1, c, twin ? 0 : fl ? mul(0x400000, c.phase, 1) : 0x7fff00);
			const int32_t t2 = tap(m_line1, c, twin ? 0x7fff00 : -0x400000);
			const int32_t t3 = tap(m_line2, c, 0);
			const int32_t t4 = tap(m_line2, c, twin ? 0 : 0x400000);

			constexpr int32_t w = 28672;	// 0.875
			const int32_t send = mul(x, c.send);
			lineIn = sat(mul(own ? tap1 : tap4, c.feedback) + send);
			int32_t l, r;
			if (twin) { l = mul(tap3, w) + mul(tap4, w); r = mul(tap1, w) + mul(tap2, w); }
			else if (fl) { l = mul(tap3, w); r = mul(tap1, w); }
			else if (dim) { l = mul(tap1, w); r = mul(tap3, w); }
			else { l = mul(tap4, w) + mul(tap1, w); r = mul(tap2, w) + mul(tap3, w); }
			const int32_t in2 = sat(send + mul(own ? t3 : tap2, c.feedback));
			m_line1[size_t(m_pos)] = in1;
			m_line2[size_t(m_pos)] = in2;
			tap1 = t1; tap2 = t2; tap3 = t3; tap4 = t4;

			m_phase = wrap(m_phase + c.rate);
			const int32_t dry = mul(x, c.dry);
			return {sat(dry + mul(sat(l), 32767)), sat(dry + mul(sat(r), 32767))};
		}

		// Four first order allpasses in a row, with feedback from the last one
		static int32_t stages(std::array<int32_t, 5>& s, int32_t in, int32_t k)
		{
			const int32_t a = k >> 8;
			for (int i = 0; i < 4; ++i)
			{
				const int32_t before = s[size_t(i)];
				s[size_t(i)] = in;
				in = sat(before + mul(s[size_t(i + 1)], a) + mul(in, ~a));
			}
			s[4] = in;
			return in;
		}

		Out phaser(const Coefs& c, int32_t x)
		{
			const int32_t now = wrap(m_phase + c.rate), other = wrap(m_phase + mul(0x400000, c.phase, 1));
			const int32_t ka = (c.sweep ? mulAbs(now, c.sweep) : 0) + mul(0x400000, c.centre);
			const int32_t kb = (c.sweep ? mulAbs(other, c.sweep) : 0) + mul(0x400000, c.centre);
			const int32_t dry = mul(x, 22937);	// 0.7
			const int32_t a = stages(chainA, sat(dry + mul(chainA[4], c.reso)), sat(ka));
			const int32_t b = stages(chainB, sat(dry + mul(chainB[4], c.reso)), sat(kb));
			m_phase = now;
			const int32_t direct = mul(x, 22938);
			return {sat(direct + mul(a, 32767)), sat(direct + mul(b, 32767))};
		}

		Out tremolo(const Coefs& c, int32_t x)
		{
			const int32_t now = wrap(m_phase + c.rate), other = wrap(m_phase + mul(0x400000, c.phase, 1));
			const int32_t ka = mulAbs(now, c.trem) + mul(0x400000, c.tremBase, 1);
			const int32_t kb = mulAbs(other, c.trem) + mul(0x400000, c.tremBase, 1);
			m_phase = now;
			return {mul(x, sat(kb) >> 8), mul(x, sat(ka) >> 8)};
		}

		int32_t m_phase = 0;
	};
}
