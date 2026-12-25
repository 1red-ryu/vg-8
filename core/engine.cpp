#include "engine.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

#include "firmware.h"

namespace vg8
{
	namespace
	{
		constexpr uint32_t kMagic = 0x53384756;	// "VG8S"
		// Where the two systems keep things
		struct Map
		{
			uint32_t index, edit, original, title, fields;	// RAM
			int patchSize, fieldSize;
			uint8_t knobFlag;	// in byte 1 of a field: place in dots instead of characters
		};
		constexpr Map kVg8 = {0x3d00, 0x3d02, 0x3da2, 0x347c, 0x3540, 160, 21, 0x08}, kEx = {0x184a, 0x1786, 0x16c6, 0x0ce2, 0x0e2d, 188, 19, 0x10};
		const Map& map(Model m) { return m == Model::ex ? kEx : kVg8; }
		constexpr uint32_t kRamUser = 0x5800, kCardPatches = 0x20, kRomPresets = 0x1ef1d;
		// VG-8EX: a user patch is in two parts. The presets are packed: 28 characters, the instrument and 160 bytes; a byte
		// with bit 7 set stands for several of the same. A table has the place of each in its group of 64
		constexpr uint32_t kExRamTail = 0x5100, kExPacked = 0x75c1c, kExTable = 0x7ccc8;
		constexpr uint8_t kFill[4] = {0x00, 0x0e, 0x40, 0x64};
	}

	Engine::Engine() { prepare(48000); }

	std::string Engine::loadFirmware(const std::vector<std::vector<uint8_t>>& files) { return loadImage(buildFirmware(files)); }
	std::string Engine::loadFirmware(const std::vector<std::vector<uint8_t>>& files, Model model) { return loadImage(buildFirmware(files, model)); }

	std::string Engine::loadImage(Firmware fw)
	{
		if (!fw.ok()) return fw.error.empty() ? "These are not the VG-8 system files." : fw.error;
		std::lock_guard k(m_bootLock);
		std::lock_guard g(m_lock);
		m_ready = false;
		if (fw.model != m_model) { m_sram.clear(); m_card.clear(); m_cardIn = false; }	// the memory of the other unit means nothing here
		m_model = fw.model;
		m_image = std::move(fw.image);
		return {};
	}

	void Engine::prepare(double hostRate)
	{
		std::lock_guard g(m_lock);
		m_rate = hostRate;
		m_r128 = hostRate / 128000.;
		m_r256 = hostRate / 256000.;
		const int halfIn = int(std::ceil(32 * std::max(1., hostRate / 48000.)));
		const int halfOut = int(std::ceil(24 * 256000. / hostRate));
		m_in.prepare(std::min(15800., hostRate * 0.45) / hostRate, halfIn);
		m_inOpen.prepare(0.47, halfIn);	// all there is: what is above 16 kHz folds over, as on the unit
		m_out.prepare(std::min(24000., hostRate * 0.46) / 256000., halfOut);
		for (auto& f : m_inFilter) f.prepare(128000);
		for (auto& f : m_outFilter) f.prepare(256000);
		m_split.prepare(hostRate);
		m_toneMatch.reset();
		m_latency = int(std::ceil(halfIn + (halfOut + 2) * m_r256 + hostRate / 32000. + 2));
		m_dry.assign(size_t(m_latency), 0.f);
		m_dryPos = 0;
		m_t128 = 0;
		m_n = 0;
	}

	Engine::Packed Engine::packed(int group, int number)
	{
		const auto entry = [&](int i) { return rom(kExTable + uint32_t(i) * 2); };
		uint32_t base = kExPacked;
		for (int g = 0; g < group; ++g) base += uint32_t(entry(g * 65 + 64)[0] | entry(g * 65 + 64)[1] << 8);
		return {entry(group * 65 + number), base};
	}

