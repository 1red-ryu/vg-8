#include "board.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "firmware.h"

namespace vg8
{
	struct Board::Region final : emu::DeviceLE
	{
		using R = std::function<uint8_t(uint32_t)>;
		using W = std::function<void(uint32_t, uint8_t)>;
		Region(R r, W w) : rd(std::move(r)), wr(std::move(w)) {}
		uint8_t read8(uint32_t a) override { return rd(a & 0xffff); }
		void write8(uint32_t a, uint8_t v) override { wr(a & 0xffff, v); }
		R rd;
		W wr;
	};

	namespace
	{
		uint8_t rev(uint8_t v)
		{
			v = uint8_t((v >> 4) | (v << 4));
			v = uint8_t(((v & 0xcc) >> 2) | ((v & 0x33) << 2));
			return uint8_t(((v & 0xaa) >> 1) | ((v & 0x55) << 1));
		}

		// The boot sector is not part of the update files, so this stands in for the two services the OS takes from
		// it: the jump to 8040:0000 and INT 21h functions 25h / 35h (set / get interrupt vector).
		constexpr uint8_t kInt21[] = {
			0x80, 0xfc, 0x25, 0x75, 0x1a, 0x50, 0x53, 0x06, 0x30, 0xe4, 0xd1, 0xe0, 0xd1, 0xe0, 0x89, 0xc3, 0x31, 0xc0,
			0x8e, 0xc0, 0x26, 0x89, 0x17, 0x26, 0x8c, 0x5f, 0x02, 0x07, 0x5b, 0x58, 0xcf,
			0x80, 0xfc, 0x35, 0x75, 0x12, 0x50, 0x30, 0xe4, 0xd1, 0xe0, 0xd1, 0xe0, 0x89, 0xc3, 0x31, 0xc0, 0x8e, 0xc0,
			0x26, 0xc4, 0x1f, 0x58, 0xcf, 0xcf};
		constexpr uint8_t kBoot[] = {
			0xfa, 0x31, 0xc0, 0x8e, 0xd8, 0x8e, 0xc0, 0x31, 0xff, 0xb9, 0x00, 0x01,				// cli; ds=es=0; di=0; cx=256
			0xc7, 0x05, 0x40, 0xfe, 0xc7, 0x45, 0x02, 0x00, 0xf0, 0x83, 0xc7, 0x04, 0xe2, 0xf3,	// all vectors -> F000:FE40 (iret)
			0xc7, 0x06, 0x84, 0x00, 0x80, 0xfe,													// INT 21h -> F000:FE80
			0xea, 0x00, 0x00, 0x40, 0x80};														// jmp 8040:0000
	}

