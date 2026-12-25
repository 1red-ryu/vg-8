// What every module plugin has: its parameters, where they are in the two units, and how the display shows them.
// Field entries (addresses in the ROM), places in the patch and all names were read from the running units, page by page.
#pragma once
#include <cmath>
#include <functional>
#include <string>
#include <vector>
#include "../../core/remote.h"
#include "Tables.h"

namespace vg8m
{
	using vg8::Program;
	using vg8::Value;
	enum { kV = 0, kE = 1 };	// VG-8, VG-8EX

	// One parameter of the plugin. The host sees 0 .. text.size() - 1
	struct Param
	{
		std::string id, name, label;			// label: as on the display
		std::vector<std::string> text;
		std::vector<int> raw[2];				// number in the unit's memory, -1: this unit does not have it
		int def = 0;
		bool words = false;						// a list to pick from, not a knob
		bool has(int unit, int i) const { return raw[unit][size_t(i)] >= 0; }
		// What sounds when the unit does not have the chosen one
		int use(int unit, int i) const
		{
			if (has(unit, i)) return i;
			if (has(unit, def)) return def;
			for (int k = 0; k < int(text.size()); ++k) if (has(unit, k)) return k;
			return -1;
		}
		int count(int unit) const { int c = 0; for (int r : raw[unit]) c += r >= 0; return c; }
		bool on(int unit) const { return count(unit) > 1; }		// there is something to choose
	};

	struct Def;
	struct Now	// the state of a plugin
	{
		const Def* def = nullptr;
		int unit = kV;
		std::array<int, 96> value{};
		int operator[](int p) const;	// what the unit uses
	};
	using When = std::function<bool(const Now&)>;

	// Where a value stands on a page of the display: the six knobs, the list on the left, or a cell of a table
	enum Spot { kHidden, kType, k1, k2, k3, k4, k5, k6, kCell };
	struct Control
	{
		int param = -1;
		std::string label;
		int page = 0;
		Spot spot = kHidden;
		int col = 0, row = 0;					// for kCell
		Value place[2];
		When when;								// also decides whether it is shown
		std::function<int(const Now&)> raw;		// when it does not follow from the parameter
	};
	struct Example { int value; std::vector<std::pair<int, int>> set; };	// settings of a factory patch
	struct Menu { std::string name; std::vector<std::pair<int, int>> set; };

	enum Input { kMono, kStereo, kStrings, kNotes };	// kNotes: strings, and single notes are found on their string
	struct Def
	{
		std::string id, title;
		std::string code;
		Input input = kMono;
		bool exOnly = false;
		std::vector<Param> params;
		std::vector<Control> controls;
		std::vector<uint8_t> bases;
		std::function<Program(const Now&)> program;
		std::function<bool(const Now&)> strings;	// true: through the pickup models (kStrings and kNotes)
		int model = -1;							// the parameter that has examples
		std::vector<Example> examples;
		std::function<std::vector<Menu>(const Now&)> menu;	// "TUNING" and the like: sets several at once
		std::string menuName;
		std::vector<std::vector<int>> alone;	// COSM: groups of parameters of which only one is in use
		std::vector<std::string> pages;			// titles for the display
		int find(const std::string& id_) const { for (size_t i = 0; i < params.size(); ++i) if (params[i].id == id_) return int(i); return -1; }
	};
	inline int Now::operator[](int p) const { return def->params[size_t(p)].use(unit, value[size_t(p)]); }

	class Builder
	{
	public:
		explicit Builder(Def& d) : m_d(d) {}

		// Parameters
		int list(std::string id, std::string name, std::vector<std::string> text, std::vector<int> v, std::vector<int> e, int def)
		{
			Param p{std::move(id), name, up(name), std::move(text), {}, def, true};
			p.raw[kV] = std::move(v); p.raw[kE] = std::move(e);
			return add(std::move(p));
		}
		int choice(std::string id, std::string name, std::vector<std::string> text, int def)	// the same numbers on both, from 0
		{
			std::vector<int> r(text.size());
			for (size_t i = 0; i < r.size(); ++i) r[i] = int(i);
			return list(std::move(id), std::move(name), std::move(text), r, r, def);
		}
		int number(std::string id, std::string name, int def, int first = 0, int count = 101, std::function<std::string(int)> text = {}, int raw = -1)
		{
			Param p{std::move(id), name, up(name), {}, {}, def - (raw < 0 ? first : 0), false};
			for (int i = 0; i < count; ++i)
			{
				p.text.push_back(text ? text(i) : std::to_string(first + i));
				for (auto& r : p.raw) r.push_back((raw < 0 ? first : raw) + i);
			}
			return add(std::move(p));
		}
		int both(std::string id, std::string name, int def = 0)	// -50 .. 50, 64 in the middle
		{
			return number(std::move(id), std::move(name), def + 50, 0, 101, [](int i) { return (i > 50 ? "+" : "") + std::to_string(i - 50); }, 14);
		}
		int gain(std::string id, std::string name)	// -12 .. 12 dB in halves
		{
			return number(std::move(id), std::move(name), 24, 0, 49, [](int i) { const int h = i - 24; return std::string(h < 0 ? "-" : h > 0 ? "+" : "") + std::to_string(std::abs(h) / 2) + (h % 2 ? ".5" : ".0") + " dB"; }, 40);
		}
		int hertz(std::string id, std::string name, const int* table, int count, int def) { return number(std::move(id), std::move(name), def, 0, count, [table](int i) { return std::to_string(table[i]) + " Hz"; }, 0); }
		int thirds(std::string id, std::string name, int from, int count, int def)	// semitones up from a frequency
		{
			return number(std::move(id), std::move(name), def, 0, count, [from](int i) { return std::to_string(i ? int(from * std::pow(2., i / 12.) - 1e-6) : from) + " Hz"; }, 0);
		}
		Param& par(int i) { return m_d.params[size_t(i)]; }

		// Values: field entry and place on the VG-8, the same on the VG-8EX; entry 0 = not there
		Control& at(int param, int page, Spot spot, uint32_t v, int vat, uint32_t e, int eat, When when = {}, std::string label = {})
		{
			Control c;
			c.param = param; c.page = page; c.spot = spot; c.when = std::move(when);
			c.label = label.empty() && param >= 0 ? par(param).label : label;
			for (int u = 0; u < 2; ++u)
			{
				auto& q = c.place[u];
				q.entry = u ? e : v; q.at = u ? eat : vat;
				if (param < 0) continue;
				// numbers in a row, or the list the dial goes through
				std::vector<uint8_t> order;
				bool row = true;
				int last = -1;
				for (int r : par(param).raw[u]) if (r >= 0) { if (last >= 0 && r != last + 1) row = false; last = r; if (r < 256) order.push_back(uint8_t(r)); q.lo = std::min(q.lo, r); }
				if (row) { q.lo = par(param).raw[u].empty() ? 0 : last - int(order.size()) + 1; q.hi = last; if (last > 255) q.lo = 0; } else q.order = order;
				if (par(param).text.size() > 256) q.word = true;
			}
			m_d.controls.push_back(std::move(c));
			return m_d.controls.back();
		}
		Control& same(int param, int page, Spot spot, uint32_t v, uint32_t e, int byte, When when = {}, std::string label = {}) { return at(param, page, spot, v, byte, e, byte, std::move(when), std::move(label)); }
		// A value that does not belong to the module and has to stay where it is
		Control& fixed(uint32_t v, int vat, uint32_t e, int eat, std::function<int(const Now&)> raw, When when = {})
		{
			auto& c = at(-1, 0, kHidden, v, vat, e, eat, std::move(when));
			c.raw = std::move(raw);
			return c;
		}
		static std::string up(std::string s) { for (auto& c : s) c = char(std::toupper(c)); return s; }
	private:
		int add(Param p) { p.raw[0].resize(p.text.size(), -1); p.raw[1].resize(p.text.size(), -1); m_d.params.push_back(std::move(p)); return int(m_d.params.size()) - 1; }
		Def& m_d;
	};

	// --- The parts ------------------------------------------------------------------------------------------------

	constexpr int kSpEx[3] = {0xe536f, 0xe5395, 0xe53a8}, kSpV[3] = {0xd1957, 0xd1981, 0xd1996};

	inline void pitchOff(Builder& b) { b.fixed(0, 0, 0xd66ac, -678, [](const Now&) { return 0; }).place[kE].hi = 3; }
	inline void speakerOff(Builder& b, When when = {})
	{
		auto& c = b.fixed(kSpV[0], 37, kSpEx[0], 254, [](const Now&) { return 0; }, std::move(when));
		c.place[kV].hi = 3;
		c.place[kE].order = {0, 1, 2, 4, 5, 3, 6};
	}
	inline void ampOutput(Builder& b, When when = {}) { b.fixed(0xd48f5, 132, 0xe8f93, 132, [](const Now&) { return 64; }, std::move(when)); }

