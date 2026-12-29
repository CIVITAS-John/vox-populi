// helper_bundle.cpp: see helper_bundle.h (ticket 5456). zlib 1.3.1 (deps/third-party.lock [zlib-helper]; its notice is
// in the installer's third-party notices) is compiled into the helper by proxy/build_proxy.py step 5b.
#include "helper_bundle.h"

#include "../src/clean_text.h"   // header only, by path (tickets 6029, 6042)

#include "zlib.h"

#include <stdio.h>
#include <string.h>

namespace HelperBundle
{
unsigned long Crc32(const void* p, size_t n, unsigned long crc)
{
	const unsigned char* b = (const unsigned char*)p;
	uLong c = (uLong)crc;
	while (n > 0)
	{
		const uInt part = n > 0x40000000u ? 0x40000000u : (uInt)n;
		c = crc32(c, b, part);
		b += part;
		n -= part;
	}
	return (unsigned long)c;
}

bool Deflate(const std::string& in, std::string* out)
{
	out->clear();
	z_stream z;
	memset(&z, 0, sizeof(z));
	// raw deflate (negative window bits): zip's method 8 carries no zlib header or adler32
	if (deflateInit2(&z, 6, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) != Z_OK) return false;
	const uLong bound = deflateBound(&z, (uLong)in.size());
	out->resize((size_t)bound);
	z.next_in = (Bytef*)(in.empty() ? "" : in.data());
	z.avail_in = (uInt)in.size();
	z.next_out = (Bytef*)&(*out)[0];
	z.avail_out = (uInt)out->size();
	const int rc = deflate(&z, Z_FINISH);
	const uLong n = z.total_out;
	deflateEnd(&z);
	if (rc != Z_STREAM_END)
	{
		out->clear();
		return false;
	}
	out->resize((size_t)n);
	return true;
}

bool Pack(const std::string& name, const std::string& raw, bool deflate, Packed* p)
{
	if (raw.size() >= 0x80000000u) return false;
	p->name = name;
	p->crc = Crc32(raw.data(), raw.size());
	p->rawSize = (unsigned long)raw.size();
	std::string d;
	if (deflate && !raw.empty())
	{
		if (!Deflate(raw, &d)) return false;
		if (d.size() < raw.size())
		{
			p->data.swap(d);
			p->method = 8;
			return true;
		}
	}
	p->data = raw;
	p->method = 0;
	return true;
}

namespace
{
void Put16(std::string& s, unsigned v)
{
	s += (char)(v & 0xFF);
	s += (char)((v >> 8) & 0xFF);
}

void Put32(std::string& s, unsigned long v)
{
	Put16(s, (unsigned)(v & 0xFFFF));
	Put16(s, (unsigned)((v >> 16) & 0xFFFF));
}

const unsigned long long kZipMax = 0xFFFFFFFFull;   // no zip64
}  // namespace

ZipWriter::ZipWriter() : h_(INVALID_HANDLE_VALUE), dosTime_(0), dosDate_(0), size_(0), done_(false) {}

ZipWriter::~ZipWriter()
{
	if (!done_) Abort();
}

bool ZipWriter::Open(const std::wstring& path, const SYSTEMTIME& t, DWORD* err)
{
	path_ = path;
	h_ = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h_ == INVALID_HANDLE_VALUE)
	{
		*err = GetLastError();
		done_ = true;   // nothing of ours to delete
		return false;
	}
	dosTime_ = (unsigned)((t.wHour << 11) | (t.wMinute << 5) | (t.wSecond / 2));
	dosDate_ = (unsigned)(((t.wYear < 1980 ? 0 : t.wYear - 1980) << 9) | (t.wMonth << 5) | t.wDay);
	return true;
}

bool ZipWriter::Write(const std::string& bytes, DWORD* err)
{
	size_t at = 0;
	while (at < bytes.size())
	{
		const DWORD part = (DWORD)((bytes.size() - at) > (1u << 24) ? (1u << 24) : (bytes.size() - at));
		DWORD put = 0;
		if (!WriteFile(h_, bytes.data() + at, part, &put, NULL) || put != part)
		{
			*err = GetLastError();
			if (*err == 0) *err = ERROR_WRITE_FAULT;
			return false;
		}
		at += part;
	}
	size_ += bytes.size();
	return true;
}