	// index as the OS counts
	std::vector<uint8_t> Engine::patchData(int i)
	{
		const auto* user = m_board->sram() + kRamUser + (i & 63) * 160;
		if (m_model == Model::vg8)
		{
			const uint8_t* p = i < 64 ? user : i < 128 ? m_board->card() + kCardPatches + (i - 64) * 160 : rom(kRomPresets + uint32_t(i - 128) * 160);
			return {p, p + 160};
		}
		std::vector<uint8_t> r;
		if (i < 64)
		{
			const uint8_t* tail = m_board->sram() + kExRamTail + i * 28;
			r.assign(user, user + 160);
			r.insert(r.end(), tail, tail + 28);
		}
		else if (i >= 128)
		{
			const auto q = packed((i - 128) / 64 + 1, i & 63);
			const uint8_t* p = rom(q.base + uint32_t(q.entry[0] | q.entry[1] << 8));
			while (r.size() < 189) { if (*p < 0x80) r.push_back(*p); else r.insert(r.end(), size_t(*p & 31) + 1, kFill[*p >> 5 & 3]); ++p; }
			r.resize(189);
			r.erase(r.begin() + 28);
		}
		return r;
	}

	bool Engine::putPatch(int i, const std::vector<uint8_t>& d)
	{
		if (d.size() != 160 || m_model != Model::vg8) return false;
		std::copy(d.begin(), d.end(), i < 64 ? m_board->sram() + kRamUser + i * 160 : i < 128 ? m_board->card() + kCardPatches + (i - 64) * 160 : rom(kRomPresets + uint32_t(i - 128) * 160));
		return true;
	}

	Engine::Places Engine::places() const { const auto& m = map(m_model); return {m.index, m.edit, m.title, m.fields, m.patchSize}; }

	void Engine::setUserPatch(int i, const std::vector<uint8_t>& d)
	{
		std::copy_n(d.begin(), 160, m_board->sram() + kRamUser + i * 160);
		if (m_model == Model::ex) std::copy_n(d.begin() + 160, 28, m_board->sram() + kExRamTail + i * 28);
	}

	void Engine::run(int ms)
	{
		const float s[6] = {};
		float o[2];
		for (int i = 0; i < ms * 32; ++i) m_board->process(s, o);
	}

	void Engine::boot()
	{
		std::lock_guard k(m_bootLock);
		{
			std::lock_guard g(m_lock);
			m_ready = false;
			if (m_image.empty()) return;
			if (!m_board)
			{
				m_board = std::make_unique<Board>();
				m_board->onMidiOut = [this](uint8_t b) { std::lock_guard l(m_midiLock); if (m_midiOut.size() < 65536) m_midiOut.push_back(b); };
			}
		}
		// m_ready is false: nobody else touches the board now
		auto& b = *m_board;
		b.loadFirmware(m_image);
		std::memset(b.sram(), 0, Board::kSramSize);
		if (m_sram.size() == Board::kSramSize) std::memcpy(b.sram(), m_sram.data(), m_sram.size());
		if (m_card.size() == Board::kCardSize) std::memcpy(b.card(), m_card.data(), m_card.size());
		b.setCard(m_cardIn, m_cardProtect);
		const uint32_t held = m_bootHold.exchange(0) | m_down;
		for (int i = 0; i < 32; ++i) b.setSwitch(i, held >> i & 1);
		b.setPort1(0);
		b.setAdc(0, uint8_t(m_gkVol * 255.f));
		b.setAdc(1, uint8_t(m_pedal * 255.f));
		b.setAdc(2, 0xa0);	// batteries good
		b.setAdc(3, 0xa0);
		b.reset();
		run(2200);
		for (int i = 0; i < 32; ++i) b.setSwitch(i, m_down >> i & 1);
		if (m_sram.size() == Board::kSramSize && !held) restoreEdit(m_sram);
		run(1800);	// the OS fades in
		{ std::lock_guard l(m_midiLock); m_midiOut.clear(); m_midiIn.clear(); m_midiPos = 0; }
		m_dial = 0;
		m_pulse = 0;
		m_portPulse = 0;
		m_hold.fill(0);
		m_portHold.fill(0);
		if (onBoot) onBoot();
		updatePanel();
		m_ready = true;
	}