	struct Speaker { int type, mic, position; };
	inline Speaker speaker(Builder& b, int page, When when, int def)
	{
		Speaker s;
		s.type = b.list("speaker", "Speaker", {"OFF", "Open 1x12", "Classic 2x12", "British 2x12", "Classic 4x10", "Classic Stack", "Modern Stack"}, {0, 1, 2, -1, -1, 3, -1}, {0, 1, 2, 4, 5, 3, 6}, def);
		s.mic = b.choice("mic", "Mic", {"Small Dynamic", "Large Dynamic", "Condenser"}, 0);
		s.position = b.choice("micpos", "Mic Position", {"On", "Off", "Angled"}, 0);
		b.par(s.position).label = "POSITION";
		b.at(s.type, page, kType, kSpV[0], 37, kSpEx[0], 254, when).place[kE].order = {0, 1, 2, 4, 5, 3, 6};
		const When on = [when, t = s.type](const Now& n) { return (!when || when(n)) && n[t] != 0; };
		b.at(s.mic, page, k5, kSpV[1], 38, kSpEx[1], 256, on);
		b.at(s.position, page, k6, kSpV[2], 39, kSpEx[2], 258, on);
		return s;
	}

	inline const std::vector<std::string>& ampNames()
	{
		static const std::vector<std::string> n{"OFF", "American Tweed", "Classic Stack", "Studio Lead", "Studio Rhythm", "SLDN", "British Combo", "Modern Stack"};
		return n;
	}
	enum Amp { kAmpOff, kTweed, kClassic, kLead, kRhythm, kSldn, kCombo, kModern };
	// The knobs of the amplifiers: name, place in the patch, page and spot per amplifier (0 = it has none), entries, and
	// what the factory patches have there
	struct AmpKnob { const char *id, *name; int byte; uint32_t v, e; uint8_t spot[8]; uint8_t page[8]; uint8_t example[8]; };
	inline const std::vector<AmpKnob>& ampKnobs()
	{
		//                                                              off tweed classic lead rhythm sldn combo modern
		static const std::vector<AmpKnob> k{
			{"volume", "Volume", 134, 0xd490a, 0xe8fa6,                {0, k1, k1, k1, k1, k1, k1, k1}, {}, {0, 80, 50, 64, 32, 32, 50, 28}},
			{"volume2", "Volume 2", 135, 0, 0xe9619,                   {0, 0, 0, 0, 0, 0, k3, k3}, {}, {0, 0, 0, 0, 0, 0, 47, 62}},
			{"drive", "L-Drive", 142, 0xd4aef, 0xe91a9,                {0, 0, 0, k3, 0, 0, 0, 0}, {}, {0, 0, 0, 71, 0, 0, 0, 0}},
			{"inbal", "In-Bal", 141, 0xd49ff, 0xe90a9,                 {0, 0, k3, 0, 0, 0, 0, k4}, {0, 0, 0, 0, 0, 0, 0, 1}, {0, 0, 84, 0, 0, 0, 0, 68}},
			{"master", "Master", 133, 0xd491f, 0xe8fb9,                {0, k5, k5, k5, k5, k5, k5, k5}, {}, {0, 91, 91, 100, 100, 100, 93, 99}},
			{"bass", "Bass", 140, 0xd495e, 0xe8ff2,                    {0, k1, k1, k1, k1, k1, k1, k1}, {1, 1, 1, 1, 1, 1, 1, 1}, {0, 15, 3, 65, 64, 64, 8, 29}},
			{"middle", "Middle", 139, 0xd4973, 0xe9005,                {0, k3, k3, k3, k3, k3, 0, k3}, {1, 1, 1, 1, 1, 1, 1, 1}, {0, 43, 62, 85, 64, 64, 0, 60}},
			{"treble", "Treble", 138, 0xd4988, 0xe9018,                {0, k5, k5, k5, k5, k5, k3, k5}, {1, 1, 1, 1, 1, 1, 1, 1}, {0, 58, 44, 50, 64, 64, 86, 72}},
			{"cut", "Cut", 139, 0, 0xe9438,                            {0, 0, 0, 0, 0, 0, k5, 0}, {1, 1, 1, 1, 1, 1, 1, 1}, {0, 0, 0, 0, 0, 0, 35, 0}},
			{"presence", "Presence", 137, 0xd4a3e, 0xe90e2,            {0, 0, k2, k2, k2, 0, 0, k2}, {0, 0, 1, 2, 2, 0, 0, 1}, {0, 0, 29, 20, 32, 0, 0, 11}},
			{"bright", "Bright", 136, 0xd4949, 0xe8fdf,                {0, k4, 0, k4, k4, k4, 0, 0}, {0, 1, 0, 2, 2, 1, 0, 0}, {0, 0, 0, 0, 32, 32, 0, 0}},
			{"lbright", "L-Bright", 143, 0xd4beb, 0xe928d,             {0, 0, 0, k5, 0, 0, 0, 0}, {2, 2, 2, 2, 2, 2, 2, 2}, {}},
			{"output", "Amp Output", 132, 0xd48f5, 0xe8f93,            {k6, k6, k6, k6, k6, k6, k6, k6}, {}, {74, 54, 45, 47, 64, 64, 63, 43}},
		};
		return k;
	}
	// The switches of the Studio amplifiers, in the order the entries lie in memory
	struct AmpSwitch { const char *id, *name; uint32_t v; int vat; uint32_t e; int eat; Spot spot; };
	constexpr AmpSwitch kShifts[3] = {
		{"bshift", "B-Shift", 0xd4b2e, -3398, 0xe91e2, -3984, k2}, {"mshift", "M-Shift", 0xd4b43, -3397, 0xe91f5, -3983, k4}, {"tshift", "T-Shift", 0xd4b58, -3396, 0xe9208, -3982, k6}};

	// With knobs, or as they are in the factory patches
	inline void amplifier(Def& d, Builder& b, int type, bool knobs, When when)
	{
		if (knobs) { d.model = type; for (int a = 0; a < 8; ++a) d.examples.push_back({a, {}}); }
		for (const auto& k : ampKnobs())
		{
			const int p = knobs ? b.number(k.id, k.name, k.example[kTweed] ? k.example[kTweed] : 50) : -1;
			if (knobs && std::string(k.id) == "output") b.par(p).label = "OUTPUT";
			if (knobs) for (int a = 0; a < 8; ++a) if (k.spot[a]) d.examples[size_t(a)].set.push_back({p, k.example[a]});
			for (int a = 0; a < 8; ++a)
			{
				if (!k.spot[a]) continue;
				const When on = [when, type, a](const Now& n) { return (!when || when(n)) && n[type] == a; };
				if (knobs)
				{
					std::string label;
					if (a >= kCombo && std::string(k.id) == "volume") label = "VOLUME1";
					if (std::string(k.id) == "volume2") label = "VOLUME2";
					b.same(p, k.page[a], Spot(k.spot[a]), k.v, k.e, k.byte, on, label);
				}
				else b.fixed(k.v, k.byte, k.e, k.byte, [v = int(k.example[a])](const Now&) { return v; }, on);
			}
		}
		for (const auto& s : kShifts)
		{
			const When on = [when, type](const Now& n) { return (!when || when(n)) && (n[type] == kLead || n[type] == kRhythm); };
			if (knobs) b.at(b.choice(s.id, s.name, {"OFF", "ON"}, 0), 1, s.spot, s.v, s.vat, s.e, s.eat, on);
			else b.fixed(s.v, s.vat, s.e, s.eat, [](const Now&) { return 0; }, on).place[0].hi = 1;
		}
		const When sldn = [when, type](const Now& n) { return (!when || when(n)) && n[type] == kSldn; };
		if (knobs) b.at(b.list("gain", "Gain", {"Normal", "Crunch", "Lead"}, {}, {0, 1, 2}, 0), 0, k3, 0, 0, 0xe94f4, 1090, sldn);
		else b.fixed(0, 0, 0xe94f4, 1090, [](const Now&) { return 0; }, sldn).place[kE].hi = 2;
	}

