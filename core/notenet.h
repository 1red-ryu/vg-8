// The small neural network of basic-pitch (Spotify, Apache 2.0): which notes sound in a recording, and where they begin.
// Written again for running along with the sound: every hop only the newest frames are worked out, in many short steps.
// tests/chords compares it with the original.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include <xmmintrin.h>

#include "notenet_data.h"

namespace vg8
{
	class NoteNet
	{
	public:
		static constexpr int kRate = 22050, kFrame = 256;	// samples a frame
		static constexpr int kNotes = 88, kFirst = 21;		// MIDI number of note 0

		// Every run gives frames newest - ahead - hop + 1 .. newest - ahead. Frames before those are worked out again for past
		// frames; notes from .. to are wanted
		void prepare(int hop, int ahead, int past, int from, int to, bool silenceBefore)
		{
			m_hop = hop; m_ahead = ahead; m_past = past; m_from = from; m_to = to;
			for (int s = 0; s < kLevels; ++s) { m_level[size_t(s)].clear(); m_base[size_t(s)] = m_settled[size_t(s)] = 0; }
			for (int s = 0; s < kLevels; ++s) m_level[size_t(s)].reserve(size_t((kWindow * kFrame >> s) + 12000));	// so that this can be called while sound runs
			m_wait.clear();
			m_wait.reserve(kWindow * kFrame);
			m_have = 0;
			for (auto* v : {&m_log, &m_min, &m_max, &m_in, &m_c1, &m_c2, &m_n1, &m_o1, &m_note, &m_onset}) v->clear();
			m_log.resize(kRing * kBins); m_min.assign(kRing, -100.f); m_max.assign(kRing, -100.f); m_in.resize(kRing * 8 * kWide); m_c1.resize(kRing * 8 * kWide); m_c2.resize(kRing * kWide);
			m_n1.resize(kRing * kNotes * 32); m_o1.resize(kRing * kNotes * 32); m_note.resize(kRing * kNotes); m_onset.resize(kRing * kNotes);
			m_steps = 0;
			if (silenceBefore) { m_wait.assign(kWindow * kFrame, 0.f); start(); while (m_steps) step(); }
		}
		void push(float x) { m_wait.push_back(x); }

		// Takes what was pushed. Then step() until it returns false
		void start()
		{
			auto& x = m_level[0];
			x.insert(x.end(), m_wait.begin(), m_wait.end());
			m_have += int64_t(m_wait.size());
			m_settled[0] = m_have;
			m_wait.clear();
			m_newest = m_have / kFrame - (m_have % kFrame ? 0 : 1);
			const int64_t a = first();
			const auto from = [this](int64_t t) { return std::max<int64_t>(t, std::max<int64_t>(0, m_newest - kRing + 1)); };
			m_t0 = from(a - m_past);
			m_tIn = from(m_t0 - 2);
			m_end = std::min(m_newest, a + m_hop + 8);
			m_count = 0;
			add(kDecimate, 0, 1); add(kLog, m_tIn, m_newest); add(kScale, 0, 0); add(kIn, m_tIn, std::min(m_newest, m_end + 1));
			add(kC1, m_t0, m_end); add(kC2, m_t0, m_end);
			add(kN1, m_t0, std::min(m_newest, a + m_hop + 3)); add(kO1, m_t0, std::min(m_newest, a + m_hop));
			add(kNote, m_t0, std::min(m_newest, a + m_hop)); add(kOnset, m_t0, std::min(m_newest, a + m_hop - 1));
			m_steps = 0;
			for (int i = 0; i < m_count; ++i) m_steps += int(m_job[size_t(i)].b - m_job[size_t(i)].a + 1);
			m_total = m_steps;
		}
		int total() const { return m_total; }
		bool busy() const { return m_steps > 0; }
		bool step()
		{
			if (!m_steps) return false;
			int i = m_total - m_steps, j = 0;
			while (i > int(m_job[size_t(j)].b - m_job[size_t(j)].a)) { i -= int(m_job[size_t(j)].b - m_job[size_t(j)].a + 1); ++j; }
			const int64_t t = m_job[size_t(j)].a + i;
			switch (m_job[size_t(j)].what)
			{
				case kDecimate: decimate(int(t)); break;
				case kLog: logFrame(t); break;
				case kScale: scale(); break;
				case kIn: input(t); break;
				case kC1: c1(t); break;
				case kC2: c2(t); break;
				case kN1: n1(t); break;
				case kO1: o1(t); break;
				case kNote: note(t); break;
				case kOnset: onset(t); break;
			}
			return --m_steps > 0;
		}
		int64_t first() const { return m_newest - m_ahead - m_hop + 1; }	// first wanted frame of this run
		const float* notes(int64_t frame) const { return &m_note[at(frame) * kNotes]; }
		const float* onsets(int64_t frame) const { return &m_onset[at(frame) * kNotes]; }
		const float* log(int64_t frame) const { return &m_log[at(frame) * kBins]; }	// three places a semitone from 27.5 Hz, dB
		float top() const { return m_top; }		// the loudest place of the last two seconds in dB, before anything is evened out
		float floor = -200;						// quieter than this counts as if it were this loud, so that noise does not turn into notes

