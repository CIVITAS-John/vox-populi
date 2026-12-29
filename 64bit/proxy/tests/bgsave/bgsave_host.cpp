// bgsave_host.cpp - the stand-in EXE for proxy/src/proxy_bgsave.cpp's offline test (ticket 5641). Own code,
// GPL-3.0-or-later. Built by test_bgsave.py: clang-cl -m32, VC9 headers and libraries, /MD (MSVCR90.dll), linked with
// a zlib1.dll import library (zlib 1.2.3 built by the test), so that its import directory has what the EXE's has for a
// save: zlib1.dll!deflateInit_/deflate/deflateEnd, KERNEL32 CreateFileW/A, WriteFile, CloseHandle, MoveFileW,
// DeleteFileW/A, MSVCR90 _wfopen/fopen.
//
// It writes a save as the EXE does (research/03-dll-engine-boundary/cut-saves.md 2): the file created with
// GENERIC_READ|GENERIC_WRITE and CREATE_ALWAYS, the header and the pregame written raw, u32 2, then a compressing stream
// (deflateInit_ at the default level, version "1.2.3"; deflate(Z_NO_FLUSH) on each 4 KB write; a full 64 KiB output
// buffer goes out as u32 65536 and its bytes), the finish (Z_SYNC_FLUSH until done, deflateEnd, the rest as u32 n and n
// bytes), CloseHandle. The steps come from the command line, one per argument, fields separated by '|':
//
//   bgsave_host.exe --dll D --worker W --folder F [--folder F2] --key K [--wait-ms N] STEP...
//     configure | configure-fail | configure-self   ProxyBgSave::Configure on this image (expect on / expect off /
//                                                   on the DLL's own image: expect off, no zlib import)
//     save|DIR|NAME|HDR|PRE|BODY                    the save inside an active scope (the post-turn autosave)
//     stock|DIR|NAME|HDR|PRE|BODY                   the save outside any scope (stock)
//     savemid|DIR|NAME|HDR|PRE|BODY                 as save, with one Z_SYNC_FLUSH inside the stream (not the EXE's form)
//     savepause|DIR|NAME|HDR|PRE|BODY               as save, with 600 ms spent between two writes (the game's own work)
//     slow|WHAT|MS                                  a slow drive: the next `create`, `piece` (one 64 KB write) or `close`
//                                                   waits MS first; `each`: every 64 KB write does, until slow|each|0
//     limit|BYTES|US                                the rule alone: is a write of US microseconds for BYTES too slow
//     read|PATH|EXPECT                              CreateFileW read of the whole file, compared with EXPECT; prints ms
//     fopen|PATH|EXPECT                             the same through _wfopen "rb"
//     delete|PATH  movew|FROM|TO                    DeleteFileW, MoveFileW; print ms
//     idle|MS  sleep|MS  uninstall|MS  counters     wait for no job; sleep; Uninstall; print the counters
//     exit | crash                                  ExitProcess(0) / TerminateProcess(self, 3) at once
// Output: one line per step ("step <name>: ..."), the DLL's log lines ("log: ..."), "bgsave_host: done". The Python
// side checks everything. Exit 0 when every step ran (a check failure is the Python side's to see), 2 on bad usage.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "zlib.h"