	void Engine::restoreEdit(const std::vector<uint8_t>& sram)
	{
		// The unit always powers up at USER A11 and forgets edits that were not written. A project must come back as it was
		// saved, so: put the edited data where the patch is stored, let the OS select that patch, put the stored data back.
		auto& b = *m_board;
		const auto& at = map(m_model);
		const auto size = size_t(at.patchSize);
		const auto index = [&] { return b.sram()[at.index] | b.sram()[at.index + 1] << 8; };
		const int target = sram[at.index] | sram[at.index + 1] << 8;
		if (target < 0 || target >= patchCount() + 64 || (target >= 64 && target < 128 && !m_cardIn)) return;
		const std::vector<uint8_t> wanted(&sram[at.edit], &sram[at.edit] + size);
		// The dial runs from USER A11 over CARD, if there is one, to PRESET B84, and the OS follows half a second later
		const auto place = [&](int i) { return i >= 128 && !m_cardIn ? i - 64 : i; };
		const auto go = [&](int to)
		{
			for (int tries = 0; index() != to && tries < 5; ++tries)
			{
				b.turnDial(place(to) - place(index()));
				for (int ms = 0; index() != to && ms < 1500; ms += 10) run(10);
			}
			run(150);
		};
		if (m_model == Model::ex)
		{
			// Its presets are packed and it rewrites some bytes while it loads, so here the edit goes into the edit buffer,
			// and COMPARE, there and back, makes the OS take it from there
			if (index() != target) { go(target); run(300); }
			uint8_t *edit = b.sram() + at.edit, *original = b.sram() + at.original;
			if (std::equal(wanted.begin(), wanted.end(), edit)) return;
			const std::vector<uint8_t> stored(original, original + size);
			std::copy(wanted.begin(), wanted.end(), edit);
			for (int i = 0; i < 2; ++i) { b.setSwitch(kCompare, true); run(60); b.setSwitch(kCompare, false); run(350); }
			std::copy(stored.begin(), stored.end(), original);
			return;
		}
		const auto stored = patchData(target);
		if (stored == wanted && index() == target) return;
		if (index() == target) go(target ? 0 : 1);
		if (!putPatch(target, wanted)) { go(target); return; }
		go(target);
		run(200);
		putPatch(target, stored);
		std::copy(stored.begin(), stored.end(), b.sram() + at.original);
	}

	void Engine::midiIn(const uint8_t* d, size_t n)
	{
		std::lock_guard l(m_midiLock);
		if (m_midiIn.size() < 1 << 20) m_midiIn.insert(m_midiIn.end(), d, d + n);
	}

	std::vector<uint8_t> Engine::takeMidiOut()
	{
		std::lock_guard l(m_midiLock);
		return std::exchange(m_midiOut, {});
	}

	void Engine::controls()	// every millisecond of the unit's time
	{
		constexpr int kHoldMs = 60;	// the OS scans and debounces; a click must last that long
		auto& b = *m_board;
		const uint32_t down = m_down, pulse = m_pulse.exchange(0);
		for (int i = 0; i < 32; ++i)
		{
			auto& h = m_hold[size_t(i)];
			if (pulse >> i & 1) h = kHoldMs; else if (h) --h;
			b.setSwitch(i, (down >> i & 1) || h);
		}
		const uint32_t port = m_port, pp = m_portPulse.exchange(0);
		uint8_t p1 = 0;
		for (int i = 0; i < 8; ++i)
		{
			auto& h = m_portHold[size_t(i)];
			if (pp >> i & 1) h = kHoldMs; else if (h) --h;
			if ((port >> i & 1) || h) p1 = uint8_t(p1 | 1 << i);
		}
		b.setPort1(p1);
		if (const int d = m_dial.exchange(0)) b.turnDial(d);
		b.setAdc(0, uint8_t(std::clamp(m_gkVol * 255.f + 0.5f, 0.f, 255.f)));
		b.setAdc(1, uint8_t(std::clamp(m_pedal * 255.f + 0.5f, 0.f, 255.f)));
		if (std::unique_lock l(m_midiLock, std::try_to_lock); l.owns_lock() && m_midiPos < m_midiIn.size())
		{
			for (int k = 0; k < 3 && m_midiPos < m_midiIn.size(); ++k) b.midiIn(m_midiIn[m_midiPos++]);	// 31250 baud
			if (m_midiPos >= m_midiIn.size()) { m_midiIn.clear(); m_midiPos = 0; }
		}
		if (onControls) onControls();
		if (++m_panelCtl >= 16) { m_panelCtl = 0; updatePanel(); }
	}