	enum Pickup { kLp, kClaSt, kModSt, kRick, kTel, kP90, kLips, kPaf, kChet, kSsh, kVari };
	inline const std::vector<std::string>& pickupNames() { static const std::vector<std::string> n{"LP", "CLA-ST", "MOD-ST", "RICK", "TEL", "P-90", "LIPS", "P.A.F.", "CHET", "S-S-H", "VARI"}; return n; }
	inline bool fiveWay(int m) { return m == kClaSt || m == kModSt || m == kSsh; }
	// first: how many entries of the list come before LP
	inline void pickupPlace(Def& d, Builder& b, int model, int first, When when)
	{
		int list = 0;	// the VG-8EX places the pickups by the model that was turned to last
		for (size_t i = 0; i < d.controls.size(); ++i) if (d.controls[i].param == model) list = int(i);
		const int pos = b.choice("position", "Position", {"REAR", "C+R", "CENTER", "F+C", "FRONT"}, 4);
		b.par(pos).label = "PICKUP";
		b.at(pos, 0, k1, 0xd0fce, 542, 0xe4bd9, 240, [when, model, first](const Now& n) { return (!when || when(n)) && fiveWay(n[model] - first); });
		// two pickups: REAR, F+R, FRONT
		auto& c = b.at(pos, 0, k1, 0xd0fce, 542, 0xe4bd9, 240, [when, model, first](const Now& n) { const int m = n[model] - first; return (!when || when(n)) && m >= 0 && m != kVari && !fiveWay(m); });
		c.raw = [pos](const Now& n) { const int p = n[pos]; return p == 0 ? 0 : p == 4 ? 4 : 2; };
		for (auto& q : c.place) q.order = {0, 2, 4};
		for (size_t i = d.controls.size() - 2; i < d.controls.size(); ++i) d.controls[i].place[kE].first = list;
	}
	inline int pickupModel(Builder& b, bool off, When when)
	{
		auto names = pickupNames();
		std::vector<int> v{0, 1, 2, -1, -1, -1, -1, -1, -1, -1, 3}, e{0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 3};
		if (off) { names.pop_back(); names.insert(names.begin(), "OFF"); v.pop_back(); e.pop_back(); v.insert(v.begin(), 99); e.insert(e.begin(), 99); }
		const int p = b.list(off ? "pickup" : "model", off ? "Pickup" : "Model", names, v, e, off ? 0 : int(kModSt));
		auto& c = b.at(p, 0, kType, 0xd0f8f, 541, 0xe4ba0, 239, std::move(when));
		c.place[kV].order = {0, 1, 2, 3};
		c.place[kE].order = {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 3};
		return p;
	}

	// The synthesizers: name, number of the instrument, a factory patch, and the knobs from the left (upper and lower row in
	// turn, as on the display), DYNAMICS or SYM-Q on the second page
	struct SynthKnob { const char* label; int byte; uint32_t v, e; int example; };
	struct Synth { const char* name; uint8_t type, base; std::vector<std::pair<Spot, SynthKnob>> knobs; };
	inline const std::vector<Synth>& synths()
	{
		static const std::vector<Synth> s{
			{"ARTICULATED", 48, 3, {{k1, {"CUTOFF", 99, 0xd0184, 0xe2ee7, 0}}, {k2, {"RESO", 97, 0xd0199, 0xe2efa, 55}}, {k3, {"TOUCH-S", 98, 0xd01ae, 0xe2f0d, 70}}, {k4, {"P-BEND", 100, 0xd01c3, 0xe2f20, 20}}, {k5, {"P-BEND-Q", 101, 0xd01d8, 0xe2f33, 30}}, {k6, {"OUTPUT", 96, 0xd01ed, 0xe2f46, 73}}, {kCell, {"DYNAMICS", 102, 0xd0217, 0xe2f6c, 70}}}},
			{"BOWED", 49, 7, {{k1, {"CUTOFF", 97, 0xd0241, 0xe2f9e, 12}}, {k2, {"RESO", 98, 0xd0256, 0xe2fb1, 20}}, {k3, {"TOUCH-S", 99, 0xd026b, 0xe2fc4, 60}}, {k4, {"P-BEND", 101, 0xd0280, 0xe2fd7, 90}}, {k5, {"P-BEND-Q", 100, 0xd0295, 0xe2fea, 79}}, {k6, {"OUTPUT", 96, 0xd02aa, 0xe2ffd, 100}}, {kCell, {"DYNAMICS", 102, 0xd02d4, 0xe3023, 75}}}},
			{"SOLO", 51, 48, {{k1, {"CUTOFF", 100, 0xd037c, 0xe30d3, 0}}, {k2, {"RESO", 98, 0xd0391, 0xe30e6, 0}}, {k3, {"TOUCH-S", 99, 0xd03a6, 0xe30f9, 0}}, {k4, {"COLOR", 97, 0xd03bb, 0xe310c, 0}}, {k5, {"DYNAMICS", 101, 0xd03d0, 0xe311f, 70}}, {k6, {"OUTPUT", 96, 0xd03e5, 0xe3132, 55}}}},
			{"PIPE", 44, 54, {{k1, {"CUTOFF", 99, 0xcff0e, 0xe2c7d, 25}}, {k2, {"RESO", 97, 0xcff23, 0xe2c90, 14}}, {k3, {"TOUCH-S", 98, 0xcff38, 0xe2ca3, 35}}, {k4, {"P-BEND", 100, 0xcff4d, 0xe2cb6, 58}}, {k5, {"P-BEND-Q", 101, 0xcff62, 0xe2cc9, 0}}, {k6, {"OUTPUT", 96, 0xcff77, 0xe2cdc, 38}}, {kCell, {"DYNAMICS", 102, 0xcffa1, 0xe2d02, 53}}}},
			{"DUAL", 41, 58, {{k1, {"CUTOFF", 100, 0xcfd16, 0xe2a91, 26}}, {k2, {"RESO", 101, 0xcfd2b, 0xe2aa4, 37}}, {k3, {"TOUCH-S", 98, 0xcfd40, 0xe2ab7, 55}}, {k4, {"GLD-SENS", 97, 0xcfd55, 0xe2aca, 0}}, {k5, {"GLD-TIME", 99, 0xcfd6a, 0xe2add, 0}}, {k6, {"OUTPUT", 96, 0xcfd7f, 0xe2af0, 42}}, {kCell, {"DYNAMICS", 102, 0xcfda9, 0xe2b16, 50}}}},
			{"PWM", 47, 59, {{k1, {"CUTOFF", 97, 0xd00c7, 0xe2e30, 38}}, {k2, {"RESO", 100, 0xd00dc, 0xe2e43, 51}}, {k3, {"TOUCH-S", 101, 0xd00f1, 0xe2e56, 66}}, {k4, {"PWM-DEP", 99, 0xd0106, 0xe2e69, 48}}, {k5, {"PWM-RATE", 98, 0xd011b, 0xe2e7c, 10}}, {k6, {"OUTPUT", 96, 0xd0130, 0xe2e8f, 27}}, {kCell, {"DYNAMICS", 102, 0xd015a, 0xe2eb5, 60}}}},
			{"RESONATOR", 53, 62, {{k1, {"ATK-LENG", 97, 0xd040f, 0xe3167, 0}}, {k2, {"ATK-LEV", 102, 0xd0424, 0xe317a, 0}}, {k3, {"BODY1-F", 98, 0xd0439, 0xe318d, 100}}, {k4, {"BODY2-F", 99, 0xd044e, 0xe31a0, 30}}, {k5, {"SYMPATHY", 101, 0xd0463, 0xe31b3, 100}}, {k6, {"OUTPUT", 96, 0xd0478, 0xe31c6, 57}}, {kCell, {"SYM-Q", 100, 0xd04a2, 0xe31ec, 55}}}},
			{"FILTER-BASS", 40, 63, {{k1, {"CUTOFF", 101, 0xcfc83, 0xe2a00, 20}}, {k2, {"RESO", 99, 0xcfc98, 0xe2a13, 60}}, {k3, {"TOUCH-S", 97, 0xcfcad, 0xe2a26, 40}}, {k4, {"DCAY-TIME", 98, 0xcfcc2, 0xe2a39, 73}}, {k5, {"COLOR", 100, 0xcfcd7, 0xe2a4c, 100}}, {k6, {"OUTPUT", 96, 0xcfcec, 0xe2a5f, 100}}}},
			{"SYNTHETIC", 52, 89, {{k1, {"CUTOFF", 97, 0xcffcb, 0xe2d34, 22}}, {k2, {"RESO", 98, 0xcffe0, 0xe2d47, 33}}, {k3, {"TOUCH-S", 99, 0xcfff5, 0xe2d5a, 75}}, {k5, {"DYNAMICS", 100, 0xd000a, 0xe2d6d, 87}}, {k6, {"OUTPUT", 96, 0xd001f, 0xe2d80, 67}}}},
			{"CAVITY", 50, 91, {{k1, {"CUTOFF", 99, 0xd02fe, 0xe3055, 15}}, {k2, {"RESO", 97, 0xd0313, 0xe3068, 65}}, {k3, {"TOUCH-S", 98, 0xd0328, 0xe307b, 54}}, {k5, {"DYNAMICS", 100, 0xd033d, 0xe308e, 85}}, {k6, {"OUTPUT", 96, 0xd0352, 0xe30a1, 53}}}},
			{"CRYSTAL", 43, 93, {{k1, {"ATK-LENG", 97, 0xcfe51, 0xe2bc6, 42}}, {k2, {"ATK-LEV", 100, 0xcfe66, 0xe2bd9, 60}}, {k3, {"MOD-DEP", 98, 0xcfe7b, 0xe2bec, 47}}, {k4, {"MOD-TUNE", 99, 0xcfe90, 0xe2bff, 56}}, {k5, {"BODY-LEV", 101, 0xcfea5, 0xe2c12, 100}}, {k6, {"OUTPUT", 96, 0xcfeba, 0xe2c25, 88}}, {kCell, {"DYNAMICS", 102, 0xcfee4, 0xe2c4b, 0}}}},
			{"COMPLEX", 42, 94, {{k1, {"ATK-LENG", 99, 0xcfdd3, 0xe2b48, 96}}, {k2, {"ATK-LEV", 97, 0xcfde8, 0xe2b5b, 88}}, {k4, {"COLOR", 100, 0xcfdfd, 0xe2b6e, 0}}, {k5, {"BRI", 98, 0xcfe12, 0xe2b81, 96}}, {k6, {"OUTPUT", 96, 0xcfe27, 0xe2b94, 31}}}},
			{"DRAWBAR", 46, 95, {{k1, {"FEET-4", 97, 0xd0049, 0xe2db2, 56}}, {k2, {"FEET-8", 98, 0xd005e, 0xe2dc5, 30}}, {k3, {"FEET-16", 99, 0xd0073, 0xe2dd8, 26}}, {k5, {"DYNAMICS", 100, 0xd0088, 0xe2deb, 75}}, {k6, {"OUTPUT", 96, 0xd009d, 0xe2dfe, 34}}}},
		};
		return s;
	}
	constexpr uint8_t kVioType = 38, kVioBase = 176, kBodyType = 39, kBodyBase = 128;
	struct VioKnob { const char *label; int byte; uint32_t e; int page; Spot spot; int example; };
	constexpr VioKnob kVio[] = {
		{"OV-TONE", 148, 0xe79de, 0, k1, 66}, {"ATTACK", 154, 0xe79f1, 0, k2, 83}, {"P-BEND", 157, 0xe7a04, 0, k3, 68}, {"SLD-TIME", 151, 0xe7a17, 0, k4, 0}, {"OUTPUT", 147, 0xe7a3d, 0, k6, 100},
		{"COLOR", 150, 0xe7a63, 1, k2, 13}, {"LEAD-EMPH", 65, 0xe7a76, 1, k3, 59}, {"TOUCH-S", 158, 0xe7a89, 1, k4, 63},
		{"HR-ATACK", 153, 0xe797f, 2, k1, 77}, {"HR-GAIN", 152, 0xe79a5, 2, k3, 30}, {"BYPASS", 149, 0xe79b8, 2, k5, 42}};

