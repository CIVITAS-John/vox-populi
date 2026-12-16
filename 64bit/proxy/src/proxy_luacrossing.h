// proxy_luacrossing.h - ticket 5491: two pieces of the proxy's per-crossing bookkeeping for a Lua call, made cheaper.
// Hand-written; used by proxy_lua.cpp and by proxy/tests/luacrossing.
//
// 1. ReplyBuf: the reply of a kRt_LuaCall. Before 5491 SendLuaCall copied every reply into a std::string; the VC9
//    library's string keeps at most 15 bytes inline, and a reply of one number (status, count, tag, value: 20 bytes) or
//    one boolean (16 bytes) is longer, so nearly every crossing allocated and freed a heap block (5488's profile, `recv`,
//    research/03-dll-engine-boundary/server-host.md 22.4). ReplyBuf keeps up to kInline bytes inside itself (on the
//    caller's stack) and only a longer reply in a string. The bytes are the same.
// 2. ReleaseQueue: the queued releases of server values of one channel (kLSRef closures the EXE's Lua collected). Every
//    Lua call flushes its channel's queue first; before 5491 it took the Lua lock on every call to find the queue empty
//    (almost always). Take now reads a count first and takes the lock only when the count says something is queued. A
//    count read just before another thread's Push misses that id until this channel's next call, exactly as if the Push
//    had come just after the flush (the order of a release against other threads' calls was never fixed).
// 3. TokenStore: an instance argument's (type name, server pointer) read without the Lua lock (below).
#ifndef PROXY_LUACROSSING_H
#define PROXY_LUACROSSING_H

#include <windows.h>
#include <intrin.h>

#include <stdint.h>
#include <string.h>
#include <new>
#include <string>
#include <vector>

namespace ProxyLuaCrossing
{
class ReplyBuf
{
public:
	enum { kInline = 256 };
	ReplyBuf() : m_p(m_inl), m_n(0) {}
	void Assign(const void* src, uint32_t n)
	{
#ifdef LUACROSSING_TODAY
		m_big.assign(n ? static_cast<const char*>(src) : "", n);  // as before 5491: always a std::string
		m_p = reinterpret_cast<const uint8_t*>(m_big.data());
#else
		if (n <= (uint32_t)kInline)
		{
			if (n) memcpy(m_inl, src, n);
			m_p = m_inl;
		}
		else
		{
			m_big.assign(static_cast<const char*>(src), n);
			m_p = reinterpret_cast<const uint8_t*>(m_big.data());
		}
#endif
		m_n = n;
	}
	const uint8_t* data() const { return m_p; }
	uint32_t size() const { return m_n; }
	std::string str() const { return std::string(reinterpret_cast<const char*>(m_p), m_n); }
	bool equals(const void* p, uint32_t n) const { return n == m_n && (!n || memcmp(p, m_p, n) == 0); }

private:
	ReplyBuf(const ReplyBuf&);             // m_p may point into m_inl: no copies
	ReplyBuf& operator=(const ReplyBuf&);
	uint8_t m_inl[kInline];
	std::string m_big;
	const uint8_t* m_p;
	uint32_t m_n;
};

// LockT: a scoped lock type (the proxy's LuaLock). One queue per channel.
template <class LockT>
class ReleaseQueue
{
public:
	ReleaseQueue() : m_n(0) {}
	void Push(uint32_t id)
	{
		LockT l;
		m_ids.push_back(id);
		m_n = (long)m_ids.size();  // written under the lock, after the id is in
	}
	// Moves every queued id into out (empty before); false when nothing was queued.
	bool Take(std::vector<uint32_t>& out)
	{
#ifndef LUACROSSING_TODAY
		if (m_n == 0) return false;  // ticket 5491: the common case, no lock
#endif
		LockT l;
		if (m_ids.empty()) return false;
		out.swap(m_ids);
		m_n = 0;
		return true;
	}

private:
	std::vector<uint32_t> m_ids;
	volatile long m_n;
};

// 3. TokenStore: the instance tokens' (type name, server pointer), token = index + 1, never removed or changed. Before
//    5491 they were a std::vector read under the Lua lock: every instance argument of a call (the plot of each of the
//    map script's ~6 M plot reads a map) took the lock to encode itself (EncTable's TokenLookup). Entries now live in
//    chunks that never move; Append (under the caller's lock, the only writer) fills the entry, then publishes the count;
//    Lookup reads the count, then the entry, without a lock: an entry below the count is complete and never changes.
//    LockT: the proxy's LuaLock (taken by Lookup only in the LUACROSSING_TODAY arm, as before 5491).
template <class LockT>
class TokenStore
{
public:
	enum { kChunkBits = 12, kChunk = 1 << kChunkBits, kMaxChunks = 4096 };  // 16.7 M tokens
	TokenStore() : m_count(0) { memset(m_chunks, 0, sizeof(m_chunks)); }
	// Under the caller's lock (one writer at a time). Returns the new token, 0 when the store is full.
	uint32_t Append(const std::string& name, uint64_t ptr)
	{
		const uint32_t i = (uint32_t)m_count;
		const uint32_t c = i >> kChunkBits;
		if (c >= (uint32_t)kMaxChunks) return 0;
		if (!m_chunks[c])
		{
			m_chunks[c] = new (std::nothrow) Entry[kChunk];
			if (!m_chunks[c]) return 0;
		}
		Entry& e = m_chunks[c][i & (kChunk - 1)];
		e.name = name;
		e.ptr = ptr;
		_ReadWriteBarrier();
		InterlockedExchange(&m_count, (long)(i + 1));  // publish after the entry is complete
		return i + 1;
	}
	// Any thread. False for 0 or a token not appended yet.
	bool Lookup(uint32_t tok, std::string& name, uint64_t& ptr) const
	{
#ifdef LUACROSSING_TODAY
		LockT l;
#endif
		const uint32_t n = (uint32_t)m_count;
		_ReadWriteBarrier();  // the entry is read after the count (x86 keeps loads in order)
		if (tok == 0 || tok > n) return false;
		const Entry& e = m_chunks[(tok - 1) >> kChunkBits][(tok - 1) & (kChunk - 1)];
		name = e.name;
		ptr = e.ptr;
		return true;
	}
	uint32_t Count() const { return (uint32_t)m_count; }

private:
	struct Entry
	{
		std::string name;
		uint64_t ptr;
		Entry() : ptr(0) {}
	};
	TokenStore(const TokenStore&);
	TokenStore& operator=(const TokenStore&);
	Entry* m_chunks[kMaxChunks];
	volatile long m_count;
};
}  // namespace ProxyLuaCrossing

#endif
