// VP64MtAiC8Visitor.h: child C8 of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic 5628), own code of
// ticket 5758, which replaces ticket 5646's per-value test. x64 fork only, behind the key SaveWriteBlocks (VP64MtAiC8.h).
// Included by CvPlot.cpp alone, after CvPlot.h and CvGameCoreUtils.h, inside `#if defined(VP64_MT_AI_C8)`.
//
// CvBlockSaveVisitor writes one object into the buffer of an open save section: the same values in the same order as
// CvStreamSaveVisitor, each appended in place when it fits whole; one that does not fit, and every type not listed here,
// goes through the stream operator as before, so the target stream receives the stock writes. An object is given to it
// only after VP64SaveBlocks::ActiveFor has found the section open (one test per object); with the key off
// CvStreamSaveVisitor runs, unchanged, and no value is tested.
#pragma once
#if defined(VP64_MT_AI_C8)

class CvBlockSaveVisitor
{
public:
	explicit CvBlockSaveVisitor(CvBufferedWriteStream& kBuffer) : m_kBuffer(kBuffer) {}

	template<typename T>
	inline void operator()(const T& value) { Put(value); }
	template<typename To, typename From>
	inline void as(const From& value) { Put(static_cast<To>(value)); }
	template<typename T>
	inline CvBlockSaveVisitor& operator<<(const T& value) { Put(value); return *this; }
	template<typename T>
	inline CvBlockSaveVisitor& operator>>(const T&) { ASSERT(false, "CvBlockSaveVisitor is not meant for loading"); return *this; }

	static inline bool isSaving() { return true; }
	static inline bool isLoading() { return false; }
	inline const FDataStream& stream() const { return m_kBuffer; }
	inline FDataStream& stream() { return m_kBuffer; }
	inline CvBufferedWriteStream& buffer() { return m_kBuffer; }

	template<typename Dst, typename Src>
	inline void loadAssign(Dst&, const Src&) { ASSERT(false, "CvBlockSaveVisitor is not meant for loading"); }
	template<typename T>
	void loadIgnore() { ASSERT(false, "CvBlockSaveVisitor is not meant for loading"); }

private:
	CvBlockSaveVisitor& operator=(const CvBlockSaveVisitor&);

	// the types whose FDataStream::Write is one WriteIt of the value's own bytes (bool: one byte, 0 or 1)
	inline void Put(const bool& value) { const unsigned char c = value ? 1 : 0; Plain(c); }
	inline void Put(const char& value) { Plain(value); }
	inline void Put(const unsigned char& value) { Plain(value); }
	inline void Put(const INT16& value) { Plain(value); }
	inline void Put(const UINT16& value) { Plain(value); }
	inline void Put(const INT32& value) { Plain(value); }
	inline void Put(const UINT32& value) { Plain(value); }
	// the enums of a plot whose stream operator writes static_cast<int>(value)
	inline void Put(const PlayerTypes& value) { Plain(static_cast<int>(value)); }
	inline void Put(const FeatureTypes& value) { Plain(static_cast<int>(value)); }
	inline void Put(const ResourceTypes& value) { Plain(static_cast<int>(value)); }
	inline void Put(const ImprovementTypes& value) { Plain(static_cast<int>(value)); }
	inline void Put(const EraTypes& value) { Plain(static_cast<int>(value)); }
	inline void Put(const GreatWorkType& value) { Plain(static_cast<int>(value)); }
	inline void Put(const GreatWorkArtifactClass& value) { Plain(static_cast<int>(value)); }
	// the plot's own nested object, one per plot, with this visitor (its stream operator would start a stock one)
	inline void Put(const CvArchaeologyData& value) { CvArchaeologyData::Serialize(value, *this); }
	// everything else: its stream operator, as the stock visitor
	template<typename T>
	inline void Put(const T& value) { static_cast<FDataStream&>(m_kBuffer) << value; }

	template<typename T>
	inline void Plain(const T& value)
	{
		if (!m_kBuffer.Append(value))
			static_cast<FDataStream&>(m_kBuffer) << value;
	}

	CvBufferedWriteStream& m_kBuffer;
};

namespace VP64SaveBlocks
{
	// the buffer for a plot's team rows (CvPlot::Serialize), known from the visitor's type: none for the stock visitors
	template<typename Visitor>
	inline CvBufferedWriteStream* RowsOf(Visitor&) { return NULL; }
	inline CvBufferedWriteStream* RowsOf(CvBlockSaveVisitor& visitor) { return &visitor.buffer(); }
}

#endif