namespace
{
typedef int(__cdecl* ConfigureFn)(const wchar_t*, const wchar_t*, const wchar_t*, int, HMODULE, char*, int);
typedef void*(__cdecl* ScopeBeginFn)(int);
typedef void(__cdecl* ScopeEndFn)(void*);
typedef int(__cdecl* WaitIdleFn)(DWORD);
typedef void(__cdecl* UninstallFn)(DWORD, char*, int);
typedef void(__cdecl* SetWaitFn)(DWORD);
typedef void(__cdecl* CountersFn)(char*, int);
typedef void(__cdecl* SlowFn)(int, int);
typedef int(__cdecl* TooSlowFn)(int, int, DWORD*);

ConfigureFn p_configure;
ScopeBeginFn p_begin;
ScopeEndFn p_end;
WaitIdleFn p_idle;
UninstallFn p_uninstall;
SetWaitFn p_setWait;
CountersFn p_counters, p_countersLine;
SlowFn p_slow;
TooSlowFn p_tooSlow;
HMODULE g_dll;

std::wstring W(const char* s)
{
	wchar_t buf[1024];
	MultiByteToWideChar(CP_UTF8, 0, s, -1, buf, 1024);
	return buf;
}

bool ReadAll(const char* path, std::string& out)
{
	FILE* f = NULL;
	if (fopen_s(&f, path, "rb") || !f) return false;
	out.clear();
	char buf[65536];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
	fclose(f);
	return true;
}

void Split(const char* arg, std::vector<std::string>& f)
{
	f.clear();
	std::string cur;
	for (const char* p = arg; *p; ++p)
	{
		if (*p == '|')
		{
			f.push_back(cur);
			cur.clear();
		}
		else
			cur += *p;
	}
	f.push_back(cur);
}

bool WriteRaw(HANDLE h, const void* p, DWORD n)
{
	DWORD w = 0;
	return WriteFile(h, p, n, &w, NULL) && w == n;
}

bool Piece(HANDLE h, const unsigned char* p, DWORD n)
{
	return WriteRaw(h, &n, 4) && WriteRaw(h, p, n);
}

// The EXE's way of writing a save (the header and pregame raw, then the compressing stream).
bool WriteSave(const std::wstring& path, const std::string& prefix, const std::string& body, std::string& why,
               bool midFlush = false, DWORD pauseMs = 0)
{
	HANDLE h = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
	{
		why = "CreateFileW failed";
		return false;
	}
	const unsigned int two = 2;
	bool ok = WriteRaw(h, prefix.data(), (DWORD)prefix.size()) && WriteRaw(h, &two, 4);
	z_stream z;
	memset(&z, 0, sizeof(z));
	if (ok && deflateInit_(&z, Z_DEFAULT_COMPRESSION, "1.2.3", (int)sizeof(z_stream)) != Z_OK)
	{
		why = "deflateInit_ failed";
		ok = false;
	}
	std::vector<unsigned char> out(65536);
	z.next_out = &out[0];
	z.avail_out = (uInt)out.size();
	for (size_t at = 0; ok && at < body.size();)
	{
		const size_t n = body.size() - at < 4096 ? body.size() - at : 4096;
		z.next_in = (Bytef*)body.data() + at;
		z.avail_in = (uInt)n;
		at += n;
		const bool flushHere = midFlush && at == n;   // savemid: one Z_SYNC_FLUSH after the first 4 KB
		while (ok && z.avail_in)
		{
			const int rc = deflate(&z, flushHere ? Z_SYNC_FLUSH : Z_NO_FLUSH);
			if (rc != Z_OK && rc != Z_BUF_ERROR) ok = false, why = "deflate failed";
			if (z.avail_out == 0)
			{
				ok = ok && Piece(h, &out[0], (DWORD)out.size());
				z.next_out = &out[0];
				z.avail_out = (uInt)out.size();
			}
		}
	}
	if (pauseMs) Sleep(pauseMs);
	for (bool done = false; ok && !done;)
	{
		const int rc = deflate(&z, Z_SYNC_FLUSH);
		if (rc != Z_OK && rc != Z_BUF_ERROR) ok = false, why = "deflate(Z_SYNC_FLUSH) failed";
		if (z.avail_out == 0)
		{
			ok = ok && Piece(h, &out[0], (DWORD)out.size());
			z.next_out = &out[0];
			z.avail_out = (uInt)out.size();
		}
		else
			done = true;
	}
	deflateEnd(&z);
	const DWORD rest = (DWORD)(out.size() - z.avail_out);
	if (ok && rest) ok = Piece(h, &out[0], rest);
	if (!CloseHandle(h)) ok = false, why = "CloseHandle failed";
	if (!ok && why.empty()) why = "a write failed";
	return ok;
}

// Touches the imports a save path does not call, so that the image imports them as the EXE does.
void TouchImports(bool never)
{
	if (!never) return;
	CreateFileA("nul", 0, 0, NULL, OPEN_EXISTING, 0, NULL);
	DeleteFileA("nul-never");
	FILE* f = fopen("nul-never", "rb");
	if (f) fclose(f);
}

void Counters(const char* step)
{
	char line[1200];
	p_counters(line, sizeof(line));
	printf("step %s: %s\n", step, line);
	p_countersLine(line, sizeof(line));
	printf("step %s: line %s\n", step, line);
}
}  // namespace

