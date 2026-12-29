// proxy_bgsave.cpp - the post-turn autosave compressed in the background (ticket 5641, R1). See proxy_bgsave.h.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Adapted from OberjarlMagnus's "VP64 Multithreaded AI" v0.1.0-beta (runtime/64bit/proxy/src/steam_autosave_trace.h,
// steam_background_capture.h, steam_background_job.h; research/08-performance/multithreaded-ai-port.md row R1). The
// import-slot walk and its checks, the capture of the save (file, codec, writes, close), the job's identity checks and
// the atomic replacement follow theirs; the per-path waits, the cancel, the drain and uninstall, the job thread holding a
// module reference instead of a pin, the orphan sweep, both EXE builds and both save folders, the hold mode and the
// counters are VP64's (mt-ai-c9.md section 2).
//
// No EXE code byte is read or written (D228): only import slots of the image, found by name in its import directory, each
// checked to hold the export's own address before it is changed (a slot another module changed is left alone).
// Toolchain: clang-cl -m32, VC9 headers (Windows SDK 6.0A), C++03 style, Win32 primitives; x86 only (slots are DWORDs).
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include "proxy_bgsave.h"
#include <windows.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

namespace ProxyRtInt  // proxy_rt_internal.h (declared here so that the offline test needs no generated header)
{
void Log(const char* fmt, ...);
}  // namespace ProxyRtInt

namespace
{
// ================================================================================================ constants
DWORD g_waitMs = 15000;                   // an EXE file call on the pending file waits at most this long for the job
const DWORD kChildDeadlineMs = 30000;     // the worker's limit (a huge late 43-civ save: about 1-2 s)
const DWORD kMaxStoredBytes = 73u * 1024u * 1024u;   // srv_save_repack.h kMaxFileBytes
const unsigned __int64 kMinFreeBytes = 576ull * 1024ull * 1024ull;   // the folder's free space to try at all
const DWORD kUninstallSettleMs = 5000;    // calls still inside a wrapper after the slots went back (then the image is pinned)
const DWORD kCancelSettleMs = 5000;       // a cancelled job closes its handles within this
// Ticket 5765: a stored save is worth its larger write only while the write costs the game thread less than the compression
// it saves. That gain was 262 ms for a stored file of 29.48 MB (Large T200 on a SATA SSD, mt-ai-c9.md sections 11 and 13.4)
// and grows with the file, so the limit is this rate. Never under kSlowFloorMs: 5761's worst cached write was 36.7 ms, and
// one hiccup on a small save must not switch a healthy drive off (the floor binds below 11.3 MB).
const DWORD kGainMs = 262, kGainBytes = 29480000, kSlowFloorMs = 100;
const wchar_t kTempPrefix[] = L"~vp64bg-";

// ================================================================================================ small helpers
struct KeepErrors
{
	DWORD lastError;
	int crtError;
	KeepErrors() : lastError(GetLastError()), crtError(errno) {}
	~KeepErrors()
	{
		errno = crtError;
		SetLastError(lastError);
	}
};

void Narrow(const wchar_t* w, char* out, size_t cap)
{
	if (!w || !WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)cap, NULL, NULL))
		_snprintf_s(out, cap, _TRUNCATE, "%s", "<unavailable>");
}

// ================================================================================================ state
int g_keyOverride = -1;
volatile LONG g_option = 0;  // ticket 5645: [Performance] BackgroundAutosave
volatile LONG g_state = 0;   // 0 not configured, 1 configuring, 2 on, 3 off (until Uninstall)
char g_stateWhy[300] = "not configured (no post-turn autosave with the key on yet)";
wchar_t g_folders[2][MAX_PATH];
int g_nFolders = 0;
wchar_t g_worker[MAX_PATH];
HMODULE g_image = NULL;

CRITICAL_SECTION g_gate;            // EXE mutations of an autosave path, the pending record, the publication
volatile LONG g_gateInit = 0;
volatile LONG g_inWrappers = 0;     // calls inside a wrapper (Uninstall waits for 0)
void PinSelf(const char* why);      // below: the image stays mapped for the process's life

struct Pending
{
	bool active;
	LONG cancel;
	wchar_t path[MAX_PATH];
	HANDLE child;        // the worker's job object while it runs (Drain may end it)
};
Pending g_pending = {false, 0, {0}, NULL};
HANDLE g_done = NULL;               // manual reset: set while no job is pending
volatile LONG g_pendingFlag = 0;    // a cheap read of g_pending.active
volatile LONG g_busy = 0;           // one job at a time (from Start to the job's end)
volatile LONG g_tempSerial = 0;
volatile LONG g_slow = 0;           // 5765: a stored save was written too slowly; until Uninstall the saves go the stock way

// counters
volatile LONG c_scopes = 0, c_stored = 0, c_published = 0, c_kept = 0, c_busy = 0, c_waits = 0, c_waitTimeouts = 0,
              c_cancelled = 0, c_orphans = 0, c_childFails = 0, c_waitMsTotal = 0, c_waitMsMax = 0, c_lastJobMs = 0,
              c_lastChildMs = 0, c_slowStock = 0, c_lastWriteMs = 0, c_maxWriteMs = 0;
char g_lastOutcome[300] = "none";

void Raise(volatile LONG* p, LONG v)
{
	LONG seen = *p;
	while (v > seen)
	{
		const LONG prev = InterlockedCompareExchange(p, v, seen);
		if (prev == seen) break;
		seen = prev;
	}
}

void GateInit()
{
	if (InterlockedCompareExchange(&g_gateInit, 1, 0) == 0)
	{
		InitializeCriticalSection(&g_gate);
		g_done = CreateEventW(NULL, TRUE, TRUE, NULL);
		InterlockedExchange(&g_gateInit, 2);
	}
	while (g_gateInit != 2) Sleep(0);
}

// ================================================================================================ paths
// A full path of a file directly in one of the autosave folders whose name starts with AutoSave_Post_ and ends in
// .Civ5Save; text[0] == 0 otherwise. Only while the module is on.
struct Path
{
	wchar_t text[MAX_PATH];
	explicit Path(const wchar_t* raw) { Set(raw); }
	explicit Path(const char* raw)
	{
		text[0] = 0;
		if (!raw || g_state != 2) return;
		wchar_t wide[MAX_PATH];
		if (!MultiByteToWideChar(CP_ACP, 0, raw, -1, wide, MAX_PATH)) return;
		Set(wide);
	}
	bool Valid() const { return text[0] != 0; }
	bool Same(const wchar_t* other) const { return Valid() && _wcsicmp(text, other) == 0; }

private:
	void Set(const wchar_t* raw)
	{
		text[0] = 0;
		if (g_state != 2 || !raw || !raw[0]) return;
		KeepErrors keep;
		wchar_t full[MAX_PATH];
		const DWORD n = GetFullPathNameW(raw, MAX_PATH, full, NULL);
		if (!n || n >= MAX_PATH) return;
		for (int i = 0; i < g_nFolders; ++i)
		{
			const size_t pre = wcslen(g_folders[i]);
			if (n <= pre || _wcsnicmp(full, g_folders[i], pre)) continue;
			const wchar_t* name = full + pre;
			const size_t len = wcslen(name);
			if (wcschr(name, L'\\') || wcschr(name, L'/') || wcschr(name, L':')) return;
			if (len < 14 + 9 || _wcsnicmp(name, L"AutoSave_Post_", 14) || _wcsicmp(name + len - 9, L".Civ5Save")) return;
			wcscpy_s(text, MAX_PATH, full);
			return;
		}
	}
};

bool OpensForMutation(DWORD access, DWORD creation)
{
	return creation != OPEN_EXISTING || (access & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA | DELETE)) != 0;
}

template <typename Char>
bool ModeMutates(const Char* mode)
{
	if (!mode) return false;
	if (mode[0] != 'r') return true;
	for (; *mode; ++mode)
		if (*mode == '+') return true;
	return false;
}

