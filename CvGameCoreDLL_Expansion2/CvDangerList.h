#pragma once

#include <utility>
#include "CvEnums.h"

// The unit and city lists of a danger plot entry. Every player keeps one entry per plot of the map, so the size of the
// list object matters more than its speed: this one is a pointer and two 16-bit counts (8 bytes; std::vector is 16 with
// VS2008). It keeps the elements in insertion order, as std::vector does, and offers only what the danger code uses.
template<typename T>
class CvDangerList
{
public:
	typedef T value_type;
	typedef T* iterator;
	typedef const T* const_iterator;

	CvDangerList() : m_pData(NULL), m_uSize(0), m_uCapacity(0) {}
	CvDangerList(const CvDangerList& other) : m_pData(NULL), m_uSize(0), m_uCapacity(0) { assign(other); }
	~CvDangerList() { delete[] m_pData; }
	CvDangerList& operator=(const CvDangerList& other)
	{
		if (this != &other)
			assign(other);
		return *this;
	}

	iterator begin() { return m_pData; }
	iterator end() { return m_pData + m_uSize; }
	const_iterator begin() const { return m_pData; }
	const_iterator end() const { return m_pData + m_uSize; }
	size_t size() const { return m_uSize; }
	bool empty() const { return m_uSize == 0; }
	size_t capacity() const { return m_uCapacity; }

	void clear() { m_uSize = 0; }
	// frees the storage too
	void release()
	{
		delete[] m_pData;
		m_pData = NULL;
		m_uSize = m_uCapacity = 0;
	}
	void reserve(size_t uCapacity)
	{
		if (uCapacity > m_uCapacity)
			grow(uCapacity);
	}
	void push_back(const T& value)
	{
		if (m_uSize == m_uCapacity)
		{
			// a list holds each unit or city at most once per update, so this needs 65535 live units (or cities) of other
			// players that can reach one plot
			if (m_uCapacity == USHRT_MAX)
			{
				ASSERT(false, "danger list full: entry dropped");
				return;
			}
			grow(m_uCapacity < 4 ? 4 : std::min<size_t>(2 * m_uCapacity, USHRT_MAX));
		}
		m_pData[m_uSize++] = value;
	}

private:
	void grow(size_t uCapacity)
	{
		T* pData = new T[uCapacity];
		for (unsigned short i = 0; i < m_uSize; ++i)
			pData[i] = m_pData[i];
		delete[] m_pData;
		m_pData = pData;
		m_uCapacity = static_cast<unsigned short>(uCapacity);
	}
	void assign(const CvDangerList& other)
	{
		if (other.m_uSize > m_uCapacity)
		{
			release();
			grow(other.m_uSize);
		}
		for (unsigned short i = 0; i < other.m_uSize; ++i)
			m_pData[i] = other.m_pData[i];
		m_uSize = other.m_uSize;
	}

	T* m_pData;
	unsigned short m_uSize;
	unsigned short m_uCapacity;
};

// Stores all possible damage sources on a tile (terrain, improvements, cities, units)
typedef CvDangerList<std::pair<PlayerTypes,int>> DangerUnitVector;
typedef CvDangerList<std::pair<PlayerTypes,int>> DangerCityVector;
