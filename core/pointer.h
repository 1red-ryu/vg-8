// Mouse on the display. The OS keeps a table of the fields of every edit screen (place, cursor neighbours, address of the
// value); Engine::Panel carries it. A press walks the cursor to the field with the unit's own cursor keys, and turning then
// goes to the VALUE dial, so everything happens the way a hand on the panel would do it.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <tuple>
#include "engine.h"

namespace vg8
{
	class Pointer
	{
	public:
		using Panel = Engine::Panel;
		// patch = the name on the PLAY screen: turning means changing patches, which is up to the caller
		struct Hit { enum Kind { none, field, key, patch } kind = none; int index = 0; float x = 0, y = 0, w = 0, h = 0; };

		static bool is(const Panel& p, const char* title) { return !std::strncmp(p.title.data(), title, std::strlen(title)); }

		static Hit hit(const Panel& p, float x, float y)
		{
			if (x < 0 || y < 0 || x >= 160 || y >= 64) return {};
			if (y < 9) return x >= 145 && (p.led[3] & 0x40) ? Hit{Hit::key, kPage, 146, 0, 14, 8} : Hit{};
			if (is(p, "Play"))
			{
				if (y < 54) return {Hit::patch, 0, 0, 10, 160, 43};
				if (p.ex)	// MOD DLY REV, tuner, group down, group up
				{
					const int i = std::clamp(int((x - 1.5f) / 25), 0, 5);
					return {Hit::key, fkey(i), 2.f + 25 * float(i), 55, 24, 9};
				}
				if (x < 26) return {Hit::key, kF1, 3, 55, 22, 9};	// tuner
				for (int i = 3; i < 6; ++i) if (std::abs(x - pill(i)) < 12) return {Hit::key, fkey(i), pill(i) - 11, 55, 23, 9};
				return {};
			}
			int best = -1;
			float score = 1e9f;
			for (int i = 0; i < p.fields; ++i)
			{
				const auto& f = p.field[size_t(i)];
				if (!f.w) continue;
				const auto r = area(f);
				const float dx = out(x, r.x, r.x + r.w), dy = out(y, r.y, r.y + r.h);
				// Lists: the text to the left of a value belongs to it
				const float d = f.knob ? dx + dy : dy == 0 ? dx * 0.2f : dx + dy * 2;
				const float s = d + 0.2f * (out(x, f.x, f.x + f.w) + out(y, f.y, f.y + 8));
				if (d <= (f.knob ? 3.f : 14.f) && s < score) { score = s; best = i; }
			}
			// Below the values are the soft keys
			if (best >= 0 && !(y >= 56 && out(y, p.field[size_t(best)].y, p.field[size_t(best)].y + 8) > 0 && !p.field[size_t(best)].knob))
			{
				const auto r = area(p.field[size_t(best)]);
				return {Hit::field, best, r.x, r.y, r.w, r.h};
			}
			return softKey(p, x, y);
		}

		// The mouse goes down (or the wheel turns) at x, y
		Hit press(Engine& e, const Panel& p, float x, float y)
		{
			const auto h = hit(p, x, y);
			stop();
			m_held = true;
			m_title = p.title;
			if (h.kind == Hit::field) { m_target = h.index; m_table = p.table; }
			if (h.kind == Hit::key)
			{
				click(e, h.index);
				// On a page with knobs the F key has selected one of them: look again when the OS has done it
				if (!menu(p) && !is(p, "Play") && h.index != kPage) { m_again = true; m_x = x; m_y = y; m_wait = 170; }
			}
			return h;
		}
		void turn(int steps) { if (m_target >= 0 || m_again) m_steps += steps; }
		void release() { m_held = false; }
		void stop() { m_target = -1; m_steps = m_tries = m_wait = m_odd = 0; m_from = m_missed = -1; m_again = m_held = m_forgot = false; }
		// Double click: the value the patch was stored with
		void restore(const Panel& p)
		{
			if (m_target < 0 || m_target >= p.fields || p.title != m_title) return;
			const auto& f = p.field[size_t(m_target)];
			if (f.inPatch) m_steps = int(f.stored) - int(f.now);
		}
		bool busy() const { return m_again || (m_target >= 0 && (m_steps || m_tries)); }
		int target() const { return m_target; }

