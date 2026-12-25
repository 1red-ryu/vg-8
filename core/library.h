// The factory patches out of the system files, without running a unit: 64 USER and 64 PRESET of the VG-8, 64 USER and
// 160 PRESET of the VG-8EX. In the order of Engine::selectPatch().
#pragma once
#include <algorithm>
#include <array>
#include <string>
#include <vector>
#include "firmware.h"

namespace vg8
{
	struct FactoryPatch { std::string name, comment; std::vector<uint8_t> data; };
	inline std::vector<FactoryPatch> factoryPatches(const Firmware& fw)
	{
		std::vector<FactoryPatch> out;
		if (!fw.ok() || fw.image.size() < kImageSize) return out;
		const auto add = [&](std::vector<uint8_t> d)
		{
			const auto text = [&](size_t at, size_t n) { std::string t; for (size_t k = at; k < at + n; ++k) t += d[k] >= 32 && d[k] < 127 ? char(d[k]) : ' '; while (!t.empty() && t.back() == ' ') t.pop_back(); return t; };
			FactoryPatch p{text(0, 8), text(8, 20), {}};
			p.data = std::move(d);
			out.push_back(std::move(p));
		};
		const auto& m = fw.image;
		if (fw.model == Model::vg8)
		{
			constexpr size_t kUser = 0x1c71d, kPreset = 0x1ef1d;
			for (size_t i = 0; i < 128; ++i) { const size_t at = i < 64 ? kUser + i * 160 : kPreset + (i - 64) * 160; add({m.begin() + ptrdiff_t(at), m.begin() + ptrdiff_t(at) + 160}); }
			return out;
		}
		// Packed, see Engine::patchData()
		constexpr size_t kPacked = 0x75c1c, kTable = 0x7ccc8;
		constexpr std::array<uint8_t, 4> kFill{0x00, 0x0e, 0x40, 0x64};
		size_t base = kPacked;
		for (size_t g = 0; g < 4; ++g)
		{
			const auto entry = [&](size_t i) { return size_t(m[kTable + (g * 65 + i) * 2] | m[kTable + (g * 65 + i) * 2 + 1] << 8); };
			for (size_t i = 0; i < (g == 3 ? 32u : 64u); ++i)
			{
				std::vector<uint8_t> r;
				for (size_t at = base + entry(i); r.size() < 189 && at < m.size(); ++at) if (m[at] < 0x80) r.push_back(m[at]); else r.insert(r.end(), size_t(m[at] & 31) + 1, kFill[m[at] >> 5 & 3]);
				r.resize(189);
				r.erase(r.begin() + 28);
				add(std::move(r));
			}
			base += entry(64);
		}
		return out;
	}
}
