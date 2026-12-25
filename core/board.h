// The VG-8 main board: V55PI CPU, 32 KB battery-backed SRAM, 512 KB flash, gate array,
// two CSP effect DSPs, SED1335 LCD, panel matrix. Address decoding and port wiring
// follow the service notes (74VHC138 on A16..A18).
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "analog.h"
#include "cpu/v55/machine.hpp"
#include "custom_chips/csp/csp.h"
#include "pitchdsp.h"
#include "sed1335.h"

namespace vg8
{
	using Csp = CSPDispatcher<CSPVariantVG8>;

	// Panel switches: scan row (SCANn) * 8 + column (SWDn). Positions confirmed with the factory KEY check.
	enum Button : int
	{
		kBankUp = 2, kBankDown = 3, kFoot4 = 4, kFoot3 = 5, kFoot2 = 6, kFoot1 = 7,
		kCopy = 9, kCompare = 10, kWrite = 11, kCommon = 12, kEffect = 13, kInst = 14, kEqVol = 15,
		kPage = 18, kLeft = 20, kUp = 21, kRight = 22, kDown = 23,
		kF4 = 24, kF2 = 25, kF1 = 26, kF3 = 27, kF5 = 28, kPlay = 29, kF6 = 30, kSystem = 31
	};
	// Port 1 inputs, confirmed with the factory GK / EXT.SW / EXP.PDL checks
	enum Port1 : uint8_t { kPedalPlugged = 0x04, kExtSw2 = 0x08, kExtSw1 = 0x10, kGkS2 = 0x20, kGkS1 = 0x40 };

	class Board
	{
	public:
		static constexpr uint32_t kCpuHz = 12500000;	// 25 MHz crystal / 2

		Board();
		~Board();

		// image: kImageSize bytes for 0x80000..0xFFFFF
		void loadFirmware(const std::vector<uint8_t>& image);
		void reset();

		void runCpu(uint64_t states);

		// One word clock: CPU share, both CSPs, serial links. Audio goes in through csp(0) SIO inputs.
		void tick(int sampleRate);
		static constexpr int kSampleRate = 32000;	// 65.152 MHz / 2 = 1018 slots; the programs use up to 1014
		// The same with audio: strings[i] is string i + 1 at the GK input, before the switched gain stage (1.0 = A/D full
		// scale at unity gain); out is what the D/A converter gets.
		void process(const float* strings, float* out);

		// Module plugins: a finished signal per string in place of the modelled pickup. The programs of all instruments
		// that have a pickup (every one but the HRM synths) treat a string the same way: two combs for the place of the
		// pickup, the pitch shifter, two biquads for its resonance, tone, level. The first comb gets a free input slot of
		// the DSP and nothing else, and the biquads get gain 1. The OS writes the programs, so this is done again before
		// the DSP runs whenever they were written. The real strings still go in as well; the OS watches them.
		void setDirect(bool on = true) { if (on != direct) { direct = m_directDirty = on; if (!on) m_directNow = false; } }	// off: with the next patch
		std::array<float, 6> directIn{};
		bool directNow() const { return m_directNow; }		// the running program has taken the change

		Csp& csp(int i) { return *m_csp[size_t(i)]; }
		v55::Machine& machine() { return *m_machine; }
		Sed1335& lcd() { return m_lcd; }
		uint8_t* sram() { return m_machine->bus().ptr(0); }
		static constexpr size_t kSramSize = 0x8000;
		static constexpr size_t kCardSize = 0x10000;
		uint8_t* card() { return m_card.data(); }
		void setCard(bool inserted, bool writeProtected) { m_cardIn = inserted; m_cardProtect = writeProtected; }

		void setSwitch(int index, bool down);
		void turnDial(int steps) { m_dial += steps; }
		void setAdc(int ch, uint8_t v) { m_machine->periph().set_adc(unsigned(ch), v); }
		void setPort1(uint8_t v) { m_p1 = v; }
		uint8_t led(int row) const { return m_led[size_t(row & 3)]; }
		// Input stage gain of a string: 10k in, 4.7k + 4.7k (ATT bit 0 shorts it) + 15k (ATT bit 1 shorts it) feedback
		float inputGain(int string) const
		{
			static constexpr float kGain[4] = {2.44f, 1.97f, 0.94f, 0.47f};
			return kGain[(m_att >> (2 * string)) & 3];
		}
		uint16_t attenuators() const { return m_att; }
		uint8_t port(int p) const { return m_portOut[size_t(p)]; }

		void midiIn(uint8_t b) { m_machine->periph().receive_serial(0, b); }
		std::function<void(uint8_t)> onMidiOut;

		std::atomic<bool> patentPitch{false};	// see PitchPatent
		std::atomic<bool> dirt{false};			// see Dirt

		// A measurement from the pitch DSP: string 0..5, level 0..7fff, period (8000h = none).
		void pitchPacket(int string, uint16_t level, uint16_t period);
		const std::array<uint8_t, 0x20>& gateRegs() const { return m_gaRegs; }

		std::function<void(const char*)> trace;
		uint64_t invalidOpcodes = 0;	// instructions the CPU core skipped; must stay 0
		bool traceBus = false, traceText = false, traceCsp = false;

	private:
		struct Region;
		uint8_t portRead(unsigned p);
		void portWrite(unsigned p, uint8_t v);
		void log(const char* fmt, ...);

		std::unique_ptr<v55::Machine> m_machine;
		std::vector<std::unique_ptr<Region>> m_regions;
		std::array<std::unique_ptr<Csp>, 2> m_csp;
		Sed1335 m_lcd;
		std::array<uint8_t, 4> m_switch{}, m_led{};
		std::array<uint8_t, 9> m_portOut{};
		std::array<uint8_t, 0x20> m_gaRegs{};
		bool direct = false, m_directNow = false, m_directDirty = false;
		void keepDirect();
		void presentPacket();
		std::array<uint8_t, 6> m_gaPitch{};
		std::deque<std::array<uint8_t, 6>> m_packets;
		bool m_packetPending = false;
		std::array<PitchPatent, 6> m_patent;
		bool m_patentNow = false;
		Dirt m_dirt;
		std::array<PitchDsp, 6> m_pitch{PitchDsp(0), PitchDsp(1), PitchDsp(2), PitchDsp(3), PitchDsp(4), PitchDsp(5)};
		std::vector<uint8_t> m_card;
		bool m_cardIn = false, m_cardProtect = false;
		uint8_t m_scan = 0, m_p1 = 0;
		uint16_t m_att = 0;
		int m_dial = 0, m_dialGap = 0;
		int64_t m_cpuBalance = 0;	// in states * sampleRate
		bool m_dialLatched = false, m_dialUp = false;
	};
}