int main(int argc, char** argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	std::string dll, worker;
	std::vector<std::wstring> folders;
	int key = 1;
	int option = -1;
	int first = argc;
	DWORD waitMs = 15000;
	for (int i = 1; i < argc; ++i)
	{
		if (!strcmp(argv[i], "--dll") && i + 1 < argc) dll = argv[++i];
		else if (!strcmp(argv[i], "--worker") && i + 1 < argc) worker = argv[++i];
		else if (!strcmp(argv[i], "--folder") && i + 1 < argc) folders.push_back(W(argv[++i]));
		else if (!strcmp(argv[i], "--key") && i + 1 < argc) key = atoi(argv[++i]);
		else if (!strcmp(argv[i], "--option") && i + 1 < argc) option = atoi(argv[++i]);  // ticket 5645, with --key -1
		else if (!strcmp(argv[i], "--wait-ms") && i + 1 < argc) waitMs = (DWORD)atoi(argv[++i]);
		else if (!strcmp(argv[i], "--stored-save-repack"))
			return 1;   // the negative probe test: an exe without the verb
		else
		{
			first = i;
			break;
		}
	}
	TouchImports(argc > 1000);
	if (dll.empty()) return 2;
	g_dll = LoadLibraryW(W(dll.c_str()).c_str());
	if (!g_dll)
	{
		printf("bgsave_host: LoadLibrary failed (%lu)\n", GetLastError());
		return 2;
	}
	p_configure = (ConfigureFn)GetProcAddress(g_dll, "BgT_Configure");
	if (option >= 0)
	{
		typedef void(__cdecl * SetOptionFn)(int);
		SetOptionFn setOption = (SetOptionFn)GetProcAddress(g_dll, "BgT_SetOption");
		if (!setOption) return 2;
		setOption(option);
	}
	p_begin = (ScopeBeginFn)GetProcAddress(g_dll, "BgT_ScopeBegin");
	p_end = (ScopeEndFn)GetProcAddress(g_dll, "BgT_ScopeEnd");
	p_idle = (WaitIdleFn)GetProcAddress(g_dll, "BgT_WaitIdle");
	p_uninstall = (UninstallFn)GetProcAddress(g_dll, "BgT_Uninstall");
	p_setWait = (SetWaitFn)GetProcAddress(g_dll, "BgT_SetWaitMs");
	p_counters = (CountersFn)GetProcAddress(g_dll, "BgT_Counters");
	p_countersLine = (CountersFn)GetProcAddress(g_dll, "BgT_CountersLine");
	p_slow = (SlowFn)GetProcAddress(g_dll, "BgT_Slow");
	p_tooSlow = (TooSlowFn)GetProcAddress(g_dll, "BgT_TooSlow");
	if (!p_slow || !p_tooSlow || !p_configure || !p_begin || !p_end || !p_idle || !p_uninstall || !p_setWait || !p_counters || !p_countersLine) return 2;
	p_setWait(waitMs);
	const std::wstring f1 = folders.size() > 0 ? folders[0] : L"", f2 = folders.size() > 1 ? folders[1] : L"";
	for (int i = first; i < argc; ++i)
	{
		std::vector<std::string> f;
		Split(argv[i], f);
		const std::string& s = f[0];
		const DWORD t0 = GetTickCount();
		if (s == "configure" || s == "configure-fail" || s == "configure-self")
		{
			char line[800] = "";
			const HMODULE image = s == "configure-self" ? g_dll : GetModuleHandleW(NULL);
			const int on = p_configure(W(worker.c_str()).c_str(), f1.c_str(), f2.c_str(), key, image, line, sizeof(line));
			printf("step %s: %s in %lu ms: %s\n", s.c_str(), on ? "ON" : "OFF", GetTickCount() - t0, line);
		}
		else if ((s == "save" || s == "stock" || s == "savemid" || s == "savepause") && f.size() == 6)
		{
			std::string hdr, pre, body, why;
			if (!ReadAll(f[3].c_str(), hdr) || !ReadAll(f[4].c_str(), pre) || !ReadAll(f[5].c_str(), body))
			{
				printf("step %s: cannot read the inputs\n", s.c_str());
				continue;
			}
			const std::wstring path = W(f[1].c_str()) + L"\\" + W(f[2].c_str());
			void* scope = p_begin(s != "stock");
			const bool ok = WriteSave(path, hdr + pre, body, why, s == "savemid", s == "savepause" ? 600 : 0);
			p_end(scope);
			printf("step %s: %s %s in %lu ms%s%s\n", s.c_str(), f[2].c_str(), ok ? "written" : "FAILED", GetTickCount() - t0,
			       ok ? "" : ": ", why.c_str());
		}
		else if ((s == "read" || s == "fopen") && f.size() == 3)
		{
			std::string got, want;
			bool ok = false;
			if (s == "read")
			{
				HANDLE h = CreateFileW(W(f[1].c_str()).c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
				if (h != INVALID_HANDLE_VALUE)
				{
					char buf[65536];
					DWORD n = 0;
					while (ReadFile(h, buf, sizeof(buf), &n, NULL) && n) got.append(buf, n);
					CloseHandle(h);
					ok = true;
				}
			}
			else
			{
				FILE* fp = _wfopen(W(f[1].c_str()).c_str(), L"rb");
				if (fp)
				{
					char buf[65536];
					size_t n;
					while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) got.append(buf, n);
					fclose(fp);
					ok = true;
				}
			}
			const DWORD ms = GetTickCount() - t0;
			ReadAll(f[2].c_str(), want);
			printf("step %s: opened %d, %u bytes, %s the expected file, after %lu ms\n", s.c_str(), (int)ok, (unsigned)got.size(),
			       ok && got == want ? "EQUAL to" : "DIFFERENT from", ms);
		}
		else if (s == "delete" && f.size() == 2)
		{
			const BOOL ok = DeleteFileW(W(f[1].c_str()).c_str());
			printf("step delete: %d after %lu ms\n", (int)ok, GetTickCount() - t0);
		}
		else if (s == "movew" && f.size() == 3)
		{
			const BOOL ok = MoveFileW(W(f[1].c_str()).c_str(), W(f[2].c_str()).c_str());
			printf("step movew: %d after %lu ms\n", (int)ok, GetTickCount() - t0);
		}
		else if (s == "idle" && f.size() == 2)
			printf("step idle: %d after %lu ms\n", p_idle((DWORD)atoi(f[1].c_str())), GetTickCount() - t0);
		else if (s == "slow" && f.size() == 3)
		{
			const int what = f[1] == "create" ? 0 : f[1] == "piece" ? 1 : f[1] == "close" ? 2 : f[1] == "each" ? 3 : -1;
			p_slow(what, atoi(f[2].c_str()));
			printf("step slow: %s %s ms%s\n", f[1].c_str(), f[2].c_str(), what < 0 ? " UNKNOWN" : "");
		}
		else if (s == "limit" && f.size() == 3)
		{
			DWORD limit = 0;
			const int slow = p_tooSlow(atoi(f[2].c_str()), atoi(f[1].c_str()), &limit);
			printf("step limit: %s bytes %s us slow=%d limit=%lu\n", f[1].c_str(), f[2].c_str(), slow, limit);
		}
		else if (s == "sleep" && f.size() == 2)
			Sleep((DWORD)atoi(f[1].c_str()));
		else if (s == "uninstall" && f.size() == 2)
		{
			char line[1200];
			p_uninstall((DWORD)atoi(f[1].c_str()), line, sizeof(line));
			printf("step uninstall: after %lu ms: %s\n", GetTickCount() - t0, line);
		}
		else if (s == "counters")
			Counters("counters");
		else if (s == "exit")
		{
			printf("step exit: ExitProcess(0)\n");
			ExitProcess(0);
		}
		else if (s == "crash")
		{
			printf("step crash: TerminateProcess(self, 3)\n");
			TerminateProcess(GetCurrentProcess(), 3);
		}
		else
		{
			printf("bgsave_host: unknown step %s\n", argv[i]);
			return 2;
		}
	}
	printf("bgsave_host: done\n");
	return 0;
}