	private:
		static constexpr int kLevels = 9, kBins = 309, kCont = 264, kPad = 24, kWide = kPad + kCont + 40, kWindow = 172;
		static constexpr size_t kRing = 256;
		enum { kDecimate, kLog, kScale, kIn, kC1, kC2, kN1, kO1, kNote, kOnset };
		struct Job { int what; int64_t a, b; };
		void add(int what, int64_t a, int64_t b) { if (b >= a) m_job[size_t(m_count++)] = {what, a, b}; }
		static size_t at(int64_t frame) { return size_t(frame) & (kRing - 1); }

		static float sum(__m128 v) { alignas(16) float f[4]; _mm_store_ps(f, v); return f[0] + f[1] + f[2] + f[3]; }
		static float dot(const float* a, const float* b, int n)	// n: a multiple of 8
		{
			__m128 x = _mm_setzero_ps(), y = x;
			for (int i = 0; i < n; i += 8)
			{
				x = _mm_add_ps(x, _mm_mul_ps(_mm_loadu_ps(a + i), _mm_loadu_ps(b + i)));
				y = _mm_add_ps(y, _mm_mul_ps(_mm_loadu_ps(a + i + 4), _mm_loadu_ps(b + i + 4)));
			}
			return sum(_mm_add_ps(x, y));
		}
		static float sigmoid(float x) { return 1.f / (1.f + std::exp(-x)); }