// The EXE's call on a path waits for a job pending on that same path (never while holding the gate). On timeout the job
// is cancelled: it will not publish, and the call goes on with the stored file.
void WaitForPath(const Path& p)
{
	if (!p.Valid() || g_pendingFlag == 0) return;
	EnterCriticalSection(&g_gate);
	const bool same = g_pending.active && _wcsicmp(g_pending.path, p.text) == 0;
	LeaveCriticalSection(&g_gate);
	if (!same) return;
	const DWORD t0 = GetTickCount();
	const DWORD w = WaitForSingleObject(g_done, g_waitMs);
	const LONG ms = (LONG)(GetTickCount() - t0);
	InterlockedIncrement(&c_waits);
	InterlockedExchangeAdd(&c_waitMsTotal, ms);
	Raise(&c_waitMsMax, ms);
	if (w != WAIT_OBJECT_0)
	{
		InterlockedIncrement(&c_waitTimeouts);
		// Review 5641 (2): the worker is ended at once and the job given a bounded time to close its handles on the file,
		// so that the EXE's call (a delete, a CREATE_ALWAYS, an open without sharing) does not meet them
		EnterCriticalSection(&g_gate);
		if (g_pending.active && _wcsicmp(g_pending.path, p.text) == 0)
		{
			g_pending.cancel = 1;
			if (g_pending.child) TerminateJobObject(g_pending.child, ERROR_CANCELLED);
		}
		LeaveCriticalSection(&g_gate);
		const DWORD settled = WaitForSingleObject(g_done, kCancelSettleMs);
		ProxyRtInt::Log("LOUD: background autosave: an EXE file call waited %ld ms for the job on its file; the job is "
		                "cancelled (the stored save stays)%s", (long)ms,
		                settled == WAIT_OBJECT_0 ? "" : "; the job had not ended 5 s later, the call goes on");
	}
}

// Held around an EXE call that creates, writes, moves or deletes an autosave path (after WaitForPath), so that a
// publication never interleaves with it.
struct Mutation
{
	bool locked;
	explicit Mutation(bool on) : locked(on)
	{
		if (locked) EnterCriticalSection(&g_gate);
	}
	~Mutation()
	{
		if (locked) LeaveCriticalSection(&g_gate);
	}
};

struct InWrapper
{
	InWrapper() { InterlockedIncrement(&g_inWrappers); }
	~InWrapper() { InterlockedDecrement(&g_inWrappers); }
};

// ================================================================================================ Win32 by name
// Resolved at run time: the VC9 SDK headers lack the newer file information classes and their flags.
typedef BOOL(WINAPI* SetInfoFn)(HANDLE, DWORD, LPVOID, DWORD);
typedef BOOL(WINAPI* InitAttrFn)(void*, DWORD, DWORD, SIZE_T*);
typedef BOOL(WINAPI* UpdateAttrFn)(void*, DWORD, DWORD_PTR, PVOID, SIZE_T, PVOID, SIZE_T*);
typedef void(WINAPI* DeleteAttrFn)(void*);
FARPROC Kernel(const char* name)
{
	const HMODULE k = GetModuleHandleW(L"kernel32.dll");
	return k ? GetProcAddress(k, name) : NULL;
}
const DWORD kFileRenameInfo = 3, kFileDispositionInfo = 4, kFileRenameInfoEx = 22;
const DWORD kRenameReplace = 0x1, kRenamePosix = 0x2;
const DWORD kExtendedStartupInfoPresent = 0x00080000;
const DWORD_PTR kAttrHandleList = 0x00020002;
struct RenameInfo   // FILE_RENAME_INFO with the Windows 10 flags word in place of ReplaceIfExists (same offsets on x86)
{
	DWORD flags;
	HANDLE root;
	DWORD nameBytes;
	WCHAR name[1];
};
struct StartupInfoEx
{
	STARTUPINFOW si;
	void* attributes;
};

// ================================================================================================ the job
struct Handle
{
	HANDLE h;
	explicit Handle(HANDLE v = NULL) : h(v) {}
	~Handle() { Close(); }
	bool Valid() const { return h != NULL && h != INVALID_HANDLE_VALUE; }
	void Close()
	{
		if (Valid()) CloseHandle(h);
		h = NULL;
	}

private:
	Handle(const Handle&);
	Handle& operator=(const Handle&);
};

