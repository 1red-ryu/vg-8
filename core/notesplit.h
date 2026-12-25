// Pulls a chord apart into six strings when its notes are known from MIDI. Every note takes its own partials out of the
// spectrum; where two notes share one it is divided by how loud the smooth curves of their other partials say each is there.
// The six strings always add up to exactly what came in. The prototype and its measurements: tests/rompler.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

#include "fft.h"
#include "strings.h"

namespace vg8
{
	// Finds out in which octave a sound plays: many presets sound an octave below the key. The right one is the lowest whose
	// odd partials are there.
	class OctaveFinder
	{
	public:
		static constexpr int kLow = -1, kHigh = 1, kCount = 3;
		void reset(int start) { m_odd.fill(0); m_all.fill(0); m_now = std::clamp(start, kLow, kHigh); }
		int octave() const { return m_now; }
		// amp: magnitudes with a full scale sine at full, df: Hz a bin, f: the played keys in Hz
		void update(const float* amp, int bins, float df, const float* f, int notes, float full)
		{
			for (int o = kLow; o <= kHigh; ++o)
			{
				float odd = 0, all = 0;
				for (int n = 0; n < notes; ++n)
				{
					const float step = f[n] * std::ldexp(1.f, o) / df;
					if (step < 6) continue;
					float x = 0, y = 0; int usable = 0;
					for (int h = 1; h <= 8; ++h)
					{
						const float b = step * float(h);
						if (b + step * 0.5f > float(bins - 3)) break;
						bool shared = false;	// with what another note could have there, an octave below its key too
						for (int m = 0; m < notes; ++m)
							if (m != n) { const float q = f[m] * 0.5f / df, d = std::fabs(b / q - std::round(b / q)) * q; shared |= q < 6 || d < 2.8f; }
						if (shared) continue;
						const float side = std::max(peak(amp, b - step * 0.5f, step * 0.12f), peak(amp, b + step * 0.5f, step * 0.12f));
						const float v = std::max(0.f, peak(amp, b, std::max(1.f, b * 0.003f)) - 1.5f * side);
						y += v;
						if (h & 1) { x += v; ++usable; }
					}
					if (usable >= 2) { odd += x; all += y; }
				}
				auto &x = m_odd[size_t(o - kLow)], &y = m_all[size_t(o - kLow)];
				x = x * 0.995f + odd / full; y = y * 0.995f + all / full;
			}
			for (int o = kLow; o <= kHigh; ++o)
			{
				const float y = m_all[size_t(o - kLow)], r = m_odd[size_t(o - kLow)] / (y + 1e-9f);
				if (y > 0.03f && r > (o == m_now ? 0.1f : 0.22f)) { m_now = o; break; }
			}
		}
		std::array<float, kCount> scores() const { std::array<float, kCount> r{}; for (size_t i = 0; i < kCount; ++i) r[i] = m_odd[i] / (m_all[i] + 1e-9f); return r; }
	private:
		static float peak(const float* a, float at, float w) { float m = 0; for (int i = std::max(1, int(std::floor(at - w + 0.5f))); i <= int(at + w + 0.5f); ++i) m = std::max(m, a[i]); return m; }
		std::array<float, kCount> m_odd{}, m_all{};
		int m_now = 0;
	};

	class NoteSplitter
	{
	public:
		static constexpr int kAuto = 100;
		static int size(double rate) { return rate <= 50000 ? 8192 : rate <= 100000 ? 16384 : 32768; }
		int latency() const { return m_size + m_hop; }

