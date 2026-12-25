// Rebuilds the operating system image from Roland's update files: VG-8 v1.04
// (VG1.MID, VG2.MID, VG3.MID) or VG-8EX v1.01 (VG1.MID to VG4.MID). No Roland data is part of this source tree.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace vg8
{
	constexpr uint32_t kImageBase = 0x80000;	// CPU address of the image
	constexpr uint32_t kImageSize = 0x80000;	// the VG-8 uses 0x60000 of it
	enum class Model { vg8, ex };
	constexpr uint32_t kPageSize = 128;

	struct Firmware
	{
		Model model = Model::vg8;
		std::vector<uint8_t> image;	// kImageSize bytes, FFh where the update has nothing
		int pages = 0;				// pages received
		int badChecksums = 0;
		std::string error;
		bool ok() const { return error.empty(); }
	};

	// Each element holds one MIDI (or raw SysEx) file, in any order; files of the other model are ignored.
	Firmware buildFirmware(const std::vector<std::vector<uint8_t>>& files, Model model);
	// Whichever is complete, the VG-8 first
	Firmware buildFirmware(const std::vector<std::vector<uint8_t>>& files);
}
