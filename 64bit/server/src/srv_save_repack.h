// srv_save_repack.h - the background autosave's re-deflate (ticket 5641, epic 5628 child C9, inventory row R1;
// research/08-performance/mt-ai-c9.md, saves-off-the-game-thread.md way (b1)).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Adapted from OberjarlMagnus's "VP64 Multithreaded AI" v0.1.0-beta (source zip SHA-256 ef3800a1...,
// research/08-performance/multithreaded-ai-port.md section 1): runtime/64bit/server/src/steam_stored_save_repack.h
// (the checks of a stored save and its repack) and steam_save_worker.h (the worker on two inherited handles). Changed for
// VP64: one header for both the server's verb and civ5save.exe, a stored-form maker for the offline tests (MakeStored),
// a probe, the exit codes named, a test-only delay, and the limits as constants of their own.
//
// What it does: the proxy lets the EXE write a post-turn autosave with zlib level 0 (a valid save, about the body's
// size). A child process (VP64Server.exe --stored-save-repack IN OUT, the two numbers inherited handle values) reads that
// stored save, inflates its body, deflates it again exactly as the game does (Civ5Pack: zlib 1.2.3, level 6, the game's
// pieces), inflates the result and compares it with the body, and writes the result into the output handle. The proxy
// then renames it over the stored save (proxy_bgsave.cpp). The result equals the file the stock EXE writes for the same
// game state (server-host.md section 9: the server's writer equals the game's on the corpus).
//
// No file system operation here other than the two handles' reads and writes.
#pragma once
#include "srv_civ5save.h"
#include <windows.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "zlib.h"

