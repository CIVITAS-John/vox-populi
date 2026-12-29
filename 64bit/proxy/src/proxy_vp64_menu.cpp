// proxy_vp64_menu.cpp - the in-game options menu's way into the proxy (ticket 5734). Hand-written, 2026-12-18.
// SPDX-License-Identifier: GPL-3.0-or-later
// Header, rules and how it is reached: proxy_vp64_menu.h. Contract: research/06-tooling-and-workflows/live-options.md 4.2.
// Toolchain: clang-cl -m32 with the VC9 headers (no C++11 library), and MSVC for the ASan test (proxy/tests/vp64_menu/).
#include "proxy_vp64_menu.h"
#include "vp64_presets.h"   // ticket 6111
#include "proxy_livereload.h"   // SetNextFrame: the frame hook this file is chained to
#include "proxy_options.h"      // LiveOptionsSet, LiveOptionsValues, OptionsMenuSource
#include "proxy_live_apply.h"   // ProxyLive::NetworkGame, RunningGameValue, RefusedInProcess
#include "proxy_u8.h"
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

extern "C" {
#include "lua.h"
#include "lauxlib.h"
}

namespace ProxyRtInt
{
void Log(const char* fmt, ...);  // proxy_rt.cpp (declared here, as proxy_options.cpp does: no generated header)
}