		// The sound at half the rate, again and again; the newest samples of each still change
		void decimate(int part)
		{
			for (int s = part ? 2 : 1; s < (part ? kLevels : 2); ++s)
			{
				auto &x = m_level[size_t(s - 1)], &y = m_level[size_t(s)];
				const int64_t xb = m_base[size_t(s - 1)], xe = xb + int64_t(x.size()), end = xe / 2;
				y.resize(size_t(m_settled[size_t(s)] - m_base[size_t(s)]));
				for (int64_t n = m_settled[size_t(s)]; n < end; ++n)
				{
					const int64_t a = 2 * n - 127;
					if (a >= xb && a + 256 <= xe) { y.push_back(dot(&x[size_t(a - xb)], notenet::kHalf, 256)); continue; }
					float v = 0;
					for (int k = int(std::max<int64_t>(0, xb - a)); k < 256 && a + k < xe; ++k) v += notenet::kHalf[k] * x[size_t(a + k - xb)];
					y.push_back(v);
				}
				const int64_t from = m_settled[size_t(s - 1)];
				m_settled[size_t(s)] = std::max(m_settled[size_t(s)], from >= 129 ? (from - 129) / 2 + 1 : 0);
				// what no later run looks at any more
				const int64_t keep = std::max<int64_t>(0, std::min(2 * m_settled[size_t(s)] - 128, (((m_newest - m_ahead - m_hop - m_past - 4) * kFrame) >> (s - 1)) - 130)) & ~int64_t(1);
				if (keep > xb + 4096) { x.erase(x.begin(), x.begin() + (keep - xb)); m_base[size_t(s - 1)] = keep; }
			}
		}
		void logFrame(int64_t t)
		{
			float* out = &m_log[at(t) * kBins], lo = 1e9f, hi = -1e9f;
			alignas(16) float g[256];
			for (int s = kLevels - 1, b = 0; s >= 0; --s)
			{
				const auto& x = m_level[size_t(s)];
				const int64_t base = m_base[size_t(s)], end = base + int64_t(x.size()), a = t * (kFrame >> s) - 128;
				const float* p = g;
				if (a >= base && a + 256 <= end) p = &x[size_t(a - base)];
				else for (int k = 0; k < 256; ++k)
				{
					int64_t i = a + k;
					if (i < 0) i = -i;
					if (i >= end) i = 2 * (end - 1) - i;
					g[k] = i >= base && i < end ? x[size_t(i - base)] : 0.f;
				}
				for (int r = b ? 0 : 15; r < 36; ++r, ++b)
				{
					const float u = dot(p, notenet::kWaveA + r * 256, 256), v = dot(p, notenet::kWaveB + r * 256, 256), l = notenet::kLength[b];
					const float d = 10.f * std::log10(l * l * (u * u + v * v) + 1e-10f);
					out[b] = d; lo = std::min(lo, d); hi = std::max(hi, d);
				}
			}
			m_min[at(t)] = lo; m_max[at(t)] = hi;
		}
		void scale()
		{
			float lo = 1e9f, hi = -1e9f;
			for (int64_t t = std::max<int64_t>(0, m_newest - kWindow + 1); t <= m_newest; ++t) { lo = std::min(lo, m_min[at(t)]); hi = std::max(hi, m_max[at(t)]); }
			m_top = hi;
			hi = std::max(hi, floor);
			m_low = lo; m_gain = hi > lo ? 1.f / (hi - lo) : 0.f;
		}
		float* wide(std::vector<float>& v, int64_t t, int ch = 0, int of = 1) { return &v[(at(t) * size_t(of) + size_t(ch)) * kWide]; }
		// Eight copies, each moved by a harmonic
		void input(int64_t t)
		{
			static constexpr int shift[8] = {-36, 0, 36, 57, 72, 84, 93, 101};
			const float* l = &m_log[at(t) * kBins];
			alignas(16) float v[kBins];
			for (int i = 0; i < kBins; ++i) v[i] = (l[i] - m_low) * m_gain * 2.480741f - 0.8769183f;
			for (int h = 0; h < 8; ++h)
			{
				float* o = wide(m_in, t, h, 8);
				std::memset(o, 0, sizeof(float) * kWide);
				const int a = std::max(0, -shift[h]), b = std::min(kCont, kBins - shift[h]);
				std::memcpy(o + kPad + a, v + a + shift[h], sizeof(float) * size_t(b - a));
			}
		}
		// frames that are not there count as zero
		bool there(int64_t t) const { return t >= 0 && t <= m_newest; }
		int contFrom(int more) const { return std::max(0, 3 * std::max(0, m_from - 2) - 2 - more); }
		int contTo(int more) const { return std::min(kCont, 3 * std::min(kNotes - 1, m_to + 2) + 5 + more); }
		void c1(int64_t t)
		{
			const int from = contFrom(2), to = contTo(2);
			for (int c = 0; c < 8; ++c)
			{
				float* o = wide(m_c1, t, c, 8);
				for (int f = from; f < to; f += 16)
				{
					__m128 a = _mm_set1_ps(notenet::kC1b[c]), b = a, d = a, e = a;
					for (int i = 0; i < 8; ++i)
						for (int k = -1; k <= 1; ++k)
						{
							if (!there(t + k)) continue;
							const float *p = wide(m_in, t + k, i, 8) + kPad + f - 19, *w = notenet::kC1 + ((c * 8 + i) * 3 + k + 1) * 39;
							for (int j = 0; j < 39; ++j)
							{
								const __m128 g = _mm_set1_ps(w[j]);
								a = _mm_add_ps(a, _mm_mul_ps(g, _mm_loadu_ps(p + j)));
								b = _mm_add_ps(b, _mm_mul_ps(g, _mm_loadu_ps(p + j + 4)));
								d = _mm_add_ps(d, _mm_mul_ps(g, _mm_loadu_ps(p + j + 8)));
								e = _mm_add_ps(e, _mm_mul_ps(g, _mm_loadu_ps(p + j + 12)));
							}
						}
					const __m128 z = _mm_setzero_ps();
					float* q = o + kPad + f;
					_mm_storeu_ps(q, _mm_max_ps(a, z)); _mm_storeu_ps(q + 4, _mm_max_ps(b, z)); _mm_storeu_ps(q + 8, _mm_max_ps(d, z)); _mm_storeu_ps(q + 12, _mm_max_ps(e, z));
				}
				std::memset(o + kPad + kCont, 0, sizeof(float) * (kWide - kPad - kCont));
			}
		}
		void c2(int64_t t)
		{
			float* o = wide(m_c2, t) + kPad;
			for (int f = contFrom(0), to = contTo(0); f < to; f += 4)
			{
				__m128 a = _mm_set1_ps(notenet::kC2b[0]);
				for (int i = 0; i < 8; ++i)
					for (int k = -2; k <= 2; ++k)
					{
						if (!there(t + k)) continue;
						const float *p = wide(m_c1, t + k, i, 8) + kPad + f - 2, *w = notenet::kC2 + (i * 5 + k + 2) * 5;
						for (int j = 0; j < 5; ++j) a = _mm_add_ps(a, _mm_mul_ps(_mm_set1_ps(w[j]), _mm_loadu_ps(p + j)));
					}
				_mm_storeu_ps(o + f, a);
				for (int i = 0; i < 4; ++i) o[f + i] = sigmoid(o[f + i]);
			}
			std::memset(o + kCont, 0, sizeof(float) * (kWide - kPad - kCont));
		}
		// 32 values for a note from bins next to it: the strides are three bins a note
		template <int Freq, int Off, class In> void fan(int64_t t, int time, int chans, In in, const float* w, const float* bias, float* out, int from, int to)
		{
			for (int n = std::max(0, from); n <= std::min(kNotes - 1, to); ++n)
			{
				__m128 a[8];
				for (int i = 0; i < 8; ++i) a[i] = _mm_loadu_ps(bias + i * 4);
				for (int c = 0; c < chans; ++c)
					for (int k = 0; k < time; ++k)
					{
						const int64_t u = t + k - time / 2;
						if (!there(u)) continue;
						const float *p = in(u, c) + kPad + 3 * n - Off, *g = w + ((c * time + k) * Freq) * 32;
						for (int j = 0; j < Freq; ++j, g += 32)
						{
							const __m128 v = _mm_set1_ps(p[j]);
							for (int i = 0; i < 8; ++i) a[i] = _mm_add_ps(a[i], _mm_mul_ps(v, _mm_loadu_ps(g + i * 4)));
						}
					}
				for (int i = 0; i < 8; ++i) _mm_storeu_ps(out + n * 32 + i * 4, _mm_max_ps(a[i], _mm_setzero_ps()));
			}
		}
		void n1(int64_t t) { fan<7, 2>(t, 7, 1, [this](int64_t u, int) { return wide(m_c2, u); }, notenet::kN1, notenet::kN1b, &m_n1[at(t) * kNotes * 32], m_from - 2, m_to + 2); }
		void o1(int64_t t) { fan<5, 1>(t, 5, 8, [this](int64_t u, int c) { return wide(m_in, u, c, 8); }, notenet::kO1, notenet::kO1b, &m_o1[at(t) * kNotes * 32], m_from - 1, m_to + 1); }
		void note(int64_t t)
		{
			for (int n = std::max(0, m_from - 1); n <= std::min(kNotes - 1, m_to + 1); ++n)
			{
				float v = notenet::kN2b[0];
				for (int k = -3; k <= 3; ++k)
					if (there(t + k))
						for (int j = -1; j <= 1; ++j)
							if (n + j >= 0 && n + j < kNotes) v += dot(&m_n1[(at(t + k) * kNotes + size_t(n + j)) * 32], notenet::kN2 + ((k + 3) * 3 + j + 1) * 32, 32);
				m_note[at(t) * kNotes + size_t(n)] = sigmoid(v);
			}
		}
		void onset(int64_t t)
		{
			for (int n = m_from; n <= m_to; ++n)
			{
				float v = notenet::kO2b[0];
				for (int k = -1; k <= 1; ++k)
					if (there(t + k))
						for (int j = -1; j <= 1; ++j)
							if (n + j >= 0 && n + j < kNotes)
								v += dot(&m_o1[(at(t + k) * kNotes + size_t(n + j)) * 32], notenet::kO2 + ((k + 1) * 3 + j + 1) * 32, 32) + notenet::kO2n[(k + 1) * 3 + j + 1] * m_note[at(t + k) * kNotes + size_t(n + j)];
				m_onset[at(t) * kNotes + size_t(n)] = sigmoid(v);
			}
		}

		int m_hop = 2, m_ahead = 7, m_past = 0, m_from = 0, m_to = kNotes - 1, m_count = 0, m_steps = 0, m_total = 0;
		std::array<Job, 10> m_job{};
		std::array<std::vector<float>, kLevels> m_level;
		std::array<int64_t, kLevels> m_base{}, m_settled{};
		int64_t m_have = 0, m_newest = 0, m_t0 = 0, m_tIn = 0, m_end = 0;
		float m_low = 0, m_gain = 0, m_top = -100;
		std::vector<float> m_wait, m_log, m_min, m_max, m_in, m_c1, m_c2, m_n1, m_o1, m_note, m_onset;
	};
}