namespace SrvSaveRepack
{
// The verb's exit codes (the proxy logs them).
enum
{
	kExitOk = 0,
	kExitBadInput = 2,      // bad arguments, a handle that is not a regular file, a read failed, the output is not empty
	kExitRefused = 3,       // the input is not a stored save of the game's form, or the repack's own check failed
	kExitWriteFailed = 4,   // the output could not be written or flushed
	kExitProbe = 0          // --stored-save-repack --probe: the verb exists
};

const size_t kPieceBytes = 64u * 1024u;
const size_t kMaxBodyBytes = 64u * 1024u * 1024u;   // a huge late 43-civ body is about 42 MB (cut-saves.md 1)
const size_t kMaxPrefixBytes = 8u * 1024u * 1024u;
const size_t kMaxFileBytes = kMaxBodyBytes + kMaxPrefixBytes + 1024u * 1024u;

namespace Detail
{
// The game's container puts piece lengths between parts of one zlib stream: read the stream across them.
class Pieces
{
	const std::string& m_file;
	const std::vector<std::pair<size_t, size_t> >& m_blocks;
	size_t m_piece;
	size_t m_offset;
	Pieces& operator=(const Pieces&);

public:
	Pieces(const std::string& data, const Civ5SaveParts& parts) : m_file(data), m_blocks(parts.pieces), m_piece(0), m_offset(0) {}
	bool Done() const { return m_piece == m_blocks.size(); }
	int Read()
	{
		if(Done())
			return -1;
		const int value = static_cast<unsigned char>(m_file[m_blocks[m_piece].first + m_offset]);
		Skip(1);
		return value;
	}
	bool Skip(size_t bytes)
	{
		while(bytes && !Done())
		{
			const size_t left = m_blocks[m_piece].second - m_offset;
			if(bytes < left)
			{
				m_offset += bytes;
				return true;
			}
			bytes -= left;
			++m_piece;
			m_offset = 0;
		}
		return bytes == 0;
	}
};

// Every piece but the last is 64 KiB (the EXE writes a piece when its output buffer is full), the last at most that.
inline bool Framed(const Civ5SaveParts& parts)
{
	if(parts.headerBytes.size() + parts.pregame.size() > kMaxPrefixBytes || parts.pieces.empty())
		return false;
	for(size_t i = 0; i + 1 < parts.pieces.size(); ++i)
		if(parts.pieces[i].second != kPieceBytes)
			return false;
	return parts.pieces.back().second <= kPieceBytes;
}

// A level-0 body: the zlib header 78 01, then only byte-aligned non-final stored blocks, the last of them the empty
// block of the Z_SYNC_FLUSH (no final block, no Adler-32: the game's stream); no empty block before a non-empty one (a
// flush in the middle) and at most two at the end. decodedBytes = the sum of their lengths.
inline bool StoredBodySize(const std::string& file, const Civ5SaveParts& parts, size_t& decodedBytes)
{
	Pieces stream(file, parts);
	if(stream.Read() != 0x78 || stream.Read() != 0x01)
		return false;
	decodedBytes = 0;
	unsigned int lastLength = 0;
	int emptyBlocks = 0;   // review 5641 (3): empty blocks only at the end (the sync flush), at most two
	while(!stream.Done())
	{
		if(stream.Read() != 0)
			return false;
		const int lo = stream.Read();
		const int hi = stream.Read();
		const int inverseLo = stream.Read();
		const int inverseHi = stream.Read();
		if(inverseHi < 0 || (lo ^ inverseLo) != 0xff || (hi ^ inverseHi) != 0xff)
			return false;
		lastLength = static_cast<unsigned int>(lo | (hi << 8));
		if(lastLength == 0 ? ++emptyBlocks > 2 : emptyBlocks != 0)
			return false;   // a flush inside the stream: the one-flush re-deflate would not give the game's bytes
		if(lastLength > kMaxBodyBytes - decodedBytes || !stream.Skip(lastLength))
			return false;
		decodedBytes += lastLength;
	}
	return lastLength == 0 && decodedBytes != 0;
}

inline void PutU32(std::string& o, unsigned int v)
{
	const char b[4] = {(char)(v & 0xFF), (char)((v >> 8) & 0xFF), (char)((v >> 16) & 0xFF), (char)((v >> 24) & 0xFF)};
	o.append(b, 4);
}
}  // namespace Detail

// True when `file` is a whole stored save of the game's form (any size within the limits).
inline bool IsStored(const std::string& file)
{
	Civ5SaveParts parts;
	std::string why;
	size_t n = 0;
	return file.size() <= kMaxFileBytes && Civ5Split(file, parts, why) && Detail::Framed(parts) &&
	       Detail::StoredBodySize(file, parts, n);
}

// For a closed level-0 autosave: the same save as the stock EXE writes it. On false `output` is untouched and `why`
// says what failed; nothing is written anywhere.
inline bool Repack(const std::string& file, std::string& output, std::string& why)
{
	if(file.size() > kMaxFileBytes || strcmp(Civ5ZlibVersion(), "1.2.3"))
	{
		why = "input exceeds the save limit or the codec is not zlib 1.2.3";
		return false;
	}
	Civ5SaveParts source;
	if(!Civ5Split(file, source, why))
		return false;
	size_t expectedBytes = 0;
	if(!Detail::Framed(source) || !Detail::StoredBodySize(file, source, expectedBytes))
	{
		why = "not a stored (level 0) save body of the game's form";
		return false;
	}
	std::string body;
	if(!Civ5Inflate(file, source, body, why))
		return false;
	if(body.size() != expectedBytes)
	{
		why = "the stored body's decoded length differs from its block lengths";
		return false;
	}
	std::string candidate;
	if(!Civ5Pack(source.headerBytes, source.pregame, body, candidate, why))
		return false;
	if(candidate.size() >= file.size())
	{
		why = "the repacked save is not smaller than the stored one";
		return false;
	}
	Civ5SaveParts target;
	if(!Civ5Split(candidate, target, why))
		return false;
	if(!Detail::Framed(target) || source.headerBytes != target.headerBytes || source.pregame != target.pregame)
	{
		why = "the repacked save changed the header, the pregame or the piece framing";
		return false;
	}
	std::string verification;
	if(!Civ5Inflate(candidate, target, verification, why))
		return false;
	if(verification != body)
	{
		why = "the repacked save inflates to a different body";
		return false;
	}
	why.clear();
	output.swap(candidate);
	return true;
}

// Tests: the stored form the EXE writes with deflateInit_ at level 0, from a normal save. The EXE's compressing stream
// deflates each write call it gets (Z_NO_FLUSH; the proxy hands the server's bodies over in pieces), writes a 64 KiB
// piece whenever its output buffer is full, then Z_SYNC_FLUSH, deflateEnd and the rest (cut-saves.md 2). `chunk` = the
// size of the simulated write calls.
// midFlush (tests only): one Z_SYNC_FLUSH after the first chunk as well, a stream the repack must refuse.
inline bool MakeStored(const std::string& save, std::string& out, std::string& why, size_t chunk = 4096, bool midFlush = false)
{
	Civ5SaveParts parts;
	if(!Civ5Split(save, parts, why))
		return false;
	std::string body;
	if(!Civ5Inflate(save, parts, body, why))
		return false;
	z_stream z;
	memset(&z, 0, sizeof(z));
	if(deflateInit(&z, 0) != Z_OK)
	{
		why = "deflateInit(0) failed";
		return false;
	}
	std::string comp;
	std::vector<unsigned char> buf(kPieceBytes);
	z.next_out = &buf[0];
	z.avail_out = (uInt)buf.size();
	size_t at = 0;
	bool ok = true;
	for(int flush = Z_NO_FLUSH; ok;)
	{
		bool midNow = false;
		if(z.avail_in == 0 && at < body.size() && flush == Z_NO_FLUSH)
		{
			if(midFlush && at == chunk)
				midNow = true;   // the first chunk is in: flush before the next one
			else
			{
				const size_t n = body.size() - at < chunk ? body.size() - at : chunk;
				z.next_in = (Bytef*)body.data() + at;
				z.avail_in = (uInt)n;
				at += n;
			}
		}
		const int rc = deflate(&z, midNow ? Z_SYNC_FLUSH : flush);
		if(midNow && z.avail_out != 0)
			midFlush = false;   // the flush is complete (a full output buffer flushes again next round)
		if(rc != Z_OK && rc != Z_BUF_ERROR)
		{
			ok = false;
			why = "deflate failed";
			break;
		}
		if(z.avail_out == 0)
		{
			comp.append((const char*)&buf[0], buf.size());
			z.next_out = &buf[0];
			z.avail_out = (uInt)buf.size();
			continue;
		}
		if(z.avail_in != 0 || at < body.size())
			continue;
		if(flush == Z_SYNC_FLUSH)
			break;
		flush = Z_SYNC_FLUSH;
	}
	comp.append((const char*)&buf[0], buf.size() - z.avail_out);
	deflateEnd(&z);
	if(!ok)
		return false;
	out = parts.headerBytes + parts.pregame;
	Detail::PutU32(out, 2);
	for(size_t i = 0; i < comp.size(); i += kPieceBytes)
	{
		const size_t len = comp.size() - i < kPieceBytes ? comp.size() - i : kPieceBytes;
		Detail::PutU32(out, (unsigned int)len);
		out.append(comp, i, len);
	}
	return true;
}

namespace Worker
{
inline HANDLE ParseHandle(const char* token)
{
	char* end = NULL;
	errno = 0;
	const unsigned long long value = _strtoui64(token, &end, 10);
	if(!value || errno || !end || *end || end == token || reinterpret_cast<HANDLE>(value) == INVALID_HANDLE_VALUE)
		return NULL;
	return reinterpret_cast<HANDLE>(value);
}

inline bool Info(HANDLE file, BY_HANDLE_FILE_INFORMATION& info)
{
	return file && GetFileType(file) == FILE_TYPE_DISK && GetFileInformationByHandle(file, &info) &&
	       !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
}

// Test only: VP64_BACKGROUND_AUTOSAVE_TEST_DELAY_MS (0-60000) holds the worker before it writes, so that the tests can
// act while a job runs (a load, a quit, a second save). Never set by the product.
inline void TestDelay()
{
	char v[16];
	const DWORD n = GetEnvironmentVariableA("VP64_BACKGROUND_AUTOSAVE_TEST_DELAY_MS", v, sizeof(v));
	if(n == 0 || n >= sizeof(v))
		return;
	const long ms = strtol(v, NULL, 10);
	if(ms > 0 && ms <= 60000)
		Sleep((DWORD)ms);
}

// The input handle: the stored save (read from its start); the output: an empty regular file of another identity.
inline int RepackHandles(HANDLE input, HANDLE output)
{
	BY_HANDLE_FILE_INFORMATION source = {}, target = {};
	if(!Info(input, source) || !Info(output, target) || source.nFileSizeHigh || !source.nFileSizeLow ||
	   source.nFileSizeLow > kMaxFileBytes || target.nFileSizeHigh || target.nFileSizeLow ||
	   (source.dwVolumeSerialNumber == target.dwVolumeSerialNumber && source.nFileIndexHigh == target.nFileIndexHigh &&
	    source.nFileIndexLow == target.nFileIndexLow))
		return kExitBadInput;
	LARGE_INTEGER start = {};
	if(!SetFilePointerEx(input, start, NULL, FILE_BEGIN) || !SetFilePointerEx(output, start, NULL, FILE_BEGIN))
		return kExitBadInput;
	std::string file(source.nFileSizeLow, '\0');
	DWORD transferred = 0;
	if(!ReadFile(input, &file[0], source.nFileSizeLow, &transferred, NULL) || transferred != source.nFileSizeLow)
		return kExitBadInput;
	std::string packed, why;
	if(!Repack(file, packed, why) || packed.empty())
		return kExitRefused;
	TestDelay();
	if(!WriteFile(output, packed.data(), static_cast<DWORD>(packed.size()), &transferred, NULL) ||
	   transferred != packed.size() || !FlushFileBuffers(output))
		return kExitWriteFailed;
	return kExitOk;
}

// The verb: `--stored-save-repack IN OUT` (decimal handle values inherited from the proxy) or `--stored-save-repack
// --probe`. Returns -1 when argv is not this verb.
inline int Verb(int argc, char** argv)
{
	if(argc < 2 || strcmp(argv[1], "--stored-save-repack"))
		return -1;
	if(argc == 3 && !strcmp(argv[2], "--probe"))
		return kExitProbe;
	if(argc != 4)
		return kExitBadInput;
	try
	{
		return RepackHandles(ParseHandle(argv[2]), ParseHandle(argv[3]));
	}
	catch(...)
	{
		return kExitBadInput;
	}
}
}  // namespace Worker
}  // namespace SrvSaveRepack
