#include "firmware.h"

#include <algorithm>
#include <cstring>

namespace vg8
{
	namespace
	{
		// Collects SysEx payloads (without F0 / F7).
		void sysexFromSmf(const std::vector<uint8_t>& b, std::vector<std::vector<uint8_t>>& out)
		{
			size_t i = 14;
			const auto vlq = [&](size_t& p)
			{
				uint32_t v = 0;
				while (p < b.size())
				{
					const uint8_t c = b[p++];
					v = (v << 7) | (c & 0x7f);
					if (c < 0x80) break;
				}
				return v;
			};
			while (i + 8 <= b.size())
			{
				const bool track = std::memcmp(&b[i], "MTrk", 4) == 0;
				const size_t len = (size_t(b[i + 4]) << 24) | (b[i + 5] << 16) | (b[i + 6] << 8) | b[i + 7];
				i += 8;
				const size_t end = std::min(b.size(), i + len);
				uint8_t running = 0;
				while (track && i < end)
				{
					vlq(i);
					if (i >= end) break;
					uint8_t s = b[i];
					if (s == 0xff)
					{
						i += 2;
						const uint32_t n = vlq(i);
						i += n;
					}
					else if (s == 0xf0 || s == 0xf7)
					{
						++i;
						const uint32_t n = vlq(i);
						if (i + n > b.size()) break;
						std::vector<uint8_t> m(b.begin() + long(i), b.begin() + long(i + n));
						if (!m.empty() && m.back() == 0xf7) m.pop_back();
						out.push_back(std::move(m));
						i += n;
					}
					else
					{
						if (s & 0x80) { running = s; ++i; }
						i += ((running & 0xf0) == 0xc0 || (running & 0xf0) == 0xd0) ? 1 : 2;
					}
				}
				i = end;
			}
		}

		void sysexFromRaw(const std::vector<uint8_t>& b, std::vector<std::vector<uint8_t>>& out)
		{
			for (size_t i = 0; i < b.size(); ++i)
			{
				if (b[i] != 0xf0) continue;
				size_t e = i + 1;
				while (e < b.size() && b[e] != 0xf7) ++e;
				out.emplace_back(b.begin() + long(i + 1), b.begin() + long(e));
				i = e;
			}
		}
	}

	namespace
	{
		// 41 7F 74 12 | 7E hh mm ll | 147 x 7 bit | checksum
		bool isBlock(const std::vector<uint8_t>& m) { return m.size() == 4 + 4 + 147 + 1 && m[0] == 0x41 && m[2] == 0x74 && m[3] == 0x12 && m[4] == 0x7e; }
		uint32_t number(const std::vector<uint8_t>& m) { return (uint32_t(m[5]) << 14) | (uint32_t(m[6]) << 7) | m[7]; }
	}

	Firmware buildFirmware(const std::vector<std::vector<uint8_t>>& files, Model model)
	{
		Firmware fw;
		fw.model = model;
		fw.image.assign(kImageSize, 0xff);
		std::vector<bool> have(kImageSize / kPageSize, false);

		for (const auto& f : files)
		{
			std::vector<std::vector<uint8_t>> msgs;
			if (f.size() > 14 && std::memcmp(f.data(), "MThd", 4) == 0) sysexFromSmf(f, msgs);
			else sysexFromRaw(f, msgs);

			// The VG-8 counts blocks, the VG-8EX counts 16 byte paragraphs
			bool ex = true;
			for (const auto& m : msgs) if (isBlock(m) && number(m) % 8) ex = false;
			if (ex != (model == Model::ex)) continue;

			for (const auto& m : msgs)
			{
				if (!isBlock(m)) continue;
				uint32_t sum = 0;
				for (size_t i = 4; i < m.size(); ++i) sum += m[i];
				if (sum & 0x7f) { ++fw.badChecksums; continue; }
				const uint32_t page = ex ? number(m) / 8 : number(m);
				if (page >= have.size()) continue;
				uint32_t bits = 0;
				int n = 0;
				uint8_t* dst = &fw.image[page * kPageSize];
				uint32_t w = 0;
				for (size_t i = 8; i < 8 + 147 && w < kPageSize; ++i)
				{
					bits = (bits << 7) | m[i];
					n += 7;
					if (n >= 8)
					{
						n -= 8;
						dst[w++] = uint8_t(bits >> n);
						bits &= (1u << n) - 1;
					}
				}
				if (!have[page]) { have[page] = true; ++fw.pages; }
			}
		}

		// The updates carry neither the first blocks nor the boot sector
		const size_t first = model == Model::ex ? 2 : 8, last = (model == Model::ex ? 0x7fe00 : 0x60000) / kPageSize;
		int missing = 0;
		for (size_t p = first; p < last; ++p) missing += !have[p];
		if (fw.pages == 0) fw.error = "No VG-8 system update data found";
		else if (missing) fw.error = "System update incomplete: " + std::to_string(missing) + " blocks missing";
		else if (fw.image[0x400] != 0xfa) fw.error = "Unexpected system image";
		return fw;
	}

	Firmware buildFirmware(const std::vector<std::vector<uint8_t>>& files)
	{
		auto a = buildFirmware(files, Model::vg8);
		if (a.ok()) return a;
		auto b = buildFirmware(files, Model::ex);
		return b.ok() || b.pages > a.pages ? b : a;
	}
}
