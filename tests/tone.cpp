// tone <firmware dir> <user|preset> <patch 0..159> <keys> [<in.f32> <out.f32> <1|6 channels> <gain>]
// Selects a patch, works the panel like a player and plays a recording through it (44.1 kHz float; one channel = GUITAR
// input, six = HEX, string 1 first). keys: words separated by commas; a key name, dN = turn the dial, @name = screenshot, ? = list of the fields, CARD = insert a blank card.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include "../core/chords.h"
#include "../core/engine.h"
using namespace vg8;
static std::vector<uint8_t> slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
int main(int argc, char** argv)
{
	if (argc < 5) return 2;
	const std::string d = argv[1];
	Engine e; e.prepare(44100);
	const auto err = e.loadFirmware({slurp(d + "/VG1.MID"), slurp(d + "/VG2.MID"), slurp(d + "/VG3.MID"), slurp(d + "/VG4.MID")});
	if (!err.empty()) { puts(err.c_str()); return 1; }
	e.boot();
	if (!strcmp(argv[2], "list"))
	{
		e.idle(200);
		const auto names = e.patchNames();
		for (int i = 0; i < int(names.size()); ++i)
		{
			const int n = i < 64 ? i : i - 64;
			std::printf("%s %c%d%d %d %-8s %-20s %s\n", i < 64 ? "USER" : "PRESET", 'A' + n / 32, n % 32 / 4 + 1, n % 4 + 1, n, names[size_t(i)].name.c_str(), names[size_t(i)].comment.c_str(), names[size_t(i)].instrument);
		}
		return 0;
	}
	static const std::map<std::string, int> keys = {{"F1", kF1}, {"F2", kF2}, {"F3", kF3}, {"F4", kF4}, {"F5", kF5}, {"F6", kF6}, {"INST", kInst}, {"EFF", kEffect}, {"EQ", kEqVol},
		{"PLAY", kPlay}, {"PAGE", kPage}, {"L", kLeft}, {"R", kRight}, {"U", kUp}, {"D", kDown}, {"WRITE", kWrite}, {"COPY", kCopy}, {"SYS", kSystem}, {"COM", kCommon}, {"COMP", kCompare}};
	e.selectPatch(atoi(argv[3]) + (strcmp(argv[2], "preset") ? 0 : 64));
	e.idle(1500);
	const auto shot = [&](const std::string& n) { e.idle(300); const auto p = e.panel(); std::ofstream f(n + ".pgm", std::ios::binary); f << "P5 160 64 255\n"; for (auto v : p.lcd) f.put(char(v ? 20 : 200)); };
	std::stringstream ss(argv[4]);
	for (std::string k; std::getline(ss, k, ',');)
	{
		if (k == "CARD") { e.insertCard(nullptr); e.idle(500); }
		else if (k[0] == '@') shot(k.substr(1));
		else if (k == "?")	// the fields of the screen
		{
			e.idle(200); const auto p = e.panel();
			std::printf("[%s] table %05x cursor %d of %d%s\n", p.title.data(), p.table, p.index, p.fields, p.edited ? " edited" : "");
			for (int i = 0; i < p.fields; ++i) { const auto& f = p.field[size_t(i)]; std::printf("  %d: %s %d,%d w%d  U%02x D%02x L%02x R%02x  %s%d/%d\n", i, f.knob ? "knob" : "text", f.x, f.y, f.w, f.next[0], f.next[1], f.next[2], f.next[3], f.inPatch ? "" : "- ", f.now, f.stored); }
		}
		else if (k[0] == 'd') { const int n = atoi(k.c_str() + 1); for (int i = 0; i < std::abs(n); ++i) { e.turnDial(n > 0 ? 1 : -1); e.idle(60); } e.idle(300); }
		else if (const auto it = keys.find(k); it != keys.end()) { e.setButton(it->second, true); e.setButton(it->second, false); e.idle(400); }
		else { std::printf("unknown key %s\n", k.c_str()); return 2; }
	}
	e.idle(500);
	const uint8_t* edit = e.board().sram() + (e.model() == Model::ex ? 0x1786 : 0x3d02);
	if (e.cardIn()) { const auto c = e.cardImage(); std::ofstream("card.bin", std::ios::binary).write(reinterpret_cast<const char*>(c.data()), std::streamsize(c.size())); }
	std::printf("patch %d %.28s\n edit", e.patch(), reinterpret_cast<const char*>(edit));
	for (int i = 28; i < (e.model() == Model::ex ? 188 : 160); ++i) std::printf(" %d", edit[i]);
	puts("");
	if (argc < 9) return 0;
	const int ch = atoi(argv[7]);
	auto raw = slurp(argv[5]);
	const float* in = reinterpret_cast<const float*>(raw.data());
	const int n = int(raw.size() / 4 / size_t(ch)), lat = e.latency(), total = n + lat;
	e.setPatentPitch(std::getenv("VG8_PATENT")); e.setDirt(std::getenv("VG8_DIRT"));
	e.setInput(ch == 1 ? Engine::kGuitar : Engine::kHex, float(atof(argv[8])));
	std::vector<std::vector<float>> s(6, std::vector<float>(size_t(total)));
	for (int c = 0; c < ch; ++c) for (int i = 0; i < n; ++i) s[size_t(c)][size_t(i)] = in[i * ch + c];
	std::vector<float> l(static_cast<size_t>(total)), r(l), o;
	// VG8_CHORDS: what the plugin does with GUITAR and CHORDS; VG8_MATCH: TONE MATCH
	int late = 0;
	if (std::getenv("VG8_MATCH")) e.setToneMatch(true);
	if (ch == 1 && std::getenv("VG8_CHORDS"))
	{
		auto c = std::make_unique<ChordSplitter>(); c->prepare(44100); late = c->latency();
		std::vector<float> x = s[0]; x.resize(size_t(total + late)); std::vector<std::vector<float>> y(6, std::vector<float>(size_t(total + late)));
		float* o[6]; for (size_t i = 0; i < 6; ++i) o[i] = y[i].data();
		c->process(x.data(), o, total + late);
		for (size_t i = 0; i < 6; ++i) std::copy(y[i].begin() + late, y[i].end(), s[i].begin());
		e.setInput(Engine::kNotes, float(atof(argv[8])));
	}
	for (int at = 0; at < total; at += 256)
	{
		const float* p[6]; for (int c = 0; c < 6; ++c) p[c] = &s[size_t(c)][size_t(at)];
		e.process(p, &l[size_t(at)], &r[size_t(at)], std::min(256, total - at));
	}
	for (int i = lat; i < total; ++i) { o.push_back(l[size_t(i)]); o.push_back(r[size_t(i)]); }
	std::ofstream(argv[6], std::ios::binary).write(reinterpret_cast<const char*>(o.data()), std::streamsize(o.size() * 4));
}
