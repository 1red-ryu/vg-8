// Works the unit for the module plugins, the way a hand on the panel would: a sound program is put into a USER patch and
// selected, single values are set with the VALUE dial. The OS does everything else, so what sounds is always what the unit
// itself makes of these settings.
//
// The OS turns whatever the field words in its RAM point at. So for a value the remote writes the address of its field
// entry there, puts the neighbour of the wanted value into the patch and gives one click of the dial.
#pragma once
#include <array>
#include <atomic>
#include <cstring>
#include <map>
#include <vector>
#include "engine.h"

namespace vg8
{
	// A sound program: what has to be loaded as a whole
	struct Program
	{
		uint8_t base = 11;		// patch to start from, as Engine::selectPatch counts
		uint8_t type = 30;		// byte 95, the instrument
		uint8_t amp = 20;		// byte 146: the amplifier; the pedal instruments (30 to 37) count it from 20 on, and anything else crashes the OS
		bool direct = true;		// input behind the pickup models
		bool wide = false;		// strings 1 and 2 are left and right
		uint8_t fx = 0;			// byte 46: 1 MOD, 2 DELAY, 4 REVERB are on
		uint32_t key() const { return base | uint32_t(type) << 8 | uint32_t(amp) << 16 | uint32_t(direct) << 24 | uint32_t(wide) << 25 | uint32_t(fx) << 26 | 1u << 31; }
		static Program from(uint32_t k) { return {uint8_t(k), uint8_t(k >> 8), uint8_t(k >> 16), bool(k >> 24 & 1), bool(k >> 25 & 1), uint8_t(k >> 26 & 7)}; }
	};

	// A value of the unit
	struct Value
	{
		uint32_t entry = 0;		// its field entry in the ROM; 0: this unit does not have it
		int at = 0;				// address, counted from the edit buffer
		bool word = false;		// two bytes
		int lo = 0, hi = 100;	// numbers in the order of the dial ...
		std::vector<uint8_t> order;	// ... unless they are listed here
		int first = -1;			// a value that has to be turned once after each load before this one works
		bool load = false;		// the dial does not reach every number: load the program again instead
	};

	class Remote
	{
	public:
		static constexpr int kMax = 96;
		explicit Remote(Engine& e) : m_e(e)
		{
			e.onBoot = [this] { booted(); };
			e.onControls = [this] { tick(); };
		}
		// Before Engine::boot(), while the engine is not running
		void setup(std::vector<Value> values, std::vector<uint8_t> bases)
		{
			m_values = std::move(values);
			m_values.resize(std::min(m_values.size(), size_t(kMax)));
			m_bases = std::move(bases);
			for (auto& w : want) w = -1;
			program = 0;
		}
		// Any thread
		std::array<std::atomic<int>, kMax> want{};	// the number the value shall have, -1 = leave it alone
		std::atomic<uint32_t> program{0};			// Program::key(); nothing sounds before the first one
		bool sounding() const { return m_sounding; }	// a program is loaded and no other is on its way
		bool settled() const { return m_settled; }		// and all values are set
		int failures() const { return m_failures; }		// tests: values the unit did not take
		int loads() const { return m_loads; }

	private:
		static constexpr int kSlot = 20, kUnknown = 0xeeee;
		enum State { kIdle, kToPlay, kToPatch, kToEdit, kTurning };

		uint8_t* ram() { return m_e.board().sram(); }
		int now(const Value& v) { const uint8_t* p = ram() + int(m_at.edit) + v.at; return v.word ? p[0] | p[1] << 8 : p[0]; }
		void put(const Value& v, int n) { uint8_t* p = ram() + int(m_at.edit) + v.at; p[0] = uint8_t(n); if (v.word) p[1] = uint8_t(n >> 8); }
		bool playing() { return !std::memcmp(ram() + m_at.title, "Play", 4); }
		int slotNow() { return ram()[m_at.index] | ram()[m_at.index + 1] << 8; }
		void click(int button) { m_e.setButton(button, true); m_e.setButton(button, false); }
		void to(State s) { m_state = s; m_time = 0; }

		void booted()
		{
			m_at = m_e.places();
			m_patches.clear();
			for (const uint8_t b : m_bases) m_patches[b] = m_e.listedPatchData(b);
			m_loaded = 0;
			m_sounding = m_settled = false;
			m_stuck.fill(-1);
			m_up = true;
			to(kIdle);
		}

		// Everything around the module itself is out of the way: no effects, flat EQ, full volume, strings as they are
		std::vector<uint8_t> patch(const Program& p)
		{
			auto d = m_patches.count(p.base) ? m_patches[p.base] : m_patches.begin()->second;
			d[95] = p.type;
			if (p.type < 38) d[146] = p.amp;	// the others have something else there
			d[46] = p.fx;
			d[75] = 0;							// noise suppressor
			d[85] = d[87] = d[90] = 64;			// EQ
			d[93] = 100;						// P-VOLUME
			for (size_t i = 79; i < 85; ++i) d[i] = 64;	// PANPOT
			if (p.wide) { d[79] = 114; d[80] = 14; }
			if (p.type < 40)
			{
				if (p.direct) { d[103] = 100; d[105] = 64; }	// pickup LEVEL, TONE
				if (d.size() == 160)			// pitch shifter of the VG-8; the VG-8EX has a TYPE with OFF
				{
					d[107] = 0;
					for (size_t i = 108; i < 114; ++i) d[i] = 100;	// LEVEL
					for (size_t i = 114; i < 120; ++i) d[i] = 14;	// BALANCE
					for (size_t i = 120; i < 132; ++i) d[i] = 64;	// SHIFT, FINE
				}
			}
			for (size_t i = 0; i < m_values.size(); ++i)
			{
				const auto& v = m_values[i];
				const int w = want[i];
				if (w >= 0 && v.entry && !v.word && v.at >= 0 && v.at < int(d.size())) d[size_t(v.at)] = uint8_t(w);
			}
			return d;
		}

