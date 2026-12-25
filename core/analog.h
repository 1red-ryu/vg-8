// The analog stages around the converters, from the main board schematic, and the resampling between the host rate and
// the 32 kHz of the unit.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace vg8
{
	inline double bessel0(double x)
	{
		double s = 1, t = 1;
		for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; }
		return s;
	}

	// Windowed sinc with interpolated phases. Positions are in input samples.
	template <int Ch>
	class SincReader
	{
	public:
		// cutoff in cycles per input sample, half = half width in input samples
		void prepare(double cutoff, int half)
		{
			m_half = half;
			m_taps = 2 * half;
			m_table.assign(size_t((kPhases + 1) * m_taps), 0.f);
			const double beta = 8.0, i0 = bessel0(beta);
			for (int p = 0; p <= kPhases; ++p)
			{
				const double frac = double(p) / kPhases;
				double sum = 0;
				float* row = &m_table[size_t(p * m_taps)];
				for (int i = 0; i < m_taps; ++i)
				{
					const double t = double(i - half + 1) - frac;	// distance of tap i from the read point
					const double w = std::fabs(t) < half ? bessel0(beta * std::sqrt(1 - (t / half) * (t / half))) / i0 : 0.;
					const double x = 2 * cutoff * t;
					const double v = 2 * cutoff * (std::fabs(x) < 1e-9 ? 1. : std::sin(3.14159265358979 * x) / (3.14159265358979 * x)) * w;
					row[i] = float(v);
					sum += v;
				}
				for (int i = 0; i < m_taps; ++i) row[i] = float(row[i] / sum);
			}
			m_size = 1;
			while (m_size < m_taps * 4) m_size <<= 1;
			m_buf.assign(size_t(m_size * 2 * Ch), 0.f);
			m_count = 0;
		}
		void clear() { std::fill(m_buf.begin(), m_buf.end(), 0.f); m_count = 0; }
		int half() const { return m_half; }
		int64_t count() const { return m_count; }
		void push(const float* v)
		{
			const auto i = size_t(m_count & (m_size - 1));
			std::memcpy(&m_buf[i * Ch], v, Ch * sizeof(float));
			std::memcpy(&m_buf[(i + size_t(m_size)) * Ch], v, Ch * sizeof(float));
			++m_count;
		}
		// Highest position that can be read now
		double limit() const { return double(m_count - 1 - m_half); }
		void read(double pos, float* out) const
		{
			const double fl = std::floor(pos);
			const double ph = (pos - fl) * kPhases;
			const int p = int(ph);
			const float f = float(ph - p);
			const float* a = &m_table[size_t(p * m_taps)];
			const float* b = a + m_taps;
			const int64_t first = int64_t(fl) - m_half + 1;
			const float* x = &m_buf[size_t(first & (m_size - 1)) * Ch];
			float acc[Ch] = {};
			for (int i = 0; i < m_taps; ++i, x += Ch)
			{
				const float c = a[i] + (b[i] - a[i]) * f;
				for (int k = 0; k < Ch; ++k) acc[k] += c * x[k];
			}
			std::memcpy(out, acc, sizeof(acc));
		}

	private:
		static constexpr int kPhases = 256;
		int m_half = 0, m_taps = 0, m_size = 0;
		int64_t m_count = 0;
		std::vector<float> m_table, m_buf;
	};

	// What keeps the converters from being perfect. LC7886 (IC50..52), data sheet: S/N 86 dB, 0.02 % distortion at full scale,
	// successive approximation, so nothing in it holds back what lies above 16 kHz; that folds over. In front of the second
	// conversion the hiss of the 18k resistors goes through 30 times gain. The op-amps have +-7 V. PCM69A and the stages
	// behind it: the service manual gives less than -84 dBm of noise at a normal level of -10 dBm; about -94 dB below full
	// scale is an estimate from that.
	class Dirt
	{
	public:
		static constexpr float kConverter = 3.54e-5f, kResistors = 1.8e-6f, kOutput = 1.41e-5f;	// RMS, 1 = full scale = 2.5 V
		static constexpr float kRail = 2.2f;	// 5.5 V, about what an op-amp gives on 7 V
		void reset() { m_seed = 0x2545f491; }
		float noise(float rms)	// close to Gaussian
		{
			float v = 0;
			for (int i = 0; i < 3; ++i) { m_seed ^= m_seed << 13; m_seed ^= m_seed >> 17; m_seed ^= m_seed << 5; v += float(int32_t(m_seed)); }
			return v * (rms / 2147483648.f);
		}
		// second and third harmonic at 0.014 % each for a full scale sine
		static float bend(float x) { x = std::clamp(x, -1.2f, 1.2f); return x + 2.8e-4f * x * x + 5.6e-4f * x * x * x; }
	private:
		uint32_t m_seed = 0x2545f491;
	};

	// IC33/IC34: 18k, 18k, 18k, 560p, 560p -> 1 / (1 + s t + s^2 t^2), t = RC: 15.8 kHz, Q = 1.
	// C25/R34 and C201/R37 (10u into 18k and 10k) block DC in front of and behind it.
	class InputFilter
	{
	public:
		void prepare(double rate)
		{
			const double t = 18e3 * 560e-12;
			const double k = 1 / (t * std::tan(1 / (2 * t * rate)));	// prewarped at the corner
			const double a = t * k, a2 = a * a, d = 1 + a + a2;
			b0 = float(1 / d); b1 = 2 * b0; b2 = b0;
			a1 = float((2 - 2 * a2) / d); a2_ = float((1 - a + a2) / d);
			h1 = float(1 - std::exp(-1 / (18e3 * 10e-6 * rate)));
			h2 = float(1 - std::exp(-1 / (10e3 * 10e-6 * rate)));
			reset();
		}
		void reset() { d1 = d2 = z1 = z2 = 0; }
		float process(float x)
		{
			d1 += (x - d1) * h1; x -= d1;
			const float y = b0 * x + z1;
			z1 = b1 * x - a1 * y + z2;
			z2 = b2 * x - a2_ * y;
			d2 += (y - d2) * h2;
			return y - d2;
		}
	private:
		float b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2_ = 0, h1 = 0, h2 = 0, d1 = 0, d2 = 0, z1 = 0, z2 = 0;
	};

	// IC56: 5.6k, 5.6k, 5.6k with 2700p, 0.012u, 150p, third order. Runs on the held converter output.
	class OutputFilter
	{
	public:
		void prepare(double rate)
		{
			const double R = 5600, C1 = 2700e-12, C2 = 0.012e-6, C3 = 150e-12, k = 2 * rate;
			const double p1 = R * (3 * C3 + C1) * k, p2 = R * R * 2 * C3 * (C1 + C2) * k * k, p3 = R * R * R * C1 * C2 * C3 * k * k * k;
			const double d = 1 + p1 + p2 + p3;
			b[0] = 1 / d; b[1] = 3 / d; b[2] = 3 / d; b[3] = 1 / d;
			a[1] = (3 + p1 - p2 - 3 * p3) / d;
			a[2] = (3 - p1 - p2 + 3 * p3) / d;
			a[3] = (1 - p1 + p2 - p3) / d;
			hp = 1 - std::exp(-1 / (47e3 * 10e-6 * rate));	// C58, R163
			reset();
		}
		void reset() { z[0] = z[1] = z[2] = dc = 0; }
		double process(double x)
		{
			const double y = b[0] * x + z[0];
			z[0] = b[1] * x - a[1] * y + z[1];
			z[1] = b[2] * x - a[2] * y + z[2];
			z[2] = b[3] * x - a[3] * y;
			dc += (y - dc) * hp;
			return y - dc;
		}
	private:
		double b[4]{}, a[4]{}, z[3]{}, dc = 0, hp = 0;
	};
}
