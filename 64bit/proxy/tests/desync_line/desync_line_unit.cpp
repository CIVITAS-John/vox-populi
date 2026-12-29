// desync_line_unit.cpp - offline test of proxy/src/proxy_desync_line.cpp (ticket 6047): which chat texts of the DLL get
// VP64's words. Built and run by test_desync_line.py. SPDX-License-Identifier: GPL-3.0-or-later
//
// Send() does what the hook does around the core: the arguments as the server writes them, then either the rewritten
// bytes or the original ones. DESYNC_LINE_TODAY: nothing is rewritten, as before the ticket (the failing-first arm: the
// [6047] checks fail, the others pass).
#define VP_DESYNC_LINE_OFFLINE
#include "../../src/proxy_desync_line.cpp"
#include <stdio.h>
#include <string>

namespace
{
int g_pass = 0, g_fail = 0;
void Check(bool ok, const char* name)
{
	ok ? ++g_pass : ++g_fail;
	printf("%s %s\n", ok ? "ok  " : "FAIL", name);
}

struct Out { bool changed, same, ok; std::string text; int32_t target, player; };

Out Send(const char* s, uint32_t len, int32_t target, int32_t player, uint32_t cut = 0)
{
	vpipc::Writer in;
	uint8_t a[64];  // small: a long text goes to the writer's own heap block, so ASan sees a read past its end
	in.reset(a, sizeof(a), true);
	if (s) in.str(s, len); else in.str(NULL);
	in.i32(target);
	in.i32(player);
	const std::string before((const char*)in.data(), in.size());
	vpipc::Reader args(in.data(), in.size() - cut);
	const uint8_t* const at = args.cursor();
	uint8_t b[512];
	vpipc::Writer w;
	w.reset(b, sizeof(b), false);
	Out o;
#ifdef DESYNC_LINE_TODAY
	o.changed = false;
#else
	o.changed = ProxyDesyncLine::Rewrite(args, w);
#endif
	o.same = args.cursor() == at && args.ok() && before == std::string((const char*)in.data(), in.size());
	vpipc::Reader r = args;
	if (o.changed) r.reset(w.data(), w.size());
	uint32_t n = 0;
	const char* t = r.cstr(&n);
	o.text = t ? std::string(t, n) : std::string();
	o.target = r.i32();
	o.player = r.i32();
	o.ok = r.ok() && r.remaining() == 0;
	return o;
}
Out Send(const std::string& s, int32_t target = -2, int32_t player = -1) { return Send(s.data(), (uint32_t)s.size(), target, player); }

bool Ours(const Out& o, int32_t target, int32_t player)
{
	return o.changed && o.same && o.ok && o.text == ProxyDesyncLine::kWords && o.target == target && o.player == player;
}
void Passes(const std::string& s, const char* name)
{
	const Out o = Send(s, 7, 21);
	Check(!o.changed && o.same && o.ok && o.text == s && o.target == 7 && o.player == 21, name);
}
}  // namespace

int main()
{
	// written out here, not taken from the table under test
	const std::string head = "My client has desynced, undefined behavior may occur. Please open a bug report on GitHub: ";
	const std::string vp551 = head + "[COLOR_CYAN]https://github.com/VoxPopuliTeam/Vox-Populi/issues[ENDCOLOR]";
	const std::string vp55 = head + "[COLOR_CYAN]https://github.com/LoneGazebo/Community-Patch-DLL/issues[ENDCOLOR]";
	const std::string vp548 = head + "https://github.com/LoneGazebo/Community-Patch-DLL/issues";
	const std::string words = ProxyDesyncLine::kWords;

	Check(Ours(Send(vp551), -2, -1), "[6047] 5.5.1's sentence gets VP64's words, target and player kept");
	Check(Ours(Send(vp551, 3, 12), 3, 12), "[6047] another target and player are kept");
	Check(Ours(Send(vp55), -2, -1), "[6047] 5.5's sentence");
	Check(Ours(Send(vp548), -2, -1), "[6047] 5.4.8's sentence");
	Check(Ours(Send("\r\n\t\t\t\t" + vp551 + "\r\n\t\t\t"), -2, -1), "[6047] the Modpack Maker's spaces around it");

	Check(words.size() == sizeof(ProxyDesyncLine::kWords) - 1 && words.size() < 255, "VP64's words are below 255 bytes");
	bool ascii = true;
	for (size_t i = 0; i < words.size(); ++i) ascii = ascii && words[i] >= 32 && words[i] < 127;
	Check(ascii, "VP64's words are plain ASCII, one line");
	Check(words.find("https://github.com/VoxPopuliTeam/VP64/issues[") != std::string::npos &&
	      words.find("Vox-Populi") == std::string::npos, "VP64's words name VP64's page only");

	Passes(vp551.substr(0, vp551.size() - 1), "near miss: the last character missing");
	Passes(vp551 + ".", "near miss: one character more");
	Passes("m" + vp551.substr(1), "near miss: the first letter small");
	Passes("Player said: " + vp551, "the sentence quoted in a longer text");
	Passes(vp551 + "[NEWLINE]" + vp551, "the sentence twice");
	std::string mid = vp551;
	mid[40] = 'X';
	Passes(mid, "near miss: one character inside, the same length");
	Passes(std::string(vp551.data(), 60) + std::string(1, '\0') + vp551.substr(61), "a NUL inside, the same length");
	Passes("Mein Spiel ist asynchron: https://github.com/VoxPopuliTeam/Vox-Populi/issues", "another language");
	Passes("I scheduled a forced resync. Next turn, the session will be reloaded.", "the resync line");
	Passes("TXT_KEY_VP_MP_WARNING_DESYNC", "the key itself");
	Passes("", "an empty text");
	Passes(" \r\n\t ", "spaces only are passed as they came");
	Passes("gg \xC3\xA4\xFF", "bytes above 127");
	Passes(std::string(100000, 'x'), "a long text");
	Passes(words, "VP64's own words are not touched again");

	const Out n = Send(NULL, 0, 1, 2);
	Check(!n.changed && n.same, "a null text is left to the generated call");
	Check(!Send(vp551.data(), (uint32_t)vp551.size(), 1, 2, 4).changed, "arguments cut short are left to the generated call");

	printf("desync_line_unit: %d/%d checks passed\n", g_pass, g_pass + g_fail);
	return g_fail ? 1 : 0;
}