		void prepare(double rate)
		{
			m_rate = rate;
			m_size = size(rate);
			m_hop = m_size / 8;
			m_slot = m_hop / kSlots;
			m_bins = m_size / 2 + 1;
			m_fft.prepare(m_size);
			m_win.resize(size_t(m_size));
			for (int i = 0; i < m_size; ++i) m_win[size_t(i)] = float(0.5 - 0.5 * std::cos(6.283185307179586 * i / m_size));
			// Hann twice, eight frames deep, adds up to 3; the FFT there and back multiplies by the size
			m_scale = 1.f / (3.f * float(m_size));
			for (auto* v : {&m_re, &m_im, &m_wr, &m_wi}) v->assign(size_t(m_size), 0.f);
			m_amp.assign(size_t(m_bins), 0.f);
			m_in.assign(size_t(m_size), 0.f);
			m_total.assign(size_t(m_bins), 0.f);
			for (auto& p : m_power) p.assign(size_t(m_bins), 0.f);
			m_past.assign(size_t(m_size + m_hop), 0.f);
			m_fall = std::exp(-1.f / (0.004f * float(rate)));
			for (auto& o : m_out) o.assign(size_t(m_size + m_hop), 0.f);
			for (auto& o : m_ready) o.assign(size_t(m_hop), 0.f);
			// how much partial k says about partial h of the same note
			m_reach.resize(kPartials); m_kernel.resize(kPartials);
			for (int h = 1; h <= kPartials; ++h)
			{
				const float s = 0.8f + 0.12f * float(h);
				const int r = m_reach[size_t(h - 1)] = int(2.6f * s) + 1;
				auto& k = m_kernel[size_t(h - 1)];
				k.resize(size_t(2 * r + 1));
				for (int i = -r; i <= r; ++i) k[size_t(i + r)] = std::exp(-0.5f * float(i * i) / (s * s));
			}
			reset();
		}
		void reset()
		{
			m_whole = 0; m_part = {};
			for (auto* v : {&m_in, &m_re, &m_im, &m_past}) std::fill(v->begin(), v->end(), 0.f);
			for (auto& o : m_out) std::fill(o.begin(), o.end(), 0.f);
			for (auto& o : m_ready) std::fill(o.begin(), o.end(), 0.f);
			m_player.reset();
			m_track = {};
			m_bend = {};
			m_bends = m_events = 0;
			m_time = 0; m_fill = 0; m_stage = kSlots; m_sources = 0;
			m_last = {}; m_last[3] = 1;
			m_finder.reset(m_found);
			m_tuning = {};
		}

		// Octave of the sound against the keys. Any thread
		void setOctave(int o) { m_octave = o; }
		int found() const { return m_found; }
		bool follow = false;	// looks for how far each note is from its pitch: guitars are out of tune, strings are bent
		bool listen = false;	// only finds the octave; the strings stay silent
		void setFound(int o) { m_found = std::clamp(o, OctaveFinder::kLow, OctaveFinder::kHigh); m_newFound = true; }
		int octave() const { const int o = m_octave; return o == kAuto ? m_found.load() : o; }

		// Notes of the block that process() gets next; at counts from its start. In the order of time
		void noteOn(int note, int at) { push({m_time + at, kOn, note}); }
		void noteOff(int note, int at) { push({m_time + at, kOff, note}); }
		void pedal(bool down, int at) { push({m_time + at, down ? kDown : kUp, 0}); }
		void allOff(int at) { push({m_time + at, kAllOff, 0}); }
		void bend(float semitones, int at) { m_bend[size_t(m_bends++ % kBends)] = {m_time + at, semitones}; }
		std::function<void(int note, int string, int64_t time)> onString;	// tests

		void process(const float* in, float* const* out, int n)
		{
			for (int i = 0; i < n; ++i)
			{
				const float x = in[i];
				m_in[size_t(m_time & (m_size - 1))] = x;
				// The parts of a hard attack begin ahead of it and only cancel together. Alone on a string they would be heard, so
				// no string gets louder than the whole sound around that moment
				const size_t past = m_past.size(), ahead = size_t(m_size + m_hop - kAhead);
				m_past[size_t(m_time) % past] = x;
				const float now = m_time >= int64_t(ahead) ? std::fabs(m_past[(size_t(m_time) - ahead) % past]) : 0.f;
				m_whole = std::max(now, m_whole * m_fall);
				for (size_t s = 0; s < 6; ++s)
				{
					const float y = m_ready[s][size_t(m_fill)];
					m_part[s] = std::max(std::fabs(y), m_part[s] * m_fall);
					const float top = kRoom * m_whole;
					out[s][i] = m_part[s] > top ? y * top / m_part[s] : y;
				}
				++m_time;
				if (++m_fill % m_slot == 0 && m_stage < kSlots) work(m_stage++);
				if (m_fill == m_hop)
				{
					while (m_stage < kSlots) work(m_stage++);
					m_fill = 0;
					// what the last frame has completed goes out during this hop
					for (int s = 0; s < 6; ++s)
					{
						auto& o = m_out[size_t(s)];
						std::copy_n(o.begin(), m_hop, m_ready[size_t(s)].begin());
						std::copy(o.begin() + m_hop, o.end(), o.begin());
						std::fill(o.end() - m_hop, o.end(), 0.f);
					}
					m_frame = m_time;
					const int at = int(m_time & (m_size - 1));
					for (int k = 0; k < m_size; ++k) m_re[size_t(k)] = m_in[size_t((at + k) & (m_size - 1))] * m_win[size_t(k)];
					std::fill(m_im.begin(), m_im.end(), 0.f);
					m_stage = 0;
				}
			}
		}
		const OctaveFinder& finder() const { return m_finder; }

