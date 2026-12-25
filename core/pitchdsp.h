// Behavioural model of IC23, the TMP320P16 that measures pitch and level of the six strings.
//
// Its mask ROM has never been read out, so the inside is not the original program. What it reports is known from the
// code that reads it (OS 1.04, 9968:0000 and 9975:0000):
//   - one packet per half cycle and string: number 0..5, peak level 0..7FFFh, time since the previous packet;
//   - the CPU adds two packets for a period (four when the second harmonic is strong) and compares each with the packet
//     two before it, so events alternate between the two polarities;
//   - its note table puts 8000h counts at 62.50 Hz: the clock is 2.048 MHz = 64 counts per 32 kHz sample, so events are
//     interpolated between samples;
//   - 8000h as the time means "level only".
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vg8
{
	class PitchDsp
	{
	public:
		struct Packet { uint16_t level, period; };

		explicit PitchDsp(int string = 0)
		{
			static constexpr float kOpen[6] = {329.63f, 246.94f, 196.f, 146.83f, 110.f, 82.41f};
			const float f = kOpen[string];
			// Two one-pole pairs, wide enough for the 22nd fret, steep enough to leave the fundamental in charge
			const float w = 6.2831853f * f * 1.8f / 32000.f;
			m_lp = 1.f - std::exp(-w);
			m_hp = 1.f - std::exp(-6.2831853f * f * 0.35f / 32000.f);
			m_decay = std::exp(std::log(0.6f) * f / 32000.f);	// followers lose 40% per open string period
		}

		// x: level at the A/D converter, 1.0 = full scale. True when a packet is ready.
		bool process(float x, Packet& p)
		{
			m_peak = std::max(m_peak, std::fabs(x));
			m_dc += (x - m_dc) * m_hp;
			const float in = x - m_dc;
			m_l1 += (in - m_l1) * m_lp;
			m_l2 += (m_l1 - m_l2) * m_lp;
			m_l3 += (m_l2 - m_l3) * m_lp;
			const float y = m_l3, prev = m_y;
			m_y = y;
			m_pos = std::max(y, m_pos * m_decay);
			m_neg = std::max(-y, m_neg * m_decay);
			++m_count;

			if (y > 0.55f * m_pos) m_armPos = true;
			if (-y > 0.55f * m_neg) m_armNeg = true;

			const bool loud = std::max(m_pos, m_neg) > kFloor;
			const bool fall = m_lookPos && m_armPos && prev > 0 && y <= 0;
			const bool rise = !m_lookPos && m_armNeg && prev < 0 && y >= 0;
			if (loud && (fall || rise))
			{
				const float frac = prev / (prev - y);	// 0..1 from the previous sample
				const float at = float(m_count - 1) + frac;
				const int t = int(std::lrint((at - m_last) * 64.f));
				m_last = at - float(m_count);	// relative to the restarted counter
				m_count = 0;
				m_lookPos = !m_lookPos;
				if (m_lookPos) m_armPos = y > 0.55f * m_pos; else m_armNeg = false;
				p = {level(), uint16_t(m_valid && t < 0x8000 ? std::max(t, 1) : 0x8000)};
				m_valid = true;
				m_idle = 0;
				return true;
			}
			if (m_count >= 512)
			{
				// Counter overflow: level only; silence is reported now and then
				m_count = 0;
				m_last = 0;
				m_valid = false;
				const bool quiet = m_peak <= kFloor;
				if (quiet && ++m_idle < 16) { m_peak = 0; if (m_idle > 2) return false; }
				if (m_idle >= 16) m_idle = 2;
				p = {level(), 0x8000};
				return true;
			}
			return false;
		}

	private:
		static constexpr float kFloor = 1.f / 16384.f;
		uint16_t level()
		{
			const auto v = uint16_t(std::min(32767.f, m_peak * 32767.f));
			m_peak = 0;
			return v;
		}
		float m_lp, m_hp, m_decay;
		float m_dc = 0, m_l1 = 0, m_l2 = 0, m_l3 = 0, m_y = 0, m_pos = 0, m_neg = 0, m_peak = 0, m_last = 0;
		int m_count = 0, m_idle = 0;
		bool m_armPos = false, m_armNeg = false, m_lookPos = true, m_valid = false;
	};

	// The detector as Roland describes it in its patents for string pitch detection, JPH07110687A (filed 1993) and again
	// US 2005/0145103: a five tap low-pass, two followers that jump up with the wave and sink slowly (K = 0.99 and 0.01 at
	// 32 kHz, the patents' example values), a peak where the wave leaves its follower, a flip-flop between the highest and
	// the lowest point, and a count between its changes, interpolated between samples. That is just what the packets of IC23
	// look like to the OS. Harmonics that make a second peak get through, so it is less steady than PitchDsp.
	// Not in the patents and taken from PitchDsp: the floor, the overflow, the level. The taps are a guess,
	// and so is that they stand at 8 kHz; it tracked the test guitars best.
	class PitchPatent
	{
	public:
		using Packet = PitchDsp::Packet;
		explicit PitchPatent(int = 0) {}
		bool process(float x, Packet& p)
		{
			m_peak = std::max(m_peak, std::fabs(x));
			m_d[m_at & 31] = x;
			const auto d = [this](unsigned k) { return m_d[(m_at - k * kSpace) & 31]; };
			const float y = kTaps[0] * (d(0) + d(4)) + kTaps[1] * (d(1) + d(3)) + kTaps[2] * d(2);
			++m_at;
			++m_count;
			const float up = m_up.process(y), down = m_down.process(-y);
			const bool loud = std::max(m_up.level(), m_down.level()) > kFloor;
			const float hit = m_high ? down : up;	// the flip-flop only turns over at the other kind of peak
			if (loud && hit >= 0)
			{
				m_high = !m_high;
				const float at = float(m_count - 1) + hit;
				const int t = int(std::lrint((at - m_last) * 64.f));
				m_last = at - float(m_count);
				m_count = 0;
				p = {level(), uint16_t(m_valid && t < 0x8000 ? std::max(t, 1) : 0x8000)};
				m_valid = true;
				m_idle = 0;
				return true;
			}
			if (m_count >= 512)
			{
				m_count = 0;
				m_last = 0;
				m_valid = false;
				const bool quiet = m_peak <= kFloor;
				if (quiet && ++m_idle < 16) { m_peak = 0; if (m_idle > 2) return false; }
				if (m_idle >= 16) m_idle = 2;
				p = {level(), 0x8000};
				return true;
			}
			return false;
		}

	private:
		static constexpr unsigned kSpace = 4;	// samples between the taps
		static constexpr float kFloor = 1.f / 16384.f, kTaps[3] = {0.0625f, 0.25f, 0.375f};
		struct Follower
		{
			float s = 0, y = 0, top = 0;
			// Where between the sample before (0) and this one (1) the wave had its peak, or -1
			float process(float x)
			{
				const float before = y;
				y = s - x;
				s -= (y < 0 ? 0.99f : 0.01f) * y;
				top = std::max(x, top * 0.9995f);
				return before < 0 && y >= 0 ? before / (before - y) : -1.f;
			}
			float level() const { return top; }
		};
		uint16_t level()
		{
			const auto v = uint16_t(std::min(32767.f, m_peak * 32767.f));
			m_peak = 0;
			return v;
		}
		Follower m_up, m_down;
		float m_d[32] = {}, m_peak = 0, m_last = 0;
		int m_count = 0, m_idle = 0;
		unsigned m_at = 0;
		bool m_high = false, m_valid = false;
	};
}