	// Every string to the same place in the patch as before; needs the type in the Program
	inline void noEffects(Builder& b, When when = {}) { pitchOff(b); speakerOff(b, when); }

	// --- The plugins ----------------------------------------------------------------------------------------------

	inline Def pedal()
	{
		Def d{"pedal", "VG-8 PEDAL", "Vgpd", kMono};
		Builder b(d);
		const int type = b.list("type", "Type", {"DRIVE", "DIST", "METAL", "COMP", "LIMIT", "EQ", "WAH"}, {31, 32, 33, 34, -1, -1, -1}, {31, 32, 33, 34, 35, 36, 37}, 0);
		const auto is = [type](int t) -> When { return [type, t](const Now& n) { return n[type] == t; }; };
		const int drive = b.number("drive", "Drive", 60), dist = b.number("dist", "Dist", 60), sustain = b.number("sustain", "Sustain", 50), attack = b.number("attack", "Attack", 30), thresh = b.number("thresh", "Threshold", 50), release = b.number("release", "Release", 50);
		b.par(thresh).label = "THRESH";
		const int ratio = b.choice("ratio", "Ratio", {"1.5:1", "2.0:1", "4.0:1", "100:1"}, 2), tone = b.both("tone", "Tone"), low = b.both("low", "Low"), mid = b.both("mid", "Mid"), high = b.both("high", "High"), midf = b.thirds("midf", "Mid-F", 250, 49, 12);
		const int loGain = b.gain("logain", "Lo-Gain"), hiGain = b.gain("higain", "Hi-Gain");
		const int loType = b.choice("lotype", "Lo-Type", {"Shelv", "Peak 0.5", "Peak 1.0", "Peak 2.0"}, 0), loFreq = b.hertz("lofreq", "Lo-Freq", kPedalEqLow, 101, 32), hiType = b.choice("hitype", "Hi-Type", {"Shelv", "Peak 0.5", "Peak 1.0", "Peak 2.0"}, 0), hiFreq = b.hertz("hifreq", "Hi-Freq", kPedalEqHigh, 101, 32);
		const int preset = b.choice("wah", "Preset", {"USER", "CRY", "BOX"}, 1), fmin = b.number("fmin", "Frq-Min", 38), fmax = b.number("fmax", "Frq-Max", 81), mode = b.choice("mode", "Mode", {"LPF", "BPF"}, 1), atk = b.number("atktime", "Atk-Time", 67), q = b.number("q", "Q", 54), sens = b.number("tsens", "T-Sens", 60);
		const int level = b.number("level", "Pedal Level", 80);
		b.par(level).label = "PDL-LEV";
		b.same(drive, 0, k4, 0xd45f5, 0xe75a3, 149, is(0));
		b.same(dist, 0, k4, 0xd4585, 0xe7473, 150, is(1));
		b.same(dist, 0, k4, 0xd4665, 0xe7755, 151, is(2));
		b.same(sustain, 0, k4, 0xd4469, 0xe71aa, 155, is(3));
		b.same(attack, 0, k3, 0xd4493, 0xe71d0, 156, is(3));
		b.same(thresh, 0, k4, 0, 0xe721c, 157, is(4));
		b.same(release, 0, k1, 0, 0xe7242, 158, is(4));
		b.same(ratio, 0, k3, 0, 0xe7255, 159, is(4));
		b.same(tone, 0, k5, 0xd461f, 0xe75c9, 148, is(0));
		b.same(tone, 0, k5, 0xd45af, 0xe7499, 148, is(1));
		b.same(tone, 0, k5, 0xd44a8, 0xe71e3, 148, is(3));
		b.same(tone, 0, k5, 0, 0xe7268, 148, is(4));
		b.same(low, 0, k1, 0xd468f, 0xe777b, 154, is(2));
		b.same(mid, 0, k3, 0xd46a4, 0xe778e, 152, is(2));
		b.same(high, 0, k5, 0xd46b9, 0xe77a1, 148, is(2));
		b.same(midf, 1, k4, 0xd46e3, 0xe77c7, 153, is(2));
		b.same(loGain, 0, k4, 0, 0xe7b2c, 154, is(5));
		b.same(hiGain, 0, k5, 0, 0xe7b3f, 152, is(5));
		b.same(loType, 0, k1, 0, 0xe7b06, 968, is(5));
		b.same(loFreq, 0, k3, 0, 0xe7b19, 151, is(5));
		b.same(hiType, 1, k1, 0, 0xe7b78, 969, is(5));
		b.same(hiFreq, 1, k3, 0, 0xe7b8b, 153, is(5));
		b.same(preset, 0, k4, 0, 0xe7d6f, 980, is(6));
		const When user = [type, preset](const Now& n) { return n[type] == 6 && n[preset] == 0; };	// a turned knob makes it USER
		b.same(fmin, 0, k1, 0, 0xe7d95, 151, user);
		b.same(fmax, 0, k3, 0, 0xe7da8, 153, user);
		b.same(mode, 0, k5, 0, 0xe7dbb, 981, user);
		b.same(atk, 1, k2, 0, 0xe7de1, 156, user);
		b.same(q, 1, k4, 0, 0xe7df4, 155, user);
		b.same(sens, 1, k6, 0, 0xe7e07, 157, user);
		const uint32_t lv[7] = {0xd460a, 0xd459a, 0xd467a, 0xd447e, 0, 0, 0}, le[7] = {0xe75b6, 0xe7486, 0xe7768, 0xe71bd, 0xe722f, 0xe7af3, 0xe7d82};
		for (int t = 0; t < 7; ++t) b.same(level, 0, k6, lv[t], le[t], 147, is(t));
		noEffects(b);
		d.model = type;
		d.pages = {"EFFECT PEDAL"};
		d.bases = {11};
		d.program = [type](const Now& n) { Program p; p.type = uint8_t(31 + n[type]); return p; };
		return d;
	}