	private:
		// One frame is worked off in 16 parts during the following hop, so that no block has to carry it whole
		static constexpr int kSlots = 16, kRounds = 9, kPartials = 420, kSources = 12, kBends = 256, kEvents = 512;
		static constexpr float kLobe = 2.f;
		static constexpr int64_t kHeld = INT64_MAX;
		struct Track { bool used = false; int note = 0, string = 0; int64_t start = 0, end = 0; std::array<float, 25> tune{}; };
		struct Bend { int64_t time = 0; float semitones = 0; };
		struct Source
		{
			int string = 0, partials = 0;
			float f0 = 0, age = 0;
			std::array<int, kPartials> bin;
			std::array<float, kPartials> level, est, env, weight;
			std::array<std::array<int16_t, kPartials>, kSources> near;	// partial of the other source in the same place, or -1
			std::array<bool, kPartials> shared;
		};

		enum { kOn, kOff, kDown, kUp, kAllOff };
		struct Event { int64_t time = 0; int what = 0, note = 0; };
		void push(const Event& e) { if (m_events < int(m_event.size())) m_event[size_t(m_events++)] = e; }

		// Takes the notes up to a time. Those that begin within a strum of each other get their strings together
		void play(int64_t until)
		{
			const auto stop = [this](int s, int k, int64_t t) { end(s, k, t); };
			const int64_t strum = int64_t(0.03 * m_rate);
			m_player.shift = 12 * octave();
			int at = 0;
			std::array<bool, kEvents> done{};
			for (; at < m_events && m_event[size_t(at)].time <= until; ++at)
			{
				const auto& e = m_event[size_t(at)];
				if (done[size_t(at)]) continue;
				if (e.what == kOff) m_player.off(e.note, e.time, stop);
				else if (e.what == kDown || e.what == kUp) m_player.pedal(e.what == kDown, e.time, stop);
				else if (e.what == kAllOff) m_player.allOff(e.time, stop);
				else
				{
					StringPlayer::Note chord[StringPlayer::kMaxBatch];
					int n = 0;
					const auto in = [&](int note) { for (int i = 0; i < n; ++i) if (chord[i].note == note) return true; return false; };
					for (int i = at; i < m_events && m_event[size_t(i)].time <= e.time + strum; ++i)
					{
						const auto& x = m_event[size_t(i)];
						if (done[size_t(i)]) continue;
						if (x.what == kOn && n < StringPlayer::kMaxBatch && !in(x.note)) { chord[n++] = {x.note, 0, x.time, 0}; done[size_t(i)] = true; }
						else if (x.what == kOff && !in(x.note)) { m_player.off(x.note, x.time, stop); done[size_t(i)] = true; }	// the chord before, let go a little late
						else break;
					}
					m_player.on(chord, n, [this](const StringPlayer::Note& x) { begin(x); }, stop);
				}
			}
			int left = 0;
			for (int i = 0; i < m_events; ++i) if (i >= at && !done[size_t(i)]) m_event[size_t(left++)] = m_event[size_t(i)];
			m_events = left;
		}
		// The octave turned out to be another one: the notes that are on change to the strings where they belong
		void finger()
		{
			StringPlayer::Note chord[StringPlayer::kMaxBatch]; Track* of[StringPlayer::kMaxBatch]; int n = 0;
			for (auto& t : m_track) if (t.used && t.end == kHeld && n < StringPlayer::kMaxBatch) { chord[n] = {t.note, 0, t.start, 0}; of[n++] = &t; }
			m_player.reset();	// with the pedal down the keys may be up already; they then end with the next note on their string
			m_player.shift = 12 * octave();
			m_player.on(chord, n, [&](const StringPlayer::Note& x) { for (int i = 0; i < n; ++i) if (of[i]->note == x.note) { of[i]->string = x.string; if (onString) onString(x.note, x.string, x.time); } }, [](int, int, int64_t) {});
		}

		void begin(const StringPlayer::Note& n)
		{
			Track* t = nullptr;
			for (auto& x : m_track) if (!x.used) { t = &x; break; }
			if (!t) t = &*std::min_element(m_track.begin(), m_track.end(), [](const Track& a, const Track& b) { return a.end < b.end; });
			*t = {true, n.note, n.string, n.time, kHeld, {}};
			if (onString) onString(n.note, n.string, n.time);
		}
		void end(int string, int note, int64_t time) { for (auto& t : m_track) if (t.used && t.string == string && t.note == note && t.end == kHeld) t.end = time; }

