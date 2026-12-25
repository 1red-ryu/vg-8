// Headless boot: runs the OS and prints the LCD. boot <firmware dir> [ms] [-k index:ms:ms ...] [-t]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include "../core/board.h"
#include "../core/firmware.h"

using namespace vg8;
static std::vector<uint8_t> slurp(const std::string& p)
{
	std::ifstream f(p, std::ios::binary);
	return {std::istreambuf_iterator<char>(f), {}};
}
static void show(Board& b)
{
	uint8_t px[160 * 64];
	b.lcd().render(px);
	for (int y = 0; y < 64; y += 2)
	{
		std::string s;
		for (int x = 0; x < 160; ++x)
		{
			const int t = px[y * 160 + x], u = px[(y + 1) * 160 + x];
			s += t ? (u ? "#" : "\"") : (u ? "_" : " ");
		}
		while (!s.empty() && s.back() == ' ') s.pop_back();
		printf("|%s\n", s.c_str());
	}
	printf("LEDs %02x %02x %02x %02x\n", b.led(0), b.led(1), b.led(2), b.led(3));
}
static void dumpCsp(Board& b, const std::string& p)
{
	std::ofstream f(p, std::ios::binary);
	for (int c = 0; c < 2; ++c)
		for (int i = 0; i < 1024; ++i)
		{
			auto& k = b.csp(c).base();
			const uint8_t r[5] = {k.instr0[i], k.instr1[i], k.instr2[i], uint8_t(k.coefs[i] >> 8), uint8_t(k.coefs[i])};
			f.write((const char*)r, 5);
		}
}
static void pgm(Board& b, const std::string& p)
{
	uint8_t px[160 * 64];
	b.lcd().render(px);
	std::ofstream f(p, std::ios::binary);
	f << "P5 160 64 255\n";
	for (auto v : px) f.put(char(v ? 20 : 200));
}
int main(int argc, char** argv)
{
	const std::string dir = argv[1];
	auto fw = buildFirmware({slurp(dir + "/VG1.MID"), slurp(dir + "/VG2.MID"), slurp(dir + "/VG3.MID"), slurp(dir + "/VG4.MID")});
	printf("firmware: %d pages, %d bad, %s\n", fw.pages, fw.badChecksums, fw.ok() ? "ok" : fw.error.c_str());
	if (!fw.ok()) return 1;
	Board b;
	b.trace = [&](const char* s) { static int n = 0; if (n++ < 4000) printf("  [%8.3f ms %05x] %s\n", double(b.machine().now()) / 12500., b.machine().cpu().current_pc(), s); };
	int ms = argc > 2 ? atoi(argv[2]) : 1000;
	struct Key { int i, a, z; };
	std::vector<Key> keys;
	bool prof = false, quiet = false;
	int gs = -1;
	float ga = 0, gf = 0;
	std::vector<std::pair<int, int>> dials;
	std::vector<std::pair<int, std::vector<uint8_t>>> midi;
	std::vector<uint8_t> sent;
	uint8_t p1 = 0;
	int cardAt = -1;
	bool cardProt = false;
	b.onMidiOut = [&](uint8_t v) { sent.push_back(v); };
	double peak[2] = {}, zc = 0, last = 0;
	std::string out;
	int adc[4] = {0x80, 0xff, 0xa0, 0xa0};
	std::vector<std::pair<int, int>> shots;
	for (int i = 3; i < argc; ++i)
	{
		if (!strcmp(argv[i], "-t")) b.traceBus = true;
		if (!strcmp(argv[i], "-x")) b.traceText = b.traceCsp = true;
		if (!strcmp(argv[i], "-p")) prof = true;
		if (!strcmp(argv[i], "-o")) out = argv[++i];
		int st, ev;
		if (!strcmp(argv[i], "-s") && sscanf(argv[++i], "%d:%d", &st, &ev) == 2) shots.push_back({st, ev});	// snapshot at ms, name
		if (!strcmp(argv[i], "-q")) quiet = true;
		if (!strcmp(argv[i], "-loop")) b.machine().periph().set_serial_loopback(0, true);
		if (!strcmp(argv[i], "-p1")) b.setPort1(p1 = uint8_t(strtol(argv[++i], nullptr, 16)));	// -k 100+n:from:to toggles P1 bit n
		if (!strcmp(argv[i], "-card")) cardAt = atoi(argv[++i]);	// blank card inserted at ms
		if (!strcmp(argv[i], "-cardp")) cardProt = true;
		if (!strcmp(argv[i], "-ram")) { const auto r = slurp(argv[++i]); std::copy(r.begin(), r.begin() + 0x8000, b.sram()); }	// battery-backed memory
		if (!strcmp(argv[i], "-m"))	// ms:hexbytes
		{
			std::string a = argv[++i]; const auto c = a.find(':');
			std::vector<uint8_t> v; for (size_t q = c + 1; q + 1 < a.size(); q += 2) v.push_back(uint8_t(strtol(a.substr(q, 2).c_str(), nullptr, 16)));
			midi.push_back({atoi(a.c_str()), v});
		}
		if (!strcmp(argv[i], "-g")) sscanf(argv[++i], "%d:%f:%f", &gs, &ga, &gf);	// string:level:Hz test tone
		int dt, dn;
		if (!strcmp(argv[i], "-d") && sscanf(argv[++i], "%d:%d", &dt, &dn) == 2) dials.push_back({dt, dn});
		if (!strcmp(argv[i], "-a")) sscanf(argv[++i], "%d:%d:%d:%d", adc, adc + 1, adc + 2, adc + 3);
		Key k;
		if (!strcmp(argv[i], "-k") && sscanf(argv[++i], "%d:%d:%d", &k.i, &k.a, &k.z) == 3) keys.push_back(k);
	}
	b.loadFirmware(fw.image);
	for (int c = 0; c < 4; ++c) b.setAdc(c, uint8_t(adc[c]));
	b.reset();
	std::map<uint32_t, int> pcs;
	for (int t = 0; t < ms; ++t)
	{
		for (auto& k : keys) { if (k.i >= 100) { const uint8_t m = uint8_t(1 << (k.i - 100)); if (t == k.a) b.setPort1(p1 = uint8_t(p1 | m)); if (t == k.z) b.setPort1(p1 = uint8_t(p1 & ~m)); continue; } if (t == k.a) b.setSwitch(k.i, true); if (t == k.z) b.setSwitch(k.i, false); }
		for (auto& m : midi) if (m.first == t) for (auto v : m.second) b.midiIn(v);
		if (t == cardAt) b.setCard(true, cardProt);
		for (auto& d : dials) if (d.first == t) b.turnDial(d.second);
		for (auto& sh : shots) if (sh.first == t) pgm(b, out + std::to_string(sh.second) + ".pgm");
		for (int q = 0; q < 32; ++q) { 
			float in[6] = {}, o[2];
			if (gs >= 0) in[gs] = ga * float(std::sin(6.283185307 * gf * (t * 32 + q) / 32000.));
			b.process(in, o);
			if (t > ms - 1000) { peak[0] = std::max(peak[0], double(std::fabs(o[0]))); peak[1] = std::max(peak[1], double(std::fabs(o[1]))); if (last < 0 && o[0] >= 0) ++zc; last = o[0]; }
 if (prof && t > ms / 2) pcs[b.machine().cpu().pc() & ~15u]++; }
	}
	if (!quiet) show(b);
	if (!out.empty()) { dumpCsp(b, out + ".csp"); std::ofstream(out + ".ram", std::ios::binary).write((const char*)b.sram(), 0x8000); pgm(b, out + ".pgm"); std::ofstream(out + ".card", std::ios::binary).write((const char*)b.card(), 0x10000); std::ofstream(out + ".vram", std::ios::binary).write((const char*)b.lcd().ram(), 0x2000); }
	printf("port2 %02x patch %d\nled %02x %02x %02x %02x\nmidi out %zu:", b.port(2), b.sram()[0x3d00] | b.sram()[0x3d01] << 8, b.led(0), b.led(1), b.led(2), b.led(3), sent.size());
	for (size_t q = 0; q < sent.size() && q < 48; ++q) printf(" %02x", sent[q]);
	printf("\n");
	if (!out.empty() && !sent.empty()) std::ofstream(out + ".syx", std::ios::binary).write((const char*)sent.data(), long(sent.size()));
	printf("out peak %.4f %.4f, %.0f Hz, att %03x\n", peak[0], peak[1], zc, b.attenuators());
	printf("pc %05x ie %d halted %d lcd writes %u on %d overlay %02x attr %02x sys", b.machine().cpu().pc(), b.machine().cpu().ie(), b.machine().cpu().halted(), b.lcd().writes(), b.lcd().on(), b.lcd().overlay(), b.lcd().displayAttr());
	for (auto v : b.lcd().systemSet()) printf(" %02x", v);
	printf(" scroll"); for (auto v : b.lcd().scroll()) printf(" %02x", v);
	printf("\n");
	if (prof) { std::vector<std::pair<int, uint32_t>> v; for (auto& p : pcs) v.push_back({p.second, p.first}); std::sort(v.rbegin(), v.rend()); for (size_t i = 0; i < v.size() && i < 20; ++i) printf("  %05x %d\n", v[i].second, v[i].first); }
}
