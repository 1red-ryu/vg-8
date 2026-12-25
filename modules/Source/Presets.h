// The factory patches of a unit as presets of one module: of every patch that uses the module, the module's values.
// Most values are bytes of the patch. The others the OS unpacks when it loads a patch; how was found by letting both
// units load all of their patches and comparing (modules/Test/presets_test.cpp does that again).
#pragma once
#include "../../core/library.h"
#include "Defs.h"

namespace vg8m
{
	struct Preset
	{
		int number = 0;						// as in Engine::selectPatch()
		std::string place, name, comment, what;
		std::vector<std::pair<int, int>> set;	// parameter, index
	};

	// The value at a place in the unit's memory after it has loaded a patch, -1: not in the patch
	inline int stored(int unit, int at, const std::vector<uint8_t>& p)
	{
		const auto b = [&](int i) { return int(p[size_t(i)]); };
		const auto word = [&](int i) { return b(i) | b(i + 1) << 7; };
		if (at >= 0 && at < int(p.size())) return b(at);
		const auto position = [&] { return (b(102) >> 4) == 3 ? 4 : b(102) & 15; };
		if (unit == kV)
		{
			switch (at)
			{
				case 541: return b(102) >> 4 & 3;		// pickup model
				case 542: return position();
				case 555: return word(60);				// delay TIME, SHIFT
				case 557: return word(62);
				case -3398: case -3397: case -3396: return b(144) >> (at + 3398) & 1;	// B-, M-, T-SHIFT
				default: return -1;
			}
		}
		if (at >= 1009 && at < 1009 + 24) return b(167 + (at - 1009) / 2) >> ((at - 1009) % 2 * 4) & 7;	// resonators
		if (at >= -668 && at <= -657) return b(120 + at + 668);	// SHIFT, FINE
		if (at >= -656 && at <= -651) return b(114 + at + 656);	// BALANCE
		if (at >= -650 && at <= -645) return b(108 + at + 650);	// LEVEL
		switch (at)
		{
			case 239: return b(187) & 15;
			case 240: return position();
			case 254: return b(37);						// speaker, microphone, its position
			case 256: return b(38);
			case 258: return b(39);
			case 269: return word(60);
			case 271: return word(62);
			case 968: case 980: return b(159) & 15;		// pedal EQ LO-TYPE, WAH preset
			case 969: case 981: return b(159) >> 4;
			case -3984: case -3983: case -3982: return b(144) >> (at + 3984) & 1;
			case -678: { const int t = b(107); return t == 0 ? 0 : t < 13 ? 1 : t < 43 ? 2 : t < 55 ? 3 : 1; }	// pitch TYPE
			case -672: return b(32) ? b(32) : 64;		// GLIDE
			case -671: return b(33);
			default: return -1;
		}
	}
	inline int indexOf(const Param& p, int unit, int raw)
	{
		const auto& r = p.raw[unit];
		if (raw >= 0) for (size_t i = 0; i < r.size(); ++i) if (r[i] == raw) return int(i);
		return -1;
	}
	inline std::string patchPlace(int i) { const int n = i < 64 ? i : i - 64; return std::string(i < 64 ? "U" : "P") + char('A' + n / 32) + char('1' + n / 4 % 8) + char('1' + n % 4); }

