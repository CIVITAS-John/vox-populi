// helper_bundle.h: the parts of vp64helper's bug report zip (ticket 5456, fork issue #74) that need no player folder:
// a zip file written as a stream with deflated or stored entries, and the head-and-tail read of a large text file.
// Built into vp64helper.exe (proxy/build_proxy.py step 5b) with zlib's deflate (deps/third-party.lock [zlib-helper],
// linked statically: the helper's imports stay kernel32, user32, gdi32, shell32). Unit test:
// proxy/tools/rt_tests/bundle_unit.cpp (run by proxy/tools/test_vp64helper.py). Knowledge base:
// research/06-tooling-and-workflows/bug-report-bundle.md.
#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace HelperBundle
{
// CRC-32 (zip's, zlib's crc32) of n bytes, continuing from crc (0 to start).
unsigned long Crc32(const void* p, size_t n, unsigned long crc = 0);

// Raw deflate (zip method 8: no zlib header, window 32 KB, level 6) of in into *out. False on a zlib error.
bool Deflate(const std::string& in, std::string* out);

// One entry made ready for the zip: its name (UTF-8, '/' separators), its bytes as they go into the file (deflated or
// stored), the CRC and size of the original bytes, and the method (0 stored, 8 deflated).
struct Packed
{
	std::string name;
	std::string data;
	unsigned long crc;
	unsigned long rawSize;
	unsigned method;
	Packed() : crc(0), rawSize(0), method(0) {}
};

// Makes p from raw: deflated when deflate is true and the deflated bytes are smaller, else stored. False when the
// deflate failed or raw is 2 GB or more (no zip64 here).
bool Pack(const std::string& name, const std::string& raw, bool deflate, Packed* p);

// A zip file written entry by entry: the local header and the bytes go to the file at once (nothing of an earlier
// entry is held in memory), the central directory is kept (small) and written by Finish. The file is made with
// CREATE_NEW. Finish puts the entries named in first (in that order) at the head of the central directory, so a
// reader lists them first whatever order they were written in. Abort (and the destructor before Finish) closes and
// deletes the file. Sizes are bounded by 4 GB minus one (no zip64): Add refuses an entry that would pass it.
class ZipWriter
{
public:
	ZipWriter();
	~ZipWriter();
	bool Open(const std::wstring& path, const SYSTEMTIME& when, DWORD* err);
	bool Add(const Packed& p, DWORD* err);
	bool Finish(const std::vector<std::string>& first, DWORD* err);
	void Abort();
	unsigned long long Size() const { return size_; }   // bytes written so far (local headers and data)
	size_t Count() const { return entries_.size(); }
	// What Finish will add for the central directory and its end record, for count entries whose names total nameBytes.
	static unsigned long long DirectoryBytes(size_t count, size_t nameBytes);

private:
	struct Entry
	{
		std::string name;
		unsigned long crc, packed, raw, offset;
		unsigned method;
	};
	bool Write(const std::string& bytes, DWORD* err);
	HANDLE h_;
	std::wstring path_;
	unsigned dosTime_, dosDate_;
	unsigned long long size_;
	std::vector<Entry> entries_;
	bool done_;
};

// A text file for a report or the bundle: whole when it has at most wholeMax bytes; else its first head bytes and its
// last tail bytes, each cut at a line start (head back to its last line end, tail on from its first), with one line
// between them: "[... <label>: <n> bytes of this file left out here; the first <h> KB and the last <t> KB are kept ...]".
// *size is the file's size. The file is opened with read, write and delete sharing (a log still being written can be
// read). False with *err when it cannot be opened or read. A UTF-16 file (by its mark, or nearly every second byte 0) comes
// out as UTF-8 without a mark (ticket 6029).
bool ReadCut(const std::wstring& path, size_t wholeMax, size_t head, size_t tail, const char* label, std::string* out,
             bool* cut, unsigned long long* size, DWORD* err);

// Ticket 6029: e-mail addresses, IPv4 and IPv6 addresses and short Steam ids ([U:1:N], STEAM_x:y:N) of a UTF-8 text as <email>,
// <ip>, <steamid>. A version number of four small parts looks like an IPv4 address: networkLog (NetworkLogName: net_*) says that
// the text is a network log, where only a version word before it keeps it. The rule: bug-report-bundle.md 5.2a.
std::string CleanPersonal(const std::string& text, bool networkLog);
bool NetworkLogName(const std::string& entryName);

// The whole file (any size up to maxBytes; larger: false with *err = ERROR_FILE_TOO_LARGE), for the saves and dumps.
bool ReadWhole(const std::wstring& path, unsigned long long maxBytes, std::string* out, DWORD* err);
}  // namespace HelperBundle