bool Regular(HANDLE h, BY_HANDLE_FILE_INFORMATION& info)
{
	return h && h != INVALID_HANDLE_VALUE && GetFileType(h) == FILE_TYPE_DISK && GetFileInformationByHandle(h, &info) &&
	       !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
}
bool SameId(const BY_HANDLE_FILE_INFORMATION& a, const BY_HANDLE_FILE_INFORMATION& b)
{
	return (a.nFileIndexHigh || a.nFileIndexLow) && a.dwVolumeSerialNumber == b.dwVolumeSerialNumber &&
	       a.nFileIndexHigh == b.nFileIndexHigh && a.nFileIndexLow == b.nFileIndexLow;
}
bool SameVersion(const BY_HANDLE_FILE_INFORMATION& a, const BY_HANDLE_FILE_INFORMATION& b)
{
	return SameId(a, b) && a.nFileSizeHigh == b.nFileSizeHigh && a.nFileSizeLow == b.nFileSizeLow &&
	       CompareFileTime(&a.ftLastWriteTime, &b.ftLastWriteTime) == 0;
}
HANDLE OpenNoFollow(const wchar_t* path, DWORD access, DWORD share)
{
	return CreateFileW(path, access, share, NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
}

struct Job
{
	wchar_t path[MAX_PATH];
	BY_HANDLE_FILE_INFORMATION closed;   // the file as the EXE closed it
	DWORD t0;
};

// A temporary file of ours, removed unless published (by its handle, even if its name moved).
struct Temp
{
	wchar_t path[MAX_PATH];
	Handle h;
	bool published;
	Temp() : published(false) { path[0] = 0; }
	~Temp()
	{
		if (!h.Valid() || published) return;
		SetInfoFn setInfo = reinterpret_cast<SetInfoFn>(Kernel("SetFileInformationByHandle"));
		BOOLEAN del = TRUE;
		if (!setInfo || !setInfo(h.h, kFileDispositionInfo, &del, sizeof(del)))
		{
			h.Close();
			DeleteFileW(path);
		}
	}
};

bool MakeTemp(const wchar_t* target, Temp& t)
{
	wchar_t folder[MAX_PATH];
	wcscpy_s(folder, MAX_PATH, target);
	wchar_t* cut = wcsrchr(folder, L'\\');
	if (!cut) return false;
	cut[1] = 0;
	for (int i = 0; i < 16; ++i)
	{
		_snwprintf_s(t.path, MAX_PATH, _TRUNCATE, L"%s%s%lu-%ld.tmp", folder, kTempPrefix, GetCurrentProcessId(),
		             (long)InterlockedIncrement(&g_tempSerial));
		t.h.h = CreateFileW(t.path, GENERIC_READ | GENERIC_WRITE | DELETE | FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES,
		                    FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
		if (t.h.Valid()) return true;
		t.h.h = NULL;
		if (GetLastError() != ERROR_FILE_EXISTS && GetLastError() != ERROR_ALREADY_EXISTS) return false;
	}
	return false;
}

// The worker on two inherited handles, in a job object that ends it with the job handle (a quit or a crash of the game
// ends it too), below normal priority, no window. Returns the exit code, or -1 (could not start), -2 (deadline or
// cancelled).
long RunChild(HANDLE input, HANDLE output, DWORD* childMs)
{
	*childMs = 0;
	InitAttrFn initAttr = reinterpret_cast<InitAttrFn>(Kernel("InitializeProcThreadAttributeList"));
	UpdateAttrFn updateAttr = reinterpret_cast<UpdateAttrFn>(Kernel("UpdateProcThreadAttribute"));
	DeleteAttrFn deleteAttr = reinterpret_cast<DeleteAttrFn>(Kernel("DeleteProcThreadAttributeList"));
	if (!initAttr || !updateAttr || !deleteAttr) return -1;
	Handle job(CreateJobObjectW(NULL, NULL));
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
	memset(&limits, 0, sizeof(limits));
	limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	if (!job.Valid() || !SetInformationJobObject(job.h, JobObjectExtendedLimitInformation, &limits, sizeof(limits))) return -1;
	Handle in, out;
	const HANDLE self = GetCurrentProcess();
	if (!DuplicateHandle(self, input, self, &in.h, FILE_GENERIC_READ, TRUE, 0) ||
	    !DuplicateHandle(self, output, self, &out.h, FILE_GENERIC_WRITE | FILE_READ_ATTRIBUTES, TRUE, 0))
		return -1;
	HANDLE listed[2] = {in.h, out.h};
	SIZE_T size = 0;
	initAttr(NULL, 1, 0, &size);
	if (!size) return -1;
	std::vector<char> attrBuf(size);
	void* attrs = &attrBuf[0];
	if (!initAttr(attrs, 1, 0, &size)) return -1;
	const bool listedOk = updateAttr(attrs, 0, kAttrHandleList, listed, sizeof(listed), NULL, NULL) != FALSE;
	if (!listedOk)
	{
		deleteAttr(attrs);
		return -1;
	}
	StartupInfoEx sx;
	memset(&sx, 0, sizeof(sx));
	sx.si.cb = sizeof(sx);
	sx.attributes = attrs;
	wchar_t cmd[MAX_PATH + 96];
	_snwprintf_s(cmd, _countof(cmd), _TRUNCATE, L"\"%s\" --stored-save-repack %Iu %Iu", g_worker,
	             reinterpret_cast<ULONG_PTR>(in.h), reinterpret_cast<ULONG_PTR>(out.h));
	PROCESS_INFORMATION pi;
	memset(&pi, 0, sizeof(pi));
	const DWORD t0 = GetTickCount();
	const BOOL created = CreateProcessW(g_worker, cmd, NULL, NULL, TRUE,
	                                    CREATE_SUSPENDED | CREATE_NO_WINDOW | kExtendedStartupInfoPresent | BELOW_NORMAL_PRIORITY_CLASS,
	                                    NULL, NULL, &sx.si, &pi);
	deleteAttr(attrs);
	in.Close();
	out.Close();
	if (!created) return -1;
	Handle process(pi.hProcess), thread(pi.hThread);
	if (!AssignProcessToJobObject(job.h, process.h))
	{
		TerminateProcess(process.h, ERROR_CANCELLED);
		WaitForSingleObject(process.h, 2000);
		return -1;
	}
	EnterCriticalSection(&g_gate);
	g_pending.child = job.h;
	const bool cancelled = g_pending.cancel != 0;
	LeaveCriticalSection(&g_gate);
	long rc = -2;
	if (!cancelled && ResumeThread(thread.h) == 1)
	{
		const DWORD w = WaitForSingleObject(process.h, kChildDeadlineMs);
		DWORD code = 0;
		if (w == WAIT_OBJECT_0 && GetExitCodeProcess(process.h, &code)) rc = (long)code;
	}
	EnterCriticalSection(&g_gate);
	g_pending.child = NULL;
	LeaveCriticalSection(&g_gate);
	if (rc == -2)
	{
		TerminateJobObject(job.h, ERROR_CANCELLED);
		WaitForSingleObject(process.h, 2000);
	}
	*childMs = GetTickCount() - t0;
	return rc;
}

bool PublishByRename(HANDLE temp, const wchar_t* target)
{
	SetInfoFn setInfo = reinterpret_cast<SetInfoFn>(Kernel("SetFileInformationByHandle"));
	if (!setInfo) return false;
	const size_t chars = wcslen(target);
	const DWORD bytes = (DWORD)(chars * sizeof(WCHAR));
	std::vector<char> buf(offsetof(RenameInfo, name) + bytes + sizeof(WCHAR), 0);
	RenameInfo* info = reinterpret_cast<RenameInfo*>(&buf[0]);
	info->nameBytes = bytes;
	memcpy(info->name, target, bytes + sizeof(WCHAR));
	// POSIX semantics (Windows 10 1607+): the target is replaced while a reader has it open only if that reader shares
	// delete (the reader keeps the stored bytes); otherwise, and on systems without it (older, Wine: the plain replace),
	// the rename fails while the target is open and the save is kept stored (safe, larger).
	info->flags = kRenameReplace | kRenamePosix;
	if (setInfo(temp, kFileRenameInfoEx, info, (DWORD)buf.size())) return true;
	info->flags = 1;   // FILE_RENAME_INFO.ReplaceIfExists = TRUE (a BOOLEAN in the same first byte)
	return setInfo(temp, kFileRenameInfo, info, (DWORD)buf.size()) != FALSE;
}

const char* Process(Job& job)
{
	Handle source;
	BY_HANDLE_FILE_INFORMATION original;
	memset(&original, 0, sizeof(original));
	source.h = OpenNoFollow(job.path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE);
	// The identity and the size as the EXE closed it (its last-write time may still move at the close itself).
	if (!Regular(source.h, original) || !SameId(job.closed, original) || original.nFileSizeLow != job.closed.nFileSizeLow ||
	    original.nFileSizeHigh != job.closed.nFileSizeHigh || original.nNumberOfLinks != 1 ||
	    original.nFileSizeHigh || !original.nFileSizeLow || original.nFileSizeLow > kMaxStoredBytes)
		return "the file changed after the EXE closed it, or it is too large";
	Temp temp;
	if (!MakeTemp(job.path, temp)) return "the temporary file could not be made";
	DWORD childMs = 0;
	const long rc = RunChild(source.h, temp.h.h, &childMs);
	InterlockedExchange(&c_lastChildMs, (LONG)childMs);
	if (rc != 0 && g_pending.cancel)   // ended by TerminateJobObject (exit code ERROR_CANCELLED) or never resumed
		return "cancelled: the worker was ended (an EXE call on the file waited too long, or the session ended)";
	if (rc != 0)
	{
		InterlockedIncrement(&c_childFails);
		static char s_why[120];
		_snprintf_s(s_why, sizeof(s_why), _TRUNCATE, "the worker %s (code %ld after %lu ms)",
		            rc == -1 ? "could not start" : rc == -2 ? "was ended (deadline or cancel)" : "refused or failed", rc,
		            (unsigned long)childMs);
		return s_why;
	}
	// The stored file's creation, access and last-write times (review 5641 (4)); its file id and short name are new
	if (!SetFileTime(temp.h.h, &original.ftCreationTime, &original.ftLastAccessTime, &original.ftLastWriteTime))
		return "the file times could not be kept";
	BY_HANDLE_FILE_INFORMATION candidate;
	memset(&candidate, 0, sizeof(candidate));
	if (!Regular(temp.h.h, candidate) || candidate.nNumberOfLinks != 1 || candidate.nFileSizeHigh || !candidate.nFileSizeLow ||
	    candidate.nFileSizeLow >= original.nFileSizeLow)
		return "the worker's output is empty or not smaller than the stored save";
	EnterCriticalSection(&g_gate);
	const char* why = NULL;
	if (g_pending.cancel)
		why = "cancelled (an EXE call waited too long, or the session ended)";
	else
	{
		Handle latest(OpenNoFollow(job.path, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE));
		BY_HANDLE_FILE_INFORMATION now;
		memset(&now, 0, sizeof(now));
		if (!Regular(latest.h, now) || now.nNumberOfLinks != 1 || !SameVersion(original, now))
			why = "the file changed while the worker ran";
		else
		{
			latest.Close();
			source.Close();
			if (!PublishByRename(temp.h.h, job.path))
			{
				static char s_rename[96];
				_snprintf_s(s_rename, sizeof(s_rename), _TRUNCATE, "the replacement failed (error %lu)", GetLastError());
				why = s_rename;
			}
			else
				temp.published = true;
		}
	}
	LeaveCriticalSection(&g_gate);
	return why;
}

HMODULE SelfModule()
{
	HMODULE h = NULL;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                   reinterpret_cast<LPCWSTR>(&SelfModule), &h);
	return h;
}

void EndPending()
{
	EnterCriticalSection(&g_gate);
	g_pending.active = false;
	g_pending.cancel = 0;
	g_pending.child = NULL;
	InterlockedExchange(&g_pendingFlag, 0);
	SetEvent(g_done);
	LeaveCriticalSection(&g_gate);
	InterlockedExchange(&g_busy, 0);
}

// The job thread holds a reference on this image (taken by Submit) and gives it back as its very last act.
DWORD WINAPI JobThread(void* context)
{
	Job* job = static_cast<Job*>(context);
	const char* why = "the job failed";
	try
	{
		why = Process(*job);
	}
	catch (...)
	{
		why = "the job failed with an exception";
	}
	const DWORD ms = GetTickCount() - job->t0;
	InterlockedExchange(&c_lastJobMs, (LONG)ms);
	char name[MAX_PATH * 3];
	const wchar_t* slash = wcsrchr(job->path, L'\\');
	Narrow(slash ? slash + 1 : job->path, name, sizeof(name));
	if (!why)
	{
		InterlockedIncrement(&c_published);
		_snprintf_s(g_lastOutcome, sizeof(g_lastOutcome), _TRUNCATE, "published");
		ProxyRtInt::Log("background autosave: %s compressed and published %lu ms after the EXE closed it (worker %ld ms)",
		                name, (unsigned long)ms, (long)c_lastChildMs);
	}
	else
	{
		InterlockedIncrement(&c_kept);
		if (strstr(why, "cancelled")) InterlockedIncrement(&c_cancelled);
		_snprintf_s(g_lastOutcome, sizeof(g_lastOutcome), _TRUNCATE, "%s", why);
		ProxyRtInt::Log("background autosave: %s kept stored (a valid save, larger): %s", name, why);
	}
	delete job;
	EndPending();
	FreeLibraryAndExitThread(SelfModule(), 0);
	return 0;
}

// ================================================================================================ the slow write (5765)
bool TooSlow(unsigned __int64 us, unsigned __int64 storedBytes, DWORD* limitMs)
{
	unsigned __int64 limit = storedBytes * kGainMs * 1000 / kGainBytes;
	if (limit < kSlowFloorMs * 1000) limit = kSlowFloorMs * 1000;
	*limitMs = (DWORD)(limit / 1000);
	return us > limit;
}

LONGLONG Ticks()
{
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return t.QuadPart;
}

// ================================================================================================ the capture
// One per Scope: the save file's handle, its codec stream, the writes and the close, as the EXE does them.
class Save
{
public:
	Save()
	    : m_file(INVALID_HANDLE_VALUE), m_stream(NULL), m_reserved(false), m_stored(false), m_flushed(false), m_ended(false),
	      m_closed(false), m_failed(false), m_writeFailed(false), m_codecError(0), m_fileTicks(0)
	{
		m_path[0] = 0;
		memset(&m_closedInfo, 0, sizeof(m_closedInfo));
	}
	~Save()
	{
		if (m_reserved) InterlockedExchange(&g_busy, 0);   // reserved and never submitted
	}

	void Open(const Path& path, HANDLE h, DWORD access, DWORD creation)
	{
		if (!path.Valid() || h == INVALID_HANDLE_VALUE || !(access & GENERIC_WRITE) || creation != CREATE_ALWAYS) return;
		if (m_file != INVALID_HANDLE_VALUE)
		{
			m_failed = true;   // a second save file in one scope: not the shape we know
			return;
		}
		m_file = h;
		wcscpy_s(m_path, MAX_PATH, path.text);
	}

	bool Start(void* z, int level, const char* version, int size)
	{
		if (m_file == INVALID_HANDLE_VALUE || m_closed || m_failed || m_stream || (level != -1 && level != 6) || !version ||
		    strcmp(version, "1.2.3") || size != 56)
			return false;
		if (g_slow)
		{
			InterlockedIncrement(&c_slowStock);   // 5765: this drive is slower than the gain: compressed as stock does
			return false;
		}
		if (InterlockedCompareExchange(&g_busy, 1, 0) != 0)
		{
			InterlockedIncrement(&c_busy);   // a job still runs: this save is compressed as stock does
			return false;
		}
		m_reserved = true;
		wchar_t folder[MAX_PATH];
		wcscpy_s(folder, MAX_PATH, m_path);
		wchar_t* cut = wcsrchr(folder, L'\\');
		ULARGE_INTEGER freeBytes;
		freeBytes.QuadPart = 0;
		if (!cut || (cut[1] = 0, !GetDiskFreeSpaceExW(folder, &freeBytes, NULL, NULL)) || freeBytes.QuadPart < kMinFreeBytes)
		{
			ProxyRtInt::Log("background autosave: less than %lu MB free in the save folder: this save as stock",
			                (unsigned long)(kMinFreeBytes >> 20));
			return false;
		}
		m_stream = z;
		return true;
	}
	void Initialized(int result)
	{
		m_stored = result == 0;
		if (!m_stored) m_failed = true;
		else InterlockedIncrement(&c_stored);
	}
	void Compressed(void* z, int flush, int result)
	{
		if (!m_stored || z != m_stream) return;
		if (result < 0 && result != -5) m_codecError = result;   // Z_BUF_ERROR (-5) is not fatal in zlib 1.2.3
		// The EXE's pattern is Z_NO_FLUSH writes, then Z_SYNC_FLUSH until done (review 5641 (3)): any other flush, or a
		// write after the sync flush, is a stream the worker's one-flush re-deflate would not reproduce; the save stays
		// stored (a valid save)
		if (flush == 2 && result == 0) m_flushed = true;         // Z_SYNC_FLUSH
		else if ((flush != 0 && flush != 2) || (flush == 0 && m_flushed)) m_failed = true;
	}
	void CodecEnd(void* z, int result)
	{
		if (m_stored && z == m_stream) m_ended = m_flushed && (result == 0 || result == -3);   // Z_DATA_ERROR: no final block
	}
	void Wrote(HANDLE h, bool ok, DWORD count, DWORD actual)
	{
		if (m_stored && h == m_file && (!ok || actual != count)) m_writeFailed = true;
	}
	// 5765: the time inside the EXE's WriteFile and CloseHandle calls on the save. Not its create (stock makes the same one)
	// and not the time between the calls (the DLL's serialisation, which stock has too).
	bool Times(HANDLE h) const { return h == m_file && !m_closed && h != INVALID_HANDLE_VALUE; }
	void Spent(LONGLONG ticks) { m_fileTicks += ticks; }
	bool Closing(HANDLE h) const { return m_stored && !m_closed && h == m_file; }
	void Closed(bool ok, const BY_HANDLE_FILE_INFORMATION& info)
	{
		m_closed = ok;
		m_closedInfo = info;
	}

	// The scope's end: submit the job, or keep the stored file with one line.
	void Finish()
	{
		if (!m_stored) return;
		JudgeWrite();
		char name[MAX_PATH * 3];
		const wchar_t* slash = wcsrchr(m_path, L'\\');
		Narrow(slash ? slash + 1 : m_path, name, sizeof(name));
		if (!m_ended || !m_closed || m_failed || m_codecError || m_writeFailed)
		{
			InterlockedIncrement(&c_kept);
			ProxyRtInt::Log("background autosave: %s kept stored (flush %d, end %d, close %d, codec %d, write %d)", name,
			                (int)m_flushed, (int)m_ended, (int)m_closed, m_codecError, (int)m_writeFailed);
			return;
		}
		if (ProxyBgSave::Key() == 2)
		{
			InterlockedIncrement(&c_kept);
			_snprintf_s(g_lastOutcome, sizeof(g_lastOutcome), _TRUNCATE, "held (VP64_BACKGROUND_AUTOSAVE=hold)");
			ProxyRtInt::Log("background autosave: %s written stored and held (VP64_BACKGROUND_AUTOSAVE=hold, tests)", name);
			return;
		}
		Job* job = new Job;
		wcscpy_s(job->path, MAX_PATH, m_path);
		job->closed = m_closedInfo;
		job->t0 = GetTickCount();
		HMODULE ref = NULL;
		if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&JobThread), &ref))
		{
			delete job;
			InterlockedIncrement(&c_kept);
			ProxyRtInt::Log("background autosave: %s kept stored (no module reference for the job)", name);
			return;
		}
		EnterCriticalSection(&g_gate);
		g_pending.active = true;
		g_pending.cancel = 0;
		g_pending.child = NULL;
		wcscpy_s(g_pending.path, MAX_PATH, m_path);
		ResetEvent(g_done);
		InterlockedExchange(&g_pendingFlag, 1);
		LeaveCriticalSection(&g_gate);
		m_reserved = false;   // the job owns the reservation now
		HANDLE t = CreateThread(NULL, 64 * 1024, &JobThread, job, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
		if (!t)
		{
			delete job;
			FreeLibrary(ref);
			InterlockedIncrement(&c_kept);
			ProxyRtInt::Log("background autosave: %s kept stored (the job thread could not start)", name);
			EndPending();
			return;
		}
		CloseHandle(t);
	}