		int neighbour(const Value& v, int n, int& dir) const
		{
			dir = 1;
			if (v.order.empty())
			{
				if (n > v.lo) return n - 1;
				dir = -1;
				return n + 1;
			}
			for (size_t i = 0; i < v.order.size(); ++i) if (v.order[i] == n) { if (i) return v.order[i - 1]; dir = -1; return v.order.size() > 1 ? v.order[1] : n; }
			return -1;
		}

		void turn(size_t i, int n)
		{
			const auto& v = m_values[i];
			int dir;
			const int from = neighbour(v, n, dir);
			if (from < 0) { m_stuck[i] = n; return; }
			uint8_t* f = ram() + m_at.fields;
			f[0] = v.entry & 15; f[1] = 0;
			f[2] = uint8_t(v.entry >> 4); f[3] = uint8_t(v.entry >> 12);
			put(v, from);
			m_e.board().turnDial(dir);
			m_item = i; m_aim = n;
			to(kTurning);
		}

		void tick()
		{
			if (!m_up || !m_e.ready()) return;
			++m_time;
			const uint32_t wanted = program;
			switch (m_state)
			{
			case kIdle:
				if (!wanted) return;
				if (wanted != m_loaded)
				{
					m_sounding = m_settled = false;
					if (m_quiet < 8) { ++m_quiet; return; }	// the plugin fades out
					m_quiet = 0;
					m_loading = wanted;
					const auto p = Program::from(wanted);
					m_slot = m_slot == kSlot ? kSlot + 1 : kSlot;
					m_e.setUserPatch(m_slot, patch(p));
					m_e.board().setDirect(p.direct);
					if (!playing()) click(kPlay);
					++m_loads;
					to(kToPlay);
					return;
				}
				for (size_t k = 0; k < m_values.size(); ++k)
				{
					const size_t i = (m_item + (m_values[m_item].load ? 0 : 1) + k) % m_values.size();
					const int w = want[i];
					if (w < 0 || !m_values[i].entry) continue;
					if (w != m_stuck[i]) m_stuck[i] = -1;
					if (w == m_stuck[i] || now(m_values[i]) == w) continue;
					m_settled = false;
					if (m_values[i].load)
					{
						if (w != m_aim || i != m_item) { m_aim = w; m_item = i; m_time = 0; m_tries = 0; }
						if (m_time < 120) return;		// it is still being turned
						if (m_tries) { m_stuck[i] = w; ++m_failures; return; }
						m_tries = 1;
						m_loaded = 0;
						return;
					}
					m_tries = 0;
					if (const int f = m_values[i].first; f >= 0 && !m_turned[size_t(f)] && want[size_t(f)] >= 0) { turn(size_t(f), want[size_t(f)]); return; }
					turn(i, w);
					return;
				}
				if (!m_sounding) { if (m_time >= 20) m_sounding = true; return; }
				m_settled = true;
				return;
			case kToPlay:
				if (!playing() && m_time < 1500) return;
				if (m_time < 5) return;
				// Some places outside the stored patch are only filled when their page is opened, so what is in them says
				// nothing about the sound. A number no value has makes sure that those are really set
				for (size_t i = 0; i < m_values.size(); ++i)
					if (const auto& v = m_values[i]; v.entry && want[i] >= 0 && (v.at < 0 || v.at >= m_at.patchSize)) put(v, kUnknown);
				m_e.selectPatch(m_slot);
				to(kToPatch);
				return;
			case kToPatch:
				if (slotNow() == m_slot && ram()[int(m_at.edit) + 95] == Program::from(m_loading).type)
				{
					if (++m_there < 40) return;		// the DSP programs are on their way
					m_there = 0;
					click(kEqVol);
					to(kToEdit);
				}
				else if (m_time > 1500) { m_there = 0; click(kPlay); to(kToPlay); }	// once more
				return;
			case kToEdit:
				if (playing()) { if (m_time > 800) { click(kEqVol); to(kToEdit); } return; }
				if (m_time < 30) return;
				m_loaded = m_loading;
				m_stuck.fill(-1);
				m_turned.fill(false);
				to(kIdle);
				return;
			case kTurning:
				if (now(m_values[m_item]) == m_aim) { m_turned[m_item] = true; to(kIdle); m_time = 8; return; }
				if (m_time < (m_tries < 4 ? 250 : 600)) return;		// it takes 2 to 10 ms, a resonator of the body 200, more while the display is drawn
				if (++m_tries < 6) { turn(m_item, m_aim); return; }
				m_stuck[m_item] = m_aim;
				++m_failures;
				to(kIdle);
				return;
			}
		}

		Engine& m_e;
		Engine::Places m_at{};
		std::vector<Value> m_values;
		std::vector<uint8_t> m_bases;
		std::map<uint8_t, std::vector<uint8_t>> m_patches;
		std::array<int, kMax> m_stuck{};
		std::array<bool, kMax> m_turned{};
		std::atomic<bool> m_sounding{false}, m_settled{false};
		std::atomic<int> m_failures{0}, m_loads{0};
		State m_state = kIdle;
		int m_time = 0, m_quiet = 0, m_there = 0, m_tries = 0, m_aim = 0, m_slot = kSlot;
		size_t m_item = 0;
		uint32_t m_loaded = 0, m_loading = 0;
		bool m_up = false;
	};
}
