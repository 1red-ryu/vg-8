// Turns an ordinary guitar track into six string signals. The VG-8 needs a divided pickup; this is the stand-in for
// tracks recorded without one.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace vg8
{
	class Splitter
	{
	public:
		static constexpr float kOpen[6] = {329.63f, 246.94f, 196.f, 146.83f, 110.f, 82.41f};

		void prepare(double rate)
		{
			m_rate = rate;
			m_step = std::max(1, int(rate / 8000 + 0.5));
			m_dfs = float(rate / m_step);
			m_lpA = 1.f - std::exp(-6.2831853f * 1500.f / float(rate));
			m_fade = 1.f - std::exp(-1.f / (0.004f * float(rate)));
			m_buf.assign(kWin * 2, 0.f);
			m_n = m_w = m_since = 0;
			m_l1 = m_l2 = m_acc = 0;
			m_string = 3;
			m_gain.fill(0);
			m_gain[3] = 1;
		}

		// Chords: everything on string 4. Measured against real six string playing through 62 guitar patches this comes
		// closest (5.7 dB spectral error; other strings 6.0 to 7.6, all six at once 9, split into bands 6.8).
		static void whole(float x, float* s) { s[3] = x; }

		// Single notes: the whole signal goes to the string the note would be played on in open position.
		void solo(float x, float* s)
		{
			m_l1 += (x - m_l1) * m_lpA;
			m_l2 += (m_l1 - m_l2) * m_lpA;
			m_acc += m_l2;
			if (++m_n >= m_step)
			{
				m_buf[size_t(m_w)] = m_buf[size_t(m_w + kWin)] = m_acc / float(m_step);
				m_w = (m_w + 1) % kWin;
				m_n = 0;
				m_acc = 0;
				if (++m_since >= 40) { m_since = 0; track(); }
			}
			for (int i = 0; i < 6; ++i)
			{
				m_gain[size_t(i)] += ((i == m_string ? 1.f : 0.f) - m_gain[size_t(i)]) * m_fade;
				s[i] = x * m_gain[size_t(i)];
			}
		}
		int soloString() const { return m_string; }

	private:
		static constexpr int kWin = 320;	// 40 ms at 8 kHz
		void track()
		{
			const float* x = &m_buf[size_t(m_w)];
			float e = 0;
			for (int i = 0; i < kWin; ++i) e += x[i] * x[i];
			if (e < 1e-7f * kWin) return;
			// Normalised square difference over 70..1200 Hz
			const int lo = int(m_dfs / 1200), hi = std::min(kWin / 2 - 1, int(m_dfs / 70));
			float v[kWin / 2]{}, best = 0;
			for (int t = lo; t <= hi; ++t)
			{
				float r = 0, m = 1e-12f;
				for (int i = 0; i < kWin - t; ++i) { r += x[i] * x[i + t]; m += x[i] * x[i] + x[i + t] * x[i + t]; }
				v[t] = 2 * r / m;
				best = std::max(best, v[t]);
			}
			if (best < 0.8f) return;
			for (int t = lo + 1; t < hi; ++t)
				if (v[t] > 0.9f * best && v[t] >= v[t - 1] && v[t] >= v[t + 1])
				{
					const float d = v[t - 1] - 2 * v[t] + v[t + 1];
					const float f = m_dfs / (float(t) + (d != 0 ? 0.5f * (v[t - 1] - v[t + 1]) / d : 0));
					// Stay on the string while the note is playable there: a little below open up to the 7th fret
					const float o = kOpen[m_string];
					if ((f > o * 0.95f || m_string == 5) && (f < o * 1.5f || m_string == 0)) return;
					int s = 5;
					while (s > 0 && f > kOpen[s - 1] * 0.985f) --s;
					m_string = s;
					return;
				}
		}

		double m_rate = 48000;
		float m_dfs = 8000, m_lpA = 0, m_fade = 0, m_l1 = 0, m_l2 = 0, m_acc = 0;
		int m_step = 6, m_n = 0, m_w = 0, m_since = 0, m_string = 3;
		std::array<float, 6> m_gain{};
		std::vector<float> m_buf;
	};
}