	inline Def amp()
	{
		Def d{"amp", "VG-8 AMP", "Vgam", kMono};
		Builder b(d);
		const int type = b.list("type", "Type", ampNames(), {0, 1, 2, 3, 4, -1, -1, -1}, {0, 1, 2, 3, 4, 5, 6, 7}, kTweed);
		amplifier(d, b, type, true, {});
		speaker(b, 3, {}, 1);
		pitchOff(b);
		d.pages = {"GUITAR AMP", "GUITAR AMP", "GUITAR AMP", "SPEAKER&MIC"};
		d.bases = {11};
		d.program = [type](const Now& n) { Program p; p.type = p.amp = uint8_t(n[type]); return p; };
		return d;
	}

	inline Def pickup()
	{
		Def d{"pickup", "VG-8 PICKUP", "Vgpu", kStrings};
		Builder b(d);
		const int model = pickupModel(b, false, {});
		const When vari = [model](const Now& n) { return n[model] == kVari; };
		pickupPlace(d, b, model, 0, {});
		const int tone = b.both("tone", "Tone"), level = b.number("level", "Level", 100);
		b.same(tone, 0, k3, 0xd0fb9, 0xe4bc6, 105);
		b.same(level, 0, k5, 0xd0fa4, 0xe4bb3, 103);
		const int balance = b.number("balance", "Balance", 0, 0, 101, [](int i) { return (i < 50 ? "A" : i > 50 ? "B" : "") + std::to_string(std::abs(i - 50)); }, 14);
		b.same(balance, 0, k1, 0xd1037, 0xe4c38, 104, vari);
		const auto mm = [](int from) { return [from](int i) { return std::to_string((from + i) * 5) + " mm"; }; };
		const uint32_t v[2][3] = {{0xd106b, 0xd1080, 0xd1095}, {0xd10d4, 0xd10e9, 0xd10fe}}, e[2][3] = {{0xe4c68, 0xe4c7b, 0xe4c8e}, {0xe4cc7, 0xe4cda, 0xe4ced}};
		for (int k = 0; k < 2; ++k)
		{
			const std::string id = k ? "b" : "a", name = k ? "B " : "A ";
			const int type = b.list(id + "type", name + "Type", {"Single", "Double", "Piezo", "Off"}, {1, 2, 3, 0}, {1, 2, 3, 0}, 0);
			const int pos = b.number(id + "pos", name + "Position", k ? 25 : 1, 0, 63, mm(2), 1), angle = b.number(id + "angle", name + "Angle", 63, 0, 127, mm(-63), 1);
			const When place = [vari, type](const Now& n) { return vari(n) && n[type] < 2; };	// a piezo sits in the bridge
			for (auto& q : b.same(type, 1 + k, k1, v[k][0], e[k][0], 96 + 3 * k, vari, "TYPE").place) { q.order.clear(); q.lo = 0; q.hi = 3; }
			for (auto& q : b.same(pos, 1 + k, k3, v[k][1], e[k][1], 97 + 3 * k, place, "POSITION").place) q.load = true;
			for (auto& q : b.same(angle, 1 + k, k5, v[k][2], e[k][2], 98 + 3 * k, place, "ANGLE").place) q.load = true;
		}
		b.same(b.choice("phase", "Phase", {"IN", "OUT"}, 0), 1, k6, 0xd10aa, 0xe4ca1, 106, vari);
		noEffects(b);
		d.pages = {"PICKUP", "PICKUP A", "PICKUP B"};
		d.bases = {11, 2};
		d.strings = [](const Now&) { return true; };
		d.program = [model](const Now& n) { Program p; p.direct = false; if (n[model] == kVari) p.base = 2; return p; };
		return d;
	}

	inline void body(Def& d, Builder& b, bool knobs, int type, int first, When when)
	{
		auto& t = b.at(type, 2, kType, 0, 0, 0xe819b, 161, when, "BODY-TYPE");
		t.raw = [type, first](const Now& n) { return n[type] - first; };
		t.place[kE].order.clear(); t.place[kE].lo = 0; t.place[kE].hi = 4;
		const auto one = [&](const char* id, const char* name, int page, Spot spot, uint32_t e, int byte, int def)
		{
			if (knobs) b.at(b.number(id, name, def), page, spot, 0, 0, e, byte, when);
			else b.fixed(0, 0, e, byte, [def](const Now&) { return def; }, when);
		};
		one("attack", "Attack", 0, k1, 0xe805f, 163, 96);
		one("atkleng", "Atk-Leng", 0, k2, 0xe8072, 162, 90);
		one("top", "Top", 0, k3, 0xe8085, 40, 0);
		if (knobs) b.at(b.number("hpf", "HPF-Frq", 17, 0, 101, [](int i) { return i ? std::to_string(kBodyHpf[i]) + " Hz" : std::string("OFF"); }, 0), 0, k4, 0, 0, 0xe8098, 151, when);
		if (knobs) b.at(b.number("body", "Body", 83, 0, 101, [](int i) { return std::to_string(i); }, 14), 0, k5, 0, 0, 0xe80ab, 41, when);
		one("output", "Body Output", 0, k6, 0xe80be, 35, 100);
		if (!knobs) return;
		one("low1", "Low-1", 1, k1, 0xe80e4, 165, 100);
		one("low6", "Low-6", 1, k2, 0xe80f7, 166, 82);
		b.at(b.hertz("freq1", "Freq-1", kBodyFreq, 101, 99), 1, k3, 0, 0, 0xe810a, 71, when);
		b.at(b.hertz("freq6", "Freq-6", kBodyFreq, 101, 84), 1, k4, 0, 0, 0xe811d, 72, when);
		one("high1", "High-1", 1, k5, 0xe8130, 73, 100);
		one("high6", "High-6", 1, k6, 0xe8143, 74, 78);
		one("size", "Size", 2, k6, 0xe81c1, 164, 44);
		one("resonation", "Resonation", 2, k5, 0xe81ae, 78, 0);
		static constexpr int kBars[24] = {5, 6, 3, 0, 0, 0, 3, 0, 2, 2, 5, 4};
		for (int i = 0; i < 24; ++i)
		{
			const auto n = std::to_string(i + 1);
			auto& c = b.at(b.number("bar" + n, "Resonator " + n, kBars[i], 0, 8), 3, kCell, 0, 0, 0xe81f3 + 19u * uint32_t(i), 1009 + i, when, n);
			c.col = i; c.row = 0;
		}
		const int limit = b.choice("limiter", "Limiter", {"OFF", "ON"}, 1);
		b.at(limit, 4, kType, 0, 0, 0xe83f8, 160, when, "MODE");
		one("thresh", "Threshold", 4, k4, 0xe840b, 157, 80);
		one("limout", "Limiter Output", 4, k6, 0xe841e, 147, 50);
		one("release", "Release", 4, k1, 0xe8431, 158, 50);
		b.at(b.choice("ratio", "Ratio", {"1.5:1", "2.0:1", "4.0:1", "100:1"}, 2), 4, k3, 0, 0, 0xe8444, 159, when);
		b.at(b.both("tone", "Limiter Tone", 27), 4, k5, 0, 0, 0xe8457, 148, when, "TONE");
		for (const auto& [id, label] : {std::pair("thresh", "THRESH"), std::pair("limout", "LIM-OUT"), std::pair("tone", "LIM-TONE"), std::pair("output", "OUTPUT")})
		{
			const int p = d.find(id);
			b.par(p).label = label;
			for (auto& c : d.controls) if (c.param == p) c.label = label;	// the display shows this one
		}
		one("enhance", "Enhancer Gain", 5, k2, 0xe847d, 179, 26);
		b.at(b.hertz("enhfreq", "Enhancer Freq", kEnhancerFreq, 101, 24), 5, k4, 0, 0, 0xe8490, 180, when, "FREQ");
		b.par(d.find("enhance")).label = "ENHANCER"; b.par(d.find("enhfreq")).label = "ENH-FREQ";
		for (auto& c : d.controls) if (c.page == 4 || c.page == 5) c.label = c.param == d.find("enhance") ? "GAIN" : c.param == d.find("limout") ? "OUTPUT" : c.param == d.find("thresh") ? "THRESH" : c.label;
	}