	inline std::vector<Preset> presets(const Def& d, int unit, const std::vector<vg8::FactoryPatch>& lib)
	{
		std::vector<Preset> out;
		for (size_t number = 0; number < lib.size(); ++number)
		{
			const auto& p = lib[number].data;
			const int type = p[95];
			Now n;
			n.def = &d; n.unit = unit;
			for (size_t i = 0; i < d.params.size(); ++i) n.value[i] = d.params[i].def;
			std::vector<char> have(d.params.size(), 0);
			const auto put = [&](int q, int index) { if (q < 0 || index < 0) return false; n.value[size_t(q)] = index; have[size_t(q)] = 1; return true; };
			const auto putRaw = [&](const char* id, int raw) { const int q = d.find(id); return q >= 0 && put(q, indexOf(d.params[size_t(q)], unit, raw)); };

			// Does the patch use the module, and what is chosen in it
			bool uses = true;
			std::vector<int> byHand;
			if (d.id == "amp") uses = type >= 1 && type < 8 && putRaw("type", type);
			else if (d.id == "pedal") uses = type > 30 && type < 38 && putRaw("type", type);
			else if (d.id == "pickup") uses = type < 38 && putRaw("model", stored(unit, d.controls[0].place[unit].at, p));
			else if (d.id == "body") uses = type == kBodyType && putRaw("type", p[size_t(161 % p.size())]);
			else if (d.id == "synth") uses = type >= 38 && type != kBodyType && putRaw("type", type);
			else if (d.id == "delay") uses = p[46] & 2;
			else if (d.id == "reverb") uses = p[46] & 4;
			else if (d.id == "noise") uses = p[75] == 1;
			else if (d.id == "pitch")
			{
				uses = type < 40 && p[107] != 0 && putRaw("type", unit == kE ? stored(unit, -678, p) : 1);
				n.value[size_t(d.find("split"))] = 1;	// all six strings
			}
			else if (d.id == "cosm")
			{
				const int syn = d.find("synth"), bodyP = d.find("body"), amp = d.find("amp"), pick = d.find("pickup");
				put(syn, 0); put(bodyP, 0);
				if (type == kBodyType) uses = put(bodyP, p[161] + 1);
				else if (type >= 38)
				{
					int k = type == kVioType ? int(synths().size()) : -1;
					for (size_t i = 0; i < synths().size(); ++i) if (synths()[i].type == type) k = int(i);
					uses = put(syn, k + 1) && k >= 0;
				}
				else
				{
					// a guitar: through its amplifier, or without one (AMP OFF and the pedals). DUAL AMP and POLY AMP are not here.
					// A VARI pickup is not one of the models: the pickup stays as it is then
					uses = type < 8 || type >= 30;
					put(amp, type < 8 ? type : 0);
					if (!put(pick, indexOf(d.params[size_t(pick)], unit, stored(unit, unit ? 239 : 541, p)))) n.value[size_t(pick)] = 0;
				}
				byHand = {syn, bodyP, amp, pick};
			}
			if (!uses) continue;
			if (d.model >= 0) byHand.push_back(d.model);
			for (const char* id : {"type", "model"}) if (const int q = d.find(id); q >= 0 && d.id != "delay" && d.id != "reverb") byHand.push_back(q);

			// The rest: what a value depends on may itself come from the patch, so more than once
			for (int pass = 0; pass < 3; ++pass)
				for (const auto& c : d.controls)
				{
					if (c.param < 0 || !c.place[unit].entry || std::find(byHand.begin(), byHand.end(), c.param) != byHand.end() || (c.when && !c.when(n))) continue;
					put(c.param, indexOf(d.params[size_t(c.param)], unit, stored(unit, c.place[unit].at, p)));
				}
			if (d.id == "pitch" && n[d.find("type")] == 1)
			{
				// HARMO: twelve shifts, one per note. Which harmony in which key is that?
				int best = 1 << 30, h = 0, k = 0;
				for (int i = 0; i < int(std::size(kHarmonies)); ++i) for (int key = 0; key < 12; ++key)
				{
					int off = 0;
					for (int note = 0; note < 12; ++note) off += std::abs(64 + kHarmonies[i].shift[(note - key + 12) % 12] - stored(unit, -668 + note, p));
					if (off < best) { best = off; h = i; k = key; }
				}
				put(d.find("harmony"), h); put(d.find("key"), k);
			}

			Preset r;
			r.number = int(number); r.place = patchPlace(int(number)); r.name = lib[number].name; r.comment = lib[number].comment;
			for (size_t i = 0; i < have.size(); ++i) if (have[i]) r.set.push_back({int(i), n.value[i]});
			// In a few words, for the list
			const auto text = [&](const char* id) { const int q = d.find(id); return q >= 0 && have[size_t(q)] ? d.params[size_t(q)].text[size_t(n.value[size_t(q)])] : std::string(); };
			const auto say = [&](const std::string& s) { if (!s.empty()) r.what += (r.what.empty() ? "" : "  ") + s; };
			if (d.id == "cosm") { for (const char* id : {"pickup", "body", "synth", "amp"}) if (text(id) != "OFF") say(text(id)); if (n[d.find("body")] == 0 && n[d.find("synth")] == 0 && text("speaker") != "OFF") say(text("speaker")); }
			else if (d.id == "pitch")
			{
				say(text("type"));
				if (n[d.find("type")] == 1) { say(text("harmony")); say(text("key")); }
				else
				{
					const std::string a = n[d.find("type")] == 2 ? "max" : "shift";
					std::string all;
					bool same = true;
					for (int s = 1; s <= 6; ++s) { const auto t = text((a + std::to_string(s)).c_str()); all += (s > 1 ? " " : "") + t; same &= t == text((a + "1").c_str()); }
					say(same ? text((a + "1").c_str()) : all);
					if (same && a == "shift" && text("shift1") == "0")		// then it is a detune
					{
						std::string fine;
						for (int s = 1; s <= 6; ++s) fine += " " + text(("fine" + std::to_string(s)).c_str());
						say("FINE" + fine);
					}
				}
			}
			else if (d.id == "eq") { say("LO " + text("lo")); say("MID " + text("mid")); say("HI " + text("hi")); }
			else if (d.id == "noise") { say("THRESH " + text("thresh")); say("RELEASE " + text("release")); }
			else if (d.id == "delay") { say(text("type")); say(text("time")); say("LEVEL " + text("level")); }
			else if (d.id == "reverb") { say(text("type")); say("TIME " + text("time")); say("LEVEL " + text("level")); }
			else { say(text(d.id == "pickup" ? "model" : "type")); if (d.id == "pickup") say(text("position")); if (d.id == "amp") say(text("speaker") == "OFF" ? "" : text("speaker")); if (d.id == "pedal") say("LEVEL " + text("level")); }
			for (auto& ch : r.what) ch = char(std::toupper(uint8_t(ch)));
			out.push_back(std::move(r));
		}
		return out;
	}
}
