// VP64MtAiC8.h: child C8 of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic 5628, ticket 5640):
// save writing in blocks (item G22), behind its own key, off by default. x64 fork only. Seen only inside
// `#if defined(VP64_MT_AI_C8)` (CvGameCoreUtils.h, after CvBufferedWriteStream): with the define off this file is not
// included and the DLL is the base's. The code is in VP64MtAiC8.inl; the FirePlace headers FDataStream.h and
// FStlContainerSerialization.h and CvSpanSerialization.h hold the block writes of each container type.
//
#pragma once
#if defined(VP64_MT_AI_C8)

class CvBufferedWriteStream;
class FDataStream;

// VP64_MT_AI_C8 (c5-64bit-patch ticket 5640, item G22 of the port of OberjarlMagnus's "VP64 Multithreaded AI" build
// v0.1.0-beta; its MidnightSaveArrays and PlotTeamSave): while a Scope is open on a save section's buffered stream,
// runs of plain integers (FDataStream.h, FStlContainerSerialization.h, CvSpanSerialization.h) and the per-team rows of
// each plot (CvPlot::Serialize) go into the buffer as blocks instead of one write per value. The save's bytes are the
// same, and so is every write the buffer passes on to the target stream: a block fills the buffer only with whole
// values, as the element loop does, and a plot row that does not fit whole is written value by value.
// The key: [Performance] SaveWriteBlocks of VP64Options.ini (ticket 5645 points the reader there); until then the
// environment variable VP64_SAVE_WRITE_BLOCKS, read once per process (1 or on = on; unset or anything else = off).
// The Scope opens only with the key on and outside multiplayer; otherwise every write is the stock one.
// Ticket 5758 (own code; replaces ticket 5646's form, which tested the thread's section at every plain value, also with
// the key off): the key is read once per save section, by the Scope. Runs of bools and the replay entries are blocks too,
// and a plot is written by its own visitor type (CvBlockSaveVisitor, VP64MtAiC8Visitor.h). With the key off every value
// goes through the stock stream operator and the stock visitor, without a test; what is left is one test per array and
// one per plot.
// Tests: VP64_MT_AI_C8_DIR = a folder; VP64MtAiC8-<pid>.txt is rewritten there after every save section and at DLL
// unload (the key, the blocks and rows taken, the writes the buffers passed to their targets with a hash of their
// sizes, the time in the scoped sections).
namespace VP64SaveBlocks
{
	enum { PLOT_TEAM_ROW_BYTES = 16 };

	bool KeyOn();

	class Scope
	{
	public:
		explicit Scope(CvBufferedWriteStream& kStream);
		~Scope();
	private:
		Scope(const Scope&);
		Scope& operator=(const Scope&);
		CvBufferedWriteStream* m_pPrevious;
		bool m_bOpen;
		long long m_llStart;
	};

	// the stream's buffer when a Scope has made it the active one and it wants the machine's byte order; else NULL
	CvBufferedWriteStream* ActiveFor(FDataStream& kStream);

	// test counters
	void CountTargetWrite(unsigned int uiBytes);
	void CountRows(unsigned int uiWhole, unsigned int uiSplit);
	// writes the counters file now when VP64_MT_AI_C8_DIR is set (after every save section)
	void ReportNow();
}

#endif
