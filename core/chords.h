// Finds the notes in an ordinary recording and gives them to the note splitter, so that a chord comes apart into six strings
// without MIDI. The notes are known a little after they sound; the sound waits for them.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

#include "analog.h"
#include "notenet.h"
#include "notesplit.h"

namespace vg8
{
	class ChordFinder
	{
	public:
		struct Event { int64_t time = 0; bool on = false; int note = 0; };	// in samples since prepare()
		int hop = 2, ahead = 7;
		float high = 0.3f, low = 0.18f, strike = 0.5f;
		static constexpr int kLowest = 33, kHighest = 90;	// A below the low E, for guitars that are tuned down, to the 26th fret

		void prepare(double rate)
		{
			m_rate = rate;
			m_step = rate / NoteNet::kRate;
			const int half = int(std::ceil(28 * m_step / 2.17));
			m_in.prepare(0.44 / m_step, half);
			m_lead = 2 * half;
			reset();
		}
		void reset()	// no memory is asked for
		{
			m_in.clear();
			for (int i = 0; i < m_lead; ++i) { const float z = 0; m_in.push(&z); }
			m_at = m_lead;		// sample 0 of the host is there
			m_time = 0;
			m_net.floor = kQuiet;
			m_net.prepare(hop, ahead, 0, kLowest - NoteNet::kFirst, kHighest - NoteNet::kFirst, true);
			m_first = m_net.first() + hop;
			m_seen = m_first - 1;
			m_heard = (m_net.first() + hop + ahead) * NoteNet::kFrame;	// the first sample begins a frame
			m_where.fill(-1);
			m_fill = m_done = m_count = 0;
			m_started = false;
			m_tune = m_x = m_y = m_all = 0;
			m_voice = {};
			for (auto& p : m_past) p = {};
			m_tunes.fill(0);
		}
		// How long after a note begins it is known, at most, when it is seen at once
		int delay() const { return int(std::ceil((2 * hop + ahead + 2) * NoteNet::kFrame * m_step * 1.03)) + m_lead / 2; }

		// found(Event) for every note that begins or ends
		template <class F> void process(float x, F found)
		{
			m_in.push(&x);
			++m_time;
			while (m_at <= m_in.limit())
			{
				float v; m_in.read(m_at, &v);
				if (m_heard % NoteNet::kFrame == 0) { const auto f = size_t(m_heard / NoteNet::kFrame) & 63; m_where[f] = int64_t(m_at) - m_lead; m_tunes[f] = m_tune; }
				++m_heard;
				m_at += m_step * std::exp2(-m_tune / 1200);
				m_net.push(v);
				const int size = hop * NoteNet::kFrame;
				// the work of a hop is spread over the next one
				if (m_net.busy() && ++m_fill < size) { while (m_done * int64_t(size) < int64_t(m_fill) * m_net.total() && m_net.busy()) { m_net.step(); ++m_done; } }
				if (++m_count == size)
				{
					while (m_net.busy()) m_net.step();
					if (m_started) track(found);
					m_started = true;
					m_count = m_fill = m_done = 0;
					m_net.start();
				}
			}
		}
		const NoteNet& net() const { return m_net; }
		float tuning() const { return m_tune; }	// cents
		bool follow = true;

	private:
		static constexpr float kQuiet = -45.f, kSure = 0.6f;
		struct Voice { bool on = false; int low = 0, rise = 0; int64_t start = 0; };
		struct Past { std::array<float, NoteNet::kNotes> note{}, onset{}; };
		int64_t host(int64_t frame) const { return m_where[size_t(frame) & 63]; }
		// The network knows notes that are in tune. How far the instrument is off shows in where its partials stand between the
		// semitones; the sound is then given to the network that much faster or slower
		void tune(int64_t frame)
		{
			const float* l = m_net.log(frame);
			const float before = m_tunes[size_t(frame) & 63] * 0.01f;
			float x = 0, y = 0, all = 0;
			for (int b = 13; b < 160; ++b)
				if (l[b] > l[b - 1] && l[b] >= l[b + 1] && l[b] > m_net.top() - 40)
				{
					const float at = float(b) + 0.5f * (l[b - 1] - l[b + 1]) / (l[b - 1] - 2 * l[b] + l[b + 1]), g = std::pow(10.f, l[b] * 0.025f), p = 6.2831853f * (at / 3 + before);
					x += g * std::cos(p); y += g * std::sin(p); all += g;
				}
			m_x = m_x * 0.99f + x; m_y = m_y * 0.99f + y; m_all = m_all * 0.99f + all;
		}
		void retune()
		{
			if (!follow || std::hypot(m_x, m_y) < 0.25f * m_all || m_all <= 0) return;
			float to = std::atan2(m_y, m_x) * 15.9154943f;
			if (to - m_tune > 65) to -= 100; else if (to - m_tune < -65) to += 100;	// half way between two notes: stays with the one it has
			m_tune += std::clamp(std::clamp(to, -60.f, 60.f) - m_tune, -3.f, 3.f);
		}
		Past& past(int64_t frame) { return m_past[size_t(frame) & 31]; }