		void tick(Engine& e, const Panel& p, int ms)
		{
			m_wait -= ms;
			if (m_again)
			{
				if (m_wait > 0) return;
				m_again = false;
				if (p.title != m_title) { stop(); return; }
				const auto h = hit(p, m_x, m_y);
				m_table = p.table;
				m_target = h.kind == Hit::field ? h.index : p.fields == 1 ? 0 : -1;
				if (m_target < 0) m_steps = 0;
			}
			if (m_target < 0) return;
			if (p.table != m_table)
			{
				// Turning TYPE brings another set of knobs, and the cursor stays on TYPE
				// A moment of doubt: the OS changes the place and the number of the cursor one after the other
				if (p.title != m_title || p.index != m_target || m_tries) { if ((m_odd += ms) > 200) stop(); return; }
				m_table = p.table;
			}
			m_odd = 0;
			if (m_from >= 0 && m_wait <= 0)
			{
				// A busy OS misses a key now and then: only the second time that nothing moves counts
				if (p.index != m_from || m_missed == m_key) { m_known[{p.table, m_from, m_key}] = p.index; m_missed = -1; } else m_missed = m_key;
				m_from = -1;
			}
			if (p.index == m_target)
			{
				m_tries = 0;
				if (m_steps) { e.turnDial(m_steps); m_steps = 0; }
				if (!m_held) m_target = -1;
				return;
			}
			if (m_wait > 0) return;
			const int k = way(p, p.index, m_target);
			if (k < 0 || ++m_tries > 24)
			{
				// No way: something learned here may be wrong (a link can depend on the values), so forget it once
				const auto here = m_known.lower_bound({p.table, 0, 0}), end = m_known.lower_bound({p.table + 1, 0, 0});
				if (m_forgot || here == end) { stop(); return; }
				m_known.erase(here, end);
				m_forgot = true;
				m_tries = 1;
				return;
			}
			click(e, kCursor[k]);
			m_from = p.index;
			m_key = k;
			m_wait = 95;	// the engine holds a click for 60 ms, and the OS has to see it end
		}

	private:
		static float out(float v, float a, float b) { return v < a ? a - v : v > b ? v - b : 0.f; }
		static float column(int f) { return 22.f + 22.8f * float(f); }
		static float pill(int f) { return 22.f + 22.8f * float(f) + (f > 3 ? 1.5f : 0.f); }
		static int fkey(int i) { static constexpr int k[6] = {kF1, kF2, kF3, kF4, kF5, kF6}; return k[i]; }
		static bool menu(const Panel& p) { return std::strstr(p.title.data(), "MENU") != nullptr; }
		static void click(Engine& e, int key) { e.setButton(key, true); e.setButton(key, false); }

		// A knob stands left of its number and has its name below
		static Hit area(const Panel::Field& f)
		{
			if (f.knob) return {Hit::field, 0, f.x - 20.f, f.y - 5.f, 40.f, 27.f};
			return {Hit::field, 0, f.x - 2.f, f.y - 1.f, f.w + 4.f, 10.f};
		}

