// savehead_unit.cpp - ticket 5997: a stand-in for the DLL's CvGame::Read over a save body's head, with the server's real
// srv_remote_savemods.cpp and srv_exe_crash.cpp behind its log. Run by test_savehead.py:
//   savehead_unit.exe <scenario> <new|old> <remote|direct> <run dir> <head file> [<second head file>]
// new: a DLL with upstream #13690 (its check and its texts, CvGame.cpp and CvGlobals.cpp of d3dd28603, GPL-3.0); old: without.
// remote: the server's end hook is set (a stand-in for SrvRemote::ReportAndExit); direct: none.
// Scenarios: load; mods (the DLL also reports a game data mismatch); shouted (the refusal in capitals with other spacing);
// early (the refusal's text before any load); alike (a line that begins like the refusal and ends nothing); repeat (the
// text twice); twice (a refused load whose process lives on, then a good one, then a renderer's end).
// SPDX-License-Identifier: GPL-3.0-or-later
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdexcept>
#include <string>
#include "common/sqlite_api.h"
#include "remote/srv_exe_crash.h"
#include "remote/srv_remote_savemods.h"
#include "srv_civ5save.h"

static std::string g_run;

void SrvLog(const char* szFormat, ...)
{
	char sz[8192];
	va_list v;
	va_start(v, szFormat);
	vsnprintf(sz, sizeof(sz), szFormat, v);
	va_end(v);
	printf("[log] %s\n", sz);
	fflush(stdout);
}
const char* SrvRunDir() { return g_run.c_str(); }
std::string SrvCfgStr(const char*, const char* szDefault) { return szDefault ? szDefault : ""; }
double SrvNow() { return 1.0; }
void SrvBuildIdText(char* out, size_t n) { _snprintf_s(out, n, _TRUNCATE, "build: savehead_unit"); }
// No mods database and no save folder here: neither is part of what is tested
const c5sqlite::Api& c5sqlite::Get()
{
	static Api a;
	a.why = "not in this test";
	return a;
}
Civ5SaveHeader::Civ5SaveHeader() {}
bool Civ5ReadFile(const char*, std::string&) { return false; }
bool Civ5Split(const std::string&, Civ5SaveParts&, std::string&) { return false; }
bool Civ5Inflate(const std::string&, const Civ5SaveParts&, std::string&, std::string&) { return false; }
bool Civ5ParseHeader(const std::string&, Civ5SaveHeader&, size_t&, std::string&) { return false; }

