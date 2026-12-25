// The whole unit at the host's sample rate: input modes, analog stages, the board, controls and saved state.
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "analog.h"
#include "board.h"
#include "firmware.h"
#include "match.h"
#include "splitter.h"

namespace vg8
{
	class Engine
	{
	public:
		// kDirect, kDirectHex: module plugins, see Board::setDirect(). A finished signal goes in behind the pickup models: left and
		// right as strings 1 and 2, or a signal per string
		// kNotes: six strings like kHex, made from an ordinary sound (see notesplit.h), so they get the tone match
		enum InputMode { kHex, kGuitar, kSolo, kDirect, kDirectHex, kNotes };
		enum GkSelect { kSynth, kMix, kGuitarOnly };
		static constexpr int kLcdSize = 160 * 64;

		Engine();

		// Controls. Any thread.
		void setButton(int index, bool down)	// see Button
		{
			const uint32_t m = 1u << index;
			if (down) { m_down |= m; m_pulse |= m; } else m_down &= ~m;
		}
		void setPort(uint8_t mask, bool on)	// see Port1
		{
			if (on) { m_port |= mask; m_portPulse |= mask; } else m_port &= uint32_t(~mask);
		}
		void turnDial(int steps) { m_dial += steps; }
		void setPedal(float v) { m_pedal = v; }
		void setGkVolume(float v) { m_gkVol = v; }
		void setVolume(float v) { m_volume = v; }
		void setInput(InputMode m, float gain) { m_mode = m; m_gain = gain; }
		void setGkSelect(GkSelect s) { m_select = s; }
		void setToneMatch(bool on) { m_match = on; }	// for kGuitar, kSolo and kNotes, see match.h
		void setPatentPitch(bool on) { m_patent = on; }	// the pitch detector as in Roland's patents instead of ours, see pitchdsp.h
		void setDirt(bool on) { m_dirt = on; }			// converter noise, aliasing and distortion, op-amp limits, see analog.h
		void midiIn(const uint8_t* d, size_t n);
		std::vector<uint8_t> takeMidiOut();
		// Patches count as the unit lists them, without the card: 64 USER, then PRESET (64 on the VG-8, 160 on the VG-8EX)
		int patchCount() const { return patchCount(m_model); }
		static int patchCount(Model m) { return m == Model::ex ? 224 : 128; }
		void selectPatch(int n);
		int listedPatch() const { const int p = m_patch; return p < 64 ? p : p >= 128 ? p - 64 : -1; }	// -1 = on the card

		// Setup. Not from the audio thread.
		std::string loadFirmware(const std::vector<std::vector<uint8_t>>& files);	// whichever unit they are for; returns an error text or nothing
		std::string loadFirmware(const std::vector<std::vector<uint8_t>>& files, Model model);
		Model model() const { return m_model; }
		bool hasFirmware() const { return !m_image.empty(); }
		void prepare(double hostRate);
		void off() { std::lock_guard g(m_lock); m_ready = false; }	// silent until the next boot()
		void boot();	// power on; takes about half a second; restores the patch and edits of the last state
		// Buttons to hold while the power comes on (bit = Button), once. The OS has two functions like that:
		// F1 + F3 + F5 = Memory Initialize, F2 + F4 + F6 = Program Change Renumber
		void holdAtBoot(uint32_t buttons) { m_bootHold = buttons; }
		bool ready() const { return m_ready; }

		// strings: six channels (kHex) or guitar in strings[0]; adds nothing, replaces out
		void process(const float* const* strings, float* outL, float* outR, int n);
		int latency() const { return m_latency; }
		// Keeps the unit alive while the host sends no audio
		void idle(int ms);

		std::vector<uint8_t> state();
		bool setState(const std::vector<uint8_t>& s);	// takes effect with the next boot(); must be of the loaded model
		void clearState();	// factory memory at the next boot()
		static Model stateModel(const std::vector<uint8_t>& s);

		// Card slot
		void insertCard(const std::vector<uint8_t>* image);	// nullptr: blank card
		void ejectCard();
		void protectCard(bool on);
		bool cardIn() const { return m_cardIn; }
		bool cardProtected() const { return m_cardProtect; }
		std::vector<uint8_t> cardImage();