private:
	// 5765: one stored save whose writes took longer than it can gain ends the stored way for the session (one line). This
	// save goes on as every other: the job still makes it a normal save.
	void JudgeWrite()
	{
		LARGE_INTEGER f;
		if (!m_closed || !QueryPerformanceFrequency(&f) || f.QuadPart <= 0) return;
		const unsigned __int64 bytes = ((unsigned __int64)m_closedInfo.nFileSizeHigh << 32) | m_closedInfo.nFileSizeLow;
		const unsigned __int64 us = (unsigned __int64)((double)m_fileTicks * 1e6 / (double)f.QuadPart);
		const LONG ms = (LONG)(us / 1000);
		InterlockedExchange(&c_lastWriteMs, ms);
		Raise(&c_maxWriteMs, ms);
		DWORD limitMs = 0;
		if (!TooSlow(us, bytes, &limitMs) || InterlockedExchange(&g_slow, 1)) return;
		char drive[32] = "a folder without a drive letter";   // never the path
		if (m_path[0] < 128 && m_path[1] == L':') _snprintf_s(drive, sizeof(drive), _TRUNCATE, "%c:", (char)m_path[0]);
		ProxyRtInt::Log("background autosave: the stored save took %ld ms to write to %s (limit %lu ms for %lu MB), longer than "
		                "it saves: the later autosaves of this session are compressed as the game does it",
		                (long)ms, drive, (unsigned long)limitMs, (unsigned long)((bytes + 500000) / 1000000));
	}

	HANDLE m_file;
	void* m_stream;
	wchar_t m_path[MAX_PATH];
	BY_HANDLE_FILE_INFORMATION m_closedInfo;
	bool m_reserved, m_stored, m_flushed, m_ended, m_closed, m_failed, m_writeFailed;
	int m_codecError;
	LONGLONG m_fileTicks;
};