	void Engine::updatePanel()
	{
		std::unique_lock l(m_panelLock, std::try_to_lock);
		if (!l.owns_lock()) return;
		m_board->lcd().render(m_panel.lcd.data());
		for (int i = 0; i < 4; ++i) m_panel.led[size_t(i)] = m_board->led(i);
		const uint8_t* s = m_board->sram();
		const auto word = [&](uint32_t a) { return s[a] | s[a + 1] << 8; };
		const auto& at = map(m_model);
		m_patch = word(at.index);
		auto& p = m_panel;
		for (size_t i = 0; i + 1 < p.title.size(); ++i) p.title[i] = char(s[at.title + i]);
		// Both turn a pickup setting of some factory patches (16 and up) into another form while they load them
		const bool converted = s[at.original + 102] >= 16;
		p.ex = m_model == Model::ex;
		p.edited = false;
		for (uint32_t i = 0; i < uint32_t(at.patchSize); ++i) p.edited |= s[at.edit + i] != s[at.original + i] && !(converted && (i == 101 || i == 102));
		// The field table. [1] = place in dots instead of characters, [8] segment address of the value, [12] x, y, width,
		// [15] neighbours up, down, left, right (FFh none, FEh in another table, 82h the OS looks for one)
		const int count = word(at.fields + 6), index = word(at.fields + 10);
		p.fields = 0;
		p.outside = false;
		if (count > 0 && count <= Panel::kMaxFields && index < count && word(at.fields + 2) >= 0x8000)
		{
			const auto byte = [&](uint32_t t, int i, uint32_t k) { return *m_board->machine().bus().ptr(t + uint32_t(i * at.fieldSize) + k); };
			const auto gap = [&](uint32_t t, int i) { return byte(t, i, 0) == 0xff || !byte(t, i, 14); };
			uint32_t table = uint32_t(word(at.fields + 2)) * 16 + uint32_t(word(at.fields)) - uint32_t(index * at.fieldSize);
			// Some lists are in two halves with an empty entry between them that the numbers leave out. Behind it the
			// place of the entry is one ahead of its number. (An empty first one on the VG-8 stands for TYPE, see below.)
			int skip = -1;
			for (int i = 0; i < index && skip < 0; ++i) if (gap(table, i) && (i || m_model == Model::ex)) { table -= uint32_t(at.fieldSize); skip = i + 1; }
			for (int i = index + 1; i < count && skip < 0; ++i) if (gap(table, i)) skip = i;
			// SPEAKER&MIC: the number stays behind when the cursor goes from the speaker to the last field
			const bool behind = skip < 0 && table == m_lastTable + uint32_t(at.fieldSize) && index + 1 < count && count == m_lastCount;
			if (behind) table = m_lastTable;
			m_lastTable = table;
			m_lastCount = count;
			p.fields = count;
			p.index = index + behind;
			p.table = table;
			for (int i = 0; i < count; ++i)
			{
				uint8_t q[19];
				for (uint32_t k = 0; k < 19; ++k) q[k] = byte(table, skip >= 0 && i >= skip ? i + 1 : i, k);
				auto& f = p.field[size_t(i)];
				f.knob = q[1] != 0xff && (q[1] & at.knobFlag);
				f.x = int16_t(f.knob ? q[12] : q[12] * 6);
				f.y = int16_t(f.knob ? q[13] : q[13] * 8);
				f.w = int16_t(f.knob && q[14] ? 19 : q[14] * 6);
				std::copy_n(q + 15, 4, f.next.begin());
				const int value = (q[8] | q[9] << 8) + 16 * (q[10] | q[11] << 8) - int(at.edit);
				f.inPatch = value >= 0 && value < at.patchSize;
				f.byte = uint8_t(f.inPatch ? value : 0);	// place in the patch
				f.now = f.inPatch ? s[int(at.edit) + value] : 0;
				f.stored = f.inPatch ? s[int(at.original) + value] : 0;
				if (!f.w) p.outside = true;
				for (const uint8_t n : f.next) p.outside |= n == 0xfe;
			}
			// Half changed: the OS is about to show another list
			for (int i = 0; i < count; ++i) if (p.field[size_t(i)].x >= 160 || p.field[size_t(i)].y >= 64) p.fields = 0;
			// TYPE of MOD and DELAY on the VG-8 is a table of its own, but the count is that of the knobs
			const auto& c = p.field[size_t(p.index)];
			if (index == 0 && c.w && std::count(c.next.begin(), c.next.end(), 0xfe)) p.fields = 1;
		}
		else p.table = 0;
	}

