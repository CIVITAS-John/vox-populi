// vp64_ini_writer.h - the live path's pieces of the options file (ticket 5668, D426 step 3). Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Design: research/07-architecture-decisions/architect-2026-12-16-launcher-and-live-options.md section 4.1; what was
// built and measured: research/06-tooling-and-workflows/live-options.md section 3. Three parts, all used by the proxy
// (the only process that reads VP64Options.ini after the start) and, for the message, by the server:
//   1. the writer: one option's line changed in the file, comments and order kept, written beside the file and swapped
//      in (EditText is the pure part, WriteOption the file part);
//   2. the live read: the file's values compared with the values in force (LiveCompare): a value that cannot be used
//      keeps the value in force;
//   3. the message: every value of one revision, the bytes the proxy posts to the server (vp_wire.h kRt_Options) and the
//      server decodes (EncodeLive, DecodeLive).
// Same rules as vp64_options.h: built into the x86 proxy (VC9 headers) and the x64 server, so no STL type and no C++11
// library header; buffers are HeapAlloc'd and freed by the caller with FreeText.
#pragma once
#include <stddef.h>
#include "vp64_options.h"

namespace Vp64Opt
{
// ================================================================================================ the file's text
struct FileText
{
	char* text;          // UTF-8, NUL-terminated (HeapAlloc; FreeText); NULL unless ReadText gave kLoaded
	size_t len;          // bytes without the NUL
	bool utf16;          // the file is UTF-16LE with a byte order mark (Notepad's "Unicode"): text is its conversion
	unsigned long error; // GetLastError() of a failed open or read (0 otherwise)
};
// Reads the whole file (shared read, write and delete, as LoadFile). kLoaded, kMissing, kUnreadable (also a UTF-16
// big-endian file and a failed conversion) or kTooLarge (over kMaxFileBytes).
LoadStatus ReadText(const wchar_t* path, FileText* out);
void FreeText(FileText* t);

// The file's last write time and size, for the watch (one GetFileAttributesExW). false: no such file or no access.
struct FileStamp
{
	unsigned long long writeTime;  // FILETIME as one number
	unsigned long long size;
};
bool StampOf(const wchar_t* path, FileStamp* out);
inline bool SameStamp(const FileStamp& a, const FileStamp& b) { return a.writeTime == b.writeTime && a.size == b.size; }

// The options that have at least one "Key = value" line in the text (a known key, in any section, whatever its value:
// the lines Parse reads as that option). present[] and textPresent[] get 1 or 0.
void KeysPresent(const char* text, size_t len, unsigned char present[kCount], unsigned char textPresent[kTextCount]);

// ================================================================================================ 1. the writer
enum EditStatus
{
	kEditDone = 0,         // *out holds the new text: one line changed, or one line added
	kEditSame = 1,         // the text already gives that value from a line of its own: nothing to change (*out NULL)
	kEditUnknownKey = 2,   // no option of that key (or a reserved row)
	kEditBadValue = 3,     // a value the option cannot take (not a whole number in its range; a text it refuses)
	kEditTooLarge = 4,     // the new text would be over kMaxFileBytes
	kEditCheckFailed = 5   // the new text read back does not give exactly the old values with this one changed
};
// The text with one option set to value (the value as it would stand in the file, without quotes; a text option is
// written in double quotes). Which line (Parse's rules decide what counts, the last line of a key wins):
//   - the option's last "Key = value" line in any section: only its value is replaced (the key's spelling, the spaces
//     and an inline comment stay);
//   - else its last commented line ("; Key = ..." or "# Key = ..."), in its home section when it has one there: the
//     line becomes "Key = value" (a file made by the patch has the commented default line of every option);
//   - else a new line "Key = value" after the last line of its home section, or the section added at the end.
// The line ends follow the file's first line end (CRLF when it has none); a UTF-8 byte order mark stays. Checked before
// it is given: Parse of the new text gives this option the value from the file and every other option exactly what
// Parse of the old text gave (value, from the file or not); else kEditCheckFailed. *out is HeapAlloc'd (FreeText's
// HeapFree: free it with FreeBuffer). why (may be NULL) gets one clause for every status but kEditDone and kEditSame.
EditStatus EditText(const char* text, size_t len, const char* key, const char* value, char** out, size_t* outLen,
                    char* why, size_t whyCap);
void FreeBuffer(char* p);

enum WriteStatus
{
	kWriteDone = 0,        // the file now gives the value (one line changed or added), swapped in whole
	kWriteSame = 1,        // the file already gave that value: nothing written
	kWriteUnknownKey = 2,  // as kEditUnknownKey: nothing written
	kWriteBadValue = 3,    // as kEditBadValue: nothing written
	kWriteNoFile = 4,      // the file does not exist (or cannot be read, or is too large): nothing written
	kWriteFailed = 5,      // the new file could not be written beside it or swapped in (read-only, no room, no access):
	                       // the file is as it was, the temporary file removed
	kWriteRaced = 6,       // the file changed while the new one was written (twice): nothing swapped in
	kWriteCheckFailed = 7  // as kEditCheckFailed or kEditTooLarge: nothing written
};
// Reads the file, EditText, writes the new text to "<path>.<pid>-<n>.tmp" beside it (CREATE_NEW, flushed), checks the
// file is unchanged since the read (stamp) and moves the new file over it (MoveFileExW, replace, write through). While
// another program holds the file open it waits on the calling thread, at most 500 ms for a run of calls less than a second
// apart (ticket 5935); a read-only file, missing rights or a full disk are refused at once. A
// UTF-16LE file is written back as UTF-16LE. why (may be NULL) gets one clause for every status but kWriteDone and
// kWriteSame, with the Windows error where there is one.
WriteStatus WriteOption(const wchar_t* path, const char* key, const char* value, char* why, size_t whyCap);
const char* WriteStatusName(WriteStatus st);

// ================================================================================================ 2. the live read
struct LiveResult
{
	Options next;                         // the values in force after this read
	unsigned char changed[kCount];        // 1: the file gives another value than the one in force; next has it
	unsigned char textChanged[kTextCount];
	unsigned char kept[kCount];           // 1: the option's last line in the file cannot be used: next keeps the value
	unsigned char textKept[kTextCount];   //    in force (not the default Parse would give)
	int nChanged, nKept;
	unsigned warnings;                    // Parse's warnings of this read
	bool blank;                           // ticket 5912: BlankText(text): next is inForce, nothing else is set
};
// Ticket 5912: true when the text holds nothing but white space, control characters and a UTF-8 byte order mark (also no
// text). An options file like that is being saved or was emptied; it says nothing about any option.
bool BlankText(const char* text, size_t len);
// Parses text (the whole file) and compares it with inForce. An option without a line of its own takes its default (a
// line commented out by hand is a change to the default); an option whose last line cannot be used keeps its value in
// force and is counted in kept; the rest take the file's values. A value equal to the one in force is no change (only
// next's from-the-file mark follows the file). A blank text changes nothing (r->blank). warn and ctx as Parse's.
void LiveCompare(const Options& inForce, const char* text, size_t len, LiveResult* r, WarnFn warn, void* ctx);

// ================================================================================================ 3. the message
// One revision of the values in force, every option by key: u32 magic 'VPLO' (0x4F4C5056), u32 format kLiveFormat, u32
// revision, u32 n, n x (u8 key length, key, i32 value, u8 from the file), u32 m, m x (u8 key length, key, u8 value
// length, value, u8 from the file); little-endian, no padding. By key, so a server whose table differs still takes the
// options it knows (each other one is a warning).
enum { kLiveFormat = 1, kLiveMsgMax = 8 * 1024 };   // a post may carry 16 KiB (ipc/PROTOCOL.md 4)
const unsigned kLiveMagic = 0x4F4C5056u;
// Writes the message for o and revision; returns its full length (writes at most cap bytes; buf may be NULL).
size_t EncodeLive(const Options& o, unsigned revision, unsigned char* buf, size_t cap);
// Decodes into *out, which starts as base: an option the message does not carry keeps base's value (a warning), an
// unknown key, a value out of range or a text the option refuses keeps base's value (a warning each). false: not a
// message of this format (magic, format, truncated, trailing bytes): *out is base, why says it. *revision gets the
// message's revision when true. *warnings (may be NULL) counts the warnings.
bool DecodeLive(const unsigned char* p, size_t n, const Options& base, Options* out, unsigned* revision, WarnFn warn,
                void* ctx, unsigned* warnings, char* why, size_t whyCap);

// One line naming what changed between two sets of values: "[Extras] FixSmoothWheel 1 -> 0 (A), ..." (the group letter
// of 4.3, vp64_options.h LiveGroupLetter); "no value changed" when none. Returns the full length, as snprintf.
size_t DescribeChanges(const Options& from, const Options& to, char* buf, size_t cap);
// The number of options (whole-number and text) whose value differs between from and to.
int CountChanges(const Options& from, const Options& to);
}  // namespace Vp64Opt
