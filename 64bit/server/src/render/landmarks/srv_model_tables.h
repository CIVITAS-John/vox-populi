// srv_model_tables.h - what a model library's open asked of the game database, and whether another database answers the
// same (ticket 5948). Header only. Written 2026-12-22 for this repository (GPL-3.0-or-later).
#pragma once
#include "c5models/art.h"
#include <cstdint>
#include <string>
#include <vector>

namespace srvmodels {

// A table source that passes every query on and keeps its text and a hash of its answer (the rows in their order), so the
// list of what the library depends on is always the list of what it really read.
class RecordedTables : public c5m::TableSource
{
public:
	struct Query
	{
		std::string table;
		std::vector<std::string> columns;
		bool ok = false;
		size_t rows = 0;
		uint64_t hash = 0;
	};
	void bind(c5m::TableSource* src)
	{
		m_src = src;
		m_q.clear();
	}
	bool rows(const std::string& table, const std::vector<std::string>& columns, std::vector<c5m::DbRow>& out, c5m::Error* err) override
	{
		if(!m_src)
			return false;
		const bool ok = m_src->rows(table, columns, out, err);
		m_q.push_back(Make(table, columns, ok, out));
		return ok;
	}
	const std::vector<Query>& queries() const { return m_q; }
	// The recorded queries `other` answers differently
	std::vector<const Query*> differing(c5m::TableSource& other) const
	{
		std::vector<const Query*> d;
		std::vector<c5m::DbRow> r;
		for(const Query& q : m_q)
		{
			r.clear();
			c5m::Error e;
			const Query n = Make(q.table, q.columns, other.rows(q.table, q.columns, r, &e), r);
			if(n.ok != q.ok || n.rows != q.rows || n.hash != q.hash)
				d.push_back(&q);
		}
		return d;
	}
	static std::string names(const std::vector<const Query*>& d)
	{
		std::string s;
		for(const Query* q : d)
			s += (s.empty() ? "" : ", ") + q->table;
		return s;
	}

private:
	static void Mix(uint64_t& h, const void* p, size_t n)
	{
		for(size_t i = 0; i < n; ++i)
			h = (h ^ ((const uint8_t*)p)[i]) * 1099511628211ull;   // FNV-1a 64
	}
	static Query Make(const std::string& table, const std::vector<std::string>& columns, bool ok, const std::vector<c5m::DbRow>& rows)
	{
		Query q;
		q.table = table;
		q.columns = columns;
		q.ok = ok;
		q.hash = 14695981039346656037ull;
		if(!ok)
			return q;
		q.rows = rows.size();
		for(const c5m::DbRow& r : rows)
			for(const auto& v : r)
			{
				const uint64_t n = v.null ? ~0ull : (uint64_t)v.text.size();   // a length first: ("ab","c") is not ("a","bc")
				Mix(q.hash, &n, sizeof(n));
				if(!v.null)
					Mix(q.hash, v.text.data(), v.text.size());
			}
		return q;
	}
	c5m::TableSource* m_src = nullptr;
	std::vector<Query> m_q;
};

}  // namespace srvmodels