bool ZipWriter::Add(const Packed& p, DWORD* err)
{
	if (h_ == INVALID_HANDLE_VALUE || done_)
	{
		*err = ERROR_INVALID_HANDLE;
		return false;
	}
	if (size_ + 30 + p.name.size() + p.data.size() > kZipMax || p.name.size() > 0xFFFF || entries_.size() >= 0xFFFF)
	{
		*err = ERROR_FILE_TOO_LARGE;
		return false;
	}
	Entry e;
	e.name = p.name;
	e.crc = p.crc;
	e.packed = (unsigned long)p.data.size();
	e.raw = p.rawSize;
	e.offset = (unsigned long)size_;
	e.method = p.method;
	std::string hdr;
	Put32(hdr, 0x04034b50ul);
	Put16(hdr, 20);         // version needed: 2.0 (deflate)
	Put16(hdr, 0x0800);     // the name is UTF-8
	Put16(hdr, e.method);
	Put16(hdr, dosTime_);
	Put16(hdr, dosDate_);
	Put32(hdr, e.crc);
	Put32(hdr, e.packed);
	Put32(hdr, e.raw);
	Put16(hdr, (unsigned)e.name.size());
	Put16(hdr, 0);          // no extra field
	hdr += e.name;
	if (!Write(hdr, err) || !Write(p.data, err)) return false;
	entries_.push_back(e);
	return true;
}

unsigned long long ZipWriter::DirectoryBytes(size_t count, size_t nameBytes)
{
	return 46ull * count + nameBytes + 22;
}

bool ZipWriter::Finish(const std::vector<std::string>& first, DWORD* err)
{
	if (h_ == INVALID_HANDLE_VALUE || done_)
	{
		*err = ERROR_INVALID_HANDLE;
		return false;
	}
	std::vector<size_t> order;
	std::vector<bool> taken(entries_.size(), false);
	for (size_t f = 0; f < first.size(); ++f)
		for (size_t i = 0; i < entries_.size(); ++i)
			if (!taken[i] && entries_[i].name == first[f])
			{
				order.push_back(i);
				taken[i] = true;
				break;
			}
	for (size_t i = 0; i < entries_.size(); ++i)
		if (!taken[i]) order.push_back(i);
	std::string cd;
	for (size_t k = 0; k < order.size(); ++k)
	{
		const Entry& e = entries_[order[k]];
		Put32(cd, 0x02014b50ul);
		Put16(cd, 20);           // made by: MS-DOS, 2.0
		Put16(cd, 20);           // version needed
		Put16(cd, 0x0800);
		Put16(cd, e.method);
		Put16(cd, dosTime_);
		Put16(cd, dosDate_);
		Put32(cd, e.crc);
		Put32(cd, e.packed);
		Put32(cd, e.raw);
		Put16(cd, (unsigned)e.name.size());
		Put16(cd, 0);            // no extra field
		Put16(cd, 0);            // no comment
		Put16(cd, 0);            // disk 0
		Put16(cd, 0);            // internal attributes
		Put32(cd, 0);            // external attributes
		Put32(cd, e.offset);
		cd += e.name;
	}
	const unsigned long long cdOff = size_;
	if (cdOff + cd.size() + 22 > kZipMax)
	{
		*err = ERROR_FILE_TOO_LARGE;
		return false;
	}
	const unsigned long dirSize = (unsigned long)cd.size();
	Put32(cd, 0x06054b50ul);   // the end record
	Put16(cd, 0);              // this disk
	Put16(cd, 0);              // the directory's disk
	Put16(cd, (unsigned)entries_.size());
	Put16(cd, (unsigned)entries_.size());
	Put32(cd, dirSize);
	Put32(cd, (unsigned long)cdOff);
	Put16(cd, 0);              // no comment
	if (!Write(cd, err)) return false;
	if (!FlushFileBuffers(h_))
	{
		*err = GetLastError();
		return false;
	}
	CloseHandle(h_);
	h_ = INVALID_HANDLE_VALUE;
	done_ = true;
	return true;
}