		void work(int stage)
		{
			if (listen && stage > 1) return;
			if (stage == 0) m_fft.run(m_re.data(), m_im.data());
			else if (stage == 1) find();
			else if (stage < 2 + kRounds) round();
			else if (stage == 2 + kRounds) masks();
			else if (stage < 6 + kRounds) back(stage - 3 - kRounds);
		}

		// Which notes sound in this frame, and their partials
		void find()
		{
			for (int i = 0; i < m_bins; ++i) m_amp[size_t(i)] = std::sqrt(m_re[size_t(i)] * m_re[size_t(i)] + m_im[size_t(i)] * m_im[size_t(i)]);
			const int64_t mid = m_frame - m_size / 2, early = int64_t(0.3 * m_size), tail = int64_t(kTail * m_rate);
			play(mid + early);
			float bend = 0; int64_t at = -1;
			for (int i = 0; i < std::min(m_bends, kBends); ++i) if (const auto& b = m_bend[size_t(i)]; b.time <= mid && b.time >= at) { at = b.time; bend = b.semitones; }
			std::array<Track*, kSources> now{};
			int n = 0;
			for (auto& t : m_track)
			{
				if (!t.used) continue;
				if (t.end != kHeld && mid > t.end + tail) { t.used = false; continue; }
				if (t.start - early > mid || n == kSources) continue;
				// a string that has a new note does not ring on with the old one
				bool replaced = false;
				for (auto& u : m_track) replaced |= u.used && &u != &t && u.string == t.string && u.start > t.start && u.start - early <= mid && t.end <= u.start;
				if (!replaced) now[size_t(n++)] = &t;
			}
			std::array<float, kSources> keys{};
			for (int i = 0; i < n; ++i) keys[size_t(i)] = 440.f * std::exp2((float(now[size_t(i)]->note) + bend - 69) / 12);
			const float df = float(m_rate / m_size);
			if (m_newFound.exchange(false)) m_finder.reset(m_found);
			// listens only while a chord stands: around a change the one before still rings
			bool steady = n > 0;
			for (int i = 0; i < n; ++i) steady &= now[size_t(i)]->start <= mid - early && now[size_t(i)]->end >= mid;
			if (m_octave == kAuto && steady)
			{
				const int before = m_finder.octave();
				m_finder.update(m_amp.data(), m_bins, df, keys.data(), n, float(m_size) / 4);
				if (m_finder.octave() != before) { m_found = m_finder.octave(); finger(); }
			}
			const float up = std::ldexp(1.f, octave()), top = std::min(16000.f, float(m_rate) / 2 - 200);
			m_sources = n;
			for (int a = 0; a < n; ++a)
			{
				auto& s = m_source[size_t(a)];
				s.string = now[size_t(a)]->string;
				s.f0 = keys[size_t(a)] * up * (follow ? tuned(*now[size_t(a)], keys[size_t(a)] * up, df) : 1.f);
				s.age = float(double(mid - now[size_t(a)]->start) / m_rate);
				s.partials = std::clamp(int(top / s.f0), 1, kPartials);
				for (int i = 0; i < s.partials; ++i)
				{
					const float h = float(i + 1), b = h * s.f0 * std::sqrt((1 + 1.2e-4f * h * h) / (1 + 1.2e-4f)) / df;
					// the loudest bin near where the partial should be; further away higher up, strings are never quite harmonic
					const float w = std::clamp(0.35f + h * s.f0 * 0.004f / df, 0.5f, std::max(1.f, s.f0 / df * 0.3f));
					const int lo = std::clamp(int(std::floor(b - w)), 1, m_bins - 2), hi = std::clamp(int(std::ceil(b + w)), 1, m_bins - 2);
					int p = lo;
					for (int k = lo + 1; k <= hi; ++k) if (m_amp[size_t(k)] > m_amp[size_t(p)]) p = k;
					s.bin[size_t(i)] = p;
					s.level[size_t(i)] = s.est[size_t(i)] = m_amp[size_t(p)] + 1e-9f;
				}
			}
			for (int a = 0; a < n; ++a)
			{
				auto& s = m_source[size_t(a)];
				std::fill_n(s.shared.begin(), s.partials, false);
				for (int b = 0; b < n; ++b)
				{
					if (a == b) continue;
					const auto& o = m_source[size_t(b)];
					int j = 0;
					for (int i = 0; i < s.partials; ++i)
					{
						const int p = s.bin[size_t(i)];
						while (j + 1 < o.partials && std::abs(o.bin[size_t(j + 1)] - p) <= std::abs(o.bin[size_t(j)] - p)) ++j;
						const bool near = float(std::abs(o.bin[size_t(j)] - p)) <= kLobe;
						s.near[size_t(b)][size_t(i)] = near ? int16_t(j) : int16_t(-1);
						s.shared[size_t(i)] = s.shared[size_t(i)] || near;
					}
				}
				for (int i = 0; i < s.partials; ++i) s.weight[size_t(i)] = s.shared[size_t(i)] ? 0.08f : 1.f;
			}
		}