	inline Def bodyModule()
	{
		Def d{"body", "VG-8 BODY", "Vgbd", kStrings, true};
		Builder b(d);
		const int type = b.list("type", "Body", {"FLAT", "ROUND", "fHOLE", "METAL", "BANJO"}, {}, {0, 1, 2, 3, 4}, 1);
		b.par(type).label = "BODY-TYPE";
		body(d, b, true, type, 0, {});
		pitchOff(b);
		d.pages = {"HOLLOW-BODY", "HOLLOW-BODY", "HOLLOW-BODY", "HOLLOW-BODY", "LIMITER", "ENHANCER"};
		d.bases = {kBodyBase};
		d.strings = [](const Now&) { return true; };
		d.program = [](const Now&) { Program p; p.base = kBodyBase; p.type = kBodyType; p.direct = false; return p; };
		return d;
	}

	inline Program synthProgram(int i)
	{
		Program p;
		p.direct = false;
		const bool vio = i >= int(synths().size());
		p.type = vio ? kVioType : synths()[size_t(i)].type;
		p.base = vio ? kVioBase : synths()[size_t(i)].base;
		return p;
	}

	inline Def synth()
	{
		Def d{"synth", "VG-8 SYNTH", "Vgsy", kNotes};
		Builder b(d);
		std::vector<std::string> names; std::vector<int> v, e;
		for (const auto& s : synths()) { names.push_back(s.name); v.push_back(s.type); e.push_back(s.type); d.bases.push_back(s.base); }
		names.push_back("VIO GUITAR"); v.push_back(-1); e.push_back(kVioType); d.bases.push_back(kVioBase);
		const int type = b.list("type", "Type", names, v, e, 1);
		const auto is = [type](int t) -> When { return [type, t](const Now& n) { return n[type] == t; }; };
		const auto knob = [&](const std::string& label, int def)
		{
			std::string id, name;
			for (char c : label) { if (std::isalnum(uint8_t(c))) id += char(std::tolower(c)); }
			for (size_t i = 0; i < label.size(); ++i) name += i && std::isalpha(uint8_t(label[i - 1])) ? char(std::tolower(label[i])) : label[i];
			const int have = d.find(id);
			return have >= 0 ? have : b.number(id, name, def);
		};
		d.model = type;
		for (int t = 0; t < int(synths().size()); ++t)
		{
			Example x{t, {}};
			for (const auto& [spot, k] : synths()[size_t(t)].knobs)
			{
				const int p = knob(k.label, 50);
				b.same(p, spot == kCell ? 1 : 0, spot == kCell ? k5 : spot, k.v, k.e, k.byte, is(t), k.label);
				x.set.push_back({p, k.example});
			}
			d.examples.push_back(std::move(x));
		}
		const int vio = int(synths().size());
		Example x{vio, {}};
		for (const auto& k : kVio) { const int p = knob(k.label, k.example); b.at(p, k.page, k.spot, 0, 0, k.e, k.byte, is(vio), k.label); x.set.push_back({p, k.example}); }
		const int octave = b.list("octave", "Octave", {"-1", "0", "+1"}, {}, {0, 1, 2}, 1), pitch = b.number("harmonic", "Harmonic Pitch", 24, 0, 49, [](int i) { return (i > 24 ? "+" : "") + std::to_string(i - 24); }, 40);
		b.at(octave, 0, k5, 0, 0, 0xe7a2a, 159, is(vio));
		b.at(pitch, 2, k2, 0, 0, 0xe7992, 155, is(vio), "PITCH");
		x.set.push_back({octave, 1}); x.set.push_back({pitch, 31});
		d.examples.push_back(std::move(x));
		// the first start sounds like the factory patch
		for (const auto& [p, val] : d.examples[1].set) b.par(p).def = val;
		b.fixed(0, 0, 0xd66ac, -678, [](const Now&) { return 0; }, is(vio)).place[kE].hi = 3;
		d.pages = {"", "", "HARMONICS"};
		d.strings = [](const Now&) { return true; };
		d.program = [type](const Now& n) { return synthProgram(n[type]); };
		return d;
	}

	// Semitones for the notes C to B in C major, the way the VG-8EX lays its harmonies out; other keys are the same, turned
	struct Harmony { const char* name; int8_t shift[12]; };
	constexpr Harmony kHarmonies[] = {
		{"-2 oct", {-24, -24, -24, -24, -24, -24, -24, -24, -24, -24, -24, -24}}, {"-14th", {-22, -22, -22, -22, -22, -22, -22, -22, -22, -22, -22, -22}},
		{"-13th", {-20, -21, -21, -21, -21, -20, -21, -20, -21, -21, -21, -21}}, {"-12th", {-19, -19, -19, -19, -19, -19, -19, -19, -19, -19, -19, -19}},
		{"-11th", {-17, -18, -17, -18, -17, -17, -18, -17, -18, -17, -18, -18}}, {"-10th", {-15, -15, -15, -16, -16, -15, -16, -15, -16, -16, -16, -16}},
		{"-9th", {-13, -14, -14, -15, -14, -13, -14, -14, -15, -14, -15, -14}}, {"-1 oct", {-12, -12, -12, -12, -12, -12, -12, -12, -12, -12, -12, -12}},
		{"-7th", {-10, -10, -10, -10, -10, -10, -10, -10, -10, -10, -10, -10}}, {"-6th", {-8, -9, -9, -9, -9, -8, -9, -8, -9, -9, -9, -9}},
		{"-5th", {-7, -7, -7, -7, -7, -7, -7, -7, -7, -7, -7, -7}}, {"-4th", {-5, -6, -5, -6, -5, -5, -6, -5, -6, -5, -6, -6}},
		{"-3rd", {-3, -3, -3, -4, -4, -3, -4, -3, -4, -4, -4, -4}}, {"-2nd", {-1, -2, -2, -3, -2, -1, -2, -2, -3, -2, -3, -2}},
		{"Tonic", {}}, {"+2nd", {2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2}},
		{"+3rd", {4, 3, 3, 3, 3, 4, 3, 4, 3, 3, 3, 3}}, {"+4th", {5, 5, 5, 5, 5, 6, 5, 5, 5, 5, 5, 5}},
		{"+5th", {7, 6, 7, 6, 7, 7, 6, 7, 6, 7, 6, 6}}, {"+6th", {9, 9, 9, 8, 8, 9, 8, 9, 8, 8, 8, 8}},
		{"+7th", {11, 10, 10, 9, 10, 11, 10, 10, 9, 10, 9, 10}}, {"+1 oct", {12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12}},
		{"+9th", {14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14}}, {"+10th", {16, 15, 15, 15, 15, 16, 15, 16, 15, 15, 15, 15}},
		{"+11th", {17, 17, 17, 17, 17, 18, 17, 17, 17, 17, 17, 17}}, {"+12th", {19, 18, 19, 18, 19, 19, 18, 19, 18, 19, 18, 18}},
		{"+13th", {21, 21, 21, 20, 20, 21, 20, 21, 20, 20, 20, 20}}, {"+14th", {23, 22, 22, 21, 22, 23, 22, 22, 21, 22, 21, 22}},
		{"+2 oct", {24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24}}};