	Board::Board() : m_machine(std::make_unique<v55::Machine>(v55::Variant::V55))
	{
		for (auto& c : m_csp) c = std::make_unique<Csp>();
		auto& bus = m_machine->bus();
		const auto dev = [&](uint32_t base, Region::R r, Region::W w)
		{
			m_regions.push_back(std::make_unique<Region>(std::move(r), std::move(w)));
			bus.map_device(base, 0x10000, m_regions.back().get());
		};
		bus.map_ram(0, kSramSize);
		std::memset(bus.ptr(0), 0, kSramSize);

		// XCS1: gate array IC22
		dev(0x10000, [this](uint32_t a) -> uint8_t
		{
			a &= 0x3f;
			uint8_t v = 0;
			if (a >= 0x28 && a < 0x2e) v = m_gaPitch[a - 0x28];
			if (a == 0x2d && m_packetPending) { m_packetPending = false; presentPacket(); }	// last byte of a packet
			if (traceBus) log("GA  rd %02x = %02x", a, v);
			return v;
		}, [this](uint32_t a, uint8_t v)
		{
			if (traceBus) log("GA  wr %02x = %02x", a & 0x3f, v);
			m_gaRegs[a & 0x1f] = v;
		});
		// XCS2 / XCS3: CSP1 IC24, CSP2 IC25
		for (int i = 0; i < 2; ++i)
			dev(i ? 0x30000 : 0x20000, [this, i](uint32_t a) { return m_csp[size_t(i)]->hostRead(a & 0x3fff); },
				[this, i](uint32_t a, uint8_t v)
				{
					if (traceBus && (a & 0x3fff) >= 0x800 && (a & 0x3fff) < 0x1000) log("CSP%d cfg %03x = %02x", i + 1, a & 0x3fff, v);
					if (traceCsp && i == 1 && ((a & 0x3fff) >> 1) >= 0x35b && ((a & 0x3fff) >> 1) <= 0x36e)
						log("CSP2 CRAM %03x.%d = %02x%s", (a & 0x7ff) >> 1, a & 1, v, m_machine->periph().dma_active() ? " (dma)" : "");
					m_csp[size_t(i)]->hostWrite(a & 0x3fff, v);
					if (i == 0 && ((a & 0x3fff) < 0x800 || ((a & 0x3fff) >= 0x1000 && (a & 0x3fff) < 0x2000))) m_directDirty = true;
				});
		dev(0x40000, [](uint32_t) -> uint8_t { return 0xff; }, [](uint32_t, uint8_t) {});
		dev(0x50000, [this](uint32_t a) { return m_lcd.read(a & 1); }, [this](uint32_t a, uint8_t v)
		{
			if (traceText && !(a & 1) && m_lcd.cmd() == 0x42 && m_lcd.cursor() >= 0x1800 && m_lcd.cursor() < 0x1b00 && v != 0x20)
			{
				auto& c = m_machine->cpu();
				const uint32_t ss = uint32_t(c.sreg(v55::kSS)) << 4;
				uint16_t bp = c.wreg(v55::kBP);
				std::string st;
				for (int k = 0; k < 6; ++k)
				{
					const auto w = [&](uint32_t o) { return m_machine->bus().read16(ss + uint16_t(bp + o)); };
					char t[32];
					std::snprintf(t, sizeof(t), " <- %04x:%04x", w(4), w(2));
					st += t;
					bp = w(0);
				}
				log("TEXT %04x = %02x%s", m_lcd.cursor(), v, st.c_str());
			}
			m_lcd.write(a & 1, v);
		});
		// Y6: attenuator latches IC12 / IC13
		dev(0x60000, [](uint32_t) -> uint8_t { return 0xff; }, [this](uint32_t a, uint8_t v)
		{
			if (traceBus) log("ATT wr %04x = %02x", a, v);
			if (a & 1) m_att = uint16_t((m_att & 0xff) | ((v & 0x0f) << 8));
			else m_att = uint16_t((m_att & 0xf00) | v);
		});
		// Y7: memory card slot (M-512E, 64 KB). P81 low reads the slot's switches: bit 1 = card in, bit 0 = not protected.
		m_card.assign(kCardSize, 0xff);
		dev(0x70000, [this](uint32_t a) -> uint8_t
		{
			if (!(m_portOut[8] & 2)) return uint8_t((m_cardIn ? 2 : 0) | (m_cardIn && !m_cardProtect ? 1 : 0));
			return m_cardIn ? m_card[a] : uint8_t(0xff);
		}, [this](uint32_t a, uint8_t v) { if (m_cardIn && !m_cardProtect) m_card[a] = v; });
		bus.map_rom(0x80000, 0x80000);

		m_machine->cpu().on_invalid = [this](uint32_t pc, uint8_t a, uint8_t b)
		{
			++invalidOpcodes;
			log("unimplemented opcode %02x %02x at %05x", a, b, pc);
		};
		auto& p = m_machine->periph();
		p.set_port_read_hook([this](unsigned n) { return portRead(n); });
		p.set_port_write_hook([this](unsigned n, uint8_t v) { portWrite(n, v); });
		p.set_serial_tx_hook(0, [this](uint8_t b) { if (onMidiOut) onMidiOut(b); });
	}

	Board::~Board() = default;

	void Board::loadFirmware(const std::vector<uint8_t>& image)
	{
		auto& bus = m_machine->bus();
		std::vector<uint8_t> flash(0x80000, 0xff);
		std::memcpy(flash.data(), image.data(), std::min(image.size(), flash.size()));
		std::memcpy(&flash[0x7fe00], kBoot, sizeof(kBoot));
		flash[0x7fe40] = 0xcf;
		std::memcpy(&flash[0x7fe80], kInt21, sizeof(kInt21));
		const uint8_t vec[] = {0xea, 0x00, 0xfe, 0x00, 0xf0};
		std::memcpy(&flash[0x7fff0], vec, sizeof(vec));
		bus.load(0x80000, flash.data(), flash.size());
		m_machine->cpu().invalidate_all();
	}

	void Board::reset()
	{
		m_lcd.reset();
		m_led.fill(0);
		m_scan = 0;
		m_dial = 0;
		m_dialLatched = false;
		m_packets.clear();
		m_packetPending = false;
		for (int i = 0; i < 6; ++i) { m_pitch[size_t(i)] = PitchDsp(i); m_patent[size_t(i)] = PitchPatent(i); }
		m_dirt.reset();
		m_att = 0;
		m_portOut.fill(0);
		m_gaRegs.fill(0);
		m_cpuBalance = 0;
		for (auto& c : m_csp) c->clear();
		m_machine->reset();
	}