	std::vector<Engine::PatchName> Engine::patchNames()
	{
		static constexpr const char* synth[] = {"FILTER BASS", "DUAL", "COMPLEX", "CRYSTAL", "PIPE", "", "DRAWBAR", "PWM", "ARTICULATED", "BOWED", "CAVITY", "SOLO", "SYNTHETIC", "RESONATOR"};
		std::vector<PatchName> r;
		std::lock_guard l(m_lock);
		if (!m_board || !m_ready) return r;
		for (int i = 0; i < patchCount(); ++i)
		{
			const auto p = patchData(i < 64 ? i : i + 64);
			const auto text = [&](int at, int n) { std::string t; for (int k = 0; k < n; ++k) t += p[size_t(at + k)] >= 32 && p[size_t(at + k)] < 127 ? char(p[size_t(at + k)]) : ' '; while (!t.empty() && t.back() == ' ') t.pop_back(); return t; };
			const int type = p[95];
			r.push_back({text(0, 8), text(8, 20), type >= 40 && type < 54 ? synth[type - 40] : type == 39 ? "HOLLOW BODY" : type == 38 ? "VIO GUITAR" : type >= 30 && type < 38 ? "PEDAL" : type == 15 ? "DUAL AMP" : type == 11 ? "POLY AMP" : "AMP"});
		}
		return r;
	}

	Engine::Panel Engine::panel()
	{
		std::lock_guard l(m_panelLock);
		return m_panel;
	}

	void Engine::tick(const float* s, float* out)
	{
		if (++m_ctl >= 32) { m_ctl = 0; controls(); }
		if (const int mode = m_mode; mode == kDirect || mode == kDirectHex)
		{
			// The unit watches the strings (gate, detectors, pitch), so they get the same signal
			const float mid = (s[0] + s[1]) * 0.5f, both[6] = {mid, mid, mid, mid, mid, mid};
			m_board->directIn = {};
			std::copy_n(s, mode == kDirect ? 2 : 6, m_board->directIn.begin());
			m_board->process(mode == kDirect ? both : s, out);
		}
		else m_board->process(s, out);
		if (!(m_board->port(2) & 4)) out[0] = out[1] = 0;	// P22 drives the mute transistors
	}

