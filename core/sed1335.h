// Epson SED1335 LCD controller with 8 KB of display RAM, as wired on the VG-8
// (IC3 + IC6). A0 = 1 write: command, A0 = 0 write: parameter / data,
// A0 = 1 read: data, A0 = 0 read: status.
#pragma once
#include <array>
#include <cstdint>

namespace vg8
{
	class Sed1335
	{
	public:
		static constexpr int kWidth = 160, kHeight = 64;

		void reset() { *this = Sed1335(); }

		void write(bool a0, uint8_t v)
		{
			if (a0) command(v);
			else parameter(v);
		}

		uint8_t read(bool a0)
		{
			if (!a0) return 0x40;	// status: flicker-free window, never busy
			if (m_cmd == 0x43) { const uint8_t v = vram(m_cursor); step(); return v; }
			if (m_cmd == 0x47) { return (m_n++ & 1) ? uint8_t(m_cursor >> 8) : uint8_t(m_cursor); }
			return 0;
		}

		// One byte per pixel, 1 = dark.
		void render(uint8_t* out) const
		{
			for (int y = 0; y < kHeight; ++y)
				for (int x = 0; x < kWidth; ++x)
				{
					bool px = false;
					if (m_on)
					{
						const bool l1 = layerOn(0) && pixel(0, x, y);
						const bool l2 = layerOn(1) && pixel(1, x, y);
						switch (m_overlay & 3)
						{
						case 0: px = l1 || l2; break;
						case 1: px = l1 != l2; break;
						case 2: px = l1 && l2; break;
						default: px = l1 || l2; break;
						}
					}
					out[y * kWidth + x] = px;
				}
		}

		const uint8_t* ram() const { return m_vram.data(); }
		bool usesText() const { return !(m_overlay & 4); }
		uint16_t cursor() const { return m_cursor; }
		uint8_t cmd() const { return m_cmd; }
		uint32_t writes() const { return m_writes; }
		const std::array<uint8_t, 8>& systemSet() const { return m_sys; }
		const std::array<uint8_t, 10>& scroll() const { return m_scroll; }
		uint8_t overlay() const { return m_overlay; }
		uint8_t displayAttr() const { return m_attr; }
		bool on() const { return m_on; }

	private:
		uint8_t vram(uint32_t a) const { return m_vram[a & 0x1fff]; }
		void step()
		{
			switch (m_dir)
			{
			case 0x4c: m_cursor++; break;
			case 0x4d: m_cursor--; break;
			case 0x4e: m_cursor = uint16_t(m_cursor - ap()); break;
			default: m_cursor = uint16_t(m_cursor + ap()); break;
			}
		}
		int ap() const { return m_sys[6] | (m_sys[7] << 8); }

		void command(uint8_t c)
		{
			m_cmd = c;
			m_n = 0;
			if (c >= 0x4c && c <= 0x4f) m_dir = c;
			if (c == 0x58) m_on = false;
			if (c == 0x59) m_on = true;
		}
		void parameter(uint8_t v)
		{
			const int n = m_n++;
			switch (m_cmd)
			{
			case 0x40: if (n < 8) m_sys[size_t(n)] = v; break;
			case 0x44: if (n < 10) m_scroll[size_t(n)] = v; break;
			case 0x46: m_cursor = n == 0 ? uint16_t((m_cursor & 0xff00) | v) : uint16_t((m_cursor & 0xff) | (v << 8)); break;
			case 0x42: m_vram[m_cursor & 0x1fff] = v; step(); ++m_writes; break;
			case 0x58: case 0x59: m_attr = v; break;
			case 0x5a: m_hdot = v & 7; break;
			case 0x5b: m_overlay = v; break;
			case 0x5c: break;
			default: break;
			}
		}
		bool layerOn(int l) const { return ((m_attr >> (2 + l * 2)) & 3) != 0; }
		// FX + 1 dots of every byte are shown (the VG-8 runs 6 dot cells), most significant bit first.
		bool pixel(int layer, int x, int y) const
		{
			const int fx = (m_sys[1] & 7) + 1, fy = (m_sys[2] & 15) + 1;
			const int start = layer == 0 ? (m_scroll[0] | (m_scroll[1] << 8)) : (m_scroll[3] | (m_scroll[4] << 8));
			x += m_hdot;
			const int bit = 7 - x % fx, cell = x / fx;
			if (layer == 0 && !(m_overlay & 4))
			{
				// Text screen: 8 byte character patterns from external CG memory at F000h (M0 = 1), which is the same RAM
				const uint8_t code = vram(uint32_t(start + (y / fy) * ap() + cell));
				return (vram(uint32_t(0xf000 + code * 8 + (y % fy))) >> bit) & 1;
			}
			return (vram(uint32_t(start + y * ap() + cell)) >> bit) & 1;
		}

		std::array<uint8_t, 0x2000> m_vram{};
		std::array<uint8_t, 8> m_sys{};
		std::array<uint8_t, 10> m_scroll{};
		uint8_t m_cmd = 0, m_dir = 0x4c, m_attr = 0, m_overlay = 0, m_hdot = 0;
		uint16_t m_cursor = 0;
		int m_n = 0;
		bool m_on = false;
		uint32_t m_writes = 0;
	};
}