__declspec(thread) Save* t_active = NULL;

// ================================================================================================ the wrappers
typedef int(__cdecl* InitFn)(void*, int, const char*, int);
typedef int(__cdecl* DeflateFn)(void*, int);
typedef int(__cdecl* EndFn)(void*);
typedef HANDLE(WINAPI* CreateWFn)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef HANDLE(WINAPI* CreateAFn)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef BOOL(WINAPI* WriteFn)(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED);
typedef BOOL(WINAPI* CloseFn)(HANDLE);
typedef BOOL(WINAPI* MoveWFn)(LPCWSTR, LPCWSTR);
typedef BOOL(WINAPI* DeleteWFn)(LPCWSTR);
typedef BOOL(WINAPI* DeleteAFn)(LPCSTR);
typedef FILE*(__cdecl* OpenCrtWFn)(const wchar_t*, const wchar_t*);
typedef FILE*(__cdecl* OpenCrtAFn)(const char*, const char*);

InitFn o_init;
DeflateFn o_deflate;
EndFn o_end;
CreateWFn o_createW;
CreateAFn o_createA;
WriteFn o_write;
CloseFn o_close;
MoveWFn o_moveW;
DeleteWFn o_deleteW;
DeleteAFn o_deleteA;
OpenCrtWFn o_openW;
OpenCrtAFn o_openA;

int __cdecl W_Init(void* stream, int level, const char* version, int size)
{
	InWrapper in;
	bool stored = false;
	if (t_active)
	{
		KeepErrors keep;
		stored = t_active->Start(stream, level, version, size);
	}
	int result = o_init(stream, stored ? 0 : level, version, size);
	if (stored)
	{
		KeepErrors keep;
		t_active->Initialized(result);
		if (result != 0) result = o_init(stream, level, version, size);   // as stock, then
	}
	return result;
}
int __cdecl W_Deflate(void* stream, int flush)
{
	InWrapper in;
	const int result = o_deflate(stream, flush);
	if (t_active)
	{
		KeepErrors keep;
		t_active->Compressed(stream, flush, result);
	}
	return result;
}
int __cdecl W_End(void* stream)
{
	InWrapper in;
	const int result = o_end(stream);
	if (t_active)
	{
		KeepErrors keep;
		t_active->CodecEnd(stream, result);
	}
	return result;
}
HANDLE WINAPI W_CreateW(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD how, DWORD flags, HANDLE tmpl)
{
	InWrapper in;
	const Path p(path);
	if (p.Valid()) WaitForPath(p);
	HANDLE file;
	{
		Mutation m(p.Valid() && OpensForMutation(access, how));
		file = o_createW(path, access, share, sa, how, flags, tmpl);
	}
	if (t_active && p.Valid())
	{
		KeepErrors keep;
		t_active->Open(p, file, access, how);
	}
	return file;
}
HANDLE WINAPI W_CreateA(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD how, DWORD flags, HANDLE tmpl)
{
	InWrapper in;
	const Path p(path);
	if (p.Valid()) WaitForPath(p);
	HANDLE file;
	{
		Mutation m(p.Valid() && OpensForMutation(access, how));
		file = o_createA(path, access, share, sa, how, flags, tmpl);
	}
	if (t_active && p.Valid())
	{
		KeepErrors keep;
		t_active->Open(p, file, access, how);
	}
	return file;
}
BOOL WINAPI W_Write(HANDLE file, LPCVOID data, DWORD count, LPDWORD written, LPOVERLAPPED ov)
{
	InWrapper in;
	const bool timed = t_active && t_active->Times(file);
	const LONGLONG t0 = timed ? Ticks() : 0;
	const BOOL ok = o_write(file, data, count, written, ov);
	if (t_active)
	{
		KeepErrors keep;
		if (timed) t_active->Spent(Ticks() - t0);
		t_active->Wrote(file, ok != FALSE, count, ok && written ? *written : count);
	}
	return ok;
}
BOOL WINAPI W_Close(HANDLE file)
{
	InWrapper in;
	const bool tracked = t_active && t_active->Closing(file);
	BY_HANDLE_FILE_INFORMATION info;
	bool identified = false;
	if (tracked)
	{
		KeepErrors keep;
		memset(&info, 0, sizeof(info));
		identified = GetFileInformationByHandle(file, &info) != FALSE;
	}
	const LONGLONG t0 = tracked ? Ticks() : 0;
	const BOOL ok = o_close(file);
	if (tracked)
	{
		KeepErrors keep;
		t_active->Spent(Ticks() - t0);
		t_active->Closed(ok && identified, info);
	}
	return ok;
}
BOOL WINAPI W_MoveW(LPCWSTR source, LPCWSTR target)
{
	InWrapper in;
	const Path from(source), to(target);
	if (from.Valid()) WaitForPath(from);
	if (to.Valid()) WaitForPath(to);
	Mutation m(from.Valid() || to.Valid());
	return o_moveW(source, target);
}
BOOL WINAPI W_DeleteW(LPCWSTR path)
{
	InWrapper in;
	const Path p(path);
	if (p.Valid()) WaitForPath(p);
	Mutation m(p.Valid());
	return o_deleteW(path);
}
BOOL WINAPI W_DeleteA(LPCSTR path)
{
	InWrapper in;
	const Path p(path);
	if (p.Valid()) WaitForPath(p);
	Mutation m(p.Valid());
	return o_deleteA(path);
}
FILE* __cdecl W_OpenW(const wchar_t* path, const wchar_t* mode)
{
	InWrapper in;
	const Path p(path);
	if (p.Valid()) WaitForPath(p);
	Mutation m(p.Valid() && ModeMutates(mode));
	return o_openW(path, mode);
}
FILE* __cdecl W_OpenA(const char* path, const char* mode)
{
	InWrapper in;
	const Path p(path);
	if (p.Valid()) WaitForPath(p);
	Mutation m(p.Valid() && ModeMutates(mode));
	return o_openA(path, mode);
}

