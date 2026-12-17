// VP64MtAiC8.inl: child C8 of the port of the "VP64 Multithreaded AI" build (c5-64bit-patch epic 5628, ticket 5640):
// save writing in blocks (item G22), behind its own key, off by default. x64 fork only. Included in CvGameCoreUtils.cpp
// inside `#if defined(VP64_MT_AI_C8)`, after CvBufferedWriteStream::WriteIt; with the define off this file is not read
// and the DLL is the base's.
//
// Origin: adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, source zip of gameplay revision 676ffbfeb; its
// MidnightSaveArrays and PlotTeamSave in CvGameCoreUtils.cpp/.h, FDataStream.h, FStlContainerSerialization.h,
// CvSpanSerialization.h, CvPlot.cpp and CvDllMap/Player/Team.cpp), itself a derivative of the Vox Populi DLL and under
// its licence (License.rtf). Reworked for this fork: one key from the patch's options instead of always on, stock in
// multiplayer, one active-stream pointer for both kinds of block, test counters. The analysis against stock is in
// c5-64bit-patch research/08-performance/mt-ai-c8.md.
//
// Why the bytes and the target writes are the stock ones (VP64MtAiC8.h has the summary):
// - Stock writes every integer of a run with FDataStream::Write(const T&), which makes exactly one WriteIt of
//   sizeof(T) bytes of the value, byte-swapped only when the stream wants the other byte order (CanWrite refuses that
//   case). CvBufferedWriteStream::WriteIt flushes the buffer to the target when the next value does not fit whole, so
//   the target receives the longest run of whole values that fits each time. WriteScalarSpan copies exactly that many
//   values before each flush, so the target sees the same writes of the same bytes.
// - A plot's 64 team rows: stock writes ten values per team (widths 1,1,1,1,1,4,4,1,1,1 = 16 bytes; bools as 0 or 1,
//   the two char-held enums as ints through the enum operators, which write the sign-extended value as one INT32).
//   Whole rows that fit are copied at once; a row that crosses the buffer's end is written value by value, which
//   flushes at the same value as stock.
// - Ticket 5646 (own code, the forward-port of c5-64bit-patch ticket 5038's SAVEBLK): a single plain value appended in
//   place (VP64SaveBlocks::Sink, FDataStream.h) is the same sizeof(T) bytes the stock Write would pass to WriteIt (bool
//   as 0 or 1), and it is appended only when it fits whole; otherwise the stock Write runs and WriteIt flushes first,
//   as without the key. An int-copy enum is the int its stream operator writes. The sink is set only for a stream in
//   the machine's byte order, by the Scope on the thread that writes, and restored when the Scope closes.

namespace VP64SaveBlocks
{
	static bool ReadSwitch(const char* szName)
	{
		char szValue[16] = {};
		const DWORD n = GetEnvironmentVariableA(szName, szValue, sizeof(szValue));
		if (n == 0 || n >= sizeof(szValue))
			return false;
		return strcmp(szValue, "1") == 0 || _stricmp(szValue, "on") == 0;
	}

	bool KeyOn()
	{
		static const bool s_bOn = ReadSwitch("VP64_SAVE_WRITE_BLOCKS");
		return s_bOn;
	}

	// the stream a Scope has made active on this thread
	static thread_local CvBufferedWriteStream* s_pActive = NULL;

