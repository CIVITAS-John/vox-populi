// hook.h - ticket 5954: the file looks of the two periodic calls go through here, so that the test can make one late or
// answer in the file system's place.
#include <windows.h>
extern volatile LONG g_lateMs;    // each look sleeps so long first (0: not at all)
extern volatile LONG g_looks;     // looks made
extern volatile LONG g_inLook;    // looks under way
extern volatile LONG g_answer;    // LateAttrEx: 0 the real one, 1 "no such file", 2 a made-up stamp (all words = g_looks)
inline void LookBegin() { InterlockedIncrement(&g_looks); InterlockedIncrement(&g_inLook); if (g_lateMs) Sleep(g_lateMs); }
inline DWORD LateAttr(LPCWSTR p) { LookBegin(); const DWORD a = GetFileAttributesW(p); InterlockedDecrement(&g_inLook); return a; }
inline BOOL LateAttrEx(LPCWSTR p, GET_FILEEX_INFO_LEVELS l, LPVOID o)
{
	const LONG answer = g_answer;  // of the look's begin
	BOOL b = FALSE;
	LookBegin();
	if (answer == 0) b = GetFileAttributesExW(p, l, o);
	if (answer == 2)
	{
		WIN32_FILE_ATTRIBUTE_DATA* a = static_cast<WIN32_FILE_ATTRIBUTE_DATA*>(o);
		a->ftLastWriteTime.dwHighDateTime = a->ftLastWriteTime.dwLowDateTime = a->nFileSizeHigh = a->nFileSizeLow = g_looks;
		b = TRUE;
	}
	InterlockedDecrement(&g_inLook);
	return b;
}