	inline Def pitch()
	{
		Def d{"pitch", "VG-8 PITCH", "Vgpt", kStereo};
		Builder b(d);
		const int type = b.list("type", "Type", {"STRING", "HARMO", "PEDAL"}, {1, -1, -1}, {1, 2, 3}, 0);
		const int split = b.choice("split", "Strings", {"ALL", "GK 1-6"}, 0);
		b.par(split).label = "INPUT";
		{
			auto& c = b.at(type, 0, kType, 0, 0, 0xd66ac, -678);
			c.place[kE].order.clear(); c.place[kE].lo = 0; c.place[kE].hi = 3;
		}
		const auto semi = [](int i) { return (i > 24 ? "+" : "") + std::to_string(i - 24); };
		std::vector<Menu> tunings, whole, pedals;
		const auto row = [&](const char* id, const char* name, int r, int def, bool shift, When when, int (*v)(int), int (*va)(int), int (*e)(int), int (*ea)(int), bool perString = true, bool center = false)
		{
			for (int s = 0; s < (perString ? 6 : 1); ++s)
			{
				const auto n = std::to_string(s + 1);
				const int p = shift ? b.number(id + n, std::string(name) + " " + n, def + 24, 0, 49, semi, 40) : center ? b.both(id + n, std::string(name) + " " + n) : std::string(id) == "balance" ? b.number(id + n, std::string(name) + " " + n, def, 0, 101, [](int i) { return std::to_string(i); }, 14) : b.number(id + n, std::string(name) + " " + n, def);
				b.par(p).label = b.up(name);
				const When own = [when, split, s](const Now& q) { return (!when || when(q)) && (s == 0 || q[split] == 1); };
				auto& c = b.at(p, 0, kCell, v ? uint32_t(v(s)) : 0, v ? va(s) : 0, uint32_t(e(s)), ea(s), own, n);
				c.col = s; c.row = r;
				if (s > 0) continue;
				// ALL: left is string 1, right is string 2, both follow the first column
				auto& t = b.at(p, 0, kHidden, v ? uint32_t(v(1)) : 0, v ? va(1) : 0, uint32_t(e(1)), ea(1), [when, split](const Now& q) { return (!when || when(q)) && q[split] == 0; });
				(void)t;
			}
		};
		const auto is = [type](int t) -> When { return [type, t](const Now& n) { return n[type] == t; }; };
		row("shift", "Shift", 0, 0, true, is(0), [](int s) { return 0xd3b87 + 21 * s; }, [](int s) { return 120 + s; }, [](int s) { return 0xd68ba + 19 * s; }, [](int s) { return -668 + s; });
		row("fine", "Fine", 1, 0, false, is(0), [](int s) { return 0xd3c05 + 21 * s; }, [](int s) { return 126 + s; }, [](int s) { return 0xd692c + 19 * s; }, [](int s) { return -662 + s; }, true, true);
		row("max", "Pedal Down", 0, 12, true, is(2), nullptr, nullptr, [](int s) { return 0xd6bc3 + 19 * s; }, [](int s) { return -668 + s; });
		row("min", "Pedal Up", 1, 0, true, is(2), nullptr, nullptr, [](int s) { return 0xd6c35 + 19 * s; }, [](int s) { return -662 + s; });
		row("balance", "Balance", 2, 100, false, {}, [](int s) { return 0xd3c98 + 21 * s; }, [](int s) { return 114 + s; }, [](int s) { return 0xd69d5 + 19 * s; }, [](int s) { return -656 + s; });
		row("level", "Level", 3, 100, false, {}, [](int s) { return 0xd3d16 + 21 * s; }, [](int s) { return 108 + s; }, [](int s) { return 0xd6a47 + 19 * s; }, [](int s) { return -650 + s; });
		std::vector<std::string> names;
		for (const auto& h : kHarmonies) names.push_back(h.name);
		const int count = int(names.size());
		std::vector<int> all(names.size());
		for (int i = 0; i < count; ++i) all[size_t(i)] = i;
		const int harmony = b.list("harmony", "Harmony", names, {}, all, 16), key = b.list("key", "Key", {"C (Am)", "Db (Bbm)", "D (Bm)", "Eb (Cm)", "E (C#m)", "F (Dm)", "F# (Ebm)", "G (Em)", "Ab (Fm)", "A (F#m)", "Bb (Gm)", "B (G#m)"}, {}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, 0);
		b.par(harmony).words = b.par(key).words = false;
		b.at(harmony, 0, k5, 0, 0, 0, 0, is(1));
		b.at(key, 0, k6, 0, 0, 0, 0, is(1));
		for (int note = 0; note < 12; ++note)
		{
			auto& c = b.fixed(0, 0, 0xd6acc + 19u * uint32_t(note), -668 + note, [harmony, key, note](const Now& n) { return 64 + kHarmonies[n[harmony]].shift[(note - n[key] + 12) % 12]; }, is(1));
			c.place[kE].lo = 40; c.place[kE].hi = 88;
		}
		const int pedalAt = b.number("pedal", "Pedal", 100);
		b.at(pedalAt, 0, k5, 0, 0, 0, 0, is(2));
		// -24 .. -1 semitones, -0.9 .. 0.9, 1 .. 24
		const int width = b.number("glide", "Glide Width", 33, 0, 67, [](int i) { const int v = i + 31; if (v == 64) return std::string("OFF"); if (v < 55) return std::to_string(v - 55) + ".0"; if (v < 64) return "-0." + std::to_string(64 - v); if (v < 74) return "+0." + std::to_string(v - 64); return "+" + std::to_string(v - 73) + ".0"; }, 31);
		const int time = b.number("glidetime", "Glide Time", 30);
		b.par(width).label = "GLIDE"; b.par(time).label = "GLD-TIME";
		b.at(width, 1, k3, 0, 0, 0xd6cba, -672);
		b.at(time, 1, k5, 0, 0, 0xd6ce0, -671, [width](const Now& n) { return n[width] != 33; });
		speakerOff(b);
		d.pages = {"Pitch Shifter", "P-SFT Glide"};
		d.bases = {11};
		d.program = [split](const Now& n) { Program p; p.wide = n[split] == 0; return p; };
		d.strings = [split](const Now& n) { return n[split] == 1; };
		// The tunings of the unit
		d.menuName = "TUNINGS";
		const int s1 = d.find("shift1"), f1 = d.find("fine1"), b1 = d.find("balance1"), up1 = d.find("max1"), lo1 = d.find("min1");
		const auto tuning = [=](const char* name, std::array<int, 6> shift, std::array<int, 6> fine, int balance)
		{
			Menu m{name, {}};
			const auto step = [&](int first, int s) { return first + s * 1; };
			for (int s = 0; s < 6; ++s) { m.set.push_back({step(s1, s), shift[size_t(s)] + 24}); m.set.push_back({step(f1, s), fine[size_t(s)] + 50}); m.set.push_back({step(b1, s), balance}); }
			return m;
		};
		const auto same = [](int v) { return std::array<int, 6>{v, v, v, v, v, v}; };
		tunings = {tuning("Normal", same(0), same(0), 100), tuning("Detune", same(0), same(5), 50), tuning("12Strings-1", {0, 0, 12, 12, 12, 12}, {5, 5, 0, 0, 0, 0}, 50), tuning("12Strings-2", same(12), same(0), 50), tuning("Octave Up", same(12), same(0), 100), tuning("Bass 6", same(-12), same(0), 100), tuning("Bass 12", same(-12), same(0), 50),
			tuning("Bass Split", {0, 0, 0, 0, -12, -12}, same(0), 100), tuning("Open G", {-2, 0, 0, 0, -2, -2}, same(0), 100), tuning("Open D", {-2, -2, -1, 0, 0, -2}, same(0), 100), tuning("Dropped D", {0, 0, 0, 0, 0, -2}, same(0), 100), tuning("Nashville", {0, 0, 12, 12, 12, 12}, same(0), 100)};
		whole = {tunings[0], tunings[1], tuning("12 Strings", same(12), same(0), 50), tunings[4], tuning("2 Octaves Up", same(24), same(0), 100), tuning("5th Up", same(7), same(0), 50), tuning("4th Down", same(-5), same(0), 100), tuning("Half Step Down", same(-1), same(0), 100), tuning("Whole Step Down", same(-2), same(0), 100), tuning("Octave Down", same(-12), same(0), 100), tuning("Sub Octave", same(-12), same(0), 50)};
		const auto bend = [=](const char* name, int up, int down, int balance) { Menu m{name, {}}; for (int s = 0; s < 6; ++s) { m.set.push_back({up1 + s, up + 24}); m.set.push_back({lo1 + s, down + 24}); m.set.push_back({b1 + s, balance}); } return m; };
		pedals = {bend("Octave Up", 12, 0, 100), bend("Octave Down", 0, -12, 100), bend("2 Octaves Up", 24, 0, 100), bend("2 Octaves Down", 0, -24, 100), bend("4th to 5th", 7, 5, 50), bend("3rd to 4th", 5, 4, 50), bend("Dive", 0, -24, 100), bend("Whole Step", 2, 0, 100)};
		d.menu = [type, split, tunings, whole, pedals](const Now& n) { return n[type] == 0 ? (n[split] ? tunings : whole) : n[type] == 2 ? pedals : std::vector<Menu>{}; };
		return d;
	}

	inline Program effect(uint8_t fx) { Program p; p.wide = true; p.fx = fx; return p; }

	inline Def delay()
	{
		Def d{"delay", "VG-8 DELAY", "Vgdl", kStereo};
		Builder b(d);
		const int type = b.list("type", "Type", {"STEREO", "PANNING", "CROSS-FB"}, {1, 2, 3}, {1, 2, 3}, 0);
		b.same(type, 0, kType, 0xd1e0a, 0xe5a1a, 57);
		b.same(b.number("fback", "Feedback", 35), 0, k4, 0xd1e1f, 0xe5a2d, 59, {}, "F-BACK");
		b.same(b.number("level", "Delay Level", 40), 0, k6, 0xd1e34, 0xe5a40, 58, {}, "DLY-LEV");
		b.same(b.both("balance", "Delay Balance"), 0, k1, 0xd1e88, 0xe5a8c, 64, [type](const Now& n) { return n[type] == 0; }, "DLY-BAL");
		b.at(b.number("shift", "Shift", 541, 0, 1023, [](int i) { return (i < 511 ? "L " : i > 511 ? "R " : "") + std::to_string(std::abs(i - 511)) + " ms"; }, 0), 0, k3, 0xd1e73, 557, 0xe5a79, 271, [type](const Now& n) { return n[type] != 1; });
		b.at(b.number("time", "Time", 380, 0, 1024, [](int i) { return std::to_string(i) + " ms"; }, 0), 0, k5, 0xd1e49, 555, 0xe5a53, 269);
		noEffects(b);
		d.pages = {"DELAY"};
		d.bases = {11};
		d.program = [](const Now&) { return effect(2); };
		return d;
	}