	// ---- test counters (VP64_MT_AI_C8_DIR)
	struct Counters
	{
		long long llScopes;			// Scopes constructed (map, player and team sections)
		long long llScopesOpen;		// of those, opened (key on, not multiplayer)
		long long llBlocks;			// runs written as blocks
		long long llBlockValues;	// values in them
		long long llBlockBytes;		// bytes in them
		long long llRowsWhole;		// plot team rows copied whole
		long long llRowsSplit;		// plot team rows written value by value (crossing the buffer's end)
		long long llPlotsRows;		// plots whose rows went through WritePlotTeamRows
		long long llTargetWrites;	// writes the buffered streams passed to their targets
		long long llTargetBytes;	// bytes in them
		unsigned long long ullSizeHash;	// FNV-1a 64 over the sizes of those writes, in order
		long long llScopeTicks;		// QueryPerformanceCounter ticks inside the Scopes
	};
	static Counters s_kCounters = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 14695981039346656037ULL, 0 };

	static const char* ReportDir()
	{
		static char s_szDir[MAX_PATH] = {};
		static bool s_bRead = false;
		if (!s_bRead)
		{
			const DWORD n = GetEnvironmentVariableA("VP64_MT_AI_C8_DIR", s_szDir, sizeof(s_szDir));
			if (n == 0 || n >= sizeof(s_szDir))
				s_szDir[0] = '\0';
			s_bRead = true;
		}
		return s_szDir[0] ? s_szDir : NULL;
	}

	static long long Ticks()
	{
		LARGE_INTEGER t;
		QueryPerformanceCounter(&t);
		return t.QuadPart;
	}

	void CountTargetWrite(unsigned int uiBytes)
	{
		s_kCounters.llTargetWrites++;
		s_kCounters.llTargetBytes += uiBytes;
		for (int i = 0; i < 4; i++)
		{
			s_kCounters.ullSizeHash ^= (uiBytes >> (8 * i)) & 0xFF;
			s_kCounters.ullSizeHash *= 1099511628211ULL;
		}
	}

	void CountRows(unsigned int uiWhole, unsigned int uiSplit)
	{
		s_kCounters.llRowsWhole += uiWhole;
		s_kCounters.llRowsSplit += uiSplit;
		s_kCounters.llPlotsRows++;
	}

	// the counters file, rewritten after every save section (CvBufferedWriteStream's destructor) and at unload: the
	// server ends with TerminateProcess, so an unload write alone never runs there (found by 5636, 2026-12-16)
	void ReportNow()
	{
		{
			const char* szDir = ReportDir();
			if (!szDir)
				return;
			char szPath[MAX_PATH + 64] = {};
			_snprintf_s(szPath, sizeof(szPath), _TRUNCATE, "%s\\VP64MtAiC8-%lu.txt", szDir, GetCurrentProcessId());
			FILE* pFile = NULL;
			if (fopen_s(&pFile, szPath, "w") != 0 || !pFile)
				return;
			LARGE_INTEGER f;
			QueryPerformanceFrequency(&f);
			fprintf(pFile, "key SaveWriteBlocks %d\n", KeyOn() ? 1 : 0);
			fprintf(pFile, "form saveblk-5646\n");	// ticket 5646: values and int-copy enums appended in place
#if defined(VP64_MT_AI_C8_COUNT)
			fprintf(pFile, "puts %lld bytes %lld\n", SinkOfThread().llPuts, SinkOfThread().llPutBytes);
#endif
			fprintf(pFile, "scopes %lld open %lld\n", s_kCounters.llScopes, s_kCounters.llScopesOpen);
			fprintf(pFile, "blocks %lld values %lld bytes %lld\n", s_kCounters.llBlocks, s_kCounters.llBlockValues, s_kCounters.llBlockBytes);
			fprintf(pFile, "plots %lld rows_whole %lld rows_split %lld\n", s_kCounters.llPlotsRows, s_kCounters.llRowsWhole, s_kCounters.llRowsSplit);
			fprintf(pFile, "target_writes %lld bytes %lld size_hash %016llx\n", s_kCounters.llTargetWrites, s_kCounters.llTargetBytes, s_kCounters.ullSizeHash);
			fprintf(pFile, "scope_seconds %.6f\n", f.QuadPart ? double(s_kCounters.llScopeTicks) / double(f.QuadPart) : 0.0);
			fclose(pFile);
		}
	}

	struct Report
	{
		~Report() { ReportNow(); }
	};
	static Report s_kReport;

	// ---- the scope
	Scope::Scope(CvBufferedWriteStream& kStream) : m_pPrevious(s_pActive), m_kPreviousSink(SinkOfThread()), m_bOpen(false),
		m_llStart(0)
	{
		if (ReportDir())
		{
			s_kCounters.llScopes++;
			m_llStart = Ticks();
		}
		if (KeyOn() && !GC.getGame().isGameMultiPlayer())
		{
			s_pActive = &kStream;
			kStream.OpenSink(SinkOfThread());	// ticket 5646
			m_bOpen = true;
			if (m_llStart)
				s_kCounters.llScopesOpen++;
		}
	}

	Scope::~Scope()
	{
		if (m_bOpen)
		{
			s_pActive = m_pPrevious;
			// ticket 5646: the sink as it was (the test build's counts stay)
			Sink& k = SinkOfThread();
			k.pStream = m_kPreviousSink.pStream;
			k.pBuffer = m_kPreviousSink.pBuffer;
			k.pUsed = m_kPreviousSink.pUsed;
			k.uiSize = m_kPreviousSink.uiSize;
		}
		if (m_llStart)
			s_kCounters.llScopeTicks += Ticks() - m_llStart;
	}

	CvBufferedWriteStream* ActiveFor(FDataStream& kStream)
	{
		if (s_pActive == NULL || static_cast<FDataStream*>(s_pActive) != &kStream)
			return NULL;
		if (kStream.GetDesiredEndianNess() != FEndian::GetEndianness())
			return NULL;
		return s_pActive;
	}

	bool CanWrite(FDataStream& kStream, unsigned int uiWidth, size_t count)
	{
		return count > 1 && count <= 0xFFFFFFFFu / uiWidth && ActiveFor(kStream) != NULL;
	}

	void Write(FDataStream& kStream, const void* pValues, unsigned int uiWidth, size_t count)
	{
		if (ReportDir())
		{
			s_kCounters.llBlocks++;
			s_kCounters.llBlockValues += (long long)count;
			s_kCounters.llBlockBytes += (long long)count * uiWidth;
		}
		static_cast<CvBufferedWriteStream&>(kStream).WriteScalarSpan(pValues, uiWidth, count);
	}
}