namespace
{
const int MAX_MAJOR_CIVS = 22;
const int SAVE_MAJOR_CIVS_TAG = 0x4D434300;
bool g_dies = true;       // the refusal ends the process
bool g_shouted = false;

void End(int code, const char* why)
{
	SrvExeCrash::WriteFatalRecord(code, why);
	printf("END %d\n", code);
	fflush(stdout);
	TerminateProcess(GetCurrentProcess(), (UINT)code);
	for(;;)
		Sleep(1000);
}

void CustomLog(const std::string& s) { SrvSaveMods::OnDllLog("CustomMods.log", s.c_str()); }

std::string BuildName(int n)
{
	if(n == 22)
		return "the standard version (22 major civilizations)";
	if(n == 43)
		return "the 43 Civ version (43 major civilizations)";
	char sz[80];
	snprintf(sz, sizeof(sz), "a version for %d major civilizations", n);
	return sz;
}

void ReportMismatch(int other)
{
	const std::string self = BuildName(MAX_MAJOR_CIVS);
	std::string s = "CvGlobals.cpp[2473]: ReportMajorCivCountMismatch - ";
	if(other < 0)
		s += "This save was made with an older version of the mod, which this game, running " + self +
		     ", cannot load.\n\nLoad the save with the version that made it. The game will now close.";
	else
		s += "This save was made with " + BuildName(other) + ", but this game runs " + self +
		     ", which cannot load it.\n\nLoad the save with the version that made it. The game will now close.";
	if(g_shouted)
	{
		std::string t;
		for(size_t i = 0; i < s.size(); ++i)
			t += s[i] == ' ' ? std::string("\n  ") : std::string(1, (char)toupper((unsigned char)s[i]));
		s = t;
	}
	CustomLog(s);
}

struct Stream
{
	const std::string& b;
	size_t pos;
	void Get(void* p, size_t n)
	{
		if(n > b.size() - pos)
			throw std::runtime_error("read past the end");
		memcpy(p, b.data() + pos, n);
		pos += n;
	}
};

// CvGame::Read's head. Returns the position where Serialize would begin.
size_t DllRead(const std::string& body, bool bNew, bool bMods)
{
	Stream s = {body, 0};
	unsigned int version = 0, len = 0;
	unsigned char hash[16];
	s.Get(&version, 4);
	s.Get(hash, 16);
	if(bMods)
		CustomLog("CvGame.cpp[11010]: CvGame::Read - WARNING - Save data hash mismatch! Save Hash = [0x1-0x2-0x3-0x4] Game "
		          "Hash = [0x5-0x6-0x7-0x8]");
	s.Get(&len, 4);
	if(len > 4096)
		throw std::runtime_error("bad string length");
	std::string v(len, '\0');
	if(len)
		s.Get(&v[0], len);
	CustomLog("CvGame.cpp[11016]: CvGame::Read - Savefile was generated from gamecore version " + v);
	if(bNew)
	{
		int field = 0;
		s.Get(&field, 4);
		const int count = (field & ~0xFF) == SAVE_MAJOR_CIVS_TAG ? (field & 0xFF) : -1;
		if(count != MAX_MAJOR_CIVS)
		{
			ReportMismatch(count);
			if(g_dies)
			{
				printf("DLL ENDS\n");
				fflush(stdout);
				TerminateProcess(GetCurrentProcess(), 1);
			}
		}
	}
	return s.pos;
}

std::string ReadAll(const char* p)
{
	std::string s;
	FILE* f = NULL;
	if(p && !fopen_s(&f, p, "rb") && f)
	{
		char b[4096];
		size_t n;
		while((n = fread(b, 1, sizeof(b), f)) > 0)
			s.append(b, n);
		fclose(f);
	}
	return s;
}

void Load(const std::string& body, bool bNew, bool bMods)
{
	SrvSaveMods::BeginLoad("test.Civ5Save", NULL, "Release-unit", body.substr(0, 4096));
	try
	{
		printf("LOADED at %zu\n", DllRead(body, bNew, bMods));
	}
	catch(const std::exception& e)   // SrvRt::OnCall's SaveReadThrew (ticket 5134)
	{
		End(2, (std::string("save-read: the DLL threw a C++ exception while reading the save (") + e.what() + ")").c_str());
	}
}
}  // namespace

int main(int argc, char** argv)
{
	if(argc < 6)
		return 9;
	const std::string what = argv[1];
	const bool bNew = !strcmp(argv[2], "new");
	g_run = argv[4];
	g_shouted = what == "shouted";
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	if(!strcmp(argv[3], "remote"))
		SrvSaveMods::SetEndHook(&End);
	const std::string body = ReadAll(argv[5]);
	if(what == "early")
		ReportMismatch(-1);
	else if(what == "alike")
	{
		SrvSaveMods::BeginLoad("test.Civ5Save", NULL, "Release-unit", body);
		CustomLog("CvGame.cpp[1]: CvGame::Read - This save was made with an older version of the mod; loading on");
	}
	else if(what == "repeat" || what == "twice")
	{
		g_dies = false;
		Load(body, bNew, false);
		if(what == "repeat")
			ReportMismatch(-1);
		else
		{
			Load(ReadAll(argc > 6 ? argv[6] : NULL), bNew, false);
			End(5, "ice: the render pass faulted");
		}
	}
	else
		Load(body, bNew, what == "mods");
	printf("DONE\n");
	return 0;
}
