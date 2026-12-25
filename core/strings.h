// Which string a MIDI note is played on, the way a guitarist would reach it. For the MIDI input mode and the rompler plugin.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>

namespace vg8
{
	class StringPlayer
	{
	public:
		static constexpr int kOpenNote[6] = {64, 59, 55, 50, 45, 40};
		static constexpr int kMaxBatch = 16;
		struct Note { int note = 0, velocity = 0; int64_t time = 0; int string = 0, channel = 1; };

		// Semitones between the note that is played and the one that sounds: strings are chosen by what sounds
		int shift = 0;

		// Notes that start together. start(note), stop(string, note, time) are called in the order they have to happen.
		// A string plays one note; only when all six are held down do keys share one, so nothing that is played is lost.
		template <class Start, class Stop> void on(Note* b, int n, Start start, Stop stop)
		{
			n = std::min(n, kMaxBatch);
			std::sort(b, b + n, [](const Note& x, const Note& y) { return x.note < y.note; });
			bool taken[6] = {}, done[kMaxBatch] = {};
			for (auto& v : m_voice) if (v.keys > 0) taken[v.string] = true;
			// a key that is still down or rings in the pedal stays on its string
			for (int i = 0; i < n; ++i)
				for (auto& v : m_voice)
					if (!done[i] && v.used && v.note == b[i].note)
					{
						b[i].string = v.string;
						stop(v.string, v.note, b[i].time);
						++v.keys;
						taken[v.string] = done[i] = true;
						cut(v.string, &v, b[i].time, stop);
						start(b[i]);
					}
			int left[kMaxBatch], k = 0, open = 0;
			for (int i = 0; i < n; ++i) if (!done[i]) left[k++] = i;
			for (bool t : taken) open += !t;
			// more notes than strings: the outer ones get their own, the others share
			int extra[kMaxBatch], e = 0;
			while (k > open) { const int m = k / 2; extra[e++] = left[m]; for (int i = m; i + 1 < k; ++i) left[i] = left[i + 1]; --k; }
			if (k > 0)
			{
				float best = 1e9f; int bestMask = 0;
				for (int mask = 0; mask < 64; ++mask)
				{
					int s[6], c = 0; bool ok = true;
					for (int i = 5; i >= 0; --i) if (mask >> i & 1) { ok &= !taken[i]; s[c++] = i; }
					if (!ok || c != k) continue;
					float sum = 0;
					for (int i = 0; i < k; ++i) sum += cost(b[left[i]].note, s[i]);
					if (sum < best) { best = sum; bestMask = mask; }
				}
				for (int i = 5, c = 0; i >= 0; --i)
					if (bestMask >> i & 1)
					{
						auto& note = b[left[c++]];
						note.string = i;
						cut(i, nullptr, note.time, stop);
						add(note);
						start(note);
					}
			}
			for (int i = 0; i < e; ++i)
			{
				auto& note = b[extra[i]];
				int d = 1000;
				for (auto& v : m_voice) if (v.used && v.keys > 0 && std::abs(v.note - note.note) < d) { d = std::abs(v.note - note.note); note.string = v.string; }
				add(note);
				start(note);
			}
		}
		template <class Stop> void off(int note, int64_t time, Stop stop)
		{
			for (auto& v : m_voice)
				if (v.used && v.note == note && v.keys > 0)
				{
					if (--v.keys == 0 && !m_pedal) { v.used = false; stop(v.string, note, time); }
					return;
				}
		}
		template <class Stop> void pedal(bool down, int64_t time, Stop stop)
		{
			m_pedal = down;
			if (!down) for (auto& v : m_voice) if (v.used && v.keys == 0) { v.used = false; stop(v.string, v.note, time); }
		}
		template <class Stop> void allOff(int64_t time, Stop stop)
		{
			for (auto& v : m_voice) if (v.used) { v.used = false; v.keys = 0; stop(v.string, v.note, time); }
			m_pedal = false;
		}
		bool holds(int string) const { for (auto& v : m_voice) if (v.used && v.string == string) return true; return false; }
		void reset() { m_voice = {}; m_pedal = false; }

	private:
		struct Voice { bool used = false; int note = 0, string = 0, keys = 0; };
		float cost(int played, int s) const
		{
			const int note = played + shift, fret = note - kOpenNote[s];
			float c = fret < 0 ? 40.f - 4 * float(fret) : fret <= 5 ? 0.3f * float(fret) : fret <= 12 ? 1.5f + float(fret - 5) : 8.5f + 2 * float(fret - 12);
			for (auto& v : m_voice)
				if (v.used)
				{
					if (v.string == s) c += 2;	// still rings in the pedal
					else if ((v.string > s) != (v.note < played)) c += 3;	// fingers would cross
				}
			return c;
		}
		template <class Stop> void cut(int string, const Voice* keep, int64_t time, Stop stop)
		{
			for (auto& v : m_voice) if (v.used && v.string == string && v.keys == 0 && &v != keep) { v.used = false; stop(string, v.note, time); }
		}
		void add(const Note& n)
		{
			for (auto& v : m_voice) if (!v.used) { v = {true, n.note, n.string, 1}; return; }
		}
		std::array<Voice, 64> m_voice{};
		bool m_pedal = false;
	};
}
