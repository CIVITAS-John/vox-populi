// clean_text.h - e-mail addresses, IP addresses and short Steam ids out of a report's text (ticket 6029), and UTF-16 as UTF-8 so
// that they are seen. Header only: one implementation for vp64helper's zip and report (proxy/helper/helper_bundle.cpp) and for
// the proxy's error report folder (proxy_report.cpp, ticket 6042). The rule and its limits:
// research/06-tooling-and-workflows/bug-report-bundle.md 5.2a. Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <windows.h>

#include <string>

namespace CleanText
{
// UTF-16 as UTF-8, so that the cleaning sees its words (ticket 6029).
enum { kBytes = 0, kLe = 1, kBe = 2 };

// By the mark, else by the first 4 KB: nearly every second byte 0 and no other one (a text of plain letters).
inline int Utf16Form(const std::string& s)
{
	if (s.size() >= 2 && (unsigned char)s[0] == 0xFF && (unsigned char)s[1] == 0xFE) return kLe;
	if (s.size() >= 2 && (unsigned char)s[0] == 0xFE && (unsigned char)s[1] == 0xFF) return kBe;
	const size_t n = (s.size() < 4096 ? s.size() : 4096) / 2;
	size_t zero[2] = {0, 0};
	for (size_t i = 0; i < n * 2; ++i)
		if (s[i] == 0) ++zero[i & 1];
	if (n >= 4 && zero[0] == 0 && zero[1] * 10 >= n * 9) return kLe;
	if (n >= 4 && zero[1] == 0 && zero[0] * 10 >= n * 9) return kBe;
	return kBytes;
}

inline void ToUtf8Bytes(std::string* s, int form)
{
	if (form == kBytes) return;
	std::wstring w;
	w.reserve(s->size() / 2);
	for (size_t i = 0; i + 1 < s->size(); i += 2)
	{
		const unsigned char a = (unsigned char)(*s)[i], b = (unsigned char)(*s)[i + 1];
		const wchar_t c = (wchar_t)(form == kLe ? a | (b << 8) : b | (a << 8));
		if (i > 0 || c != 0xFEFF) w += c;
	}
	const int n = w.empty() ? 0 : WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), NULL, 0, NULL, NULL);
	s->assign(n > 0 ? n : 0, '\0');
	if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &(*s)[0], n, NULL, NULL);
}