// ================================================================================================ the slots
struct Slot
{
	const char* library;
	const char* symbol;
	DWORD wrapper;
	void* original;   // where the export's address is stored (o_*)
	DWORD* at;        // the slot, once written
};
Slot g_slots[] = {
    {"zlib1.dll", "deflateInit_", 0, &o_init, NULL},  {"zlib1.dll", "deflate", 0, &o_deflate, NULL},
    {"zlib1.dll", "deflateEnd", 0, &o_end, NULL},     {"KERNEL32.dll", "CreateFileW", 0, &o_createW, NULL},
    {"KERNEL32.dll", "CreateFileA", 0, &o_createA, NULL}, {"KERNEL32.dll", "WriteFile", 0, &o_write, NULL},
    {"KERNEL32.dll", "CloseHandle", 0, &o_close, NULL}, {"KERNEL32.dll", "MoveFileW", 0, &o_moveW, NULL},
    {"KERNEL32.dll", "DeleteFileW", 0, &o_deleteW, NULL}, {"KERNEL32.dll", "DeleteFileA", 0, &o_deleteA, NULL},
    {"MSVCR90.dll", "_wfopen", 0, &o_openW, NULL},    {"MSVCR90.dll", "fopen", 0, &o_openA, NULL},
};
const int kSlots = sizeof(g_slots) / sizeof(g_slots[0]);
// Which slots must exist for the module to switch on: the codec, the file's create/write/close. The others (moves,
// deletes, the CRT opens) are wrapped when the image imports them; an import the image lacks is a call it never makes.
bool Required(int i) { return i <= 3 || i == 5 || i == 6; }

void FillWrappers()
{
	g_slots[0].wrapper = reinterpret_cast<DWORD>(&W_Init);
	g_slots[1].wrapper = reinterpret_cast<DWORD>(&W_Deflate);
	g_slots[2].wrapper = reinterpret_cast<DWORD>(&W_End);
	g_slots[3].wrapper = reinterpret_cast<DWORD>(&W_CreateW);
	g_slots[4].wrapper = reinterpret_cast<DWORD>(&W_CreateA);
	g_slots[5].wrapper = reinterpret_cast<DWORD>(&W_Write);
	g_slots[6].wrapper = reinterpret_cast<DWORD>(&W_Close);
	g_slots[7].wrapper = reinterpret_cast<DWORD>(&W_MoveW);
	g_slots[8].wrapper = reinterpret_cast<DWORD>(&W_DeleteW);
	g_slots[9].wrapper = reinterpret_cast<DWORD>(&W_DeleteA);
	g_slots[10].wrapper = reinterpret_cast<DWORD>(&W_OpenW);
	g_slots[11].wrapper = reinterpret_cast<DWORD>(&W_OpenA);
}

bool Readable(const void* p, size_t n)
{
	MEMORY_BASIC_INFORMATION mi;
	const char* at = static_cast<const char*>(p);
	const char* end = at + n;
	while (at < end)
	{
		if (VirtualQuery(at, &mi, sizeof(mi)) != sizeof(mi) || mi.State != MEM_COMMIT ||
		    (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || !mi.Protect)
			return false;
		at = static_cast<const char*>(mi.BaseAddress) + mi.RegionSize;
	}
	return true;
}

// The image's import slot of library!symbol, found by name, or NULL.
DWORD* FindSlot(HMODULE image, const char* library, const char* symbol)
{
	const BYTE* base = reinterpret_cast<const BYTE*>(image);
	if (!base || !Readable(base, sizeof(IMAGE_DOS_HEADER))) return NULL;
	const IMAGE_DOS_HEADER* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
	if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 0x10000 ||
	    !Readable(base + dos->e_lfanew, sizeof(IMAGE_NT_HEADERS32)))
		return NULL;
	const IMAGE_NT_HEADERS32* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
	if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC) return NULL;
	const DWORD size = nt->OptionalHeader.SizeOfImage;
	const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
	if (!dir.VirtualAddress || dir.VirtualAddress >= size) return NULL;
	const size_t libLen = strlen(library) + 1, symLen = strlen(symbol) + 1;
	for (DWORD d = dir.VirtualAddress;; d += sizeof(IMAGE_IMPORT_DESCRIPTOR))
	{
		if (d + sizeof(IMAGE_IMPORT_DESCRIPTOR) > size || !Readable(base + d, sizeof(IMAGE_IMPORT_DESCRIPTOR))) return NULL;
		const IMAGE_IMPORT_DESCRIPTOR* imp = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + d);
		if (!imp->Name) return NULL;
		if (imp->Name >= size || !imp->OriginalFirstThunk || !imp->FirstThunk || imp->OriginalFirstThunk >= size ||
		    imp->FirstThunk >= size || !Readable(base + imp->Name, libLen) ||
		    _strnicmp(reinterpret_cast<const char*>(base + imp->Name), library, libLen))
			continue;
		for (DWORD at = imp->OriginalFirstThunk, iat = imp->FirstThunk;; at += 4, iat += 4)
		{
			if (at + 4 > size || iat + 4 > size || !Readable(base + at, 4) || !Readable(base + iat, 4)) return NULL;
			const DWORD entry = *reinterpret_cast<const DWORD*>(base + at);
			if (!entry) break;
			if (IMAGE_SNAP_BY_ORDINAL32(entry) || entry + 2 + symLen > size || !Readable(base + entry + 2, symLen)) continue;
			if (!memcmp(base + entry + 2, symbol, symLen))
				return reinterpret_cast<DWORD*>(const_cast<BYTE*>(base) + iat);
		}
	}
}

bool WriteSlot(DWORD* slot, DWORD expected, DWORD value)
{
	DWORD old = 0, ignored = 0;
	if (!VirtualProtect(slot, sizeof(DWORD), PAGE_READWRITE, &old)) return false;
	const LONG before = InterlockedCompareExchange(reinterpret_cast<LONG volatile*>(slot), (LONG)value, (LONG)expected);
	VirtualProtect(slot, sizeof(DWORD), old, &ignored);
	return before == (LONG)expected;
}