		// How far the note is from its pitch as a factor: where its partials stand highest, five cents a step. The whole
		// instrument has a say in it
		float tuned(Track& t, float f0, float df)
		{
			std::array<float, 25> v{};
			float top = 1e-9f;
			for (int i = 0; i < 25; ++i)
			{
				const float f = f0 * std::exp2(float(i - 12) * 5 / 1200) / df;
				for (int h = 1; h <= 20; ++h)
				{
					const float x = float(h), b = x * f * std::sqrt((1 + 1.2e-4f * x * x) / (1 + 1.2e-4f));
					if (b > float(m_bins - 3)) break;
					const int k = int(b);
					v[size_t(i)] += std::sqrt(m_amp[size_t(k)] + (m_amp[size_t(k + 1)] - m_amp[size_t(k)]) * (b - float(k)));
				}
				top = std::max(top, v[size_t(i)]);
			}
			int best = 12;
			float most = 0;
			for (size_t i = 0; i < 25; ++i)
			{
				const float x = v[i] / top;
				t.tune[i] = t.tune[i] * kNoteMemory + x * (1 - kNoteMemory);
				m_tuning[i] = m_tuning[i] * 0.995f + x * 0.005f;
				if (const float y = t.tune[i] + kTogether * m_tuning[i] - 0.0004f * std::fabs(float(i) - 12); y > most) { most = y; best = int(i); }
			}
			return std::exp2(float(best - 12) * 5 / 1200);
		}

		// Smooth curves from what each note is thought to have, then the shared partials divided by them
		void round()
		{
			for (int a = 0; a < m_sources; ++a)
			{
				auto& s = m_source[size_t(a)];
				std::array<float, kPartials> lg;
				for (int i = 0; i < s.partials; ++i) lg[size_t(i)] = std::log(s.est[size_t(i)]) * s.weight[size_t(i)];
				for (int i = 0; i < s.partials; ++i)
				{
					const int r = m_reach[size_t(i)], lo = std::max(0, i - r), hi = std::min(s.partials - 1, i + r);
					const float *k = &m_kernel[size_t(i)][size_t(lo - i + r)], *l = &lg[size_t(lo)], *w = &s.weight[size_t(lo)];
					float x = 0, y = 0;
					for (int j = 0; j <= hi - lo; ++j) { x += k[j] * l[j]; y += k[j] * w[j]; }
					s.env[size_t(i)] = std::exp(x / y);
				}
			}
			for (int a = 0; a < m_sources; ++a)
			{
				auto& s = m_source[size_t(a)];
				for (int i = 0; i < s.partials; ++i)
				{
					if (!s.shared[size_t(i)]) continue;
					const float e = s.env[size_t(i)];
					float all = e * e;
					for (int b = 0; b < m_sources; ++b)
						if (b != a) if (const int j = s.near[size_t(b)][size_t(i)]; j >= 0) { const float v = m_source[size_t(b)].env[size_t(j)]; all += v * v; }
					s.est[size_t(i)] = s.level[size_t(i)] * std::max(e / std::sqrt(all), 0.02f);
				}
			}
		}