	inline Def reverb()
	{
		Def d{"reverb", "VG-8 REVERB", "Vgrv", kStereo};
		Builder b(d);
		const std::vector<int> r{1, 2, 3, 4, 5, 6, 7, 8, 9};
		b.same(b.list("type", "Type", {"PLATE-1", "PLATE-2", "PLATE-3", "ROOM-1", "ROOM-2", "ROOM-3", "HALL-1", "HALL-2", "HALL-3"}, r, r, 0), 0, kType, 0xd1f78, 0xe5b68, 67);
		b.same(b.number("hdamp", "H-Damp", 20), 0, k4, 0xd1f8d, 0xe5b7b, 69);
		b.same(b.number("level", "Reverb Level", 40), 0, k6, 0xd1fa2, 0xe5b8e, 68, {}, "REV-LEV");
		b.same(b.number("time", "Time", 30), 0, k5, 0xd1fb7, 0xe5ba1, 70);
		noEffects(b);
		d.pages = {"REVERB"};
		d.bases = {11};
		d.program = [](const Now&) { return effect(4); };
		return d;
	}

	inline Def eq()
	{
		Def d{"eq", "VG-8 EQ", "Vgeq", kStereo};
		Builder b(d);
		b.same(b.gain("lo", "Lo-Gain"), 0, k1, 0xd2267, 0xe5ed1, 85);
		b.same(b.thirds("lofreq", "Lo-Freq", 50, 41, 16), 1, k2, 0xd22bb, 0xe5f1d, 86);
		b.same(b.gain("mid", "Mid-Gain"), 0, k3, 0xd227c, 0xe5ee4, 87);
		b.same(b.thirds("midfreq", "Mid-Freq", 200, 57, 28), 0, k2, 0xd2228, 0xe5e98, 88);
		b.same(b.number("midq", "Mid-Q", 2, 0, 8, [](int i) { static const char* const t[] = {"0.25", "0.50", "0.75", "1.00", "1.25", "1.50", "1.75", "2.00"}; return std::string(t[i]); }, 1), 0, k4, 0xd223d, 0xe5eab, 89);
		b.same(b.gain("hi", "Hi-Gain"), 0, k5, 0xd2291, 0xe5ef7, 90);
		b.same(b.thirds("hifreq", "Hi-Freq", 1000, 44, 28), 1, k4, 0xd22d0, 0xe5f30, 91);
		b.same(b.choice("hitype", "Hi-Type", {"Shelv", "Peak"}, 0), 1, k6, 0xd22e5, 0xe5f43, 92);
		b.same(b.number("volume", "Volume", 100), 0, k6, 0xd2252, 0xe5ebe, 93, {}, "P-VOLUME");
		noEffects(b);
		d.pages = {"3BAND EQ & MASTER", "3BAND EQ & MASTER"};
		d.bases = {11};
		d.program = [](const Now&) { return effect(0); };
		return d;
	}

	inline Def noise()
	{
		Def d{"noise", "VG-8 NOISE SUPPRESSOR", "Vgns", kStereo};
		Builder b(d);
		b.fixed(0xd20a0, 75, 0xe5d20, 75, [](const Now&) { return 1; });
		b.same(b.number("thresh", "Threshold", 30), 0, k3, 0xd20b5, 0xe5d33, 76, {}, "THRESH");
		b.same(b.number("release", "Release", 30), 0, k5, 0xd20ca, 0xe5d46, 77);
		noEffects(b);
		d.pages = {"NOISE SUPPRESS"};
		d.bases = {11};
		d.program = [](const Now&) { return effect(0); };
		return d;
	}

	// Every model of the unit to choose from, one by one, and nothing else. The knobs stand as in the factory patches
	inline Def cosm()
	{
		Def d{"cosm", "VG-8 COSM", "Vgcs", kNotes};
		Builder b(d);
		// The strings of a guitar with its pickup and amplifier, a guitar with a body, or a synthesizer
		const int pick = pickupModel(b, true, {});
		b.par(pick).words = true;
		std::vector<std::string> bodies{"OFF", "FLAT", "ROUND", "fHOLE", "METAL", "BANJO"}, names{"OFF"};
		const int bodyP = b.list("body", "Body", bodies, {0}, {0, 1, 2, 3, 4, 5}, 0);
		std::vector<int> v{0}, e{0};
		for (const auto& s : synths()) { names.push_back(s.name); v.push_back(int(v.size())); e.push_back(int(e.size())); d.bases.push_back(s.base); }
		names.push_back("VIO GUITAR"); v.push_back(-1); e.push_back(int(e.size()));
		const int syn = b.list("synth", "Synth", names, v, e, 0);
		const When guitar = [bodyP, syn](const Now& n) { return n[bodyP] == 0 && n[syn] == 0; };
		const When hollow = [bodyP, syn](const Now& n) { return n[syn] == 0 && n[bodyP] != 0; };
		d.controls.front().when = [guitar, pick](const Now& n) { return guitar(n) && n[pick] != 0; };
		pickupPlace(d, b, pick, 1, guitar);
		const int ampP = b.list("amp", "Amp", ampNames(), {0, 1, 2, 3, 4, -1, -1, -1}, {0, 1, 2, 3, 4, 5, 6, 7}, kTweed);
		amplifier(d, b, ampP, false, guitar);
		speaker(b, 1, guitar, 1);
		body(d, b, false, bodyP, 1, hollow);
		// Tone and level of the pickup
		b.fixed(0xd0fb9, 105, 0xe4bc6, 105, [](const Now&) { return 64; }, guitar).place[0].hi = 114;
		b.fixed(0xd0fa4, 103, 0xe4bb3, 103, [](const Now&) { return 100; }, guitar);
		b.fixed(0, 0, 0xd66ac, -678, [](const Now&) { return 0; }, [syn, vio = int(names.size()) - 1](const Now& n) { return n[syn] == 0 || n[syn] == vio; }).place[kE].hi = 3;
		d.bases.push_back(kVioBase); d.bases.push_back(kBodyBase); d.bases.push_back(11);
		d.alone = {{pick, ampP, d.find("speaker"), d.find("mic"), d.find("micpos"), d.find("position")}, {bodyP}, {syn}};
		d.pages = {"PICKUP", "SPEAKER&MIC", "HOLLOW-BODY"};
		d.strings = [pick, guitar](const Now& n) { return !guitar(n) || n[pick] != 0; };
		d.program = [pick, bodyP, syn, ampP](const Now& n)
		{
			if (n[syn]) return synthProgram(n[syn] - 1);
			Program p;
			if (n[bodyP]) { p.base = kBodyBase; p.type = kBodyType; p.direct = false; return p; }
			p.type = p.amp = uint8_t(n[ampP]);
			p.direct = n[pick] == 0;
			return p;
		};
		return d;
	}

	inline Def make(const std::string& id)
	{
		if (id == "cosm") return cosm();
		if (id == "pitch") return pitch();
		if (id == "pedal") return pedal();
		if (id == "amp") return amp();
		if (id == "pickup") return pickup();
		if (id == "body") return bodyModule();
		if (id == "synth") return synth();
		if (id == "delay") return delay();
		if (id == "reverb") return reverb();
		if (id == "eq") return eq();
		return noise();
	}
	inline const std::vector<std::string>& all() { static const std::vector<std::string> a{"cosm", "pitch", "pedal", "amp", "pickup", "body", "synth", "delay", "reverb", "eq", "noise"}; return a; }

	// What the remote gets for a state
	inline std::vector<Value> values(const Def& d, int unit) { std::vector<Value> v; for (const auto& c : d.controls) v.push_back(c.place[unit]); return v; }
	inline int wanted(const Control& c, const Now& n)
	{
		if (c.when && !c.when(n)) return -1;
		if (c.raw) return c.raw(n);
		const auto& p = n.def->params[size_t(c.param)];
		const int i = n[c.param];
		return i < 0 ? -1 : p.raw[n.unit][size_t(i)];
	}
	inline bool shown(const Control& c, const Now& n) { return c.spot != kHidden && c.param >= 0 && (c.place[n.unit].entry || !c.place[1 - n.unit].entry) && (!c.when || c.when(n)) && n.def->params[size_t(c.param)].on(n.unit); }
}