// ================================================================================================ the model
// The rules are those of tools/installer/options_schema.py (its header); each function names the one it follows there.
namespace ProxyVp64Menu
{
namespace
{
bool IsDigit(char c) { return c >= '0' && c <= '9'; }
bool IsLetter(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
bool IsWord(char c) { return IsLetter(c) || IsDigit(c) || c == '_'; }
bool IsBlank(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }

std::string Strip(const std::string& s)
{
	size_t a = 0, b = s.size();
	while (a < b && IsBlank(s[a])) ++a;
	while (b > a && IsBlank(s[b - 1])) --b;
	return s.substr(a, b - a);
}

// ' '.join(s.split())
std::string OneSpaced(const std::string& s)
{
	std::string out;
	bool gap = false;
	for (size_t i = 0; i < s.size(); ++i)
	{
		if (IsBlank(s[i]))
		{
			gap = true;
			continue;
		}
		if (gap && !out.empty()) out += ' ';
		gap = false;
		out += s[i];
	}
	return out;
}

void Split(const std::string& s, const char* sep, std::vector<std::string>* out)
{
	out->clear();
	const size_t n = strlen(sep);
	size_t a = 0;
	for (;;)
	{
		const size_t p = s.find(sep, a);
		out->push_back(s.substr(a, p == std::string::npos ? std::string::npos : p - a));
		if (p == std::string::npos) return;
		a = p + n;
	}
}

// "-?\d{1,9}" at `at`; moves it behind the number.
bool Number(const std::string& s, size_t* at, int* value)
{
	size_t i = *at;
	const bool minus = i < s.size() && s[i] == '-';
	if (minus) ++i;
	const size_t first = i;
	int v = 0;
	while (i < s.size() && IsDigit(s[i]) && i - first < 9) v = v * 10 + (s[i++] - '0');
	if (i == first) return false;
	*value = minus ? -v : v;
	*at = i;
	return true;
}

bool Literal(const std::string& s, size_t* at, const char* text)
{
	const size_t n = strlen(text);
	if (s.compare(*at, n, text) != 0) return false;
	*at += n;
	return true;
}

// "<n> = " or "<a> to <b> = " at `at`; *rest = where the text begins (VALUE_RE, ONE_LINE_NEXT_RE).
bool ValueHead(const std::string& s, size_t at, int* lo, int* hi, size_t* rest)
{
	if (!Number(s, &at, lo)) return false;
	*hi = *lo;
	size_t to = at;
	int b = 0;
	if (Literal(s, &to, " to ") && Number(s, &to, &b) && Literal(s, &to, " = "))
	{
		*hi = b;
		*rest = to;
		return true;
	}
	if (!Literal(s, &at, " = ")) return false;
	*rest = at;
	return true;
}

// first_clause: the text up to its first ": " or ". ", without closing periods.
std::string FirstClause(const std::string& text)
{
	std::string t = OneSpaced(text);
	const size_t a = t.find(": "), b = t.find(". ");
	const size_t cut = a < b ? a : b;   // npos is the largest
	if (cut != std::string::npos) t.erase(cut);
	while (!t.empty() && t[t.size() - 1] == '.') t.erase(t.size() - 1);
	return Strip(t);
}

// value_lines: the help's value lines "  <n> = ..." and "  <a> to <b> = ..." with their continuation lines (indented by
// three or more), also the one-line form "  0 = off (default). 1 = on ...". `other` = the help's other lines, an empty
// string where value lines stood between two of them.
void ValueLines(const char* help, std::vector<Choice>* vals, std::vector<std::string>* other)
{
	vals->clear();
	other->clear();
	std::vector<std::string> lines;
	Split(help, "\n", &lines);
	bool open = false;   // the last value takes continuation lines
	for (size_t i = 0; i < lines.size(); ++i)
	{
		const std::string& ln = lines[i];
		Choice c;
		size_t rest = 0;
		if (ln.compare(0, 2, "  ") == 0 && ValueHead(ln, 2, &c.from, &c.to, &rest))
		{
			std::string txt = ln.substr(rest);
			for (;;)   // the one-line form
			{
				size_t k = 0;
				int lo = 0, hi = 0;
				for (; k + 1 < txt.size(); ++k)
					if (txt[k] == '.' && txt[k + 1] == ' ' && ValueHead(txt, k + 2, &lo, &hi, &rest)) break;
				if (k + 1 >= txt.size()) break;
				c.full = txt.substr(0, k + 1);
				vals->push_back(c);
				c.from = lo;
				c.to = hi;
				txt = txt.substr(rest);
			}
			c.full = txt;
			vals->push_back(c);
			open = true;
		}
		else if (open && ln.compare(0, 3, "   ") == 0 && !Strip(ln).empty())
			vals->back().full += " " + Strip(ln);
		else
		{
			if (open) other->push_back(std::string());
			open = false;
			other->push_back(ln);
		}
	}
	for (size_t i = 0; i < vals->size(); ++i)
	{
		(*vals)[i].text = FirstClause((*vals)[i].full);
		(*vals)[i].full = Strip((*vals)[i].full);
	}
}

// covers: the value lines give every value of lo..hi exactly once.
bool Covers(const std::vector<Choice>& vals, int lo, int hi)
{
	int next = lo;
	for (size_t done = 0; done < vals.size(); ++done)
	{
		size_t k = 0;
		while (k < vals.size() && vals[k].from != next) ++k;
		if (k == vals.size() || vals[k].to < vals[k].from || vals[k].to > hi) return false;
		next = vals[k].to + 1;   // beyond hi: no value line may be left
	}
	return !vals.empty() && next == hi + 1;
}

// The help's lines (wrapped at about 90 characters) as paragraphs, one '\n' between two. A paragraph ends after a line
// that ends with '.' or ':', before a line indented by exactly two (a list), and where value lines stood.
std::string Paragraphs(const std::vector<std::string>& lines)
{
	std::string out;
	bool fresh = true;
	for (size_t i = 0; i < lines.size(); ++i)
	{
		const std::string t = Strip(lines[i]);
		if (t.empty())
		{
			fresh = true;
			continue;
		}
		const bool item = lines[i].size() > 2 && lines[i].compare(0, 2, "  ") == 0 && lines[i][2] != ' ';
		if (!out.empty()) out += (fresh || item) ? "\n" : " ";
		out += t;
		const char last = t[t.size() - 1];
		fresh = last == '.' || last == ':';
	}
	return out;
}

// NEEDS_RE: the keys a help names as "needs <Key> = 1", in its order (any case of "needs", whole words).
void NeedsKeys(const char* help, std::vector<std::string>* keys)
{
	keys->clear();
	const std::string t = OneSpaced(help);
	for (size_t i = 0; i + 6 < t.size(); ++i)
	{
		if ((i > 0 && IsWord(t[i - 1])) || _strnicmp(t.c_str() + i, "needs ", 6) != 0) continue;
		size_t a = i + 6, b = a;
		if (!IsLetter(t[a])) continue;
		while (b < t.size() && IsWord(t[b])) ++b;
		size_t e = b;
		if (!Literal(t, &e, " = 1") || (e < t.size() && IsWord(t[e]))) continue;
		keys->push_back(t.substr(a, b - a));
		i = e - 1;
	}
}

// parse_ini: the default file's option blocks in its order: a block's last line "; <Key> = <n>" or '; <Key> = "<text>"'.
struct FileRow
{
	std::string section, key;
	bool isText;
};

bool OptionLine(const std::string& ln, std::string* key, bool* isText)
{
	if (ln.compare(0, 2, "; ") != 0 || ln.size() < 3 || !IsLetter(ln[2])) return false;
	size_t b = 2;
	while (b < ln.size() && IsWord(ln[b])) ++b;
	*key = ln.substr(2, b - 2);
	if (!Literal(ln, &b, " = ")) return false;
	int v = 0;
	size_t e = b;
	if (Number(ln, &e, &v) && e == ln.size())
	{
		*isText = false;
		return true;
	}
	*isText = true;
	return ln.size() >= b + 2 && ln[b] == '"' && ln.find('"', b + 1) == ln.size() - 1;
}

void FileRows(std::vector<FileRow>* rows)
{
	rows->clear();
	const size_t n = Vp64Opt::DefaultFileText(NULL, 0);
	std::string text(n + 1, '\0');
	Vp64Opt::DefaultFileText(&text[0], n + 1);
	text.resize(n);
	std::vector<std::string> lines;
	Split(text, "\r\n", &lines);
	lines.push_back(std::string());
	std::string section, last;
	for (size_t i = 0; i < lines.size(); ++i)
	{
		const std::string t = Strip(lines[i]);
		if (t.empty())
		{
			FileRow r;
			if (!last.empty() && OptionLine(last, &r.key, &r.isText))
			{
				r.section = section;
				rows->push_back(r);
			}
			last.clear();
		}
		else if (last.empty() && t[0] == '[' && t[t.size() - 1] == ']')
			section = Strip(t.substr(1, t.size() - 2));
		else
			last = lines[i];
	}
}

const char* CategoryName(unsigned char c)
{
	switch (c)
	{
	case Vp64Opt::kCatSwitch: return "switch";
	case Vp64Opt::kCatBugfix: return "bugfix";
	case Vp64Opt::kCatVisual: return "visual";
	case Vp64Opt::kCatGameplay: return "gameplay";
	}
	return NULL;
}

bool IsExtra(unsigned char c)
{
	return c == Vp64Opt::kCatBugfix || c == Vp64Opt::kCatVisual || c == Vp64Opt::kCatGameplay;
}

void Problem(std::string* why, const char* key, const char* what)
{
	if (!why->empty()) *why += "; ";
	*why += std::string(key) + ": " + what;
}

// The options `id` names as needed, nearest first, each followed by what it needs itself.
void AddNeeds(int id, std::vector<int>* out)
{
	std::vector<std::string> keys;
	NeedsKeys(Vp64Opt::Definition((Vp64Opt::Id)id).help, &keys);
	const size_t first = out->size();
	for (size_t i = 0; i < keys.size(); ++i)
	{
		const int n = Vp64Opt::FindKey(keys[i].c_str(), keys[i].size());
		bool known = n == (int)Vp64Opt::kCount || n == id;
		for (size_t k = 0; k < out->size(); ++k) known = known || (*out)[k] == n;
		if (!known) out->push_back(n);
	}
	const size_t last = out->size();
	for (size_t i = first; i < last; ++i) AddNeeds((*out)[i], out);   // ends: an id is added once
}

void FillWhole(int id, const std::vector<Shipped>& shipped, Record* r, std::string* why)
{
	const Vp64Opt::Def& d = Vp64Opt::Definition((Vp64Opt::Id)id);
	r->isText = false;
	r->id = id;
	r->kind = d.minValue == 0 && d.maxValue == 1 ? kCheck : kChoice;
	r->section = d.section;
	r->key = d.key;
	r->title = d.title ? d.title : d.key;
	r->defaultValue = r->shipped = d.defaultValue;
	r->minValue = d.minValue;
	r->maxValue = d.maxValue;
	r->defaultText = NULL;
	r->category = CategoryName(d.category);
	r->live = d.live;
	r->multiplayer = d.multiplayer;
	for (size_t i = 0; i < shipped.size(); ++i)
		if (shipped[i].id == id) r->shipped = shipped[i].value;
	r->changeable = id != (int)Vp64Opt::kServerRenderer;   // HELPER_OWNED: `vp64helper on` sets it to 1 with the patch
	if (!r->changeable) r->shipped = 1;
	std::vector<std::string> other;
	ValueLines(d.help, &r->choices, &other);
	if (Covers(r->choices, d.minValue, d.maxValue))
		r->help = Paragraphs(other);
	else
	{
		Problem(why, d.key, "its help's value lines do not cover its range once");
		r->choices.clear();
		Split(d.help, "\n", &other);
		r->help = Paragraphs(other);
	}
	AddNeeds(id, &r->needs);
}

void FillText(int id, Record* r)
{
	const Vp64Opt::TextDef& d = Vp64Opt::TextDefinition((Vp64Opt::TextId)id);
	r->isText = true;
	r->id = id;
	r->kind = kText;
	r->section = d.section;
	r->key = d.key;
	r->title = d.title ? d.title : d.key;
	r->defaultValue = r->shipped = r->minValue = r->maxValue = 0;
	r->defaultText = d.defaultValue;
	r->category = NULL;
	r->live = d.live;
	r->multiplayer = d.multiplayer;
	r->changeable = true;
	std::vector<std::string> lines;
	Split(d.help, "\n", &lines);
	r->help = Paragraphs(lines);
}

int IndexOf(const std::vector<Record>& rows, int id)
{
	for (size_t i = 0; i < rows.size(); ++i)
		if (!rows[i].isText && rows[i].id == id) return (int)i;
	return -1;
}

// build_page, "the tree": the index of the row r hangs under, -1 = its section's top.
int ParentOf(const std::vector<Record>& rows, const Record& r, std::string* why)
{
	if (r.isText) return -1;
	const Vp64Opt::Def& d = Vp64Opt::Definition((Vp64Opt::Id)r.id);
	if (d.category == Vp64Opt::kCatSwitch) return -1;
	int parent = -1;
	std::vector<std::string> keys;
	NeedsKeys(d.help, &keys);
	if (IsExtra(d.category) && d.needsKey && d.needsKey[0])
	{
		parent = IndexOf(rows, Vp64Opt::FindKey(d.needsKey, strlen(d.needsKey)));
		if (parent < 0) Problem(why, d.key, "the extra it needs is not in the list");
	}
	else if (IsExtra(d.category))
	{
		for (size_t i = 0; i < keys.size(); ++i)
		{
			const int k = IndexOf(rows, Vp64Opt::FindKey(keys[i].c_str(), keys[i].size()));
			if (k < 0 || Vp64Opt::Definition((Vp64Opt::Id)rows[k].id).category != Vp64Opt::kCatSwitch || k == parent) continue;
			if (parent >= 0) Problem(why, d.key, "its help names more than one category switch");
			else parent = k;
		}
		if (parent < 0) Problem(why, d.key, "its help names no category switch");
	}
	else
		for (size_t i = 0; i < keys.size() && parent < 0; ++i)
		{
			const int k = IndexOf(rows, Vp64Opt::FindKey(keys[i].c_str(), keys[i].size()));
			if (k >= 0 && rows[k].id != r.id && rows[k].kind == kCheck && strcmp(rows[k].section, r.section) == 0) parent = k;
		}
	if (parent >= 0 && rows[parent].kind != kCheck)
	{
		Problem(why, d.key, "the option it hangs under is no checkbox");
		parent = -1;
	}
	return parent;
}

// put(): row i, then its children in the file's order.
void Put(const std::vector<Record>& rows, size_t i, int parent, int depth, std::vector<Record>* list)
{
	const int at = (int)list->size();
	list->push_back(rows[i]);
	list->back().parent = parent;
	list->back().depth = depth;
	for (size_t k = 0; k < rows.size(); ++k)
		if (rows[k].parent == (int)i) Put(rows, k, at, depth + 1, list);
}
}  // namespace

bool BuildList(const std::vector<Shipped>& shipped, std::vector<Record>* list, std::string* why)
{
	list->clear();
	why->clear();
	std::vector<FileRow> file;
	FileRows(&file);
	std::vector<Record> rows;   // in the file's order
	std::vector<std::string> sections;
	for (size_t i = 0; i < file.size(); ++i)
	{
		const std::string& k = file[i].key;
		Record r;
		r.parent = -1;
		r.depth = 0;
		if (file[i].isText)
		{
			const Vp64Opt::TextId id = Vp64Opt::FindTextKey(k.c_str(), k.size());
			if (id == Vp64Opt::kTextCount)
			{
				Problem(why, k.c_str(), "the default file names a text option the table does not have");
				continue;
			}
			FillText((int)id, &r);
		}
		else
		{
			const Vp64Opt::Id id = Vp64Opt::FindKey(k.c_str(), k.size());
			if (id == Vp64Opt::kCount)
			{
				Problem(why, k.c_str(), "the default file names an option the table does not have");
				continue;
			}
			FillWhole((int)id, shipped, &r, why);
		}
		rows.push_back(r);
		size_t s = 0;
		while (s < sections.size() && sections[s] != r.section) ++s;
		if (s == sections.size()) sections.push_back(r.section);
	}
	for (int id = 0; id < (int)Vp64Opt::kCount; ++id)
	{
		const Vp64Opt::Def& d = Vp64Opt::Definition((Vp64Opt::Id)id);
		if (d.key[0] && !d.testOnly && IndexOf(rows, id) < 0) Problem(why, d.key, "the default file has no line for it");
	}
	for (size_t i = 0; i < rows.size(); ++i) rows[i].parent = ParentOf(rows, rows[i], why);
	for (size_t i = 0; i < rows.size(); ++i)   // no circle
	{
		int p = rows[i].parent;
		for (size_t n = 0; p >= 0 && n <= rows.size(); ++n) p = rows[p].parent;
		if (p < 0) continue;
		Problem(why, rows[i].key, "it hangs under itself");
		rows[i].parent = -1;
	}
	for (size_t s = 0; s < sections.size(); ++s)
		for (size_t i = 0; i < rows.size(); ++i)
			if (rows[i].parent < 0 && sections[s] == rows[i].section) Put(rows, i, -1, 0, list);
	return why->empty();
}

int EffectiveValue(const Vp64Opt::Options& o, const Record& r)
{
	const Vp64Opt::Id id = (Vp64Opt::Id)r.id;
	return IsExtra(Vp64Opt::Definition(id).category) ? Vp64Opt::Extra(o, id).value : o.value[id];
}

bool Differs(const Vp64Opt::Options& a, const Vp64Opt::Options& b, const Record& r)
{
	if (r.isText) return strcmp(a.text[r.id], b.text[r.id]) != 0;
	return EffectiveValue(a, r) != EffectiveValue(b, r);
}

bool LockedInNetworkGame(const Record& r) { return r.multiplayer != Vp64Opt::kMpPictureOnly; }

bool OffNow(const Vp64Opt::Options& o, const Record& r, Vp64Opt::Id* by)
{
	*by = Vp64Opt::kCount;
	if (r.isText) return false;
	const Vp64Opt::Def& d = Vp64Opt::Definition((Vp64Opt::Id)r.id);
	if (IsExtra(d.category))
	{
		int v = o.value[r.id];
		if (v == 0) v = d.maxValue >= 1 ? 1 : d.minValue;   // "could be set": as if it were on
		Vp64Opt::ExtraState need;
		const bool needs = d.needsKey && d.needsKey[0];
		if (needs) need = Vp64Opt::Extra(o, Vp64Opt::FindKey(d.needsKey, strlen(d.needsKey)));
		const Vp64Opt::ExtraState s = Vp64Opt::ExtraOf(d, v, needs ? &need : NULL, o);
		if (!s.on && (s.why == Vp64Opt::kExtraCategoryOff || s.why == Vp64Opt::kExtraNeedsOff) &&
		    s.decidedBy < Vp64Opt::kCount)
		{
			*by = s.decidedBy;
			return true;
		}
	}
	for (size_t i = 0; i < r.needs.size(); ++i)
		if (o.value[r.needs[i]] == 0)
		{
			*by = (Vp64Opt::Id)r.needs[i];
			return true;
		}
	return false;
}

// ================================================================================================ the Lua side
namespace
{
const char kMark[] = "VP64MenuOpened";   // in the InGame environment: true, then the screen's context

// Everything below belongs to the main thread (the frame hook's). The Lua functions check it (Here).
DWORD g_tid = 0;
const void* g_env = NULL;       // the environment looked at last (its address; the mark decides)
int g_frames = 0;               // frames since the last look
bool g_dead = false;            // the mark cannot be read or set: never again in this process
bool g_saidNoPack = false;
bool g_ready = false;           // g_list and g_source are filled
std::vector<Record> g_list;     // constant once filled
ProxyRtInt::MenuSource g_source;
Vp64Opt::Options g_atLoad;      // the values in force when the InGame environment in use was opened
bool g_retry = false;           // the screen asked for another raise
int g_try = 0;
int g_network = 1;              // the last answer (GetState's cache)
DWORD g_networkAt = 0;
bool g_networkKnown = false;
Stats g_stats;

struct Chain
{
	Chain() { ProxyLiveReload::SetNextFrame(OnFrame); }   // one store while the DLL loads
} g_chain;

void Say(bool loud, const char* fmt, ...)
{
	char b[1400];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, ap);
	va_end(ap);
	if (loud) ++g_stats.loud;
	ProxyRtInt::Log("menu: %s%s (ticket 5734)", loud ? "LOUD: " : "", b);
}

// ---- C++ work, no Lua call in here -----------------------------------------------------------------------------------

// Which value the running game uses for r, when that can differ from the one in force: the one place to change its source.
// Group E: the boot's. Group D: what the proxy's own step before the load took (ProxyLive::RunningGameValue, ticket 5732),
// for the options that step owns; for the others the values when this game's InGame environment was opened, the first
// frame after the start or the load (a file changed by hand between the load's read of an option and that frame is not
// seen [I]). NULL: the option acts in the running game.
const Vp64Opt::Options* RunningGame(const Record& r)
{
	if (r.live == Vp64Opt::kLiveNextStart) return &g_source.boot;
	if (r.live != Vp64Opt::kLiveNextLoad) return NULL;
	int v = 0;
	if (!r.isText && ProxyLive::RunningGameValue((Vp64Opt::Id)r.id, &v)) g_atLoad.value[r.id] = v;
	return &g_atLoad;
}

RefusedFn g_refusedForTest = NULL;

// Which value of option `key` the running game refused: ProxyLive::RefusedInProcess (ticket 5731). No exception leaves it
// (GetState calls it between two Lua calls): out of memory = no refusal is shown this time.
bool RefusedByGame(const char* key, Refused* out)
{
	memset(out, 0, sizeof(*out));
	if (g_refusedForTest) return g_refusedForTest(key, out);
	try
	{
		const Vp64Opt::Id id = Vp64Opt::FindKey(key, strlen(key));
		std::string why, report;
		if (id == Vp64Opt::kCount || !ProxyLive::RefusedInProcess(id, &out->value, &why, &report)) return false;
		_snprintf_s(out->why, sizeof(out->why), _TRUNCATE, "%s", why.c_str());
		_snprintf_s(out->report, sizeof(out->report), _TRUNCATE, "%s", report.c_str());
		return true;
	}
	catch (...)
	{
		return false;
	}
}

struct NowState
{
	Vp64Opt::Options now;
	unsigned revision;
	int network;  // 1, 0, -1 = it could not be told
};

int AskNetwork(bool cached)
{
	const DWORD t = GetTickCount();
	if (!cached || !g_networkKnown || t - g_networkAt >= (DWORD)kNetworkCacheMs)
	{
		++g_stats.networkAsked;
		try
		{
			g_network = ProxyLive::NetworkGame();
		}
		catch (...)
		{
			g_network = -1;
		}
		g_networkAt = t;
		g_networkKnown = true;
	}
	return g_network;
}

void Now(NowState* s)
{
	ProxyRtInt::LiveOptionsValues(&s->now, &s->revision);
	s->network = AskNetwork(true);
}

enum { kWhyCap = 700 };

// Set, after the arguments' types were read. text NULL: the number n. False: *why is a sentence for the player.
bool SetValueInner(const char* key, size_t keyLen, const char* text, size_t textLen, double n, char* why)
{
	const Record* r = NULL;
	for (size_t i = 0; i < g_list.size() && !r; ++i)
		if (strlen(g_list[i].key) == keyLen && _stricmp(g_list[i].key, key) == 0) r = &g_list[i];
	if (!r)
	{
		_snprintf_s(why, kWhyCap, _TRUNCATE, "This version of the patch has no option \"%.64s\" that the menu can change.", key);
		return false;
	}
	if (!r->changeable)
	{
		strcpy_s(why, kWhyCap, "The installer sets this option with the patch; it cannot be changed here.");
		return false;
	}
	std::string value;
	if (r->isText)
	{
		const char* bad = NULL;
		if (!text)
		{
			strcpy_s(why, kWhyCap, "This option takes a text.");
			return false;
		}
		if (!Vp64Opt::TextValueValid(text, textLen, &bad))
		{
			_snprintf_s(why, kWhyCap, _TRUNCATE, "The text cannot be used: %s.", bad ? bad : "not valid");
			return false;
		}
		if (memchr(text, '"', textLen))
		{
			strcpy_s(why, kWhyCap, "The text cannot hold a double quote.");
			return false;
		}
		value.assign(text, textLen);
	}
	else
	{
		if (text || n != n || n < -1e9 || n > 1e9 || n != (double)(int)n)
		{
			strcpy_s(why, kWhyCap, "This option takes a whole number.");
			return false;
		}
		if (n < r->minValue || n > r->maxValue)
		{
			_snprintf_s(why, kWhyCap, _TRUNCATE, "The value must be from %d to %d.", r->minValue, r->maxValue);
			return false;
		}
		Refused f;
		if (RefusedByGame(r->key, &f) && f.value == (int)n)
		{
			strcpy_s(why, kWhyCap, f.why);
			return false;
		}
		char b[16];
		_snprintf_s(b, sizeof(b), _TRUNCATE, "%d", (int)n);
		value = b;
	}
	if (LockedInNetworkGame(*r))
	{
		const int net = AskNetwork(false);
		if (net != 0)
		{
			strcpy_s(why, kWhyCap, net > 0 ? "This option is locked while a network or hot seat game runs: change it before such a game."
			                               : "The patch cannot tell whether a network game runs, so this option stays locked.");
			return false;
		}
	}
	std::string w;
	if (ProxyRtInt::LiveOptionsSet(r->key, value.c_str(), &w)) return true;
	_snprintf_s(why, kWhyCap, _TRUNCATE, "The options file was not changed: %s.", w.c_str());
	return false;
}

bool SetValue(const char* key, size_t keyLen, const char* text, size_t textLen, double n, char* why)
{
	why[0] = 0;
	bool ok = false;
	try
	{
		ok = SetValueInner(key, keyLen, text, textLen, n, why);
	}
	catch (...)
	{
		strcpy_s(why, kWhyCap, "The patch ran out of memory; nothing was changed.");
	}
	if (ok) ++g_stats.setOk; else ++g_stats.setRefused;
	if (!ok) Say(false, "Set(%.64s) refused: %s", key, why);
	return ok;
}

enum { kPathCap = 3 * 1024, kMaxForms = 3 };
struct Plan
{
	bool noPack;                        // no boot has named the pack's folder yet
	int forms;                          // 0: the screen's files are not there
	char path[kMaxForms][kPathCap];
};

void PrepareInner(Plan* p)
{
	ProxyRtInt::MenuSource src;
	ProxyRtInt::OptionsMenuSource(&src);
	if (src.packDir.empty())
	{
		p->noPack = true;
		return;
	}
	if (!g_ready)
	{
		std::vector<Shipped> set;
		for (size_t i = 0; i < src.set.size(); ++i)
		{
			const Shipped s = {src.set[i].id, src.set[i].value};
			set.push_back(s);
		}
		std::string why;
		if (!BuildList(set, &g_list, &why))
			Say(true, "the option table breaks a rule of the options page (the row sits at its section's top): %s", why.c_str());
		if (src.setState != 1)
			Say(false, "the release's option set %s is not used (%s): the menu offers the table's defaults as the shipped values",
			    src.setPath.c_str(), src.setWhy.c_str());
		g_ready = true;
	}
	g_source = src;
	unsigned revision = 0;
	ProxyRtInt::LiveOptionsValues(&g_atLoad, &revision);
	std::vector<std::string> forms;
	PathForms(g_source.packDir, &forms);
	const bool there = !forms.empty() && U8::IsFile(forms[0] + ".lua") && U8::IsFile(forms[0] + ".xml");
	if (!there)
	{
		Say(false, "no in-game options screen: %s\\" VP64MENU_FILE ".lua and .xml are not both there; the options file works as "
		    "before", g_source.packDir.c_str());
		return;
	}
	for (size_t i = 0; i < forms.size() && p->forms < kMaxForms; ++i)
		if (forms[i].size() < (size_t)kPathCap) strcpy_s(p->path[p->forms++], kPathCap, forms[i].c_str());
}

bool Prepare(Plan* p)
{
	memset(p, 0, sizeof(*p));
	try
	{
		PrepareInner(p);
		return true;
	}
	catch (...)
	{
		p->forms = 0;
		return false;
	}
}

// ---- the table's functions (Lua C functions: plain data and references only) -----------------------------------------

// False: nil and the reason are pushed (the function returns 2).
bool Here(lua_State* L)
{
	if (GetCurrentThreadId() == g_tid && g_ready) return true;
	lua_pushnil(L);
	lua_pushstring(L, GetCurrentThreadId() == g_tid ? "not_ready" : "not_ui_thread");
	return false;
}

void PutInt(lua_State* L, const char* name, int v)
{
	lua_pushinteger(L, v);
	lua_setfield(L, -2, name);
}

void PutStr(lua_State* L, const char* name, const char* s)
{
	lua_pushstring(L, s);   // NULL pushes nil: the field stays absent
	lua_setfield(L, -2, name);
}

const char* KindName(Kind k) { return k == kCheck ? "check" : k == kChoice ? "choice" : "text"; }

const char* MpName(unsigned char mp)
{
	return mp == Vp64Opt::kMpMustMatch ? "match" : mp == Vp64Opt::kMpPictureOnly ? "picture" : "unknown";
}

int FnGetList(lua_State* L)
{
	if (!Here(L)) return 2;
	lua_settop(L, 0);
	lua_createtable(L, (int)g_list.size(), 0);
	for (size_t i = 0; i < g_list.size(); ++i)
	{
		const Record& r = g_list[i];
		lua_createtable(L, 0, 18);
		PutStr(L, "key", r.key);
		PutStr(L, "section", r.section);
		PutStr(L, "title", r.title);
		lua_pushlstring(L, r.help.data(), r.help.size());
		lua_setfield(L, -2, "help");
		PutStr(L, "kind", KindName(r.kind));
		if (r.isText)
		{
			PutStr(L, "default", r.defaultText);
			PutStr(L, "shipped", r.defaultText);
			PutInt(L, "maxbytes", Vp64Opt::kMaxTextBytes);
		}
		else
		{
			PutInt(L, "default", r.defaultValue);
			PutInt(L, "shipped", r.shipped);
			PutInt(L, "min", r.minValue);
			PutInt(L, "max", r.maxValue);
			lua_createtable(L, (int)r.choices.size(), 0);
			for (size_t k = 0; k < r.choices.size(); ++k)
			{
				const Choice& c = r.choices[k];
				lua_createtable(L, 0, 4);
				PutInt(L, "from", c.from);
				PutInt(L, "to", c.to);
				PutStr(L, "text", c.text.c_str());
				PutStr(L, "full", c.full.c_str());
				lua_rawseti(L, -2, (int)k + 1);
			}
			lua_setfield(L, -2, "choices");
		}
		PutStr(L, "category", r.category);
		PutStr(L, "parent", r.parent >= 0 ? g_list[r.parent].key : NULL);
		PutInt(L, "depth", r.depth);
		PutStr(L, "group", Vp64Opt::LiveGroupLetter(r.live));
		PutStr(L, "mp", MpName(r.multiplayer));
		lua_pushboolean(L, r.changeable ? 1 : 0);
		lua_setfield(L, -2, "changeable");
		lua_rawseti(L, -2, (int)i + 1);
	}
	return 1;
}

int FnGetRevision(lua_State* L)
{
	if (!Here(L)) return 2;
	Vp64Opt::Options o;
	unsigned revision = 0;
	ProxyRtInt::LiveOptionsValues(&o, &revision);
	lua_pushnumber(L, (lua_Number)revision);
	lua_pushnumber(L, (lua_Number)ProxyLive::NotInEffectMark());   // ticket 5834
	return 2;
}

void PushValue(lua_State* L, const Vp64Opt::Options& o, const Record& r, bool effective)
{
	if (r.isText)
		lua_pushstring(L, o.text[r.id]);
	else
		lua_pushinteger(L, effective ? EffectiveValue(o, r) : o.value[r.id]);
}

int FnGetState(lua_State* L)
{
	if (!Here(L)) return 2;
	NowState s;
	Now(&s);
	lua_settop(L, 0);
	lua_createtable(L, 0, 8);
	lua_pushnumber(L, (lua_Number)s.revision);
	lua_setfield(L, 1, "revision");
	lua_pushboolean(L, s.network != 0 ? 1 : 0);
	lua_setfield(L, 1, "network");
	lua_createtable(L, 0, (int)g_list.size());   // 2 values
	lua_newtable(L);                             // 3 running
	lua_newtable(L);                             // 4 off
	lua_newtable(L);                             // 5 waits
	lua_newtable(L);                             // 6 refused
	lua_newtable(L);                             // 7 ineffect (ticket 5834)
	for (size_t i = 0; i < g_list.size(); ++i)
	{
		const Record& r = g_list[i];
		PushValue(L, s.now, r, false);
		lua_setfield(L, 2, r.key);
		const Vp64Opt::Options* running = RunningGame(r);
		if (running && Differs(s.now, *running, r))
		{
			PushValue(L, *running, r, true);
			lua_setfield(L, 3, r.key);
			lua_pushstring(L, r.live == Vp64Opt::kLiveNextLoad ? "load" : "start");
			lua_setfield(L, 5, r.key);
		}
		Vp64Opt::Id by = Vp64Opt::kCount;
		const bool off = OffNow(s.now, r, &by);
		if (off)
		{
			const Vp64Opt::Def& d = Vp64Opt::Definition(by);
			lua_createtable(L, 0, 2);
			PutStr(L, "why", d.category == Vp64Opt::kCatSwitch ? "switch" : "needs");
			PutStr(L, "by", d.key);
			lua_setfield(L, 4, r.key);
		}
		Refused f;
		if (!r.isText && RefusedByGame(r.key, &f))
		{
			lua_createtable(L, 0, 3);
			PutInt(L, "value", f.value);
			PutStr(L, "why", f.why);
			PutStr(L, "report", f.report[0] ? f.report : NULL);
			lua_setfield(L, 6, r.key);
		}
		ProxyLive::Ineffect e;
		char text[Vp64Opt::kMaxTextBytes + 1];
		if (r.isText && ProxyLive::TextNotInEffect((Vp64Opt::TextId)r.id, s.now, text, sizeof(text), &e))   // ticket 5936
		{
			lua_createtable(L, 0, 3);
			PutStr(L, "running", text);
			PutStr(L, "ends", "start");
			PutStr(L, "why", e.why);
			lua_setfield(L, 7, r.key);
		}
		if (!r.isText && !off && ProxyLive::NotInEffect((Vp64Opt::Id)r.id, s.now, &e))
		{
			lua_createtable(L, 0, 3);
			PutInt(L, "running", e.running);
			PutStr(L, "ends", e.ends == ProxyLive::kEndsItself ? "itself" : "start");
			PutStr(L, "why", e.why);
			lua_setfield(L, 7, r.key);
		}
	}
	lua_setfield(L, 1, "ineffect");
	lua_setfield(L, 1, "refused");
	lua_setfield(L, 1, "waits");
	lua_setfield(L, 1, "off");
	lua_setfield(L, 1, "running");
	lua_setfield(L, 1, "values");
	return 1;
}

int FnSet(lua_State* L)
{
	if (!Here(L)) return 2;
	char why[kWhyCap];
	bool ok = false;
	const int kind = lua_type(L, 2);
	if (lua_type(L, 1) != LUA_TSTRING)
		strcpy_s(why, sizeof(why), "The menu named no option.");
	else if (kind != LUA_TNUMBER && kind != LUA_TSTRING)
		strcpy_s(why, sizeof(why), "An option takes a number or a text.");
	else
	{
		size_t keyLen = 0, textLen = 0;
		const char* key = lua_tolstring(L, 1, &keyLen);
		const char* text = kind == LUA_TSTRING ? lua_tolstring(L, 2, &textLen) : NULL;
		ok = SetValue(key, keyLen, text, textLen, text ? 0.0 : (double)lua_tonumber(L, 2), why);
	}
	lua_pushboolean(L, ok ? 1 : 0);
	if (ok) return 1;
	lua_pushstring(L, why);
	return 2;
}

// Ticket 6111: the presets in the menu's order, {id, name, text, values = {key = number}}. A key a preset leaves alone, and one this
// list does not offer or cannot change, is not in its values. The screen applies one through Set, key by key.
int FnGetPresets(lua_State* L)
{
	if (!Here(L)) return 2;
	lua_settop(L, 0);
	lua_createtable(L, Vp64Opt::kPresetCount, 0);
	for (int p = 0; p < Vp64Opt::kPresetCount; ++p)
	{
		const Vp64Opt::Preset& preset = Vp64Opt::kPresets[p];
		lua_createtable(L, 0, 4);
		PutStr(L, "id", preset.id);
		PutStr(L, "name", preset.name);
		PutStr(L, "text", preset.text);
		lua_createtable(L, 0, Vp64Opt::kPresetRowCount);
		for (int i = 0; i < Vp64Opt::kPresetRowCount; ++i)
		{
			const Vp64Opt::PresetRow& row = Vp64Opt::kPresetRows[i];
			if (row.value[p] == Vp64Opt::kKeep) continue;
			for (size_t k = 0; k < g_list.size(); ++k)
				if (!g_list[k].isText && g_list[k].changeable && strcmp(g_list[k].key, row.key) == 0)
				{
					PutInt(L, row.key, row.value[p]);
					break;
				}
		}
		lua_setfield(L, -2, "values");
		lua_rawseti(L, -2, p + 1);
	}
	return 1;
}

void PushTable(lua_State* L)
{
	static const luaL_Reg kFuncs[] = {
	    {"GetList", FnGetList}, {"GetRevision", FnGetRevision}, {"GetState", FnGetState}, {"Set", FnSet},
	    {"GetPresets", FnGetPresets}};
	lua_createtable(L, 0, 7);
	PutInt(L, "Contract", kContract);
	PutStr(L, "File", g_source.file.c_str());
	for (size_t i = 0; i < sizeof(kFuncs) / sizeof(kFuncs[0]); ++i)
	{
		lua_pushcfunction(L, kFuncs[i].func);
		lua_setfield(L, -2, kFuncs[i].name);
	}
}

// ---- the opening (bodies run under lua_cpcall; LUA_ENVIRONINDEX is the InGame context's environment) ------------------

int MarkBody(lua_State* L)
{
	bool* marked = (bool*)lua_touserdata(L, 1);
	lua_pushstring(L, kMark);
	lua_rawget(L, LUA_ENVIRONINDEX);
	*marked = lua_toboolean(L, -1) != 0;
	return 0;
}

int SetBody(lua_State* L)
{
	lua_pushstring(L, kMark);
	lua_pushboolean(L, 1);
	lua_rawset(L, LUA_ENVIRONINDEX);
	lua_pushstring(L, "VP64");
	PushTable(L);
	lua_rawset(L, LUA_ENVIRONINDEX);
	return 0;
}

struct LoadCall
{
	const char* path;
	const char* missing;  // what was not there, NULL = the call was made
	bool context;         // it returned something
};

int LoadBody(lua_State* L)
{
	LoadCall* c = (LoadCall*)lua_touserdata(L, 1);
	c->missing = "ContextPtr";
	lua_getfield(L, LUA_ENVIRONINDEX, "ContextPtr");
	if (lua_isnil(L, -1)) return 0;
	c->missing = "ContextPtr:LoadNewContext";
	lua_getfield(L, -1, "LoadNewContext");
	if (lua_isnil(L, -1)) return 0;
	c->missing = NULL;
	lua_insert(L, -2);
	lua_pushstring(L, c->path);
	lua_call(L, 2, 1);
	c->context = lua_toboolean(L, -1) != 0;
	if (!c->context) return 0;
	lua_pushstring(L, kMark);   // the context is kept with the mark, as the game's own InGame.lua keeps its add-ins' contexts
	lua_insert(L, -2);
	lua_rawset(L, LUA_ENVIRONINDEX);
	return 0;
}

struct AttachCall
{
	int n;           // rec.try
	bool answered;   // the screen filled rec
	bool ok, gamemenu, options, retry;
	char err[300];
};

bool RecBool(lua_State* L, const char* name, bool* answered)
{
	lua_getfield(L, 2, name);
	const bool v = lua_toboolean(L, -1) != 0;
	if (!lua_isnil(L, -1)) *answered = true;
	lua_pop(L, 1);
	return v;
}

int AttachBody(lua_State* L)
{
	AttachCall* c = (AttachCall*)lua_touserdata(L, 1);
	lua_newtable(L);   // 2: rec
	PutInt(L, "try", c->n);
	lua_getfield(L, LUA_ENVIRONINDEX, "LuaEvents");
	lua_getfield(L, -1, "VP64MenuAttach");
	lua_pushstring(L, "VP64");
	lua_rawget(L, LUA_ENVIRONINDEX);
	if (!lua_istable(L, -1))   // another script put something else there
	{
		lua_pop(L, 1);
		PushTable(L);
	}
	lua_pushvalue(L, 2);
	lua_call(L, 2, 0);
	c->ok = RecBool(L, "ok", &c->answered);
	c->gamemenu = RecBool(L, "gamemenu", &c->answered);
	c->options = RecBool(L, "options", &c->answered);
	c->retry = RecBool(L, "retry", &c->answered);
	lua_getfield(L, 2, "err");
	if (lua_type(L, -1) == LUA_TSTRING)
	{
		c->answered = true;
		_snprintf_s(c->err, sizeof(c->err), _TRUNCATE, "%s", lua_tostring(L, -1));
	}
	return 0;
}

// lua_cpcall with the stack restored and the message copied. True when the body ended.
bool Protected(lua_State* L, lua_CFunction body, void* arg, char* err, size_t cap)
{
	err[0] = 0;
	const int top = lua_gettop(L);
	const int rc = lua_cpcall(L, body, arg);
	if (rc != 0)
		_snprintf_s(err, cap, _TRUNCATE, "%s", lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "a Lua error without a message");
	lua_settop(L, top);
	return rc == 0;
}

// One raise of LuaEvents.VP64MenuAttach. False: the screen did not answer at all (its Lua did not run or did not load).
bool Attach(lua_State* L)
{
	AttachCall c;
	memset(&c, 0, sizeof(c));
	c.n = ++g_try;
	++g_stats.raises;
	char err[300];
	g_retry = false;
	if (!Protected(L, AttachBody, &c, err, sizeof(err)))
	{
		Say(true, "LuaEvents.VP64MenuAttach raised an error (try %d): %s; no in-game options menu in this game, the options file "
		    "works as before", g_try, err);
		return true;
	}
	if (!c.answered) return false;
	if (c.ok)
	{
		++g_stats.attached;
		Say(false, "the options screen is attached (try %d)", g_try);
		return true;
	}
	if (c.retry && g_try <= kMaxRetries)
	{
		g_retry = true;
		return true;
	}
	Say(true, "the options screen is not attached after %d tries: Esc menu %s, Options screen %s%s%s; the options file works as "
	    "before", g_try, c.gamemenu ? "yes" : "no", c.options ? "yes" : "no", c.err[0] ? ": " : "", c.err);
	return true;
}

void Open(lua_State* L)
{
	static Plan plan;   // 9 KB: not on the EXE's stack
	char err[300];
	const bool prepared = Prepare(&plan);
	if (prepared && plan.noPack)
	{
		// The environment stays unmarked: looked at again every kEveryFrames frames, so a boot that comes later opens it.
		if (!g_saidNoPack) Say(false, "no boot has named the pack's folder yet: no in-game options screen");
		g_saidNoPack = true;
		return;
	}
	if (!Protected(L, SetBody, NULL, err, sizeof(err)))
	{
		g_dead = true;   // without the mark the screen would be opened again and again
		Say(true, "the InGame environment could not be marked: %s; no in-game options menu in this process", err);
		return;
	}
	++g_stats.opened;
	g_try = 0;
	g_retry = false;
	g_networkKnown = false;
	if (!prepared)
	{
		Say(true, "the option list could not be made (out of memory): no in-game options menu in this game");
		return;
	}
	for (int i = 0; i < plan.forms; ++i)
	{
		LoadCall c = {plan.path[i], NULL, false};
		++g_stats.loads;
		Say(false, "LoadNewContext(%s)%s", plan.path[i], i ? ": the screen did not answer under the form before, another is tried" : "");
		if (!Protected(L, LoadBody, &c, err, sizeof(err)))
		{
			Say(true, "ContextPtr:LoadNewContext raised an error: %s", err);
			continue;
		}
		if (c.missing)
		{
			Say(true, "the InGame environment has no %s: no in-game options menu in this game", c.missing);
			return;
		}
		g_try = 0;
		if (Attach(L)) return;
		Say(false, "the screen did not answer LuaEvents.VP64MenuAttach (LoadNewContext returned %s)", c.context ? "a context" : "nothing");
	}
	if (plan.forms)
		Say(true, "the options screen did not load (the game's Lua.log may say why): no in-game options menu in this game, the "
		    "options file works as before");
}
}  // namespace

// What is known about the encoding (2026-12-18): the pack's folder is UTF-8 here (ticket 0920). The game's own InGame.lua
// hands LoadNewContext what Modding.GetEvaluatedFilePath gives, from the mods database (SQLite: UTF-8) [I: the EXE's
// conversion of neither was traced], so UTF-8 comes first. Should the engine read the path in the system's code page, the
// screen does not answer, and that form is tried next, then the folder's short 8.3 name when it is plain ASCII. The log
// names every form that was tried; the first one is right for an ASCII path, where all are the same bytes.
void PathForms(const std::string& packDirU8, std::vector<std::string>* forms)
{
	forms->clear();
	const std::wstring given = U8::Wide(packDirU8 + "\\" VP64MENU_FILE);
	std::vector<wchar_t> full(4096);
	const DWORD n = GetFullPathNameW(given.c_str(), (DWORD)full.size(), &full[0], NULL);   // backslashes, no ".."
	const std::wstring wide = n > 0 && n < full.size() ? std::wstring(&full[0], n) : given;
	forms->push_back(U8::FromWide(wide));
	bool ascii = true;
	for (size_t i = 0; i < wide.size(); ++i) ascii = ascii && wide[i] < 0x80;
	if (ascii) return;
	char acp[4096];
	BOOL lost = FALSE;
	const int m = GetACP() == CP_UTF8 ? 0 : WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, wide.c_str(), -1, acp, sizeof(acp),
	                                                            NULL, &lost);
	if (m > 0 && !lost) forms->push_back(acp);
	const size_t slash = wide.find_last_of(L'\\');
	if (slash == std::wstring::npos) return;
	const DWORD k = GetShortPathNameW(wide.substr(0, slash).c_str(), &full[0], (DWORD)full.size());
	if (k == 0 || k >= full.size()) return;
	std::string s;
	for (DWORD i = 0; i < k; ++i)
	{
		if (full[i] >= 0x80) return;   // no short names on that drive
		s += (char)full[i];
	}
	forms->push_back(s + "\\" VP64MENU_FILE);
}