		void masks()
		{
			static constexpr float shape[4] = {1.f, 0.853553f, 0.5f, 0.146447f};	// how a partial spreads over the bins next to it
			for (auto& p : m_power) std::fill(p.begin(), p.end(), 0.f);
			std::array<bool, 6> on{};
			for (int a = 0; a < m_sources; ++a)
			{
				const auto& s = m_source[size_t(a)];
				auto& p = m_power[size_t(s.string)];
				on[size_t(s.string)] = true;
				for (int i = 0; i < s.partials; ++i)
					for (int k = -3; k <= 3; ++k)
					{
						const int b = std::clamp(s.bin[size_t(i)] + k, 0, m_bins - 1);
						const float v = s.est[size_t(i)] * shape[std::abs(k)];
						p[size_t(b)] = std::max(p[size_t(b)], v * v);
					}
			}
			// between the partials, attack and noise: goes with the curve of the note, more of it to a young one
			for (int a = 0; a < m_sources; ++a)
			{
				const auto& s = m_source[size_t(a)];
				auto& p = m_power[size_t(s.string)];
				const float g = 3e-3f + 0.1f * std::exp(-std::max(0.f, s.age) / 0.03f);
				int from = 0;
				float v0 = s.est[0] * s.est[0];
				for (int i = 0; i <= s.partials; ++i)
				{
					const bool last = i == s.partials;
					const int to = last ? m_bins : s.bin[size_t(i)];
					const float v1 = last ? v0 : s.est[size_t(i)] * s.est[size_t(i)], d = to > from ? (v1 - v0) / float(to - from) : 0.f;
					for (int b = from; b < to; ++b) p[size_t(b)] += g * (v0 + d * float(b - from)) + 1e-14f;
					from = std::max(from, to); v0 = v1;
				}
			}
			if (m_sources) { float c = 0; for (bool b : on) c += b; for (size_t s = 0; s < 6; ++s) m_last[s] = on[s] ? 1 / c : 0.f; }
			else for (size_t s = 0; s < 6; ++s) std::fill(m_power[s].begin(), m_power[s].end(), m_last[s]);	// ringing out: stays where it was
			for (int b = 0; b < m_bins; ++b)
			{
				float t = 1e-30f;
				for (auto& p : m_power) t += p[size_t(b)];
				m_total[size_t(b)] = 1 / t;
			}
		}

		// Two strings in one transform: one as the real part, the other as the imaginary part
		void back(int pair)
		{
			const auto &p = m_power[size_t(pair * 2)], &q = m_power[size_t(pair * 2 + 1)];
			const int n = m_size;
			for (int b = 0; b < m_bins; ++b)
			{
				const float t = m_total[size_t(b)], u = p[size_t(b)] * t, v = q[size_t(b)] * t, x = m_re[size_t(b)], y = m_im[size_t(b)];
				const float ar = u * x, ai = u * y, br = v * x, bi = v * y;	// A + iB, and conj(A) + i conj(B) at the mirrored bin
				m_wr[size_t(b)] = ar - bi; m_wi[size_t(b)] = ai + br;
				if (b > 0 && b < n / 2) { m_wr[size_t(n - b)] = ar + bi; m_wi[size_t(n - b)] = br - ai; }
			}
			m_fft.run(m_wi.data(), m_wr.data());
			auto &o = m_out[size_t(pair * 2)], &r = m_out[size_t(pair * 2 + 1)];
			for (int i = 0; i < n; ++i)
			{
				const float w = m_win[size_t(i)] * m_scale;
				o[size_t(i)] += m_wr[size_t(i)] * w;
				r[size_t(i)] += m_wi[size_t(i)] * w;
			}
		}

		static constexpr int kAhead = 96;
		static constexpr float kRoom = 1.5f;
		static constexpr double kTail = 0.35;	// how long a released note still counts

		static constexpr float kNoteMemory = 0.8f, kTogether = 1.f;

		double m_rate = 48000;
		int m_size = 0, m_hop = 0, m_slot = 0, m_bins = 0, m_fill = 0, m_stage = kSlots, m_sources = 0, m_bends = 0, m_events = 0;
		int64_t m_time = 0, m_frame = 0;
		float m_scale = 0, m_whole = 0, m_fall = 0;
		std::array<float, 6> m_part{};
		std::vector<float> m_past;	// what came in, until it goes out
		Fft m_fft;
		std::vector<float> m_win, m_in, m_re, m_im, m_wr, m_wi, m_amp, m_total;
		std::array<std::vector<float>, 6> m_power, m_out, m_ready;
		std::vector<int> m_reach;
		std::vector<std::vector<float>> m_kernel;
		std::array<Source, kSources> m_source;
		std::array<Track, 96> m_track{};
		std::array<Bend, kBends> m_bend{};
		std::array<Event, kEvents> m_event{};
		std::array<float, 6> m_last{};
		std::array<float, 25> m_tuning{};
		StringPlayer m_player;
		OctaveFinder m_finder;
		std::atomic<int> m_octave{kAuto}, m_found{0};
		std::atomic<bool> m_newFound{false};
	};
}