		static Hit softKey(const Panel& p, float x, float y)
		{
			bool ink = false;
			for (int j = std::max(9, int(y) - 6); j <= std::min(63, int(y) + 6); ++j) for (int i = std::max(0, int(x) - 7); i <= std::min(159, int(x) + 7); ++i) ink |= p.lcd[size_t(j * 160 + i)] != 0;
			if (!ink) return {};
			// F2, F4 and F6 belong to the upper row of the display, F1, F3 and F5 to the lower one
			bool upper = y < 38;
			float top = upper ? 10.f : 38.f, bottom = upper ? 38.f : 64.f;
			const bool effect = is(p, "EFFECT MENU"), twoRows = effect || is(p, "Patch Name") || (p.ex && is(p, "PATCH WRITE"));
			if (twoRows && y >= 47) { upper = y < 56; top = upper ? 47.f : 56.f; bottom = top + 8; }
			else if (effect) { upper = false; top = 10; bottom = 46; }
			else if (!menu(p) && y >= 56) { top = 56; bottom = 64; }
			else if (!menu(p) && p.fields > 1 && !p.outside) return {};
			int best = upper ? 1 : 0;
			for (int i = best; i < 6; i += 2) if (std::abs(x - column(i)) < std::abs(x - column(best))) best = i;
			const float shift = effect && !twoRows ? 11.f : 0.f;
			const float l = std::max(0.f, column(best) - 22 + shift);
			return {Hit::key, fkey(best), l, top, std::min(160.f, column(best) + 22) - l, bottom - top};
		}

		static constexpr int kCursor[4] = {kUp, kDown, kLeft, kRight};

		// Where a cursor key leads from a field: what it did before, or the OS's link: a number, 80h the next one, 81h the
		// one before, 82h the nearest that way. Some links are wrong, so the first time may be a detour. -1 = nowhere
		int next(const Panel& p, int at, int k) const
		{
			if (const auto it = m_known.find({p.table, at, k}); it != m_known.end()) return it->second;
			const auto& f = p.field[size_t(at)];
			const int n = f.next[size_t(k)];
			if (n < 0x80) return n < p.fields ? n : -1;
			if (n == 0x80 || n == 0x81) { const int m = at + (n == 0x80 ? 1 : -1); return m < p.fields ? m : -1; }
			if (n != 0x82) return -1;
			int best = -1;
			float score = 1e9f;
			for (int i = 0; i < p.fields; ++i)
			{
				const auto& g = p.field[size_t(i)];
				if (i == at || !g.w) continue;
				const float dx = float(g.x - f.x), dy = float(g.y - f.y);
				const float along = k == 0 ? -dy : k == 1 ? dy : k == 2 ? -dx : dx, across = std::abs(k < 2 ? dx : dy);
				if (along <= 0) continue;
				const float s = along + across * 2;
				if (s < score) { score = s; best = i; }
			}
			return best;
		}

		// First cursor key on the shortest way; without one, a key that was not tried here yet
		int way(const Panel& p, int from, int to) const
		{
			std::array<int, Panel::kMaxFields> first;
			first.fill(-1);
			std::array<int, Panel::kMaxFields> queue{};
			int a = 0, b = 0;
			if (from < 0 || from >= p.fields) return -1;
			queue[size_t(b++)] = from;
			first[size_t(from)] = 99;
			int look = -1;	// the way to the nearest field with an untried key
			while (a < b)
			{
				const int at = queue[size_t(a++)];
				for (int k : {1, 3, 0, 2})
				{
					const int step = at == from ? k : first[size_t(at)];
					const int n = next(p, at, k);
					if (look < 0 && !m_known.count({p.table, at, k})) look = step;	// the link is only a guess
					if (n < 0 || n >= p.fields) continue;
					if (first[size_t(n)] >= 0) continue;
					first[size_t(n)] = step;
					if (n == to) return step;
					queue[size_t(b++)] = n;
				}
			}
			return look;
		}

		int m_target = -1, m_steps = 0, m_wait = 0, m_tries = 0, m_odd = 0;
		uint32_t m_table = 0;
		int m_from = -1, m_key = 0, m_missed = -1;	// the last cursor key and where it was pressed
		std::map<std::tuple<uint32_t, int, int>, int> m_known;
		bool m_held = false, m_again = false, m_forgot = false;
		float m_x = 0, m_y = 0;
		decltype(Panel::title) m_title{};
	};
}
