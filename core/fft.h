// Complex FFT for the note splitter: radix 2, in place, split into real and imaginary parts.
#pragma once
#include <cmath>
#include <utility>
#include <vector>

namespace vg8
{
	class Fft
	{
	public:
		void prepare(int n)
		{
			m_n = n;
			m_cos.resize(size_t(n)); m_sin.resize(size_t(n)); m_rev.resize(size_t(n));
			for (int len = 2; len <= n; len *= 2)	// the factors of each stage lie side by side
				for (int i = 0; i < len / 2; ++i) { const double a = -6.283185307179586 * i / len; m_cos[size_t(len / 2 + i)] = float(std::cos(a)); m_sin[size_t(len / 2 + i)] = float(std::sin(a)); }
			int bits = 0; while ((1 << bits) < n) ++bits;
			for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i >> b & 1) r |= 1 << (bits - 1 - b); m_rev[size_t(i)] = r; }
		}
		// Backwards: swap re and im, nothing is divided by n
		void run(float* re, float* im) const
		{
			for (int i = 0; i < m_n; ++i) if (const int r = m_rev[size_t(i)]; r > i) { std::swap(re[i], re[r]); std::swap(im[i], im[r]); }
			for (int half = 1; half < m_n; half *= 2)
			{
				const float *c = &m_cos[size_t(half)], *s = &m_sin[size_t(half)];
				for (int at = 0; at < m_n; at += half * 2)
				{
					float *a = re + at, *b = im + at, *p = a + half, *q = b + half;
#pragma loop(ivdep)
					for (int i = 0; i < half; ++i)
					{
						const float x = p[i] * c[i] - q[i] * s[i], y = p[i] * s[i] + q[i] * c[i];
						p[i] = a[i] - x; q[i] = b[i] - y;
						a[i] += x; b[i] += y;
					}
				}
			}
		}
	private:
		int m_n = 0;
		std::vector<float> m_cos, m_sin;
		std::vector<int> m_rev;
	};
}