// Writes every slot whose value is the export's own address. False (and every slot written so far back) when a
// required slot is missing or changed; `why` names it.
bool InstallSlots(char* why, size_t cap)
{
	FillWrappers();
	int written = 0;
	for (int i = 0; i < kSlots; ++i)
	{
		Slot& s = g_slots[i];
		s.at = NULL;
		DWORD* slot = FindSlot(g_image, s.library, s.symbol);
		const HMODULE lib = GetModuleHandleA(s.library);
		const FARPROC expected = lib ? GetProcAddress(lib, s.symbol) : NULL;
		if (!slot || !expected || *slot != reinterpret_cast<DWORD>(expected))
		{
			if (Required(i))
			{
				_snprintf_s(why, cap, _TRUNCATE, "the import %s!%s is %s", s.library, s.symbol,
				            !slot ? "not in the image" : !expected ? "not loaded" : "already changed by another module");
				for (int j = 0; j < i; ++j)
					if (g_slots[j].at && !WriteSlot(g_slots[j].at, g_slots[j].wrapper, *reinterpret_cast<DWORD*>(g_slots[j].original)))
						PinSelf("an import slot could not be given back after a failed install");
				for (int j = 0; j < i; ++j) g_slots[j].at = NULL;
				if (g_inWrappers > 0) PinSelf("an EXE call was inside a wrapper when a failed install was undone");
				return false;
			}
			continue;
		}
		*reinterpret_cast<DWORD*>(s.original) = reinterpret_cast<DWORD>(expected);
		if (WriteSlot(slot, reinterpret_cast<DWORD>(expected), s.wrapper))
		{
			s.at = slot;
			++written;
		}
		else if (Required(i))
		{
			_snprintf_s(why, cap, _TRUNCATE, "the import slot %s!%s could not be written", s.library, s.symbol);
			for (int j = 0; j < i; ++j)
				if (g_slots[j].at && !WriteSlot(g_slots[j].at, g_slots[j].wrapper, *reinterpret_cast<DWORD*>(g_slots[j].original)))
					PinSelf("an import slot could not be given back after a failed install");
			for (int j = 0; j < i; ++j) g_slots[j].at = NULL;
			if (g_inWrappers > 0) PinSelf("an EXE call was inside a wrapper when a failed install was undone");
			return false;
		}
	}
	_snprintf_s(why, cap, _TRUNCATE, "%d of %d import slots written", written, kSlots);
	return true;
}

// The image stays mapped for the process's life (review 5641 (1), the queue guard's rule): when a slot could not be
// given back (another module wrote it after us) or an EXE call is still inside a wrapper, unmapping would leave a jump
// into freed code. Pinned once; a reload of the proxy then finds this image still loaded (its state is per load).
volatile LONG g_pinned = 0;
void PinSelf(const char* why)
{
	if (InterlockedExchange(&g_pinned, 1)) return;
	HMODULE h = NULL;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&PinSelf),
	                   &h);
	ProxyRtInt::Log("LOUD: background autosave: this image is pinned for the process's life: %s", why);
}

int RestoreSlots(int* failed)
{
	int n = 0, bad = 0;
	for (int i = 0; i < kSlots; ++i)
	{
		Slot& s = g_slots[i];
		if (!s.at) continue;
		if (WriteSlot(s.at, s.wrapper, *reinterpret_cast<DWORD*>(s.original))) ++n;
		else ++bad;
		s.at = NULL;
	}
	if (failed) *failed = bad;
	if (bad) PinSelf("an import slot no longer held our wrapper and was left as it is");
	return n;
}

// ================================================================================================ configure helpers
// The worker answers --probe with exit 0 (an older server.exe without the verb prints its usage and exits 1).
bool ProbeWorker(char* why, size_t cap)
{
	if (GetFileAttributesW(g_worker) == INVALID_FILE_ATTRIBUTES)
	{
		_snprintf_s(why, cap, _TRUNCATE, "the worker is missing");
		return false;
	}
	wchar_t cmd[MAX_PATH + 64];
	_snwprintf_s(cmd, _countof(cmd), _TRUNCATE, L"\"%s\" --stored-save-repack --probe", g_worker);
	STARTUPINFOW si;
	memset(&si, 0, sizeof(si));
	si.cb = sizeof(si);
	PROCESS_INFORMATION pi;
	memset(&pi, 0, sizeof(pi));
	if (!CreateProcessW(g_worker, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, NULL, NULL, &si, &pi))
	{
		_snprintf_s(why, cap, _TRUNCATE, "the worker could not be started (error %lu)", GetLastError());
		return false;
	}
	Handle process(pi.hProcess), thread(pi.hThread);
	DWORD code = 99;
	const DWORD w = WaitForSingleObject(process.h, 10000);
	if (w != WAIT_OBJECT_0)
	{
		TerminateProcess(process.h, ERROR_CANCELLED);
		_snprintf_s(why, cap, _TRUNCATE, "the worker's probe did not end in 10 s");
		return false;
	}
	GetExitCodeProcess(process.h, &code);
	if (code != 0)
	{
		_snprintf_s(why, cap, _TRUNCATE, "the worker does not know --stored-save-repack (probe exit %lu: an older server.exe?)",
		            (unsigned long)code);
		return false;
	}
	return true;
}

// Temporary files of an earlier process in the folders (a quit or a crash during a job) are removed; ours (this pid)
// never exist at Configure.
void SweepOrphans()
{
	char pidText[32];
	_snprintf_s(pidText, sizeof(pidText), _TRUNCATE, "%lu-", GetCurrentProcessId());
	for (int i = 0; i < g_nFolders; ++i)
	{
		wchar_t pattern[MAX_PATH];
		_snwprintf_s(pattern, MAX_PATH, _TRUNCATE, L"%s%s*.tmp", g_folders[i], kTempPrefix);
		WIN32_FIND_DATAW fd;
		HANDLE h = FindFirstFileW(pattern, &fd);
		if (h == INVALID_HANDLE_VALUE) continue;
		do
		{
			if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
			char name[MAX_PATH * 3];
			Narrow(fd.cFileName, name, sizeof(name));
			const char* pidAt = name + (sizeof(kTempPrefix) / sizeof(wchar_t) - 1);
			if (!strncmp(pidAt, pidText, strlen(pidText))) continue;
			// Review 5641 (6): a temporary file of a process still running (a second game on the same folder) stays
			const DWORD pid = strtoul(pidAt, NULL, 10);
			if (pid)
			{
				HANDLE proc = OpenProcess(SYNCHRONIZE, FALSE, pid);
				if (proc)
				{
					const bool running = WaitForSingleObject(proc, 0) == WAIT_TIMEOUT;
					CloseHandle(proc);
					if (running) continue;
				}
				else if (GetLastError() == ERROR_ACCESS_DENIED)
					continue;   // a process of another user or level: not ours to judge
			}
			wchar_t full[MAX_PATH];
			_snwprintf_s(full, MAX_PATH, _TRUNCATE, L"%s%s", g_folders[i], fd.cFileName);
			if (DeleteFileW(full))
			{
				InterlockedIncrement(&c_orphans);
				ProxyRtInt::Log("background autosave: removed %s, a temporary file of an earlier session (it ended during a "
				                "job; that save stayed stored)", name);
			}
		} while (FindNextFileW(h, &fd));
		FindClose(h);
	}
}
}  // namespace