	void Board::runCpu(uint64_t states) { m_machine->run(states); }

	void Board::tick(int sampleRate)
	{
		// Encoder clicks set the flip-flop, at most one per millisecond
		if (m_dialGap > 0) --m_dialGap;
		else if (m_dial != 0 && !m_dialLatched && (m_portOut[5] & 4))
		{
			m_dialLatched = true;
			m_dialUp = m_dial > 0;
			m_dial += m_dialUp ? -1 : 1;
			m_dialGap = sampleRate / 1000;
		}
		m_cpuBalance += kCpuHz;
		if (m_cpuBalance > 0)
			m_cpuBalance -= int64_t(m_machine->run(uint64_t(m_cpuBalance / sampleRate) + 1)) * sampleRate;

		if (direct && m_directDirty) { m_directDirty = false; keepDirect(); }
		// Load mode empties a DSP. Inferred: the OS lets the second one run in it for 14 ms after every program change, about one
		// turn of its internal memory. Without that, what the last program left there can drive the recursive filters of the
		// next one into full scale, and a hollow body then stays silent
		for (auto& c : m_csp) { c->checkTaint(); if (c->isLoadMode()) c->flush(); c->sync(); c->runProgram(); }
		// CSA lines: CSP1 -> CSP2
		std::memcpy(m_csp[1]->getSIOInput(), m_csp[0]->getSIOOutput(), 32 * sizeof(int32_t));
	}

	void Board::process(const float* strings, float* out)
	{
		// Every string is converted twice, once directly and once through an inverting x 100k/3.3k stage. The CSP1 program
		// crosses over between the two (it weights the second one by 1.125 * -0.029327 = -3.3k/100k).
		static constexpr int kLow[6] = {18, 17, 19, 2, 1, 3}, kHigh[6] = {22, 25, 23, 30, 29, 27};
		static constexpr float kHighGain = -100.f / 3.3f;
		const auto adc = [](float v)
		{
			// LC7886: 16 bits
			v = v * 32768.f;
			const int i = v >= 32767.f ? 32767 : v <= -32768.f ? -32768 : int(std::lrint(v));
			return int32_t(i) * 256;
		};
		auto* in = m_csp[0]->getSIOInput();
		const bool rough = dirt, patent = patentPitch;
		if (patent != m_patentNow) { m_patentNow = patent; for (int i = 0; i < 6; ++i) { m_pitch[size_t(i)] = PitchDsp(i); m_patent[size_t(i)] = PitchPatent(i); } }
		for (int s = 0; s < 6; ++s)
		{
			float v = strings[s] * inputGain(s), high = v * kHighGain;
			if (rough)
			{
				high = Dirt::bend((v + m_dirt.noise(Dirt::kResistors) * inputGain(s)) * kHighGain) + m_dirt.noise(Dirt::kConverter);
				v = Dirt::bend(v) + m_dirt.noise(Dirt::kConverter);
			}
			in[kLow[s]] = adc(v);
			in[kHigh[s]] = adc(high);
			PitchDsp::Packet p;
			const float x = std::clamp(v, -1.f, 1.f);
			if (patent ? m_patent[size_t(s)].process(x, p) : m_pitch[size_t(s)].process(x, p)) pitchPacket(s, p.level, p.period);
		}
		// The gate array repeats the direct copies of strings 2 and 3: the guitar model programs fetch them from slots
		// 17 and 19, the HRM programs from slots 9 and 7, for the same place in the same crossover.
		in[9] = in[17];
		in[7] = in[19];
		if (direct) for (int s = 0; s < 6; ++s) in[10 + s] = int32_t(std::clamp(directIn[size_t(s)], -1.f, 0.9999999f) * 8388608.f);
		tick(kSampleRate);
		const auto* o = m_csp[1]->getSIOOutput();
		out[0] = float(o[1]) / 8388608.f;
		out[1] = float(o[17]) / 8388608.f;
		if (rough) for (int i = 0; i < 2; ++i) out[i] += m_dirt.noise(Dirt::kOutput);
	}