void ZipWriter::Abort()
{
	if (h_ != INVALID_HANDLE_VALUE)
	{
		CloseHandle(h_);
		h_ = INVALID_HANDLE_VALUE;
		DeleteFileW(path_.c_str());
	}
	done_ = true;
}

namespace
{
bool ReadAt(HANDLE f, unsigned long long at, size_t n, std::string* s, DWORD* e)
{
	LARGE_INTEGER li;
	li.QuadPart = (LONGLONG)at;
	s->resize(n);
	if (!SetFilePointerEx(f, li, NULL, FILE_BEGIN))
	{
		*e = GetLastError();
		return false;
	}
	size_t got = 0;
	while (got < n)
	{
		const DWORD part = (DWORD)((n - got) > (1u << 24) ? (1u << 24) : (n - got));
		DWORD r = 0;
		if (!ReadFile(f, &(*s)[got], part, &r, NULL))
		{
			*e = GetLastError();
			return false;
		}
		if (r == 0) break;   // the file got shorter while it was read
		got += r;
	}
	s->resize(got);
	return true;
}

HANDLE OpenShared(const std::wstring& path, unsigned long long* size, DWORD* err)
{
	HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
	                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
	{
		*err = GetLastError();
		return h;
	}
	LARGE_INTEGER sz;
	if (!GetFileSizeEx(h, &sz))
	{
		*err = GetLastError();
		CloseHandle(h);
		return INVALID_HANDLE_VALUE;
	}
	*size = (unsigned long long)sz.QuadPart;
	return h;
}
}  // namespace

bool ReadCut(const std::wstring& path, size_t wholeMax, size_t head, size_t tail, const char* label, std::string* out,
             bool* cut, unsigned long long* size, DWORD* err)
{
	*cut = false;
	out->clear();
	*size = 0;
	HANDLE h = OpenShared(path, size, err);
	if (h == INVALID_HANDLE_VALUE) return false;
	bool ok;
	if (*size <= (unsigned long long)wholeMax)
	{
		ok = ReadAt(h, 0, (size_t)*size, out, err);
		CleanText::ToUtf8Bytes(out, CleanText::Utf16Form(*out));
	}
	else
	{
		std::string hd, tl;
		ok = ReadAt(h, 0, head & ~(size_t)1, &hd, err);
		const int form = CleanText::Utf16Form(hd);
		const unsigned long long at = *size - tail;
		ok = ok && ReadAt(h, form ? at & ~1ull : at, tail, &tl, err);
		const size_t read = hd.size() + tl.size();
		if (ok)
		{
			CleanText::ToUtf8Bytes(&hd, form);
			CleanText::ToUtf8Bytes(&tl, form);
			const size_t hn = hd.rfind('\n');
			if (hn != std::string::npos) hd.erase(hn + 1);
			const size_t tn = tl.find('\n');
			if (tn != std::string::npos) tl.erase(0, tn + 1);
			char mark[256];
			_snprintf_s(mark, sizeof(mark), _TRUNCATE,
			            "[... %s: %I64u bytes of this file left out here; the first %u KB and the last %u KB are kept ...]\r\n",
			            label, (unsigned __int64)(*size - (form ? read : hd.size() + tl.size())), (unsigned)(head / 1024),
			            (unsigned)(tail / 1024));
			out->reserve(hd.size() + strlen(mark) + tl.size());
			*out = hd;
			*out += mark;
			*out += tl;
			*cut = true;
		}
	}
	CloseHandle(h);
	return ok;
}

// ---- personal data (ticket 6029): the rule and why it is so are in bug-report-bundle.md 5.2a ----
std::string CleanPersonal(const std::string& s, bool networkLog) { return CleanText::CleanPersonal(s, networkLog); }
bool NetworkLogName(const std::string& name) { return CleanText::NetworkLogName(name); }

bool ReadWhole(const std::wstring& path, unsigned long long maxBytes, std::string* out, DWORD* err)
{
	out->clear();
	unsigned long long size = 0;
	HANDLE h = OpenShared(path, &size, err);
	if (h == INVALID_HANDLE_VALUE) return false;
	bool ok = false;
	if (size > maxBytes) *err = ERROR_FILE_TOO_LARGE;
	else ok = ReadAt(h, 0, (size_t)size, out, err);
	CloseHandle(h);
	return ok;
}
}  // namespace HelperBundle