inline bool Dig(char c) { return c >= '0' && c <= '9'; }
inline bool Let(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
inline bool Word(char c) { return Dig(c) || Let(c) || c == '_' || (unsigned char)c >= 0x80; }
inline bool Hex(char c) { return Dig(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
inline char Low(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

inline bool OneOf(const std::string& w, const char* const* list)
{
	for (; *list; ++list)
		if (w == *list) return true;
	return false;
}

inline size_t Digits(const std::string& s, size_t i)
{
	const size_t b = i;
	while (i < s.size() && Dig(s[i])) ++i;
	return i - b;
}

// The end of an IPv4 form at i (four parts of 0 to 255, not inside a longer number or word), else 0; its parts in p.
inline size_t Quad(const std::string& s, size_t i, int p[4])
{
	if (i > 0 && (Word(s[i - 1]) || (s[i - 1] == '.' && i > 1 && Word(s[i - 2])))) return 0;
	for (int k = 0; k < 4; ++k)
	{
		const size_t n = Digits(s, i);
		if (n == 0 || n > 3 || (n > 1 && s[i] == '0')) return 0;
		p[k] = 0;
		for (size_t j = 0; j < n; ++j) p[k] = p[k] * 10 + (s[i + j] - '0');
		if (p[k] > 255) return 0;
		i += n;
		if (k < 3)
		{
			if (i >= s.size() || s[i] != '.') return 0;
			++i;
		}
	}
	if (i < s.size() && (Word(s[i]) || ((s[i] == '.' || s[i] == '-') && i + 1 < s.size() && Word(s[i + 1]) &&
	                                    !(s[i] == '-' && Dig(s[i + 1]))))) return 0;
	return i;
}

inline bool NobodysQuad(const int p[4]) { return p[0] == 0 || p[0] == 127 || p[0] >= 224; }   // no one's address

// The word right before i on its line (lower case), over spaces and punctuation.
inline std::string WordBefore(const std::string& s, size_t i)
{
	while (i > 0 && !Word(s[i - 1]) && s[i - 1] != '\n') --i;
	size_t b = i;
	while (b > 0 && Let(s[b - 1])) --b;
	std::string w;
	for (; b < i; ++b) w += Low(s[b]);
	return w;
}

inline bool NetworkLine(const std::string& s, size_t i)
{
	static const char* const kNet[] = {"ip", "addr", "address", "addresses", "peer", "peers", "host", "socket", "port", "udp", "tcp",
	                                   "remote", "lan", "nat", "endpoint", 0};
	size_t b = i, e = i;
	while (b > 0 && s[b - 1] != '\n' && i - b < 2000) --b;
	while (e < s.size() && s[e] != '\n' && e - i < 2000) ++e;
	std::string w;
	for (; b <= e; ++b)
	{
		if (b < e && Let(s[b])) w += Low(s[b]);
		else if (!w.empty())
		{
			if (OneOf(w, kNet) || w.compare(0, 7, "connect") == 0) return true;
			w.clear();
		}
	}
	return false;
}

inline bool QuadIsAddress(const std::string& s, size_t i, size_t e, const int p[4], bool networkLog)
{
	static const char* const kVersion[] = {"version", "ver", "v", "build", "release", "driver", "runtime", "sdk", "revision", "patch",
	                                       "dll", "exe", "vp", "windows", "assembly", 0};
	if (NobodysQuad(p) || OneOf(WordBefore(s, i), kVersion)) return false;
	if (e + 1 < s.size() && s[e] == ':' && Dig(s[e + 1])) return true;   // a port
	const int large = (p[1] >= 20) + (p[2] >= 20) + (p[3] >= 20);
	return networkLog || p[0] >= 20 || large >= 2 || NetworkLine(s, i);
}

// The end of an IPv6 address at i, else 0: eight groups, or one "::" and fewer, the last two as an IPv4 form or not; the
// first group one that addresses in use have, so that times, hashes and C++ names are none.
inline size_t Six(const std::string& s, size_t i)
{
	size_t e = i;
	while (e < s.size() && (Hex(s[e]) || s[e] == ':')) ++e;
	const bool mapped = e - i >= 7 && s[i] == ':' && s[i + 1] == ':' && Low(s[i + 2]) == 'f' && Low(s[i + 3]) == 'f' &&
	                    Low(s[i + 4]) == 'f' && Low(s[i + 5]) == 'f' && s[i + 6] == ':';
	if (!mapped)
	{
		if (e - i < 6 || !Hex(s[i + 1]) || !Hex(s[i + 2]) || !Hex(s[i + 3]) || s[i + 4] != ':') return 0;
		const char a = Low(s[i]), b = Low(s[i + 1]), c = Low(s[i + 2]);
		if (!(a == '2' || a == '3' || (a == 'f' && (b == 'c' || b == 'd')) || (a == 'f' && b == 'e' && (c == '8' || c == '9' || c == 'a' || c == 'b'))))
			return 0;
	}
	int groups = 0, runs = 0;
	size_t j = i;
	while (j < s.size())
	{
		if (s[j] == ':' && j + 1 < s.size() && s[j + 1] == ':')
		{
			++runs;
			j += 2;
		}
		else if (groups > 0 && s[j] == ':' && j + 1 < s.size() && Hex(s[j + 1])) ++j;
		else if (groups > 0) break;
		size_t n = 0;
		while (j + n < s.size() && Hex(s[j + n])) ++n;
		if (n == 0) break;
		int p[4];
		if (Dig(s[j]) && j + n < s.size() && s[j + n] == '.')
		{
			// Quad looks at the character before: a ':' here
			const size_t q = Quad(s, j, p);
			if (q)
			{
				groups += 2;
				j = q;
				break;
			}
		}
		if (n > 4) return 0;
		++groups;
		j += n;
		if (j >= s.size() || s[j] != ':') break;
	}
	if (j < s.size() && (Word(s[j]) || (s[j] == ':' && j + 1 < s.size() && s[j + 1] == ':'))) return 0;
	return (runs == 0 && groups == 8) || (runs == 1 && groups >= 2 && groups <= 7) ? j : 0;
}

// The end of a short Steam id at i, else 0: [U:1:N], U:1:N, STEAM_x:y:N
inline size_t ShortSteam(const std::string& s, size_t i)
{
	const size_t b = i;
	if (s[i] == '[') ++i;
	if (i > 0 && Word(s[i - 1])) return 0;
	const bool old = s.size() - i > 6 && Low(s[i]) == 's' && Low(s[i + 1]) == 't' && Low(s[i + 2]) == 'e' && Low(s[i + 3]) == 'a' &&
	                 Low(s[i + 4]) == 'm' && s[i + 5] == '_';
	if (old) i += 6;
	else if (s.size() - i > 4 && Low(s[i]) == 'u' && s[i + 1] == ':') i += 2;
	else return 0;
	if (i + 2 >= s.size() || !Dig(s[i]) || s[i + 1] != ':') return 0;
	i += 2;
	if (old)
	{
		if (i + 2 >= s.size() || (s[i] != '0' && s[i] != '1') || s[i + 1] != ':') return 0;
		i += 2;
	}
	const size_t n = Digits(s, i);
	if (n == 0 || n > 10 || (i + n < s.size() && Word(s[i + n]))) return 0;
	i += n;
	if (s[b] == '[')
	{
		while (i < s.size() && (Dig(s[i]) || s[i] == ':')) ++i;   // [U:1:N:instance]
		if (i >= s.size() || s[i] != ']') return 0;
		++i;
	}
	return i;
}

inline bool MailChar(char c) { return Word(c) || c == '.' || c == '-' || c == '+' || c == '%'; }

// The end of the domain after the '@' at i, else 0
inline size_t MailDomain(const std::string& s, size_t i)
{
	static const char* const kFiles[] = {"dll", "exe", "lib", "obj", "pdb", "cpp", "lua", "log", "txt", "ini", "xml", "sql", 0};
	size_t j = ++i;
	for (; j < s.size() && (Dig(s[j]) || Let(s[j]) || s[j] == '-' || s[j] == '.'); ++j)
		if (s[j] == '.' && (j == i || s[j - 1] == '.')) break;
	while (j > i && (s[j - 1] == '.' || s[j - 1] == '-')) --j;   // a sentence's end
	const size_t dot = s.rfind('.', j - 1);
	if (j == i || dot == std::string::npos || dot <= i || (j < s.size() && (s[j] == '@' || s[j] == '_'))) return 0;
	std::string last;
	for (size_t k = dot + 1; k < j; ++k)
	{
		if (!Let(s[k])) return 0;
		last += Low(s[k]);
	}
	return last.size() >= 2 && last.size() <= 24 && !OneOf(last, kFiles) ? j : 0;
}

inline std::string CleanPersonal(const std::string& s, bool networkLog)
{
	std::string out;
	out.reserve(s.size());
	size_t from = 0;   // copied so far
	for (size_t i = 0; i < s.size(); ++i)
	{
		const char c = s[i];
		const char* mark = 0;
		size_t b = i, e = 0;
		if (c == '@')
		{
			while (b > from && MailChar(s[b - 1])) --b;
			if (b < i && (e = MailDomain(s, i)) != 0) mark = "<email>";
		}
		else if (c == '[' || ((c == 'U' || c == 'u' || c == 'S' || c == 's') && (i == 0 || !Word(s[i - 1]))))
		{
			if ((e = ShortSteam(s, i)) != 0) mark = "<steamid>";
		}
		else if ((Dig(c) || c == ':' || c == 'f' || c == 'F') && (i == 0 || !Word(s[i - 1])))
		{
			if ((c != ':' || (i + 1 < s.size() && s[i + 1] == ':')) && (e = Six(s, i)) != 0) mark = "<ip>";
			int p[4];
			if (!mark && Dig(c) && (e = Quad(s, i, p)) != 0 && QuadIsAddress(s, i, e, p, networkLog)) mark = "<ip>";
		}
		if (!mark) continue;
		out.append(s, from, b - from);
		out += mark;
		from = e;
		i = e - 1;
	}
	out.append(s, from, std::string::npos);
	return out;
}

inline bool NetworkLogName(const std::string& name)
{
	const size_t at = name.find_last_of("/\\") + 1;   // npos + 1 is 0
	return name.size() > at + 4 && Low(name[at]) == 'n' && Low(name[at + 1]) == 'e' && Low(name[at + 2]) == 't' && name[at + 3] == '_';
}
}  // namespace CleanText