namespace ProxyBgSave
{
int Key()
{
	if (g_keyOverride >= 0) return g_keyOverride;
	static int s_key = -1;  // the variable's word; -2 = it is not set
	if (s_key == -1)
	{
		char v[16];
		const DWORD n = GetEnvironmentVariableA("VP64_BACKGROUND_AUTOSAVE", v, sizeof(v));
		int k = n > 0 ? 0 : -2;
		if (n > 0 && n < sizeof(v))
		{
			if (!strcmp(v, "1") || !_stricmp(v, "on")) k = 1;
			else if (!_stricmp(v, "hold")) k = 2;
		}
		s_key = k;
	}
	return s_key != -2 ? s_key : g_option != 0 ? 1 : 0;
}

void SetOption(bool on) { InterlockedExchange(&g_option, on ? 1 : 0); }

bool Configure(const Host& host, char* line, size_t cap)
{
	GateInit();
	const LONG was = InterlockedCompareExchange(&g_state, 1, 0);
	if (was != 0)
	{
		while (g_state == 1) Sleep(1);
		_snprintf_s(line, cap, _TRUNCATE, "background autosave: %s", g_stateWhy);
		return g_state == 2;
	}
	char why[260] = "";
	bool ok = Key() != 0 && host.image != NULL && !host.worker.empty() && host.worker.size() < MAX_PATH &&
	          !host.folders.empty();
	if (!ok)
		_snprintf_s(why, sizeof(why), _TRUNCATE, "off: %s", Key() == 0 ? "the key is off" : "no image, worker or folder");
	if (ok)
	{
		wcscpy_s(g_worker, MAX_PATH, host.worker.c_str());
		g_image = host.image;
		g_nFolders = 0;
		for (size_t i = 0; i < host.folders.size() && g_nFolders < 2; ++i)
		{
			// the folder in the form Path compares with: full, with one trailing backslash
			wchar_t full[MAX_PATH];
			const DWORD n = host.folders[i].empty() ? 0 : GetFullPathNameW(host.folders[i].c_str(), MAX_PATH, full, NULL);
			if (!n || n >= MAX_PATH - 64) continue;
			if (full[n - 1] != L'\\') wcscat_s(full, MAX_PATH, L"\\");
			wcscpy_s(g_folders[g_nFolders++], MAX_PATH, full);
		}
		char probe[200] = "";
		if (!ProbeWorker(probe, sizeof(probe)))
		{
			ok = false;
			_snprintf_s(why, sizeof(why), _TRUNCATE, "off: %s", probe);
		}
	}
	if (ok)
	{
		InterlockedExchange(&g_state, 2);   // Path needs it for the sweep's names; no slot is written yet
		SweepOrphans();
		char slots[200] = "";
		ok = InstallSlots(slots, sizeof(slots));
		_snprintf_s(why, sizeof(why), _TRUNCATE, ok ? "on (%s; %s%s)" : "off: %s", slots,
		            Key() == 2 ? "HOLD: saves stay stored, tests only" : "post-turn autosaves are compressed in the background",
		            "");
	}
	_snprintf_s(g_stateWhy, sizeof(g_stateWhy), _TRUNCATE, "%s", why);
	InterlockedExchange(&g_state, ok ? 2 : 3);
	_snprintf_s(line, cap, _TRUNCATE, "background autosave (VP64_BACKGROUND_AUTOSAVE, ticket 5641 R1): %s", g_stateWhy);
	return ok;
}

bool Enabled()
{
	return g_state == 2;
}

Scope::Scope(bool active) : m_save(NULL)
{
	if (!active || g_state != 2 || t_active) return;
	InterlockedIncrement(&c_scopes);
	Save* s = new Save;
	m_save = s;
	t_active = s;
}

Scope::~Scope()
{
	Save* s = static_cast<Save*>(m_save);
	if (!s) return;
	KeepErrors keep;
	t_active = NULL;
	s->Finish();
	delete s;
}

void Uninstall(DWORD ms, char* line, size_t cap)
{
	if (g_gateInit != 2 || g_state == 0)
	{
		_snprintf_s(line, cap, _TRUNCATE, "background autosave: nothing to undo (%s)", g_stateWhy);
		return;
	}
	const DWORD t0 = GetTickCount();
	bool waited = false, cancelled = false;
	if (g_pendingFlag)
	{
		waited = true;
		if (WaitForSingleObject(g_done, ms) != WAIT_OBJECT_0)
		{
			cancelled = true;
			EnterCriticalSection(&g_gate);
			g_pending.cancel = 1;
			if (g_pending.child) TerminateJobObject(g_pending.child, ERROR_CANCELLED);
			LeaveCriticalSection(&g_gate);
			WaitForSingleObject(g_done, 5000);
		}
	}
	int failed = 0;
	const int restored = RestoreSlots(&failed);
	const DWORD t1 = GetTickCount();
	while (g_inWrappers > 0 && GetTickCount() - t1 < kUninstallSettleMs) Sleep(1);
	const LONG inside = g_inWrappers;
	if (inside > 0) PinSelf("an EXE call was still inside a wrapper 5 s after the slots went back");
	char counters[600];
	CountersLine(counters, sizeof(counters));
	_snprintf_s(line, cap, _TRUNCATE, "%s%s; %d slot(s) given back%s; %s",
	            waited ? (cancelled ? "LOUD: a job ran on past the drain and was cancelled (the stored save stays)" :
	                                  "waited for the running job")
	                   : "no job running",
	            failed ? " (LOUD: a slot could not be given back; pinned)" : "", restored,
	            inside > 0 ? " (LOUD: calls still inside a wrapper; pinned)" : "", counters);
	(void)t0;
	InterlockedExchange(&g_slow, 0);   // 5765: the next session tries the stored way again
	InterlockedExchange(&g_state, 0);
	_snprintf_s(g_stateWhy, sizeof(g_stateWhy), _TRUNCATE, "not configured (uninstalled at the session's end)");
}

void OnUnload()
{
	// Under the loader lock, only if the session's end did not run (Uninstall already gave the slots back): the slots
	// back, then any call still inside a wrapper pins the image (no wait here: the loader lock is held)
	if (g_gateInit != 2) return;
	RestoreSlots(NULL);
	if (g_inWrappers > 0) PinSelf("an EXE call was inside a wrapper at the unload");
}

void CountersLine(char* out, size_t cap)
{
	_snprintf_s(out, cap, _TRUNCATE,
	            "background autosave: %s; scopes %ld, stored %ld, published %ld, kept stored %ld (cancelled %ld, worker "
	            "failed %ld), stock because a job ran %ld, stock because a stored write was slow %ld (writes: last %ld ms, max "
	            "%ld ms), EXE calls that waited %ld (%ld ms in all, max %ld, timeouts %ld), "
	            "orphans removed %ld, last job %ld ms (worker %ld ms)",
	            g_stateWhy, (long)c_scopes, (long)c_stored, (long)c_published, (long)c_kept, (long)c_cancelled,
	            (long)c_childFails, (long)c_busy, (long)c_slowStock, (long)c_lastWriteMs, (long)c_maxWriteMs,
	            (long)c_waits, (long)c_waitMsTotal, (long)c_waitMsMax, (long)c_waitTimeouts,
	            (long)c_orphans, (long)c_lastJobMs, (long)c_lastChildMs);
}

namespace Test
{
void SetKey(int key)
{
	g_keyOverride = key;
}
void SetWaitMs(DWORD ms)
{
	g_waitMs = ms;
}
bool WaitIdle(DWORD ms)
{
	if (g_gateInit != 2) return true;
	return WaitForSingleObject(g_done, ms) == WAIT_OBJECT_0 && g_busy == 0;
}
void Get(Counters& c)
{
	c.scopes = c_scopes;
	c.stored = c_stored;
	c.published = c_published;
	c.kept = c_kept;
	c.busy = c_busy;
	c.waits = c_waits;
	c.waitTimeouts = c_waitTimeouts;
	c.cancelled = c_cancelled;
	c.orphansRemoved = c_orphans;
	c.childFails = c_childFails;
	c.waitMsTotal = c_waitMsTotal;
	c.waitMsMax = c_waitMsMax;
	c.lastJobMs = c_lastJobMs;
	c.lastChildMs = c_lastChildMs;
	c.slowStock = c_slowStock;
	c.lastWriteMs = c_lastWriteMs;
	c.maxWriteMs = c_maxWriteMs;
}
bool WriteTooSlow(unsigned __int64 us, unsigned __int64 storedBytes, DWORD* limitMs)
{
	return TooSlow(us, storedBytes, limitMs);
}
void SetFileCalls(void* create, void* write, void* close)
{
	if (g_state != 2) return;
	if (create) o_createW = reinterpret_cast<CreateWFn>(create);
	if (write) o_write = reinterpret_cast<WriteFn>(write);
	if (close) o_close = reinterpret_cast<CloseFn>(close);
}
void LastOutcome(char* out, size_t cap)
{
	_snprintf_s(out, cap, _TRUNCATE, "%s", g_lastOutcome);
}
}  // namespace Test
}  // namespace ProxyBgSave