		// High notes that fit a partial of one below are more often that than a fret somebody reached for
		bool overtone(int n) const
		{
			if (n < 74 - NoteNet::kFirst) return false;
			for (const int d : {19, 24, 28, 31, 34, 36}) if (n >= d && m_voice[size_t(n - d)].on) return true;
			return false;
		}
		template <class F> void track(F found)
		{
			const int64_t a = m_net.first();
			for (int i = 0; i < hop; ++i) { auto& p = past(a + i); std::copy_n(m_net.notes(a + i), NoteNet::kNotes, p.note.begin()); std::copy_n(m_net.onsets(a + i), NoteNet::kNotes, p.onset.begin()); }
			for (int i = 0; i < hop; ++i) tune(a + i);
			retune();
			// one frame behind, to see whether the next onset is higher
			for (int64_t t = a - 1; t < a + hop - 1; ++t)
			{
				if (t <= m_first + 8) continue;
				for (int n = kLowest - NoteNet::kFirst; n <= kHighest - NoteNet::kFirst; ++n)
				{
					auto& v = m_voice[size_t(n)];
					const auto on = [&](int64_t f) { return past(f).onset[size_t(n)]; };
					const float x = past(t).note[size_t(n)];
					const bool top = on(t) > strike && on(t) >= on(t - 1) && on(t) > on(t + 1);
					v.rise = x > low ? v.rise + 1 : 0;
					if (v.on)
					{
						v.low = x < low ? v.low + 1 : 0;
						if (v.low >= 2) { v.on = false; found(Event{std::max(host(t - 1), host(v.start) + 1), false, n + NoteNet::kFirst}); }
						else if (top && t - v.start > 6)
						{
							found(Event{host(t), false, n + NoteNet::kFirst});
							found(Event{host(t), true, n + NoteNet::kFirst});
							v.start = t;
						}
					}
					else if (x > (overtone(n) ? kSure : high))
					{
						const int64_t b = t - std::min(v.rise - 1, 4);
						int64_t best = b;
						float o = 0.3f;
						for (int64_t k = b - 4; k <= t + 1; ++k) if (on(k) > o) { o = on(k); best = k; }	// the onset nearby says when
						v = {true, 0, v.rise, best};
						found(Event{host(best), true, n + NoteNet::kFirst});
					}
				}
			}
		}

		double m_rate = 48000, m_step = 1, m_at = 0;
		int m_lead = 0, m_count = 0, m_fill = 0, m_done = 0;
		bool m_started = false;
		int64_t m_time = 0, m_first = 0, m_seen = 0, m_heard = 0;
		float m_tune = 0, m_x = 0, m_y = 0, m_all = 0;
		std::array<int64_t, 64> m_where{};
		std::array<float, 64> m_tunes{};
		SincReader<1> m_in;
		NoteNet m_net;
		std::array<Voice, NoteNet::kNotes> m_voice{};
		std::array<Past, 32> m_past{};
	};

	// The finder and the splitter behind it
	class ChordSplitter
	{
	public:
		bool follow = true;
		int slack = 0;	// ms the sound waits longer than the finder needs; tests
		void prepare(double rate)
		{
			m_find.follow = follow;
			m_find.prepare(rate);
			m_wait = std::max(0, m_find.delay() + int(slack * 0.001 * rate));
			m_line.assign(size_t(m_wait) + 1, 0.f);
			split.setOctave(0);
			split.follow = follow;
			split.prepare(rate);
			m_time = 0;
		}
		void reset() { m_find.reset(); split.reset(); std::fill(m_line.begin(), m_line.end(), 0.f); m_time = 0; }
		int latency() const { return m_wait + split.latency(); }
		std::function<void(const ChordFinder::Event&)> onEvent;	// tests
		void process(const float* in, float* const* out, int n)
		{
			for (int i = 0; i < n; ++i)
			{
				const size_t size = m_line.size();
				m_line[size_t(m_time) % size] = in[i];
				const float x = m_line[size_t(m_time + 1) % size];	// m_wait samples old
				++m_time;
				m_find.process(in[i], [this](const ChordFinder::Event& e)
				{
					const int at = int(e.time + m_wait - m_time + 1);
					if (e.on) split.noteOn(e.note, at); else split.noteOff(e.note, at);
					if (onEvent) onEvent(e);
				});
				float* o[6]; for (int s = 0; s < 6; ++s) o[s] = out[s] + i;
				split.process(&x, o, 1);
			}
		}
		ChordFinder& finder() { return m_find; }
		NoteSplitter split;

	private:
		ChordFinder m_find;
		std::vector<float> m_line;
		int m_wait = 0;
		int64_t m_time = 0;
	};
}