void CvBufferedWriteStream::WriteScalarSpan(const void* values, unsigned int width, size_t count)
{
	const char* pData = static_cast<const char*>(values);
	while (count > 0)
	{
		// the whole values that still fit; stock flushes before the first one that does not
		unsigned int uiRoom = (BUFFERED_WRITE_STREAM_SIZE - m_uiUsed) / width;
		if (uiRoom == 0)
		{
			Flush();
			uiRoom = BUFFERED_WRITE_STREAM_SIZE / width;
		}
		const unsigned int uiPart = count < uiRoom ? static_cast<unsigned int>(count) : uiRoom;
		const unsigned int uiBytes = uiPart * width;
		WriteIt(uiBytes, pData);
		pData += uiBytes;
		count -= uiPart;
	}
}

// ticket 5646: points the thread's sink at this buffer (a stream in the machine's byte order only; else no sink)
void CvBufferedWriteStream::OpenSink(VP64SaveBlocks::Sink& kSink)
{
	const bool bNative = GetDesiredEndianNess() == FEndian::GetEndianness();
	kSink.pStream = bNative ? this : NULL;
	kSink.pBuffer = bNative ? m_pBuffer : NULL;
	kSink.pUsed = bNative ? &m_uiUsed : NULL;
	kSink.uiSize = bNative ? BUFFERED_WRITE_STREAM_SIZE : 0;
}

void CvBufferedWriteStream::WritePlotTeamRows(const unsigned char* rows, unsigned int count)
{
	unsigned int uiWhole = 0;
	unsigned int uiSplit = 0;
	while (count > 0)
	{
		const unsigned int uiRoom = (BUFFERED_WRITE_STREAM_SIZE - m_uiUsed) / VP64SaveBlocks::PLOT_TEAM_ROW_BYTES;
		const unsigned int uiRows = uiRoom < count ? uiRoom : count;
		if (uiRows > 0)
		{
			const unsigned int uiBytes = uiRows * VP64SaveBlocks::PLOT_TEAM_ROW_BYTES;
			WriteIt(uiBytes, rows);
			rows += uiBytes;
			count -= uiRows;
			uiWhole += uiRows;
		}
		else
		{
			// the row that crosses the buffer's end, value by value as stock writes it: WriteIt flushes at the same value
			static const unsigned int auiWidths[] = { 1, 1, 1, 1, 1, 4, 4, 1, 1, 1 };
			for (size_t i = 0; i < sizeof(auiWidths) / sizeof(auiWidths[0]); i++)
			{
				WriteIt(auiWidths[i], rows);
				rows += auiWidths[i];
			}
			--count;
			uiSplit++;
		}
	}
	if (VP64SaveBlocks::ReportDir())
		VP64SaveBlocks::CountRows(uiWhole, uiSplit);
}