	void Board::keepDirect()
	{
		m_directNow = false;
		auto& b = m_csp[0]->base();
		static_assert(!CSPVariantVG8::kBigEndian);
		// The CPU may be between two bytes of a write of its own: the latch is put back afterwards
		std::array<uint8_t, 2> latch;
		std::copy_n(b.host_write_latch, 2, latch.begin());
		bool wrote = false;
		const auto host = [&](int at, uint8_t v) { m_csp[0]->hostWrite(size_t(at), v); wrote = true; };
		const auto mem = [&](int pc) { return b.instr2[pc] | (b.instr1[pc] & 1) << 8; };
		// Every string ends in SOUT21..26 = A, 48h steps apart except behind the second one
		int at[6], found = 0;
		for (int pc = 0x40; pc < 0x3f0 && found < 6; ++pc) if ((b.instr1[pc] & 14) == 6 && mem(pc) == 0x1b0 + 21 + found) at[found++] = pc;
		if (found < 6) return;
		for (int s = 0; s < 6; ++s)
		{
			const int a = at[s];
			if (mem(a - 0x12) != 0x1f1 || mem(a - 0x10) != 0x1f0 || mem(a - 0x0f) != 0x1f2) return;
			const auto coef = [&](int pc, int32_t v) { if (b.coefs[pc] != v) { host(pc * 2, uint8_t(v)); host(pc * 2 + 1, uint8_t(v >> 8)); } };
			const int slot = 0x190 + 10 + s, first = a - 0x13;
			if (mem(first) != slot)
			{
				const uint8_t w[3] = {uint8_t(slot), uint8_t((b.instr1[first] & 0xf0) | 4 | 1), b.instr0[first]};
				for (int i = 0; i < 3; ++i) host(0x1000 + first * 4 + i, w[i]);
			}
			coef(first, 0x7fff);
			for (const int k : {0x12, 0x10, 0x0f, 0x0d, 0x0c, 0x0a, 0x09, 0x35, 0x34, 0x32, 0x31, 0x2f, 0x2e, 0x2c, 0x2b}) coef(a - k, 0);
			coef(a - 0x0e, 0x7fff);
			coef(a - 0x33, 0x4000);	// these two have a shift of one
			coef(a - 0x2d, 0x4000);
		}
		if (wrote) for (int i = 0; i < 2; ++i) m_csp[0]->hostWrite(size_t(0x1000 + i), latch[size_t(i)]);
		m_directNow = true;
	}

	void Board::setSwitch(int index, bool down)
	{
		auto& r = m_switch[size_t((index >> 3) & 3)];
		const auto bit = uint8_t(1u << (index & 7));
		r = down ? uint8_t(r | bit) : uint8_t(r & ~bit);
	}

	uint8_t Board::portRead(unsigned p)
	{
		switch (p)
		{
		case 1: return m_p1;
		case 5:
			// 74HC74 on the encoder: P51 = step pending, P50 = direction, P52 (output) low clears it
			return uint8_t((m_portOut[5] & 0x04) | (m_dialLatched ? 2 : 0) | (m_dialUp ? 1 : 0));
		case 7:
		{
			uint8_t v = 0;
			for (int r = 0; r < 4; ++r)
				if (m_scan & (1 << r)) v |= m_switch[size_t(r)];
			return rev(v);
		}
		case 8: return uint8_t(m_portOut[8] | 0x01);
		default: return p < 9 ? m_portOut[p] : uint8_t(0xff);
		}
	}

	void Board::portWrite(unsigned p, uint8_t v)
	{
		if (p >= 9) return;
		if (traceBus && p != 0 && p != 4 && p != 5 && m_portOut[p] != v) log("P%u = %02x", p, v);
		m_portOut[p] = v;
		if (p == 4)
		{
			// P43..P40 = SCAN0..SCAN3
			m_scan = 0;
			for (int r = 0; r < 4; ++r)
				if (v & (8 >> r)) m_scan |= uint8_t(1 << r);
		}
		if (p == 5 && !(v & 4)) m_dialLatched = false;
		if (p == 0 && v != 0xff)
			for (int r = 0; r < 4; ++r)
				if (m_scan & (1 << r)) m_led[size_t(r)] = rev(uint8_t(~v));
	}

	void Board::pitchPacket(int string, uint16_t level, uint16_t period)
	{
		if (m_packets.size() < 24)
			m_packets.push_back({uint8_t(string), 0, uint8_t(level), uint8_t(level >> 8), uint8_t(period), uint8_t(period >> 8)});
		if (!m_packetPending) presentPacket();
	}

	void Board::presentPacket()
	{
		if (m_packets.empty()) return;
		m_gaPitch = m_packets.front();
		m_packets.pop_front();
		m_packetPending = true;
		m_machine->periph().request_intp(0);
	}

	void Board::log(const char* fmt, ...)
	{
		if (!trace) return;
		char b[256];
		va_list ap;
		va_start(ap, fmt);
		std::vsnprintf(b, sizeof(b), fmt, ap);
		va_end(ap);
		trace(b);
	}
}