		// Display
		struct Panel
		{
			static constexpr int kMaxFields = 40;
			// A value on the screen, from the OS's own table: place in dots, neighbours for the cursor keys up, down, left, right
			struct Field { int16_t x = 0, y = 0, w = 0; bool knob = false, inPatch = false; uint8_t now = 0, stored = 0, byte = 0; std::array<uint8_t, 4> next{}; };
			std::array<uint8_t, kLcdSize> lcd{};
			std::array<uint8_t, 4> led{};
			std::array<char, 24> title{};
			std::array<Field, kMaxFields> field{};
			int fields = 0, index = 0;	// how many, and where the cursor is
			uint32_t table = 0;			// which table; changes with the screen
			bool outside = false;		// the screen has another field that this table does not hold (TYPE of MOD and DELAY)
			bool ex = false;			// which unit
			bool edited = false;		// the patch differs from the stored one
		};
		Panel panel();
		struct PatchName { std::string name, comment; const char* instrument = ""; };
		std::vector<PatchName> patchNames();	// in the order of selectPatch(); empty while the unit is off
		float level(int string) const { return m_level[size_t(string)]; }
		int soloString() const { return m_split.soloString(); }
		int patch() const { return m_patch; }	// the OS's number: 0 USER, 64 CARD, 128 PRESET
		uint64_t invalidOpcodes() const { return m_board ? m_board->invalidOpcodes : 0; }
		Board& board() { return *m_board; }
		// Module plugins work the unit through these, see remote.h. onControls runs every millisecond of the unit's time, also
		// while it boots; onBoot at the end of boot(), before the sound. Set them before the first boot().
		std::function<void()> onControls, onBoot;
		struct Places { uint32_t index, edit, title, fields; int patchSize; };	// in RAM
		Places places() const;
		std::vector<uint8_t> listedPatchData(int n) { return patchData(n < 64 ? n : n + 64); }	// from onBoot only
		void setUserPatch(int n, const std::vector<uint8_t>& data);	// from the two calls above only; does not select it
		bool testThrough = false;	// tests: string 1 straight from the A/D to the D/A side

	private:
		void controls();
		void tick(const float* strings, float* out);
		void run(int ms);
		void resetAudio();
		void restoreEdit(const std::vector<uint8_t>& sram);
		uint8_t* rom(uint32_t image) { return m_board->machine().bus().ptr(kImageBase + image); }
		struct Packed { uint8_t* entry; uint32_t base; };
		Packed packed(int group, int number);
		std::vector<uint8_t> patchData(int index);
		bool putPatch(int index, const std::vector<uint8_t>& data);
		std::string loadImage(Firmware fw);
		void updatePanel();

		std::vector<uint8_t> m_image;
		std::atomic<Model> m_model{Model::vg8};
		std::unique_ptr<Board> m_board;
		std::mutex m_bootLock;	// what the next boot loads; taken before m_lock
		std::mutex m_lock;	// the board
		std::atomic<bool> m_ready{false};

		std::atomic<uint32_t> m_down{0}, m_pulse{0}, m_port{0}, m_portPulse{0}, m_bootHold{0};
		std::atomic<int> m_dial{0};
		std::atomic<float> m_pedal{1}, m_gkVol{1}, m_volume{1}, m_gain{0.25f};
		std::atomic<int> m_mode{kHex}, m_select{kSynth};
		std::array<int, 32> m_hold{};
		std::array<int, 8> m_portHold{};
		int m_ctl = 0, m_panelCtl = 0;

		std::mutex m_midiLock;
		std::vector<uint8_t> m_midiIn, m_midiOut;
		size_t m_midiPos = 0;
		int m_midiWait = 0;

		std::vector<uint8_t> m_sram;	// to load at the next boot
		std::vector<uint8_t> m_card;
		std::atomic<bool> m_cardIn{false}, m_cardProtect{false};

		double m_rate = 48000, m_r128 = 0, m_r256 = 0;
		SincReader<8> m_in, m_inOpen;
		SincReader<2> m_out;
		std::array<InputFilter, 6> m_inFilter;
		std::array<OutputFilter, 2> m_outFilter;
		Splitter m_split;
		ToneMatch m_toneMatch;
		std::atomic<bool> m_match{false}, m_patent{false}, m_dirt{false};
		float m_matchNow = 0;
		std::vector<float> m_dry;
		size_t m_dryPos = 0;
		int64_t m_t128 = 0;
		int64_t m_n = 0;
		int m_latency = 0;
		float m_volNow = 1, m_dryNow = 0, m_wetNow = 1;
		std::array<std::atomic<float>, 6> m_level{};
		std::atomic<int> m_patch{0};

		std::mutex m_panelLock;
		Panel m_panel;
		uint32_t m_lastTable = 0;
		int m_lastCount = 0;
	};
}