	void Engine::process(const float* const* in, float* outL, float* outR, int n)
	{
		std::unique_lock g(m_lock);
		const auto mode = InputMode(m_mode.load());
		const auto select = GkSelect(m_select.load());
		const float gain = m_gain, dryTo = select == kSynth ? 0.f : 1.f, wetTo = select == kGuitarOnly ? 0.f : 1.f, volTo = m_volume;
		const float k = 1.f - std::exp(-1.f / (0.01f * float(m_rate)));
		const bool on = m_ready, dirt = m_dirt;
		if (m_board) { m_board->patentPitch = m_patent.load(); m_board->dirt = dirt; }
		float peak[6] = {};
		for (int i = 0; i < n; ++i)
		{
			float s[8] = {}, dry;
			if (mode == kHex || mode == kDirectHex || mode == kNotes)
			{
				dry = 0;
				for (int c = 0; c < 6; ++c) { s[c] = in[c][i]; dry += s[c]; }
			}
			else if (mode == kDirect) { s[0] = in[0][i]; s[1] = in[1][i]; dry = 0; }
			else
			{
				dry = in[0][i];
				if (mode == kGuitar) Splitter::whole(dry, s); else m_split.solo(dry, s);
			}
			for (int c = 0; c < 6; ++c) { s[c] *= gain; peak[c] = std::max(peak[c], std::fabs(s[c])); }
			m_in.push(s);
			m_inOpen.push(s);
			for (; double(m_t128) * m_r128 <= m_in.limit(); ++m_t128)
			{
				float x[8];
				(dirt ? m_inOpen : m_in).read(double(m_t128) * m_r128, x);
				for (int c = 0; c < 6; ++c) x[c] = m_inFilter[size_t(c)].process(x[c]);
				if (dirt) for (int c = 0; c < 6; ++c) x[c] = std::clamp(x[c], -Dirt::kRail, Dirt::kRail);
				if (m_t128 & 3) continue;
				if (const float to = m_match && (mode == kGuitar || mode == kSolo || mode == kNotes) ? 1.f : 0.f; to > 0 || m_matchNow > 1e-4f)
				{
					m_matchNow += (to - m_matchNow) * 0.003f;
					for (int c = 0; c < 6; ++c) if (mode == kSolo || mode == kNotes || c == 3) x[c] += (m_toneMatch.process(c, x[c]) - x[c]) * m_matchNow;
				}
				float o[2] = {};
				if (testThrough) o[0] = o[1] = x[0]; else if (on) tick(x, o);
				for (int j = 0; j < 8; ++j)	// the converter holds each sample
				{
					const float v[2] = {float(m_outFilter[0].process(o[0])), float(m_outFilter[1].process(o[1]))};
					m_out.push(v);
				}
			}
			float o[2] = {};
			const double pos = double(m_n - m_latency) / m_r256;
			if (pos >= m_out.half()) m_out.read(pos, o);
			++m_n;
			std::swap(dry, m_dry[m_dryPos]);
			if (++m_dryPos >= m_dry.size()) m_dryPos = 0;
			m_volNow += (volTo - m_volNow) * k;
			m_dryNow += (dryTo - m_dryNow) * k;
			m_wetNow += (wetTo - m_wetNow) * k;
			outL[i] = (o[0] * m_wetNow + dry * m_dryNow) * m_volNow;
			outR[i] = (o[1] * m_wetNow + dry * m_dryNow) * m_volNow;
		}
		for (int c = 0; c < 6; ++c) m_level[size_t(c)] = std::max(peak[c], m_level[size_t(c)] * std::exp(-float(n) / (0.15f * float(m_rate))));
	}

	void Engine::idle(int ms)
	{
		const float s[6] = {};
		float o[2];
		for (; ms > 0; --ms)	// a millisecond at a time, so that audio never waits long
		{
			std::unique_lock g(m_lock, std::try_to_lock);
			if (!g.owns_lock() || !m_ready) return;
			for (int i = 0; i < 32; ++i) tick(s, o);
		}
	}

	void Engine::selectPatch(int n)
	{
		// The way another device does it: bank select and program change on channel 1
		const int p = n < 64 ? n : (n - 64) % 128, bank = n < 64 ? 0 : 1 + (n - 64) / 128;
		const uint8_t m[] = {0xb0, 0, uint8_t(bank), 0xb0, 0x20, 0, 0xc0, uint8_t(p)};
		midiIn(m, sizeof m);
	}