void OnFrame(lua_State* L)
{
	const void* env = lua_topointer(L, LUA_ENVIRONINDEX);
	if (env == g_env && ++g_frames < kEveryFrames) return;   // a frame's whole cost once the screen is open
	g_frames = 0;
	if (g_dead) return;
	if (env != g_env) g_retry = false;
	g_env = env;
	g_tid = GetCurrentThreadId();
	bool marked = false;
	char err[300];
	if (!Protected(L, MarkBody, &marked, err, sizeof(err)))
	{
		g_dead = true;
		Say(true, "the InGame environment could not be read: %s; no in-game options menu in this process", err);
		return;
	}
	if (!marked)
		Open(L);
	else if (g_retry && !Attach(L))
		Say(true, "the options screen stopped answering at try %d: no in-game options menu in this game", g_try);
}

Stats GetStats() { return g_stats; }

void SetRefusedForTest(RefusedFn fn) { g_refusedForTest = fn; }

void ResetForTest()
{
	g_tid = 0;
	g_env = NULL;
	g_frames = 0;
	g_dead = g_saidNoPack = g_ready = g_retry = g_networkKnown = false;
	g_try = 0;
	g_list.clear();
	g_source = ProxyRtInt::MenuSource();
	g_atLoad.SetDefaults();
	memset(&g_stats, 0, sizeof(g_stats));
}
}  // namespace ProxyVp64Menu