	Model Engine::stateModel(const std::vector<uint8_t>& s) { return s.size() > 8 && (s[8] & 4) ? Model::ex : Model::vg8; }

	void Engine::clearState()
	{
		std::lock_guard k(m_bootLock);
		std::lock_guard g(m_lock);
		m_ready = false;
		m_sram.clear();
		m_card.clear();
		m_cardIn = false;
	}

	std::vector<uint8_t> Engine::state()
	{
		std::lock_guard k(m_bootLock);
		std::vector<uint8_t> sram = m_sram, card = m_card;
		{
			std::lock_guard g(m_lock);
			if (m_ready)
			{
				sram.assign(m_board->sram(), m_board->sram() + Board::kSramSize);
				card.assign(m_board->card(), m_board->card() + Board::kCardSize);
			}
		}
		std::vector<uint8_t> s;
		const auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) s.push_back(uint8_t(v >> (8 * i))); };
		u32(kMagic);
		u32(1);
		u32((m_cardIn ? 1u : 0u) | (m_cardProtect ? 2u : 0u) | (m_model == Model::ex ? 4u : 0u));
		u32(uint32_t(sram.size()));
		s.insert(s.end(), sram.begin(), sram.end());
		u32(m_cardIn ? uint32_t(card.size()) : 0u);
		if (m_cardIn) s.insert(s.end(), card.begin(), card.end());
		return s;
	}

	bool Engine::setState(const std::vector<uint8_t>& s)
	{
		size_t p = 0;
		const auto u32 = [&]() -> uint32_t { if (p + 4 > s.size()) return 0; p += 4; return uint32_t(s[p - 4] | s[p - 3] << 8 | s[p - 2] << 16) | uint32_t(s[p - 1]) << 24; };
		const auto block = [&](size_t want) { const size_t n = u32(); std::vector<uint8_t> v; if (n == want && p + n <= s.size()) { v.assign(s.begin() + long(p), s.begin() + long(p + n)); p += n; } return v; };
		if (stateModel(s) != m_model && !m_image.empty()) return false;
		if (u32() != kMagic || u32() != 1) return false;
		const auto flags = u32();
		auto sram = block(Board::kSramSize), card = block(Board::kCardSize);
		std::lock_guard k(m_bootLock);
		std::lock_guard g(m_lock);
		m_ready = false;
		m_sram = std::move(sram);
		m_card = std::move(card);
		m_cardIn = (flags & 1) && !m_card.empty();
		m_cardProtect = (flags & 2) != 0;
		return true;
	}

	void Engine::insertCard(const std::vector<uint8_t>* image)
	{
		std::lock_guard k(m_bootLock);
		std::lock_guard g(m_lock);
		m_card.assign(Board::kCardSize, 0xff);
		if (image) std::copy_n(image->begin(), std::min(image->size(), m_card.size()), m_card.begin());
		m_cardIn = true;
		m_cardProtect = false;
		if (m_ready) { std::memcpy(m_board->card(), m_card.data(), m_card.size()); m_board->setCard(true, false); }
	}

	void Engine::ejectCard()
	{
		std::lock_guard k(m_bootLock);
		std::lock_guard g(m_lock);
		m_cardIn = false;
		if (m_ready) m_board->setCard(false, false);
	}

	void Engine::protectCard(bool on)
	{
		std::lock_guard k(m_bootLock);
		std::lock_guard g(m_lock);
		m_cardProtect = on;
		if (m_ready) m_board->setCard(m_cardIn, on);
	}

	std::vector<uint8_t> Engine::cardImage()
	{
		std::lock_guard k(m_bootLock);
		std::lock_guard g(m_lock);
		if (m_ready) m_card.assign(m_board->card(), m_board->card() + Board::kCardSize);
		return m_card;
	}
}
