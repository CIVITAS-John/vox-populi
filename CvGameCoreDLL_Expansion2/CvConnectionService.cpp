/*	-------------------------------------------------------------------------------------------------------
Opens an IPC channel that exposes the game's internal state to external services.
	------------------------------------------------------------------------------------------------------- */

#include "CvGameCoreDLLPCH.h"
#include "CvConnectionService.h"
#include "CvConnectionSchema.h"
#include "CvGlobals.h"
#include "CvGameCoreUtils.h"
#include "CvGame.h"
#include "CvPlayer.h"
#include "CustomMods.h"
#include "FireWorks/FILogFile.h"
#include "ICvDLLScriptSystem.h"
#include "Lua/CvLuaSupport.h"
#include <lua.hpp>
#include <sstream>
#include <iomanip>
#include <cmath>
#include <climits>
#include <algorithm>
#include <memory>
#include <psapi.h>
// Vox Deorum: Winsock for the optional loopback TCP transport (ws2_32 ships with Windows and Wine)
#include <winsock2.h>

// Note: Buffer allocation moved to Setup() to avoid unnecessary memory usage when IPC is disabled

// Vox Deorum: Registry keys for the tables that hold our registered functions (by name)
// and pending async callbacks (by call ID). We used to keep both in numbered registry
// slots from luaL_ref, but luaL_ref and luaL_unref share one unlocked free list (headed at
// registry[0]) with the engine and every UI context, and we call them from the UI thread
// as well as the game-core thread. A lost race on that list handed one slot to two owners:
// after a crash-recovery reload, getVictoryProgress and getMilitaryReport ended up at the
// same ref and every victory call ran the military script. String keys in our own tables
// never touch the free list, and an entry can only be replaced by registering the same
// name again.
static const char* const s_szFunctionsKey = "VoxDeorum.Functions";
static const char* const s_szCallbacksKey = "VoxDeorum.Callbacks";

// Nesting allowed when parsing bridge JSON. ArduinoJson's default of 10 is too shallow for
// rich-text payloads such as newspaper issues, whose link targets sit about 11 levels deep.
static const uint8_t s_iJsonNestingLimit = 32;

// Push one of our private registry tables onto L's stack, creating it if it is missing.
// Setup creates both tables before any concurrent access. The create-if-missing check is
// not thread safe, so it only serves registrations that run before Setup (on the
// game-core thread) and a state whose registry Setup did not reach.
static void PushPrivateTable(lua_State* L, const char* key)
{
	lua_pushstring(L, key);
	lua_rawget(L, LUA_REGISTRYINDEX);
	if (!lua_istable(L, -1))
	{
		lua_pop(L, 1);
		lua_newtable(L);
		lua_pushstring(L, key);
		lua_pushvalue(L, -2);
		lua_rawset(L, LUA_REGISTRYINDEX);
	}
}

// Store the value on top of L's stack at table[field] in a private table, and pop it.
static void SetPrivateEntry(lua_State* L, const char* tableKey, const char* field)
{
	PushPrivateTable(L, tableKey);   // value, table
	lua_pushstring(L, field);        // value, table, field
	lua_pushvalue(L, -3);            // value, table, field, value
	lua_rawset(L, -3);               // value, table
	lua_pop(L, 2);
}

// Remove table[field] from a private table.
static void ClearPrivateEntry(lua_State* L, const char* tableKey, const char* field)
{
	PushPrivateTable(L, tableKey);
	lua_pushstring(L, field);
	lua_pushnil(L);
	lua_rawset(L, -3);
	lua_pop(L, 1);
}

// Push table[field] from a private table. Returns true and leaves the function on the
// stack if the entry is a function; otherwise leaves the stack unchanged and returns false.
static bool PushPrivateFunction(lua_State* L, const char* tableKey, const char* field)
{
	PushPrivateTable(L, tableKey);
	lua_pushstring(L, field);
	lua_rawget(L, -2);
	lua_remove(L, -2);  // drop the table, keep the entry
	if (!lua_isfunction(L, -1))
	{
		lua_pop(L, 1);
		return false;
	}
	return true;
}

// Invalidate any active trade search before another thread can change the map.
static void ReleaseBridgeGameCoreLock()
{
#if defined(VP64_SPEED_TRADE)
	VP64Trade::LockYield();
#endif
	gDLL->ReleaseGameCoreLock();
}

// Local scripts use the game database and objects directly. Engine scripts must
// yield the core lock before entering the client's Lua lock. Restore either path
// on early returns and on a nested request targeting the other VM.
class BridgeLuaLock
{
	bool m_hadCore;
	bool m_needCore;
public:
	// Enter with the lock policy of the target VM.
	explicit BridgeLuaLock(bool local) : m_hadCore(gDLL->HasGameCoreLock()), m_needCore(local)
	{
		if (local && !m_hadCore)
			gDLL->GetGameCoreLock();
		else if (!local && m_hadCore)
			ReleaseBridgeGameCoreLock();
	}

	// Restore the caller's game-core lock.
	~BridgeLuaLock()
	{
		if (m_needCore && !m_hadCore)
			ReleaseBridgeGameCoreLock();
		else if (!m_needCore && m_hadCore)
			gDLL->GetGameCoreLock();
	}
};

// Only desktop gameplay accesses native objects without an engine crossing.
bool CvConnectionService::IsLocalGameplay(lua_State* L) const
{
	return m_pGameplayState != m_pLuaState && L == m_pGameplayState;
}

// Keep the main gameplay stack for callbacks even if registered by a coroutine.
// The paired client has its own dedicated callback stack, which must stay intact.
lua_State* CvConnectionService::RegistrationOwner(lua_State* L) const
{
	if (m_pGameplayState == m_pLuaState || L == m_pGameplayState)
		return L;
	lua_getfield(L, LUA_REGISTRYINDEX, "VoxDeorum.Gameplay");
	const bool local = lua_toboolean(L, -1) != 0;
	lua_pop(L, 1);
	return local ? m_pGameplayState : L;
}

// Singleton instance getter
CvConnectionService& CvConnectionService::GetInstance()
{
	static CvConnectionService instance;
	return instance;
}

// Constructor
CvConnectionService::CvConnectionService()
	: m_bInitialized(false)
	, m_pLuaState(NULL)
	, m_pGameplayState(NULL)
	, m_pkScriptSystem(NULL)  // Initialize cached script system
	, m_hPipe(INVALID_HANDLE_VALUE)
	, m_hThread(NULL)
	, m_dwThreadId(0)
	, m_lConnectionCounter(0)
	, m_bClientConnected(false)
	, m_bShutdownRequested(false)
	, m_eCaptureFault(CAPTURE_FAULT_NONE)  // Vox Deorum: armed by Setup
	, m_uiNextCallId(1)
	, m_iProcessingDepth(0)  // Vox Deorum: reentrancy guard for ProcessMessages
	, m_outerPump(DRAIN_GAME_CORE)
	, m_dwLastAITurnDeactivatedTime(0)
	, m_bAICooldownActive(false)
	, m_bProductionMode(false)
	, m_uiCurrentTurn(0)
	, m_uiEventSequence(1)
	, m_dwLastGCTime(0)
	, m_pMainThreadReadBuffer(NULL)
	, m_pMainThreadWriteBuffer(NULL)
{
	// Vox Deorum: Outlives every Setup/Shutdown cycle. Shutdown takes this section to
	// fence against an in-flight drain before freeing the buffers that drain is reading,
	// which it could not do with a section of its own making.
	InitializeCriticalSection(&m_csProcessing);
}

// Destructor
CvConnectionService::~CvConnectionService()
{
	if (m_bInitialized)
	{
		Shutdown();
	}

	// Vox Deorum: Safe here and nowhere earlier — Shutdown above has already fenced out
	// every drain, and the singleton is going away with the process.
	DeleteCriticalSection(&m_csProcessing);
}

// Vox Deorum: Scope-bound drain section and depth counter.
CvConnectionService::DrainScope::DrainScope(CRITICAL_SECTION& kSection, int& iDepth)
	: m_kSection(kSection)
	, m_iDepth(iDepth)
	, m_bHeld(false)
	, m_bCounted(false)
{
}

CvConnectionService::DrainScope::~DrainScope()
{
	// Decrement rather than clear: a nested drain runs inside an outer one, and zeroing
	// here would leave the rest of that outer drain unguarded against reentry.
	if (m_bCounted)
	{
		m_iDepth--;
	}
	if (m_bHeld)
	{
		LeaveCriticalSection(&m_kSection);
	}
}

bool CvConnectionService::DrainScope::TryAcquire()
{
	m_bHeld = (TryEnterCriticalSection(&m_kSection) != FALSE);
	return m_bHeld;
}

// Unlike a pump, shutdown and event delivery cannot defer work to another tick.
// A drain may need the caller's core lock to finish, so yield it on contention.
void CvConnectionService::DrainScope::Acquire()
{
	if (!TryAcquire())
	{
		BridgeLuaLock yieldCore(false);
		EnterCriticalSection(&m_kSection);
		m_bHeld = true;
	}
}

void CvConnectionService::DrainScope::PushDepth()
{
	m_iDepth++;
	m_bCounted = true;
}

#if defined(VP_OUT_OF_PROCESS)
// A direct UI call arrives outside DrainIncomingMessages. Never wait on another
// drain while holding the engine Lua lock. The caller releases the section.
lua_State* CvConnectionService::TryLockLua(CRITICAL_SECTION** lock)
{
	if (!TryEnterCriticalSection(&m_csProcessing))
		return NULL;
	// A held section with no state distinguishes a closed service from contention.
	*lock = &m_csProcessing;
	return m_bInitialized ? m_pLuaState : NULL;
}

// Only the desktop server installs these callbacks. Standalone already owns a local VM.
typedef lua_State* (*OpenGameplay)(Database::Connection*);
typedef void (*CloseGameplay)(lua_State*);
static OpenGameplay s_openGameplay = NULL;
static CloseGameplay s_closeGameplay = NULL;

// Bind the matching server's Lua lifetime to each game load.
extern "C" __declspec(dllexport) void DllSetConnectionGameplayLua(OpenGameplay openVm, CloseGameplay closeVm)
{
	s_openGameplay = openVm;
	s_closeGameplay = closeVm;
}

// Optional desktop-server hook. Standalone and the x86 DLL do not need it.
extern "C" __declspec(dllexport) lua_State* DllTryLockConnectionLua(CRITICAL_SECTION** lock)
{
	return CvConnectionService::GetInstance().TryLockLua(lock);
}
#endif

// Initialize the connection service
bool CvConnectionService::Setup()
{
	if (m_bInitialized)
	{
		Log(LOG_WARNING, "ConnectionService::Setup() called when already initialized");
		return true;
	}

	Log(LOG_INFO, "ConnectionService::Setup() - Initializing connection service");

	// Allocate the JSON buffers (512KB each)
	m_pMainThreadReadBuffer = new DynamicJsonDocument(524288);
	m_pMainThreadWriteBuffer = new DynamicJsonDocument(524288);

	// Initialize critical sections for thread safety
	InitializeCriticalSection(&m_csIncoming);
	InitializeCriticalSection(&m_csOutgoing);
	InitializeCriticalSection(&m_csFunctions);
	InitializeCriticalSection(&m_csExternalFunctions);
	InitializeCriticalSection(&m_csPendingCalls);
	InitializeCriticalSection(&m_csPausedPlayers);  // Vox Deorum: For thread-safe access to paused players list
	// Vox Deorum: m_csProcessing is deliberately absent — it is owned by the constructor
	// so that Shutdown can fence drains out with it. See its declaration.

	// Reset shutdown flag
	m_bShutdownRequested = false;
	m_bClientConnected = false;

	// Cache the script system instance and create Lua thread
	m_pkScriptSystem = gDLL->GetScriptSystem();
	m_pLuaState = m_pkScriptSystem->CreateLuaThread("ConnectionService");

	m_pGameplayState = m_pLuaState;
#if defined(VP_OUT_OF_PROCESS)
	if (m_pLuaState && s_openGameplay)
		m_pGameplayState = s_openGameplay(GC.GetGameDatabase());
#endif
	if (!m_pGameplayState)
	{
		Log(LOG_ERROR, "ConnectionService::Setup() - Could not initialize Lua contexts");
		ReleaseResources();
		return false;
	}

	// Vox Deorum: Arm the capture probe's test fault for the first capture of this game
	m_eCaptureFault = CAPTURE_FAULT_NONE;
	char szFault[32];
	const DWORD dwFault = GetEnvironmentVariableA("VOX_DEORUM_CAPTURE_FAULT", szFault, sizeof(szFault));
	if (dwFault > 0 && dwFault < sizeof(szFault))
	{
		if (strcmp(szFault, "allocation") == 0)
			m_eCaptureFault = CAPTURE_FAULT_ALLOCATION;
		else if (strcmp(szFault, "serialization") == 0)
			m_eCaptureFault = CAPTURE_FAULT_SERIALIZATION;
		const std::string strFault = std::string("VOX_DEORUM_CAPTURE_FAULT=") + szFault
			+ (m_eCaptureFault != CAPTURE_FAULT_NONE ? ": the first capture will fail" : " ignored: use allocation or serialization");
		Log(LOG_WARNING, strFault.c_str());
	}

	// Reading counters
	m_uiCurrentTurn = GC.getGame().getGameTurn();
	DeserializeEventSequence();

	// Register game data with the Lua state
	LuaSupport::RegisterScriptData(m_pLuaState);

	// Vox Deorum: Clear leftover items from RegisterScriptData (e.g. PushTypeTable leaves
	// type tables on the stack), so this state starts every script from an empty frame.
	// ProcessLuaResult now measures results against a base recorded per call rather than
	// against the whole frame, so leftovers are no longer mistaken for return values — but
	// starting clean keeps the self-referential type tables (Type.__index = Type), which
	// send ConvertLuaToJsonValue into infinite recursion, out of reach either way.
	lua_settop(m_pLuaState, 0);

	// Vox Deorum: Create our private registry tables now, on the game-core thread and before
	// the pipe thread starts, so the UI and game-core threads never race to create them. A
	// table that already exists (from an earlier load, or an early registration) is kept.
	PushPrivateTable(m_pLuaState, s_szFunctionsKey);
	PushPrivateTable(m_pLuaState, s_szCallbacksKey);
	lua_settop(m_pLuaState, 0);

	if (m_pGameplayState != m_pLuaState)
	{
		// Install native gameplay bindings without replaying gc_post in the engine.
		if (lua_cpcall(m_pGameplayState, LuaSupport::RegisterGameplayData, NULL) != 0)
		{
			const char* error = lua_tostring(m_pGameplayState, -1);
			Log(LOG_ERROR, error ? error : "ConnectionService::Setup() - Gameplay bindings failed");
			ReleaseResources();
			return false;
		}
		lua_pushboolean(m_pGameplayState, 1);
		lua_setfield(m_pGameplayState, LUA_REGISTRYINDEX, "VoxDeorum.Gameplay");
		PushPrivateTable(m_pGameplayState, s_szFunctionsKey);
		PushPrivateTable(m_pGameplayState, s_szCallbacksKey);
		lua_settop(m_pGameplayState, 0);
	}
	std::stringstream states;
	states << "ConnectionService::Setup() - gameplay=" << m_pGameplayState << ", client=" << m_pLuaState;
	Log(LOG_INFO, states.str().c_str());
	
	// Create the Named Pipe server thread
	m_hThread = CreateThread(
		NULL,                   // default security attributes
		0,                      // default stack size
		NamedPipeServerThread,  // thread function
		this,                   // parameter to thread function
		0,                      // default creation flags
		&m_dwThreadId);         // thread identifier

	if (m_hThread == NULL)
	{
		std::stringstream ss;
		ss << "ConnectionService::Setup() - Failed to create thread, error: " << GetLastError();
		Log(LOG_ERROR, ss.str().c_str());
		ReleaseResources();
		return false;
	}

	if (!SetThreadPriority(m_hThread, THREAD_PRIORITY_HIGHEST))
	{
		std::stringstream ss;
		ss << "ConnectionService::Setup() - Warning: Failed to set thread priority, error: " << GetLastError();
		Log(LOG_WARNING, ss.str().c_str());
	}
	else
	{
		Log(LOG_INFO, "ConnectionService::Setup() - Thread priority set to THREAD_PRIORITY_HIGHEST");
	}

	// Vox Deorum: Also set current thread (main game thread) to high priority
	if (!SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL))
	{
		std::stringstream ss;
		ss << "ConnectionService::Setup() - Warning: Failed to set current thread priority, error: " << GetLastError();
		Log(LOG_WARNING, ss.str().c_str());
	}
	else
	{
		Log(LOG_INFO, "ConnectionService::Setup() - Current thread priority set to THREAD_PRIORITY_ABOVE_NORMAL");
	}

	EnterCriticalSection(&m_csProcessing);
	m_bInitialized = true;
	LeaveCriticalSection(&m_csProcessing);
	SetVoxDeorumMode();  // Enable dialog suppression for crash auto-retry
	std::stringstream ss;
	ss << "ConnectionService::Setup() - Successfully initialized with thread ID: " << m_dwThreadId;
	Log(LOG_INFO, ss.str().c_str());
	
	return true;
}

// Shutdown the connection service and cleanup resources
void CvConnectionService::Shutdown()
{
	if (!m_bInitialized)
	{
		return;
	}

	Log(LOG_INFO, "ConnectionService::Shutdown() - Shutting down connection service");

	// Vox Deorum: Close the drain before tearing anything down. Taking the section blocks
	// until an in-flight drain finishes, and clearing m_bInitialized while holding it means
	// the next drain — including one already on its way in from a UI update, which is not
	// on this thread and does not stop when the game core does — halts at the initialized
	// check rather than reaching the critical sections and JSON buffers freed below.
	{
		DrainScope fence(m_csProcessing, m_iProcessingDepth);
		fence.Acquire();
		m_bInitialized = false;
	}

	// Save event sequence before shutting down
	SerializeEventSequence();

	// Signal the thread to shutdown
	m_bShutdownRequested = true;
	
	// Force disconnect any connected client first
	m_bClientConnected = false;

	// Close the pipe if it's open to wake up the thread
	if (m_hPipe != INVALID_HANDLE_VALUE)
	{
		// Cancel any pending I/O operations
		CancelIo(m_hPipe);
		
		// Disconnect and close the pipe
		DisconnectNamedPipe(m_hPipe);
		CloseHandle(m_hPipe);
		m_hPipe = INVALID_HANDLE_VALUE;
	}

	// Wait for the thread to finish (max 5 seconds)
	if (m_hThread != NULL)
	{
		Log(LOG_INFO, "ConnectionService::Shutdown() - Waiting for thread to terminate");
		DWORD waitResult = WaitForSingleObject(m_hThread, 5000);
		
		if (waitResult == WAIT_TIMEOUT)
		{
			Log(LOG_WARNING, "ConnectionService::Shutdown() - Thread did not terminate gracefully, forcing termination");
			TerminateThread(m_hThread, 1);
		}
		else if (waitResult == WAIT_OBJECT_0)
		{
			Log(LOG_INFO, "ConnectionService::Shutdown() - Thread terminated gracefully");
		}
		
		CloseHandle(m_hThread);
		m_hThread = NULL;
	}

	ReleaseResources();
	Log(LOG_INFO, "ConnectionService::Shutdown() - Successfully shut down");
}

// Callback data structure for Lua external calls
// The callback function lives in the "VoxDeorum.Callbacks" registry table under strCallId.
struct LuaExternalCallbackData {
	lua_State* L;
	std::string strCallId;
};

// Shared by failed setup and shutdown after the pipe and drains have stopped.
void CvConnectionService::ReleaseResources()
{
	// Clear all registered Lua functions
	EnterCriticalSection(&m_csFunctions);
	m_registeredFunctions.clear();
	m_eventCaptures.clear();  // Vox Deorum: No capture survives its Lua states
	LeaveCriticalSection(&m_csFunctions);
	
	// Clear any pending external calls
	EnterCriticalSection(&m_csPendingCalls);
	for (std::map<std::string, PendingExternalCall>::iterator it = m_pendingExternalCalls.begin();
		it != m_pendingExternalCalls.end(); ++it)
	{
		if (it->second.pCallback == HandleExternalCallCallback)
		{
			LuaExternalCallbackData* data = static_cast<LuaExternalCallbackData*>(it->second.pUserData);
			delete data;
		}
	}
	m_pendingExternalCalls.clear();
	m_syncCallResults.clear();
	LeaveCriticalSection(&m_csPendingCalls);

#if defined(VP_OUT_OF_PROCESS)
	if (m_pGameplayState && m_pGameplayState != m_pLuaState)
		s_closeGameplay(m_pGameplayState);
#endif
	m_pGameplayState = NULL;

	// Clean up Lua state
	if (m_pkScriptSystem && m_pLuaState)
	{
		m_pkScriptSystem->FreeLuaThread(m_pLuaState);
		m_pLuaState = NULL;
		Log(LOG_INFO, "ConnectionService::Shutdown() - Lua state freed");
	}

	// Clean up critical sections
	DeleteCriticalSection(&m_csIncoming);
	DeleteCriticalSection(&m_csOutgoing);
	DeleteCriticalSection(&m_csFunctions);
	DeleteCriticalSection(&m_csExternalFunctions);
	DeleteCriticalSection(&m_csPendingCalls);
	DeleteCriticalSection(&m_csPausedPlayers);  // Vox Deorum: Clean up paused players critical section
	// Vox Deorum: m_csProcessing survives — the destructor owns it. See its declaration.

	// Free the JSON buffers
	if (m_pMainThreadReadBuffer)
	{
		delete m_pMainThreadReadBuffer;
		m_pMainThreadReadBuffer = NULL;
	}
	if (m_pMainThreadWriteBuffer)
	{
		delete m_pMainThreadWriteBuffer;
		m_pMainThreadWriteBuffer = NULL;
	}

	// Clear any remaining messages in the queues
	while (!m_incomingQueue.empty())
	{
		m_incomingQueue.pop();
	}
	while (!m_outgoingQueue.empty())
	{
		m_outgoingQueue.pop();
	}

	m_bClientConnected = false;
}

// Log a message to the connection log file
void CvConnectionService::Log(LogLevel level, const char* message)
{
	// Vox Deorum: Guard against NULL messages to prevent downstream pLog->Msg(NULL)
	// which scans memory for a terminator and can walk past the end of mapped pages.
	if (message == NULL)
	{
		return;
	}

	// Only log if logging is enabled in the game
	if (!GC.getLogging())
	{
		return;
	}

	// Vox Deorum: Use a separate FILogFile for the pipe thread to avoid lock contention.
	// FILogFile::Msg holds an internal critical section during disk I/O; if both threads
	// share one instance, the main thread can block waiting for the pipe thread's write.
	bool bIsPipeThread = (GetCurrentThreadId() == m_dwThreadId);
	FILogFile* pLog = bIsPipeThread ? GetPipeLogFile() : GetLogFile();
	if (pLog)
	{
		std::stringstream ss;

		// Add timestamp
		SYSTEMTIME st;
		GetLocalTime(&st);
		ss << "[" << std::setfill('0') << std::setw(2) << st.wHour << ":"
		   << std::setfill('0') << std::setw(2) << st.wMinute << ":"
		   << std::setfill('0') << std::setw(2) << st.wSecond << "."
		   << std::setfill('0') << std::setw(3) << st.wMilliseconds << "] ";

		// Add turn number prefix. GC.getGame() is NOT thread-safe, so the pipe
		// thread uses the cached m_uiCurrentTurn (updated once per turn on the main thread).
		if (bIsPipeThread)
		{
			ss << "[Turn ~" << m_uiCurrentTurn << "] ";
		}
		else
		{
			ss << "[Turn " << GC.getGame().getElapsedGameTurns() << "] ";
		}
		
		// Add log level prefix
		switch (level)
		{
		case LOG_DEBUG:
			ss << "[DEBUG] ";
			break;
		case LOG_INFO:
			ss << "[INFO] ";
			break;
		case LOG_WARNING:
			ss << "[WARNING] ";
			break;
		case LOG_ERROR:
			ss << "[ERROR] ";
			break;
		default:
			ss << "[UNKNOWN] ";
			break;
		}
		
		// Add the actual message with truncation. FILogFile::Msg is implemented in the
		// engine and formats into an internal buffer of unknown size; keep the WHOLE
		// formatted line (timestamp/turn/level prefix + message + truncation suffix,
		// together up to ~128 bytes on top of the message) under 4096 to stay clear of it.
		std::string msgStr(message);
		const size_t maxBytes = 3968;
		if (msgStr.length() > maxBytes) {
			size_t truncatedLen = msgStr.length() - maxBytes;
			msgStr = msgStr.substr(0, maxBytes);
			ss << msgStr << "[..." << truncatedLen << " characters truncated]";
		} else {
			ss << msgStr;
		}

		// Write to log file
		// Vox Deorum: Call separate function to handle SEH without object unwinding issues
		SafeLogMessage(pLog, ss.str().c_str());
	}
}

// Vox Deorum: Separate function to handle SEH without C2712 error
void CvConnectionService::SafeLogMessage(FILogFile* pLog, const char* message)
{
	// Vox Deorum: Guard before entering the __try. pLog->Msg(NULL) will scan past the
	// end of memory for a null terminator; SEH only catches the eventual AV, which
	// can manifest as a "forever hang" from the caller's perspective.
	if (pLog == NULL || message == NULL)
	{
		return;
	}

	__try
	{
		// Vox Deorum: Msg is printf-style and previously received the message AS the
		// format string — proven by the pipe log, where the "!@#$%^!" delimiter came
		// out as "!@#$^!" (the '%' consumed as a conversion intro). Any "%s" appearing
		// in forwarded JSON or LLM-generated text would make the engine read a garbage
		// varargs pointer. Pass a fixed format so content is never interpreted.
		pLog->Msg("%s", message);
	}
	__except(EXCEPTION_EXECUTE_HANDLER)
	{
		// Vox Deorum: If logging fails, try to log a simple failure message
		pLog->Msg("[ERROR] Previous log message failed to write");
	}
}

// Get the log file for writing (main thread)
FILogFile* CvConnectionService::GetLogFile()
{
	return LOGFILEMGR.GetLog("connection.log", FILogFile::kDontTimeStamp);
}

// Vox Deorum: Separate log file for the pipe thread. FILogFile::Msg holds an internal
// critical section for the duration of its disk write. If both threads share one FILogFile,
// the main thread can block on the lock while the pipe thread is mid-write, causing hangs.
FILogFile* CvConnectionService::GetPipeLogFile()
{
	return LOGFILEMGR.GetLog("connection-pipe.log", FILogFile::kDontTimeStamp);
}

// Vox Deorum: Frame delimiter shared by both transports
static const char* const s_szFrameDelimiter = "!@#$%^!";
static const size_t s_uiFrameDelimiterLength = 7;

// Vox Deorum: Passed to QueueOutgoingMessage by paths that are not tied to one connection.
// The connection counter starts at 0 and only increases.
static const LONG s_lAnyConnection = -1;

// Vox Deorum: Loopback TCP settings
static const DWORD s_dwPairingTimeoutMs = 5000;     // A bridge must send its hello within this
static const DWORD s_dwBindRetryMs = 5000;          // Retry a failed bind this often
static const DWORD s_dwBindLogRepeatMs = 60000;     // Repeat the bind error this often while it lasts
static const size_t s_uiTcpChunkSize = 32768;       // Largest single send
static const size_t s_uiTcpWriteBudget = 262144;    // Bytes sent per pass before servicing reads
static const size_t s_uiMaxHelloBytes = 65536;      // A hello longer than this is malformed
static const UINT_PTR s_uiNoSocket = (UINT_PTR)INVALID_SOCKET;

// Vox Deorum: Parse VOX_DEORUM_TCP_PORT. Only 1 to 65535 in plain digits, with no sign,
// spaces or leading zero, is valid. The bridge's gamepipe_TCP_PORT follows the same rule.
static bool ParseTcpPort(const char* szValue, int& iPort)
{
	if (szValue == NULL || *szValue == '0' || *szValue == '\0' || strlen(szValue) > 5)
	{
		return false;
	}
	int iValue = 0;
	for (const char* p = szValue; *p != '\0'; ++p)
	{
		if (*p < '0' || *p > '9')
		{
			return false;
		}
		iValue = iValue * 10 + (*p - '0');
	}
	if (iValue < 1 || iValue > 65535)
	{
		return false;
	}
	iPort = iValue;
	return true;
}

// Vox Deorum: Serialize one pairing reply as a framed message.
static std::string BuildPairingReply(const char* szType, const std::string& strInstance, const char* szReason)
{
	DynamicJsonDocument kDoc(1024 + strInstance.size() * 2);
	kDoc["type"] = szType;
	if (szReason != NULL)
	{
		kDoc["reason"] = szReason;
	}
	kDoc["instance"] = strInstance.c_str();
#if defined(EXTERNAL_PAUSING)
	// Report the actual private mutex used by ExternalPause, not just the environment value.
	const char* szPauseMutex = GetExternalPauseMutexName();
	if (szPauseMutex != NULL && strcmp(szPauseMutex, "TurnByTurn") != 0)
		kDoc["pauseMutex"] = szPauseMutex;
#endif
	std::string strReply;
	serializeJson(kDoc, strReply);
	strReply += s_szFrameDelimiter;
	return strReply;
}

// Vox Deorum: Send a short reply in full on a nonblocking socket, waiting for writability
// up to the deadline. Used only during pairing, before the client loop owns the socket.
static bool SendAllBefore(SOCKET kSocket, const std::string& strData, DWORD dwStart, DWORD dwTimeoutMs)
{
	size_t uiSent = 0;
	while (uiSent < strData.size())
	{
		int iSent = send(kSocket, strData.c_str() + uiSent, (int)(strData.size() - uiSent), 0);
		if (iSent != SOCKET_ERROR)
		{
			uiSent += (size_t)iSent;
			continue;
		}
		if (WSAGetLastError() != WSAEWOULDBLOCK || GetTickCount() - dwStart >= dwTimeoutMs)
		{
			return false;
		}
		fd_set kWrite;
		FD_ZERO(&kWrite);
		FD_SET(kSocket, &kWrite);
		timeval kWait = { 0, 50000 };
		select(0, NULL, &kWrite, NULL, &kWait);
	}
	return true;
}

// Vox Deorum: Accept and close every connection waiting on the listener, so a second
// bridge cannot take over the game's one client slot.
static int RefuseWaitingClients(SOCKET kListener)
{
	int iRefused = 0;
	for (;;)
	{
		SOCKET kExtra = accept(kListener, NULL, NULL);
		if (kExtra == INVALID_SOCKET)
		{
			return iRefused;
		}
		closesocket(kExtra);
		++iRefused;
	}
}

// Vox Deorum: Open a nonblocking listener on 127.0.0.1:iPort. Returns INVALID_SOCKET and
// the Winsock error code on failure.
static SOCKET OpenTcpListener(int iPort, int& iError)
{
	iError = 0;
	SOCKET kListener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (kListener == INVALID_SOCKET)
	{
		iError = WSAGetLastError();
		return INVALID_SOCKET;
	}

	// Exclusive where the platform supports it, so another program cannot bind the same
	// port on top of ours. Wine may not implement the option, which is not an error.
	BOOL bExclusive = TRUE;
	setsockopt(kListener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&bExclusive, sizeof(bExclusive));

	sockaddr_in kAddress;
	memset(&kAddress, 0, sizeof(kAddress));
	kAddress.sin_family = AF_INET;
	kAddress.sin_port = htons((u_short)iPort);
	kAddress.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

	u_long ulNonBlocking = 1;
	if (::bind(kListener, (const sockaddr*)&kAddress, sizeof(kAddress)) == SOCKET_ERROR
		|| listen(kListener, 4) == SOCKET_ERROR
		|| ioctlsocket(kListener, FIONBIO, &ulNonBlocking) == SOCKET_ERROR)
	{
		iError = WSAGetLastError();
		closesocket(kListener);
		return INVALID_SOCKET;
	}
	return kListener;
}

CvConnectionService::ClientChannel::ClientChannel()
	: hPipe(INVALID_HANDLE_VALUE)
	, uiSocket(s_uiNoSocket)
	, uiListener(s_uiNoSocket)
	, uiPendingOffset(0)
	, bMoreOutput(false)
{
	strReceive.reserve(262144);
}

// Named Pipe server thread function
DWORD WINAPI CvConnectionService::NamedPipeServerThread(LPVOID lpParam)
{
	CvConnectionService* pService = static_cast<CvConnectionService*>(lpParam);

	// Get pipe name from environment variable, default to "vox-deorum-bridge"
	char pipeNameBuffer[256];
	const char* envPipeName = getenv("VOX_DEORUM_PIPE_NAME");
	const char* basePipeName = envPipeName ? envPipeName : "vox-deorum-bridge";
	sprintf_s(pipeNameBuffer, sizeof(pipeNameBuffer), "\\\\.\\pipe\\tmp-app.%s", basePipeName);
	const char* pipeName = pipeNameBuffer;

	// Vox Deorum: VOX_DEORUM_TCP_PORT switches to loopback TCP, with the pipe name as the
	// instance name the bridge must present. A bad value opens no channel rather than
	// silently falling back to the pipe.
	const char* envTcpPort = getenv("VOX_DEORUM_TCP_PORT");
	if (envTcpPort != NULL && *envTcpPort != '\0')
	{
		int iPort = 0;
		if (ParseTcpPort(envTcpPort, iPort))
		{
			pService->RunTcpServer(iPort, basePipeName);
		}
		else
		{
			std::stringstream ss;
			ss << "NamedPipeServerThread - Invalid VOX_DEORUM_TCP_PORT \"" << envTcpPort
			   << "\": expected a whole number from 1 to 65535. No connection channel is open.";
			pService->Log(LOG_ERROR, ss.str().c_str());
		}
		pService->Log(LOG_INFO, "NamedPipeServerThread - Thread exiting");
		return 0;
	}

	while (!pService->m_bShutdownRequested)
	{
		// Create the Named Pipe
		HANDLE hPipe = CreateNamedPipeA(
			pipeName,                  // pipe name
			PIPE_ACCESS_DUPLEX,        // read/write access
			PIPE_TYPE_MESSAGE |        // message type pipe
			PIPE_READMODE_MESSAGE |    // message-read mode
			PIPE_NOWAIT,               // non-blocking mode
			1,                         // max instances (only one client - Bridge Service)
			262144,                      // output buffer size
			262144,                      // input buffer size
			0,                         // client time-out
			NULL);                     // default security attributes

		if (hPipe == INVALID_HANDLE_VALUE)
		{
			std::stringstream ss;
			ss << "NamedPipeServerThread - Failed to create Named Pipe, error: " << GetLastError();
			pService->Log(LOG_ERROR, ss.str().c_str());
			Sleep(50); // Wait before retrying
			continue;
		}

		pService->m_hPipe = hPipe;
		pService->Log(LOG_INFO, "NamedPipeServerThread - Named Pipe created, waiting for client connection");

		// Wait for client to connect (non-blocking mode)
		BOOL waitingForClient = true;
		while (waitingForClient && !pService->m_bShutdownRequested)
		{
			BOOL connected = ConnectNamedPipe(hPipe, NULL);
			DWORD error = GetLastError();

			if (connected || error == ERROR_PIPE_CONNECTED)
			{
				// Client successfully connected
				waitingForClient = false;
			}
			else if (error == ERROR_PIPE_LISTENING)
			{
				// Still waiting for client connection in non-blocking mode
				Sleep(50); // Wait 50ms before checking again
			}
			else if (error == ERROR_NO_DATA)
			{
				// Pipe is in non-blocking mode and no client is ready
				Sleep(50); // Wait 50ms before checking again
			}
			else
			{
				// Actual error occurred
				std::stringstream ss;
				ss << "NamedPipeServerThread - Failed to connect to client, error: " << error;
				pService->Log(LOG_ERROR, ss.str().c_str());
				CloseHandle(hPipe);
				pService->m_hPipe = INVALID_HANDLE_VALUE;
				waitingForClient = false;

				break; // Exit the inner loop to create a new pipe
			}
		}

		// Check if we should continue (client connected) or retry (error or shutdown)
		if (pService->m_bShutdownRequested || pService->m_hPipe == INVALID_HANDLE_VALUE)
		{
			if (pService->m_hPipe != INVALID_HANDLE_VALUE)
			{
				CloseHandle(hPipe);
				pService->m_hPipe = INVALID_HANDLE_VALUE;
			}
			continue;
		}

		// Advance the counter before publishing the new connection.
		EnterCriticalSection(&pService->m_csOutgoing);
		InterlockedIncrement(&pService->m_lConnectionCounter);
		pService->m_bClientConnected = true;
		LeaveCriticalSection(&pService->m_csOutgoing);
		pService->Log(LOG_INFO, "NamedPipeServerThread - Bridge Service connected");

		// Handle the client connection
		ClientChannel kChannel;
		kChannel.hPipe = hPipe;
		pService->RunClientLoop(kChannel);

		// Client disconnected
		pService->EndClientConnection();

		// Cleanup
		if (pService->m_hPipe != INVALID_HANDLE_VALUE) {
			DisconnectNamedPipe(hPipe);
			CloseHandle(hPipe);
			pService->m_hPipe = INVALID_HANDLE_VALUE;
		}

		// Small delay before accepting new connection
		if (!pService->m_bShutdownRequested)
		{
			Sleep(50);
		}
	}

	pService->Log(LOG_INFO, "NamedPipeServerThread - Thread exiting");
	return 0;
}

// Vox Deorum: Shared teardown after a client leaves, on either transport. A bridge that
// crashed mid-turn must not leave players paused or production mode on.
void CvConnectionService::EndClientConnection()
{
	// Vox Deorum: Retire the connection and its queued output together, so a frame built
	// for this connection can neither reach the next one nor follow a partial frame.
	EnterCriticalSection(&m_csOutgoing);
	m_bClientConnected = false;
	while (!m_outgoingQueue.empty())
		m_outgoingQueue.pop();
	LeaveCriticalSection(&m_csOutgoing);
	Log(LOG_INFO, "NamedPipeServerThread - Bridge Service disconnected");

	// Vox Deorum: Nothing the departed bridge sent may act after this point, on either
	// transport. Its frames still in the queue go now; one a drain already took is stopped
	// in RouteMessage by IsCurrentConnection. The queue is dropped before the next client is
	// counted, so no frame from this bridge can be read as one from its successor.
	EnterCriticalSection(&m_csIncoming);
	size_t uiDropped = m_incomingQueue.size();
	while (!m_incomingQueue.empty())
	{
		m_incomingQueue.pop();
	}
	LeaveCriticalSection(&m_csIncoming);
	if (uiDropped > 0)
	{
		std::stringstream ss;
		ss << "EndClientConnection - Dropped " << uiDropped << " queued message(s) from the closed connection";
		Log(LOG_INFO, ss.str().c_str());
	}

	// Vox Deorum: Clear paused players list and reset production mode when the client disconnects.
	// Done under m_csPausedPlayers so a pause or production change routed from the old
	// connection either lands before this clear or sees the client gone and is dropped.
	EnterCriticalSection(&m_csPausedPlayers);
	m_pausedPlayers.clear();
	m_bAICooldownActive = false;
	m_bProductionMode = false;
	LeaveCriticalSection(&m_csPausedPlayers);
}

// Vox Deorum: A message may act only while the connection it arrived on is still the
// current, live one, on either transport. Teardown marks the client gone before taking
// m_csPausedPlayers, and a new connection advances the counter before marking itself
// connected, so a caller holding m_csPausedPlayers gets an answer that holds until it
// releases the section.
bool CvConnectionService::IsCurrentConnection(LONG lConnection) const
{
	return m_bClientConnected && m_lConnectionCounter == lConnection;
}

// Vox Deorum: Loopback TCP listener. Binds 127.0.0.1 only, retries a failed bind every
// 5 seconds without falling back to the pipe, pairs each bridge by instance name and then
// runs the same client loop as the pipe. Every wait polls at most 50 ms, so the thread
// notices m_bShutdownRequested well inside Shutdown's 5-second wait.
void CvConnectionService::RunTcpServer(int iPort, const std::string& strInstance)
{
	WSADATA kWsaData;
	int iStartup = WSAStartup(MAKEWORD(2, 2), &kWsaData);
	if (iStartup != 0)
	{
		std::stringstream ss;
		ss << "RunTcpServer - WSAStartup failed, error: " << iStartup << ". No connection channel is open.";
		Log(LOG_ERROR, ss.str().c_str());
		return;
	}

	SOCKET kListener = INVALID_SOCKET;
	DWORD dwLastBindLog = 0;
	bool bBindFailing = false;

	while (!m_bShutdownRequested)
	{
		if (kListener == INVALID_SOCKET)
		{
			int iError = 0;
			kListener = OpenTcpListener(iPort, iError);
			if (kListener == INVALID_SOCKET)
			{
				DWORD dwNow = GetTickCount();
				if (!bBindFailing || dwNow - dwLastBindLog >= s_dwBindLogRepeatMs)
				{
					std::stringstream ss;
					ss << "RunTcpServer - Cannot listen on 127.0.0.1:" << iPort << ", Winsock error: " << iError
					   << ". Is another game or program using this port? Retrying every 5 s; the named pipe is not used.";
					Log(LOG_ERROR, ss.str().c_str());
					dwLastBindLog = dwNow;
				}
				bBindFailing = true;
				for (DWORD dwWaited = 0; dwWaited < s_dwBindRetryMs && !m_bShutdownRequested; dwWaited += 50)
				{
					Sleep(50);
				}
				continue;
			}

			bBindFailing = false;
			std::stringstream ss;
			ss << "RunTcpServer - Listening on 127.0.0.1:" << iPort << " for instance \"" << strInstance << "\"";
			Log(LOG_INFO, ss.str().c_str());
		}

		SOCKET kClient = accept(kListener, NULL, NULL);
		if (kClient == INVALID_SOCKET)
		{
			int iError = WSAGetLastError();
			if (iError != WSAEWOULDBLOCK)
			{
				std::stringstream ss;
				ss << "RunTcpServer - accept failed on 127.0.0.1:" << iPort << ", Winsock error: " << iError << "; reopening the listener";
				Log(LOG_ERROR, ss.str().c_str());
				closesocket(kListener);
				kListener = INVALID_SOCKET;
			}
			Sleep(50);
			continue;
		}

		u_long ulNonBlocking = 1;
		ioctlsocket(kClient, FIONBIO, &ulNonBlocking);
		BOOL bNoDelay = TRUE;
		setsockopt(kClient, IPPROTO_TCP, TCP_NODELAY, (const char*)&bNoDelay, sizeof(bNoDelay));

		std::string strLeftover;
		if (!PairTcpClient((UINT_PTR)kClient, iPort, strInstance, strLeftover))
		{
			closesocket(kClient);
			continue;
		}

		// Paired: connection_ready is already on its way, so game threads may now send
		EnterCriticalSection(&m_csOutgoing);
		InterlockedIncrement(&m_lConnectionCounter);
		m_bClientConnected = true;
		LeaveCriticalSection(&m_csOutgoing);
		Log(LOG_INFO, "RunTcpServer - Bridge Service connected over TCP");

		ClientChannel kChannel;
		kChannel.uiSocket = (UINT_PTR)kClient;
		kChannel.uiListener = (UINT_PTR)kListener;
		kChannel.strReceive = strLeftover;
		RunClientLoop(kChannel);

		EndClientConnection();
		closesocket(kClient);
	}

	if (kListener != INVALID_SOCKET)
	{
		closesocket(kListener);
	}
	WSACleanup();
}

// Vox Deorum: Pairing check. The first frame must be a connection_hello within 5 seconds.
// A matching instance gets connection_ready; a different one gets connection_refused and
// is closed; anything else is closed without a reply. Bytes after the hello are kept.
bool CvConnectionService::PairTcpClient(UINT_PTR uiSocket, int iPort, const std::string& strInstance, std::string& strLeftover)
{
	SOCKET kSocket = (SOCKET)uiSocket;
	DWORD dwStart = GetTickCount();
	std::string strBuffer;
	char szRead[4096];
	size_t uiDelimiter = std::string::npos;

	while ((uiDelimiter = strBuffer.find(s_szFrameDelimiter)) == std::string::npos)
	{
		if (m_bShutdownRequested)
		{
			return false;
		}
		if (strBuffer.size() > s_uiMaxHelloBytes)
		{
			std::stringstream ss;
			ss << "PairTcpClient - First message on 127.0.0.1:" << iPort << " is too long for a hello; closing";
			Log(LOG_WARNING, ss.str().c_str());
			return false;
		}
		if (GetTickCount() - dwStart >= s_dwPairingTimeoutMs)
		{
			std::stringstream ss;
			ss << "PairTcpClient - No connection_hello within 5 s on 127.0.0.1:" << iPort << "; closing";
			Log(LOG_WARNING, ss.str().c_str());
			return false;
		}

		fd_set kRead;
		FD_ZERO(&kRead);
		FD_SET(kSocket, &kRead);
		timeval kWait = { 0, 50000 };
		if (select(0, &kRead, NULL, NULL, &kWait) <= 0)
		{
			continue;
		}

		int iRead = recv(kSocket, szRead, sizeof(szRead), 0);
		if (iRead > 0)
		{
			strBuffer.append(szRead, iRead);
		}
		else if (iRead == 0 || WSAGetLastError() != WSAEWOULDBLOCK)
		{
			std::stringstream ss;
			ss << "PairTcpClient - Connection on 127.0.0.1:" << iPort << " closed before its hello";
			Log(LOG_WARNING, ss.str().c_str());
			return false;
		}
	}

	std::string strHello = strBuffer.substr(0, uiDelimiter);
	strLeftover = strBuffer.substr(uiDelimiter + s_uiFrameDelimiterLength);

	DynamicJsonDocument kHello(1024 + strHello.size() * 2);
	DeserializationError kError = deserializeJson(kHello, strHello);
	const char* szType = kError ? NULL : kHello["type"].as<const char*>();
	const char* szInstance = kError ? NULL : kHello["instance"].as<const char*>();
	if (szType == NULL || strcmp(szType, "connection_hello") != 0 || szInstance == NULL)
	{
		std::stringstream ss;
		ss << "PairTcpClient - First message on 127.0.0.1:" << iPort << " is not a connection_hello; closing: "
		   << strHello.substr(0, 200);
		Log(LOG_WARNING, ss.str().c_str());
		return false;
	}

	if (strInstance != szInstance)
	{
		std::stringstream ss;
		ss << "PairTcpClient - Refused a bridge on 127.0.0.1:" << iPort << " expecting instance \"" << szInstance
		   << "\"; this game is \"" << strInstance << "\"";
		Log(LOG_WARNING, ss.str().c_str());
		SendAllBefore(kSocket, BuildPairingReply("connection_refused", strInstance, "instance mismatch"), GetTickCount(), 1000);
		shutdown(kSocket, SD_SEND);
		return false;
	}

	if (!SendAllBefore(kSocket, BuildPairingReply("connection_ready", strInstance, NULL), GetTickCount(), 1000))
	{
		std::stringstream ss;
		ss << "PairTcpClient - Could not send connection_ready on 127.0.0.1:" << iPort << ", Winsock error: " << WSAGetLastError();
		Log(LOG_WARNING, ss.str().c_str());
		return false;
	}

	std::stringstream ss;
	ss << "PairTcpClient - Paired with a bridge for instance \"" << strInstance << "\" on 127.0.0.1:" << iPort;
	Log(LOG_INFO, ss.str().c_str());
	return true;
}

// Vox Deorum: Move up to iMaxFrames complete frames from the buffer to the incoming queue.
int CvConnectionService::QueueBufferedFrames(std::string& strBuffer, int iMaxFrames)
{
	int iQueued = 0;
	size_t pos = 0;
	while (iQueued < iMaxFrames && (pos = strBuffer.find(s_szFrameDelimiter)) != std::string::npos)
	{
		// Extract the message
		std::string singleMessage = strBuffer.substr(0, pos);

		// Remove the processed message and delimiter from buffer
		strBuffer.erase(0, pos + s_uiFrameDelimiterLength);

		// Only queue non-empty messages
		if (!singleMessage.empty())
		{
			// Lock the incoming queue critical section
			EnterCriticalSection(&m_csIncoming);
			m_incomingQueue.push(singleMessage);
			LeaveCriticalSection(&m_csIncoming);

			// Log the queuing action
			std::stringstream ss;
			ss << "HandleClientConnection - Queued message: " << singleMessage;
			Log(LOG_DEBUG, ss.str().c_str());

			iQueued++;
		}
	}
	return iQueued;
}

// Vox Deorum: Shared client loop. Each pass sends output, queues up to 100 frames that are
// already buffered (even when no new bytes arrived), then reads until that limit or until
// nothing is waiting. When complete frames remain it runs another pass without idling, so
// a burst of more than 100 requests in one read is never stranded waiting for more input.
void CvConnectionService::RunClientLoop(ClientChannel& kChannel)
{
	const int maxMessagesPerIteration = 100; // Prevent processing too many messages at once
	std::vector<char> readBuffer(262144);

	while (m_bClientConnected && !m_bShutdownRequested)
	{
		if (!WriteClientOutput(kChannel))
		{
			break;
		}

		// A TCP game has one client slot: close any other connection as soon as it arrives
		if (kChannel.uiListener != s_uiNoSocket && RefuseWaitingClients((SOCKET)kChannel.uiListener) > 0)
		{
			Log(LOG_WARNING, "HandleClientConnection - Closed an extra connection; this game already has a bridge");
		}

		int messagesProcessed = QueueBufferedFrames(kChannel.strReceive, maxMessagesPerIteration);
		bool bNothingWaiting = false;
		bool bGone = false;

		while (messagesProcessed < maxMessagesPerIteration && m_bClientConnected && !m_bShutdownRequested)
		{
			int iRead = ReadClient(kChannel, &readBuffer[0], (int)readBuffer.size() - 1);
			if (iRead < 0)
			{
				bGone = true;
				break;
			}
			if (iRead == 0)
			{
				bNothingWaiting = true;
				break;
			}
			kChannel.strReceive.append(&readBuffer[0], iRead);
			messagesProcessed += QueueBufferedFrames(kChannel.strReceive, maxMessagesPerIteration - messagesProcessed);
		}
		if (bGone)
		{
			break;
		}

		// Says whether a complete frame is still buffered, so a burst test can confirm the
		// next pass picks it up without new input
		bool bFramesBuffered = kChannel.strReceive.find(s_szFrameDelimiter) != std::string::npos;
		if (messagesProcessed >= maxMessagesPerIteration)
		{
			Log(LOG_WARNING, bFramesBuffered
				? "HandleClientConnection - Reached max messages per iteration limit, complete frames still buffered"
				: "HandleClientConnection - Reached max messages per iteration limit");
		}

		// Check if buffer is getting too large (prevent memory issues)
		if (kChannel.strReceive.size() > 10485760) // 10MB limit for incomplete messages
		{
			std::stringstream ss;
			ss << "HandleClientConnection - Message buffer too large (" << kChannel.strReceive.size()
			   << " bytes), clearing to prevent memory issues";
			Log(LOG_WARNING, ss.str().c_str());
			kChannel.strReceive.clear();
			kChannel.strReceive.reserve(262144); // Re-reserve standard capacity
		}

		// Small delay only when idle: few messages, nothing left to read, no complete frame
		// still buffered and no TCP output left over from the write budget.
		bFramesBuffered = kChannel.strReceive.find(s_szFrameDelimiter) != std::string::npos;
		if (messagesProcessed < 3 && bNothingWaiting && !bFramesBuffered && !kChannel.bMoreOutput)
		{
			WaitForClient(kChannel, 20); // Small delay to avoid busy waiting when idle
		}
	}

	// Log any remaining data in buffer when disconnecting
	if (!kChannel.strReceive.empty())
	{
		std::stringstream ss;
		ss << "HandleClientConnection - Connection closed with " << kChannel.strReceive.size()
		   << " bytes of incomplete data in buffer";
		Log(LOG_WARNING, ss.str().c_str());
	}
}

// Vox Deorum: Read whatever is waiting from the client without blocking.
int CvConnectionService::ReadClient(ClientChannel& kChannel, char* pBuffer, int iCapacity)
{
	if (kChannel.uiSocket != s_uiNoSocket)
	{
		int iRead = recv((SOCKET)kChannel.uiSocket, pBuffer, iCapacity, 0);
		if (iRead > 0)
		{
			return iRead;
		}
		if (iRead == 0)
		{
			Log(LOG_INFO, "HandleClientConnection - Client disconnected");
			return -1;
		}
		int iError = WSAGetLastError();
		if (iError == WSAEWOULDBLOCK)
		{
			return 0;
		}
		std::stringstream ss;
		ss << "HandleClientConnection - recv failed, Winsock error: " << iError;
		Log(LOG_ERROR, ss.str().c_str());
		return -1;
	}

	DWORD bytesRead = 0;
	BOOL success = ReadFile(kChannel.hPipe, pBuffer, (DWORD)iCapacity, &bytesRead, NULL);
	if (!success)
	{
		DWORD error = GetLastError();

		// If no data available, we've read everything
		if (error == ERROR_NO_DATA)
		{
			return 0;
		}
		// Handle actual errors
		if (error == ERROR_BROKEN_PIPE || error == ERROR_PIPE_NOT_CONNECTED)
		{
			Log(LOG_INFO, "HandleClientConnection - Client disconnected");
			return -1;
		}
		std::stringstream ss;
		ss << "HandleClientConnection - ReadFile failed, error: " << error;
		Log(LOG_ERROR, ss.str().c_str());
		return -1;
	}
	return (int)bytesRead;
}

// Vox Deorum: Send queued output on either transport. The current frame and its offset
// survive short writes, would-block, a busy pipe and zero progress, and no other frame
// starts until it is fully sent. Those cases return to the client loop, which reads and
// checks for disconnect before the next attempt and idles briefly when nothing else is
// waiting. Each pass stops after a bounded number of bytes. Returns false once the
// connection has failed, and its teardown discards the partly sent frame.
bool CvConnectionService::WriteClientOutput(ClientChannel& kChannel)
{
	size_t uiSentThisPass = 0;
	kChannel.bMoreOutput = false;
	while (m_bClientConnected && !m_bShutdownRequested)
	{
		if (kChannel.strPendingWrite.empty())
		{
			if (!DequeueOutgoingMessage(kChannel.strPendingWrite))
				break;
			kChannel.uiPendingOffset = 0;
		}
		const char* data = kChannel.strPendingWrite.data() + kChannel.uiPendingOffset;
		size_t uiChunk = std::min(s_uiTcpChunkSize, kChannel.strPendingWrite.size() - kChannel.uiPendingOffset);
		size_t uiWritten = 0;
		if (kChannel.uiSocket != s_uiNoSocket)
		{
			int iSent = send((SOCKET)kChannel.uiSocket, data, (int)uiChunk, 0);
			if (iSent == SOCKET_ERROR)
			{
				int iError = WSAGetLastError();
				if (iError == WSAEWOULDBLOCK)
					return true;
				std::stringstream ss;
				ss << "HandleClientConnection - send failed, Winsock error: " << iError;
				Log(LOG_ERROR, ss.str().c_str());
				return false;
			}
			uiWritten = (size_t)iSent;
		}
		else
		{
			DWORD written = 0;
			if (!WriteFile(kChannel.hPipe, data, (DWORD)uiChunk, &written, NULL))
			{
				DWORD error = GetLastError();
				if (error == ERROR_PIPE_BUSY || error == ERROR_NO_DATA)
					return true;
				std::stringstream ss;
				ss << "HandleClientConnection - WriteFile failed, error: " << error;
				Log(LOG_ERROR, ss.str().c_str());
				return false;
			}
			uiWritten = written;
		}
		if (uiWritten == 0)
			return true;
		kChannel.uiPendingOffset += uiWritten;
		uiSentThisPass += uiWritten;
		if (kChannel.uiPendingOffset == kChannel.strPendingWrite.size())
		{
			std::stringstream ss;
			ss << "HandleClientConnection - Sent outgoing frame (" << kChannel.strPendingWrite.size() << " bytes)";
			Log(LOG_DEBUG, ss.str().c_str());
			std::string().swap(kChannel.strPendingWrite);
			kChannel.uiPendingOffset = 0;
		}
		if (uiSentThisPass >= s_uiTcpWriteBudget)
		{
			kChannel.bMoreOutput = true;
			break;
		}
	}
	return true;
}

// Vox Deorum: Idle briefly. The pipe sleeps as before. TCP waits on the socket instead,
// waking for input, for writability while a frame is half sent, or for an extra client
// on the listener, which the next pass closes.
void CvConnectionService::WaitForClient(ClientChannel& kChannel, DWORD dwMs)
{
	if (kChannel.uiSocket == s_uiNoSocket)
	{
		Sleep(dwMs);
		return;
	}

	SOCKET kSocket = (SOCKET)kChannel.uiSocket;
	SOCKET kListener = (SOCKET)kChannel.uiListener;
	fd_set kRead;
	fd_set kWrite;
	FD_ZERO(&kRead);
	FD_ZERO(&kWrite);
	FD_SET(kSocket, &kRead);
	if (kListener != INVALID_SOCKET)
	{
		FD_SET(kListener, &kRead);
	}
	if (!kChannel.strPendingWrite.empty())
	{
		FD_SET(kSocket, &kWrite);
	}
	timeval kWait = { 0, (long)dwMs * 1000 };
	select(0, &kRead, &kWrite, NULL, &kWait);
}


// Queue an outgoing message to send to the Bridge Service (called from game thread)
// Returns the length of the outgoing queue after adding the message, or 0 if dropped.
// Vox Deorum: messageJson is a complete frame that already ends with the delimiter, so
// queueing it allocates nothing large. A forwarded hook passes the connection counter it
// read on entry. Checking it under m_csOutgoing, which EndClientConnection and each new
// connection also take, keeps a late frame from an ended connection out of the next one.
int CvConnectionService::QueueOutgoingMessage(std::string& messageJson, LONG lConnection)
{
	// Lock the outgoing queue critical section
	EnterCriticalSection(&m_csOutgoing);

	if (lConnection != s_lAnyConnection && !IsCurrentConnection(lConnection))
	{
		LeaveCriticalSection(&m_csOutgoing);
		return 0;
	}

	// Allocate just the queue node under the lock and transfer frame ownership.
	try
	{
		m_outgoingQueue.push(std::string());
		m_outgoingQueue.back().swap(messageJson);
	}
	catch (...)
	{
		LeaveCriticalSection(&m_csOutgoing);
		throw;
	}
	
	// Get the queue size
	int queueSize = static_cast<int>(m_outgoingQueue.size());
	
	// Release the critical section
	LeaveCriticalSection(&m_csOutgoing);
	
	return queueSize;
}

// Dequeue an outgoing message to send to the Bridge Service (called from SSE thread)
bool CvConnectionService::DequeueOutgoingMessage(std::string& messageJson)
{
	bool hasMessage = false;
	
	// Lock the outgoing queue critical section
	EnterCriticalSection(&m_csOutgoing);
	
	// Check if there are messages to send
	if (!m_outgoingQueue.empty())
	{
		// Get the message from the front of the queue
		messageJson.swap(m_outgoingQueue.front());
		m_outgoingQueue.pop();
		hasMessage = true;
	}
	
	// Release the critical section
	LeaveCriticalSection(&m_csOutgoing);
	
	return hasMessage;
}

// Process queued messages from the main game thread
void CvConnectionService::ProcessMessages()
{
	DrainIncomingMessages(DRAIN_GAME_CORE);
}

// Vox Deorum: Drain on behalf of a UI Lua context while the game core is not ticking.
// Deliberately not the same drain as ProcessMessages: see the header for what a UI-thread
// caller is and is not allowed to route.
void CvConnectionService::ProcessMessagesFromUI()
{
	DrainIncomingMessages(DRAIN_UI);
}

// Vox Deorum: Whether this message type has to wait for a game-core pump point.
bool CvConnectionService::IsGameCoreOnlyMessageType(const std::string& messageType)
{
	// stub for now until we find something really bad
	return false;
}

// Vox Deorum: Shared drain body. See m_csProcessing and m_iProcessingDepth in the header
// for why only one thread drains at a time, why an ordinary pump refuses to nest, and why
// the synchronous external-call wait loop is the one caller allowed through.
void CvConnectionService::DrainIncomingMessages(DrainCaller eCaller)
{
	// Scope-bound so every path out of here — the early returns below, or a throw escaping
	// the routing loop — pops the depth and releases the section.
	DrainScope kScope(m_csProcessing, m_iProcessingDepth);

	// Another thread is already draining. Skip this pump rather than waiting: every caller
	// is latency-sensitive (a render frame, a turn, a blocked Lua call) and the queue is
	// not going anywhere — whoever holds the section is emptying it right now.
	if (!kScope.TryAcquire())
	{
		return;
	}

	// Checked under the section, not before it: Shutdown clears this while holding the
	// section, so reaching this point means the queues and buffers below stay alive for
	// the rest of this drain.
	if (!m_bInitialized)
	{
		return;
	}

	if (m_iProcessingDepth > 0)
	{
		// Only the external-call wait loop may nest. ForwardGameEvent reaches us from Lua
		// event hooks that fire during game-core mutations (e.g. CvUnit::build), and
		// nesting there defers nothing: the outer drain picks the same queue up as soon
		// as the hook returns.
		if (eCaller != DRAIN_AWAIT)
		{
			return;
		}

		// The wait loop is different — it cannot make progress until its own response
		// is routed — but bound how deep that may go.
		if (m_iProcessingDepth >= MAX_DRAIN_DEPTH)
		{
			Log(LOG_WARNING, "DrainIncomingMessages - Reentrant drain depth reached; letting the waiting call time out");
			return;
		}
	}
	else
	{
		// The outermost drain fixes the routing policy every nested drain then inherits.
		// A DRAIN_AWAIT that lands here came from Lua on a thread we cannot identify from
		// here, so it takes the restrictive policy: declining a message costs it a wait,
		// while routing one wrongly costs game-core work on the wrong thread.
		m_outerPump = eCaller;
	}
	kScope.PushDepth();
	const bool bUiPolicy = m_outerPump != DRAIN_GAME_CORE;

	int processedCount = 0;

	// Messages this drain was not allowed to route, handed back below in arrival order,
	// with the connection each was taken under.
	std::vector<std::string> deferredMessages;
	std::vector<LONG> deferredConnections;

	// Vox Deorum: Drain all queued messages in a single pass. Pause logic
	// is now handled by the caller (CvGame::update) so the engine's UI/render
	// loop keeps running during pauses, allowing camera ops like UI.LookAt.
	{
		// Track whether m_csIncoming is held so the exception handler
		// can release it if needed, preventing permanent deadlock of the pipe thread
		bool bCsHeld = false;
		try {
			// Lock the incoming queue critical section
			EnterCriticalSection(&m_csIncoming);
			bCsHeld = true;

			// Process all queued messages
			while (!m_incomingQueue.empty())
			{
				// Get the message from the front of the queue
				std::string msgJson = m_incomingQueue.front();
				m_incomingQueue.pop();

				// Vox Deorum: Read under m_csIncoming. Teardown empties the queue under
				// the same section before the next client is counted, so this names the
				// connection the message arrived on.
				LONG lConnection = m_lConnectionCounter;

				// Temporarily release the lock to process the message
				LeaveCriticalSection(&m_csIncoming);
				bCsHeld = false;

				// Route the message to the appropriate handler
				if (RouteMessage(msgJson, bUiPolicy, lConnection))
				{
					processedCount++;
				}
				else
				{
					// Not this drain's to run. Hold it aside rather than pushing it back
					// now, which would hand it straight back to this same loop.
					deferredMessages.push_back(msgJson);
					deferredConnections.push_back(lConnection);
				}

				// Re-acquire the lock for the next iteration
				EnterCriticalSection(&m_csIncoming);
				bCsHeld = true;
			}

			// Hand back everything this drain declined, in arrival order, for the next
			// game-core pump. The queue is empty at this point, so they return to the
			// front unless the pipe thread has since added more. One from a connection
			// that has since closed is dropped, as teardown did with the rest.
			for (size_t i = 0; i < deferredMessages.size(); i++)
			{
				if (IsCurrentConnection(deferredConnections[i]))
				{
					m_incomingQueue.push(deferredMessages[i]);
				}
			}
			if (!deferredMessages.empty())
			{
				std::stringstream ss;
				ss << "DrainIncomingMessages - Deferred " << deferredMessages.size()
					<< " game-core-only message(s) to the next game-core pump";
				Log(LOG_DEBUG, ss.str().c_str());
			}

			// Release the critical section
			LeaveCriticalSection(&m_csIncoming);
			bCsHeld = false;
		}
		catch (...)
		{
			// Give back anything set aside before the throw. A message this drain was not
			// allowed to route is not a message it is allowed to lose, and the queue is
			// the only copy — the pipe thread has long since moved on.
			if (!deferredMessages.empty())
			{
				if (!bCsHeld)
				{
					EnterCriticalSection(&m_csIncoming);
					bCsHeld = true;
				}
				for (size_t i = 0; i < deferredMessages.size(); i++)
				{
					if (IsCurrentConnection(deferredConnections[i]))
					{
						m_incomingQueue.push(deferredMessages[i]);
					}
				}
			}

			if (bCsHeld)
			{
				LeaveCriticalSection(&m_csIncoming);
			}
			std::stringstream ss;
			ss << "DrainIncomingMessages - Unknown exception processing messages";
			Log(LOG_ERROR, ss.str().c_str());
		}
	}

	// Check memory usage every 60 seconds (debug)
	if (processedCount > 0 && m_pLuaState)
	{
		DWORD currentTime = GetTickCount();
		DWORD timeSinceLastGC = (currentTime >= m_dwLastGCTime) ?
			(currentTime - m_dwLastGCTime) :
			(UINT_MAX - m_dwLastGCTime + currentTime + 1); // Handle tick count wrap-around

		if (timeSinceLastGC >= 60000) // 60 seconds
		{
			// Handle thread locks for safe Lua GC
			bool bHadLock = gDLL->HasGameCoreLock();
			if (bHadLock)
			{
				ReleaseBridgeGameCoreLock();
			}

			int result = lua_gc(m_pLuaState, LUA_GCCOUNT, 0);
			if (m_pGameplayState != m_pLuaState)
				result += lua_gc(m_pGameplayState, LUA_GCCOUNT, 0);

			// Restore game core lock if we had it
			if (bHadLock)
			{
				gDLL->GetGameCoreLock();
			}

			// Get process memory statistics after GC
			PROCESS_MEMORY_COUNTERS_EX pmc;
			pmc.cb = sizeof(pmc);
			GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pmc, sizeof(pmc));

			std::stringstream ss;
			ss << "GarbageCollection - Lua Memory: " << result << "KB"
				<< " | Process Memory: "
				<< "Private Bytes: " << (pmc.PrivateUsage / (1024 * 1024)) << "MB, "
				<< "Virtual Bytes: " << (pmc.PagefileUsage / (1024 * 1024)) << "MB, "
				<< "Working Set: " << (pmc.WorkingSetSize / (1024 * 1024)) << "MB, "
				<< "Peak Working Set: " << (pmc.PeakWorkingSetSize / (1024 * 1024)) << "MB";
			Log(LOG_DEBUG, ss.str().c_str());

			m_dwLastGCTime = currentTime;
		}
	}

	// Vox Deorum: kScope pops the depth and releases the section as it goes out of scope.
}

// Send a message to the Bridge Service (called from game code)
// Returns the length of the outgoing queue after adding the message
int CvConnectionService::SendMessage(const DynamicJsonDocument& message)
{
	if (!m_bInitialized)
	{
		Log(LOG_WARNING, "SendMessage - Cannot send message, service not initialized");
		return 0;
	}
	
	// Serialize the message
	std::string messageStr;
	serializeJson(message, messageStr);
	messageStr += s_szFrameDelimiter;

	// Queue the wrapped message and return the queue size
	return QueueOutgoingMessage(messageStr, s_lAnyConnection);
}

// Route incoming message to appropriate handler based on type
bool CvConnectionService::RouteMessage(const std::string& messageJson, bool bUiPolicy, LONG lConnection)
{
	// Clear and reuse the read buffer for main thread message processing
	m_pMainThreadReadBuffer->clear();
	DeserializationError error = deserializeJson(*m_pMainThreadReadBuffer, messageJson,
		DeserializationOption::NestingLimit(s_iJsonNestingLimit));

	if (error)
	{
		std::stringstream ss;
		ss << "RouteMessage - Failed to parse JSON: " << error.c_str();
		Log(LOG_ERROR, ss.str().c_str());
		return true;  // Unparseable: dropping it is the handling, not a deferral
	}

	// Vox Deorum: Every const char* returned by ArduinoJson aliases m_pMainThreadReadBuffer.
	// If any downstream handler (HandleLuaCall -> lua_pcall, etc.) transitively re-enters
	// RouteMessage, that buffer will be cleared and our pointers will dangle. Copy every
	// string we need into std::string locals up front so their lifetime is tied to this
	// stack frame, not the shared document.
	const char* rawMessageType = (*m_pMainThreadReadBuffer)["type"];
	if (rawMessageType == NULL)
	{
		Log(LOG_WARNING, "RouteMessage - Message missing 'type' field");
		return true;  // Malformed: dropping it is the handling, not a deferral
	}
	std::string messageType(rawMessageType);

	// Vox Deorum: A UI-thread drain hands this type back untouched, still queued, for the
	// next game-core pump. Checked before any handler runs so the decision cannot depend
	// on work already half-applied.
	if (bUiPolicy && IsGameCoreOnlyMessageType(messageType))
	{
		return false;
	}

	// Route to appropriate handler based on message type
	if (messageType == "lua_execute")
	{
		// Extract parameters from JSON message and copy into stable locals
		const char* rawScript = (*m_pMainThreadReadBuffer)["script"];
		const char* rawId = (*m_pMainThreadReadBuffer)["id"];

		if (rawScript && rawId)
		{
			std::string script(rawScript);
			std::string id(rawId);

			// Vox Deorum: target selects the Lua context the script runs in. Presence is
			// checked before any string conversion so an explicit null or a non-string
			// value is refused instead of reading as an absent field and defaulting to
			// gameplay. Only the exact lowercase strings "gameplay" and "client" pass.
			LuaExecutionContext eContext = LUA_CONTEXT_GAMEPLAY;
			bool bTargetValid = true;
			const char* rawTarget = NULL;
			std::string target;
			if (m_pMainThreadReadBuffer->containsKey("target"))
			{
				rawTarget = (*m_pMainThreadReadBuffer)["target"];
				if (rawTarget)
				{
					target.assign(rawTarget);
				}
				if (target == "client")
				{
					eContext = LUA_CONTEXT_CLIENT;
				}
				else if (target != "gameplay")
				{
					bTargetValid = false;
				}
			}

			if (!bTargetValid)
			{
				m_pMainThreadWriteBuffer->clear();
				(*m_pMainThreadWriteBuffer)["type"] = "lua_response";
				(*m_pMainThreadWriteBuffer)["id"] = id;
				(*m_pMainThreadWriteBuffer)["success"] = false;
				(*m_pMainThreadWriteBuffer)["error"]["code"] = "INVALID_TARGET";
				(*m_pMainThreadWriteBuffer)["error"]["message"] = "lua_execute target must be \"gameplay\" or \"client\"";
				SendMessage(*m_pMainThreadWriteBuffer);

				std::stringstream ss;
				ss << "RouteMessage - Rejected lua_execute for id " << id
					<< ": target must be \"gameplay\" or \"client\"";
				if (rawTarget)
				{
					ss << ", got \"" << target << "\"";
				}
				else
				{
					ss << ", got a non-string value";
				}
				Log(LOG_WARNING, ss.str().c_str());
				return true;  // Answered with an error response, so it is handled
			}

			HandleLuaExecute(script.c_str(), id.c_str(), eContext);
		}
	}
	else if (messageType == "lua_call")
	{
		// Extract parameters from JSON message and copy into stable locals
		const char* rawFunctionName = (*m_pMainThreadReadBuffer)["function"];
		const char* rawId = (*m_pMainThreadReadBuffer)["id"];

		if (rawFunctionName && rawId)
		{
			std::string functionName(rawFunctionName);
			std::string id(rawId);

			// Vox Deorum: Re-parse args into a function-scoped document so the
			// JsonArray passed to HandleLuaCall does not alias m_pMainThreadReadBuffer.
			// 256KB: structured Lua arguments use an ArduinoJson node pool rather
			// than a wire-byte buffer. The human-control OptionsReport and nested
			// diplomacy transcript batches need ample node overhead.
			std::string argsStr;
			if (serializeJson((*m_pMainThreadReadBuffer)["args"], argsStr) == 0)
			{
				m_pMainThreadWriteBuffer->clear();
				(*m_pMainThreadWriteBuffer)["type"] = "lua_response";
				(*m_pMainThreadWriteBuffer)["id"] = id;
				(*m_pMainThreadWriteBuffer)["success"] = false;
				(*m_pMainThreadWriteBuffer)["error"]["code"] = "ARGS_SERIALIZATION_FAILED";
				(*m_pMainThreadWriteBuffer)["error"]["message"] = "Could not serialize lua_call arguments";
				SendMessage(*m_pMainThreadWriteBuffer);
				Log(LOG_ERROR, "RouteMessage - Could not serialize lua_call arguments");
				return true;  // Answered with an error response, so it is handled
			}

			DynamicJsonDocument argsDoc(262144);
			DeserializationError argsError = deserializeJson(argsDoc, argsStr,
				DeserializationOption::NestingLimit(s_iJsonNestingLimit));
			if (argsError)
			{
				std::stringstream ss;
				ss << "RouteMessage - Failed to isolate lua_call args: " << argsError.c_str();
				Log(LOG_ERROR, ss.str().c_str());
				m_pMainThreadWriteBuffer->clear();
				(*m_pMainThreadWriteBuffer)["type"] = "lua_response";
				(*m_pMainThreadWriteBuffer)["id"] = id;
				(*m_pMainThreadWriteBuffer)["success"] = false;
				(*m_pMainThreadWriteBuffer)["error"]["code"] = "ARGS_ISOLATION_FAILED";
				(*m_pMainThreadWriteBuffer)["error"]["message"] = "Could not isolate lua_call arguments";
				SendMessage(*m_pMainThreadWriteBuffer);
				return true;  // Answered with an error response, so it is handled
			}

			JsonArray stableArgs = argsDoc.as<JsonArray>();
			HandleLuaCall(functionName.c_str(), stableArgs, id.c_str());
		}
	}
	else if (messageType == "external_register")
	{
		// Extract parameters for external function registration
		const char* rawFunctionName = (*m_pMainThreadReadBuffer)["name"];
		bool bAsync = (*m_pMainThreadReadBuffer)["async"];

		if (rawFunctionName)
		{
			std::string functionName(rawFunctionName);
			RegisterExternalFunction(functionName.c_str(), bAsync);
		}
	}
	else if (messageType == "external_unregister")
	{
		// Extract function name for unregistration
		const char* rawFunctionName = (*m_pMainThreadReadBuffer)["name"];

		if (rawFunctionName)
		{
			std::string functionName(rawFunctionName);
			UnregisterExternalFunction(functionName.c_str());
		}
	}
	else if (messageType == "external_response")
	{
		// Extract parameters for external call response
		const char* rawCallId = (*m_pMainThreadReadBuffer)["id"];
		bool bSuccess = (*m_pMainThreadReadBuffer)["success"];

		if (rawCallId == NULL)
		{
			return true;  // Unroutable without an id: dropping it is the handling
		}

		std::string callId(rawCallId);

		// Parse error code from error object if present
		std::string errorStr;
		bool bHasError = false;
		if (m_pMainThreadReadBuffer->containsKey("error") && (*m_pMainThreadReadBuffer)["error"].containsKey("code"))
		{
			const char* rawErr = (*m_pMainThreadReadBuffer)["error"]["code"];
			if (rawErr)
			{
				errorStr = rawErr;
				bHasError = true;
			}
		}

		// Convert result to string if present (protocol uses "result" field)
		std::string dataStr;
		bool bHasData = false;
		if (m_pMainThreadReadBuffer->containsKey("result"))
		{
			serializeJson((*m_pMainThreadReadBuffer)["result"], dataStr);
			bHasData = true;
		}

		// Handle the response
		HandleExternalCallResponse(callId.c_str(),
			bSuccess,
			bHasError ? errorStr.c_str() : (const char*)0,
			bHasData ? dataStr.c_str() : (const char*)0);
	}
	else if (messageType == "pause_player" || messageType == "unpause_player"
		|| messageType == "clear_paused_players" || messageType == "set_production_mode")
	{
		// Vox Deorum: Turn-control changes. Held under m_csPausedPlayers (re-entrant) so a
		// change from a bridge that has just closed cannot land after teardown cleared
		// the state, or carry over to the next bridge.
		int iPlayerID = (*m_pMainThreadReadBuffer)["playerID"];
		bool bEnabled = (*m_pMainThreadReadBuffer)["enabled"];
		EnterCriticalSection(&m_csPausedPlayers);
		if (!IsCurrentConnection(lConnection))
		{
			LeaveCriticalSection(&m_csPausedPlayers);
			std::stringstream ss;
			ss << "RouteMessage - Dropped " << messageType << " from a closed connection";
			Log(LOG_INFO, ss.str().c_str());
			return true;
		}
		if (messageType == "pause_player")
		{
			AddPausedPlayer(iPlayerID);
		}
		else if (messageType == "unpause_player")
		{
			RemovePausedPlayer(iPlayerID);
		}
		else if (messageType == "clear_paused_players")
		{
			ClearPausedPlayers();
		}
		else
		{
			SetProductionMode(bEnabled);
		}
		LeaveCriticalSection(&m_csPausedPlayers);
	}
	else
	{
		// Otherwise, create echo response with original message
		// Use the write buffer for the response
		m_pMainThreadWriteBuffer->clear();
		(*m_pMainThreadWriteBuffer)["type"] = "echo_response";
		(*m_pMainThreadWriteBuffer)["original"] = messageType;  // std::string - safe copy
		(*m_pMainThreadWriteBuffer)["timestamp"] = GetTickCount();
		(*m_pMainThreadWriteBuffer)["turn"] = GC.getGame().getElapsedGameTurns();

		// Send the response back to the Bridge Service
		SendMessage(*m_pMainThreadWriteBuffer);
	}

	return true;
}

// Handle Lua execute command from Bridge Service
void CvConnectionService::HandleLuaExecute(const char* script, const char* id, LuaExecutionContext eContext)
{
	std::stringstream logMsg;
	logMsg << "HandleLuaExecute - Executing script for id: " << id
		<< ", pump=" << PumpName() << ", target: " << (eContext == LUA_CONTEXT_CLIENT ? "client" : "gameplay");
	Log(LOG_DEBUG, logMsg.str().c_str());

	lua_State* pLuaState = eContext == LUA_CONTEXT_CLIENT ? m_pLuaState : m_pGameplayState;
	BridgeLuaLock lock(IsLocalGameplay(pLuaState));

	// Vox Deorum: Anything already on this state belongs to a caller further out, not to
	// us. Record where our own results begin so ProcessLuaResult reports and pops exactly
	// those. See its declaration for the frame this protects.
	const int iStackBase = lua_gettop(pLuaState);

	// Execute the Lua script using luaL_dostring (which is luaL_loadstring + lua_pcall)
	int result = luaL_dostring(pLuaState, script);

	// Process the Lua execution result
	ProcessLuaResult(pLuaState, result, id, iStackBase);
}

// A direct external wait uses UI policy but does not prove a UI update ran.
const char* CvConnectionService::PumpName() const
{
	if (m_iProcessingDepth > 1 || m_outerPump == DRAIN_AWAIT)
		return "await";
	return m_outerPump == DRAIN_UI ? "UI" : "core";
}

// Handle Lua function call from Bridge Service
void CvConnectionService::HandleLuaCall(const char* functionName, const JsonArray& args, const char* id)
{
	std::stringstream logMsg;
	logMsg << "HandleLuaCall - Calling function '" << functionName << "' for id: " << id;

	// Look up the registered function
	EnterCriticalSection(&m_csFunctions);
	
	std::map<std::string, LuaFunctionInfo>::iterator it = m_registeredFunctions.find(functionName);
	if (it == m_registeredFunctions.end())
	{
		// Function not found
		LeaveCriticalSection(&m_csFunctions);
		
		// Send error response using write buffer
		m_pMainThreadWriteBuffer->clear();
		(*m_pMainThreadWriteBuffer)["type"] = "lua_response";
		(*m_pMainThreadWriteBuffer)["id"] = id;
		(*m_pMainThreadWriteBuffer)["success"] = false;
		
		std::stringstream errorMsg;
		errorMsg << "Function '" << functionName << "' not found";
		(*m_pMainThreadWriteBuffer)["error"]["code"] = "INVALID_FUNCTION";
		(*m_pMainThreadWriteBuffer)["error"]["message"] = errorMsg.str();
		
		SendMessage(*m_pMainThreadWriteBuffer);
		
		logMsg.str("");
		logMsg << "HandleLuaCall - Function '" << functionName << "' not found";
		Log(LOG_WARNING, logMsg.str().c_str());
		return;
	}
	
	// Get the function info
	LuaFunctionInfo funcInfo = it->second;
	LeaveCriticalSection(&m_csFunctions);
	logMsg << ", owner=" << funcInfo.pLuaState << ", pump="
		<< PumpName();
	Log(LOG_DEBUG, logMsg.str().c_str());
	
	BridgeLuaLock lock(IsLocalGameplay(funcInfo.pLuaState));

	// Vox Deorum: Record the frame as it stands before we push anything. This state can
	// already be mid-call — a Lua function reached through an earlier lua_call may be
	// sitting inside Game.CallExternal, whose wait loop is what drained us — and its
	// arguments are on this same frame. See ProcessLuaResult's declaration.
	const int iStackBase = lua_gettop(funcInfo.pLuaState);

	// Push the function from our private registry table. If the entry is gone, answer
	// INVALID_FUNCTION so the MCP server registers it again and retries.
	if (!PushPrivateFunction(funcInfo.pLuaState, s_szFunctionsKey, functionName))
	{
		m_pMainThreadWriteBuffer->clear();
		(*m_pMainThreadWriteBuffer)["type"] = "lua_response";
		(*m_pMainThreadWriteBuffer)["id"] = id;
		(*m_pMainThreadWriteBuffer)["success"] = false;

		std::stringstream errorMsg;
		errorMsg << "Function '" << functionName << "' is registered but missing from the Lua registry";
		(*m_pMainThreadWriteBuffer)["error"]["code"] = "INVALID_FUNCTION";
		(*m_pMainThreadWriteBuffer)["error"]["message"] = errorMsg.str();

		SendMessage(*m_pMainThreadWriteBuffer);
		Log(LOG_WARNING, ("HandleLuaCall - " + errorMsg.str()).c_str());
		return;
	}

	// Push arguments onto the Lua stack
	int argCount = 0;
	for (JsonArray::iterator argIt = args.begin(); argIt != args.end(); ++argIt)
	{
		ConvertJsonToLuaValue(funcInfo.pLuaState, *argIt);
		argCount++;
	}

	// Call the function (argCount args, LUA_MULTRET results)
	int result = lua_pcall(funcInfo.pLuaState, argCount, LUA_MULTRET, 0);

	// Process the result
	ProcessLuaResult(funcInfo.pLuaState, result, id, iStackBase);
}

// Process the result of a Lua script execution
void CvConnectionService::ProcessLuaResult(lua_State* L, int executionResult, const char* id, int iStackBase)
{
	// Build the response JSON using the write buffer
	m_pMainThreadWriteBuffer->clear();
	(*m_pMainThreadWriteBuffer)["type"] = "lua_response";
	(*m_pMainThreadWriteBuffer)["id"] = id;

	if (executionResult == 0)
	{
		// Script executed successfully
		(*m_pMainThreadWriteBuffer)["success"] = true;

		// Vox Deorum: Results are what this call left above iStackBase, never the whole
		// frame. lua_gettop is relative to the innermost C function, so on a state already
		// suspended inside Game.CallExternal the old whole-frame read counted that call's
		// own arguments as results, serialized them, and then popped them out from under
		// it — corrupting the frame it resumes into.
		int numResults = lua_gettop(L) - iStackBase;
		if (numResults < 0)
		{
			numResults = 0;
		}

		if (numResults > 0)
		{
			// Use the shared conversion function (starting just above the saved base)
			ConvertLuaValuesInDocument(L, iStackBase + 1, numResults, *m_pMainThreadWriteBuffer, "result");
		}

		// Restore the frame exactly as we found it, dropping only our own results
		lua_settop(L, iStackBase);

		std::stringstream logMsg;
		logMsg << "ProcessLuaResult - Sent success response for id: " << id << ", numResults: " << numResults;
		Log(LOG_DEBUG, logMsg.str().c_str());
	}
	else
	{
		// Script execution failed
		(*m_pMainThreadWriteBuffer)["success"] = false;

		const char* errorMsg = lua_tostring(L, -1);
		std::string cleanedError = CleanLuaErrorMessage(errorMsg);

		(*m_pMainThreadWriteBuffer)["error"]["code"] = "LUA_EXECUTION_ERROR";
		(*m_pMainThreadWriteBuffer)["error"]["message"] = cleanedError;

		std::stringstream logMsg;
		logMsg << "ProcessLuaResult - Sent error response for id: " << id << ", error: " << cleanedError;
		Log(LOG_DEBUG, logMsg.str().c_str());

		// Drop the error message, again leaving anything below the base untouched
		lua_settop(L, iStackBase);
	}

	// Send the response
	SendMessage(*m_pMainThreadWriteBuffer);

	// Garbage collect
	lua_gc(L, LUA_GCCOLLECT, 0);
}

// Shared function to convert Lua values to fill a key in a JsonDocument
void CvConnectionService::ConvertLuaValuesInDocument(lua_State* L, int firstIndex, int numValues, DynamicJsonDocument& parent, const char* key)
{
	if (numValues <= 0)
	{
		// No values - set to null
		parent[key] = (char*)0;
	}
	else if (numValues == 1)
	{
		// Single value - convert directly
		ConvertLuaToJsonValue(L, firstIndex, parent.as<JsonObject>(), key);
	}
	else
	{
		// Multiple values - create an array
		JsonArray resultArray;
		resultArray = parent.createNestedArray(key);
		
		for (int i = 0; i < numValues; i++)
		{
			ConvertLuaToJsonValue(L, firstIndex + i, resultArray, (char*)0);
		}
	}
}

// Vox Deorum: Restores a Lua stack top on every exit from an event conversion step.
class EventStack
{
	lua_State* m_pState;
	int m_iTop;

	EventStack(const EventStack&);
	EventStack& operator=(const EventStack&);
public:
	explicit EventStack(lua_State* L) : m_pState(L), m_iTop(lua_gettop(L)) {}
	~EventStack() { lua_settop(m_pState, m_iTop); }
};

// Vox Deorum: How event construction ended.
enum EventResult
{
	CAPTURE_OK,          // Conversion or encoding succeeded
	CAPTURE_SKIPPED,     // The function returned nil; send the event alone
	CAPTURE_MISSING,     // Registered, but the function is gone from gameplay Lua
	CAPTURE_LUA_ERROR,   // The function or its setup raised a Lua error
	CAPTURE_INVALID,     // The result is not plain data
	CAPTURE_ALLOCATION,  // Event memory could not be allocated
	CAPTURE_EXCEPTION,   // Encoding failed with a C++ exception
	CAPTURE_POOL_FULL,   // The conversion pool filled up
	CAPTURE_BYTES_FULL,  // The escaped JSON passed the byte limit
};

// Event conversion retries traversal. Cache candidate array lookups on tables
// with metatables, since lua_gettable on a hole may execute Lua code.
struct EventLuaConversion
{
	DynamicJsonDocument* pDoc;
	int iRoots, iLookupFunction;
	int iRead, iHeld, iTable;
	std::map<int, int> candidateSizes;

	EventLuaConversion() : pDoc(NULL), iRoots(0), iLookupFunction(0), iRead(0), iHeld(0), iTable(0) {}

	// Rewind the traversal, keeping the previous reads rooted.
	void Begin(DynamicJsonDocument& doc)
	{
		pDoc = &doc;
		iRead = iTable = 0;
	}

	// Stop on exhaustion instead of traversing more Lua data.
	void Check(lua_State* L)
	{
		if (pDoc->overflowed())
			throw CAPTURE_POOL_FULL;
		if (!lua_checkstack(L, 12))
			throw CAPTURE_ALLOCATION;
	}
};

// Read and root an array entry under protection, including metamethod results.
static int EventLookupThunk(lua_State* L)
{
	lua_pushvalue(L, 2);
	lua_gettable(L, 1);
	lua_pushvalue(L, -1);
	lua_rawseti(L, 3, (int)lua_tointeger(L, 4));
	return 1;
}

// Replay previously held lookup results, including nil. Plain tables need no cache.
static void ReadEventIndex(lua_State* L, int index, int key, EventLuaConversion* retry, bool replay)
{
	if (!replay)
	{
		lua_pushnumber(L, key);
		lua_gettable(L, index);
		return;
	}
	const int slot = ++retry->iRead;
	if (slot <= retry->iHeld)
	{
		lua_rawgeti(L, retry->iRoots, slot);
		return;
	}
	// Allocate roots only when this event actually needs metamethod replay.
	if (lua_isnil(L, retry->iRoots))
	{
		lua_newtable(L);
		lua_replace(L, retry->iRoots);
		lua_pushcfunction(L, EventLookupThunk);
		lua_replace(L, retry->iLookupFunction);
	}
	lua_pushvalue(L, retry->iLookupFunction);
	lua_pushvalue(L, index);
	lua_pushnumber(L, key);
	lua_pushvalue(L, retry->iRoots);
	lua_pushinteger(L, slot);
	const int status = lua_pcall(L, 4, 1, 0);
	if (status)
		throw status == LUA_ERRMEM ? CAPTURE_ALLOCATION : CAPTURE_LUA_ERROR;
	retry->iHeld = slot;
}

// Reserve stable stack indices for replay roots outside individual attempts.
static void PrepareEventReplay(lua_State* L, EventLuaConversion& retry)
{
	lua_pushnil(L);
	retry.iRoots = lua_gettop(L);
	lua_pushnil(L);
	retry.iLookupFunction = lua_gettop(L);
}

// Convert a Lua value at the given stack index to a JsonVariant
// parent: The parent JsonVariant (object or array) that will contain this value
// key: The key/index to use when adding to parent ((char*)0 for direct assignment)
static void ConvertLuaValue(CvConnectionService& service, lua_State* L, int index, JsonVariant parent, const char* key, EventLuaConversion* retry)
{
	if (retry)
		retry->Check(L);
	// Make the index absolute if it's relative
	if (index < 0 && index > LUA_REGISTRYINDEX)
	{
		index = lua_gettop(L) + index + 1;
	}
	
	int type = lua_type(L, index);
	
	switch (type)
	{
	case LUA_TNIL:
		if (key && parent.is<JsonObject>())
		{
			parent[key] = (char*)0;
		}
		else if (parent.is<JsonArray>())
		{
			parent.add((char*)0);
		}
		else
		{
			parent.set((char*)0);
		}
		break;
		
	case LUA_TBOOLEAN:
		{
			bool bValue = lua_toboolean(L, index) != 0;
			if (key && parent.is<JsonObject>())
			{
				parent[key] = bValue;
			}
			else if (parent.is<JsonArray>())
			{
				parent.add(bValue);
			}
			else
			{
				parent.set(bValue);
			}
		}
		break;
		
	case LUA_TNUMBER:
		{
			double num = lua_tonumber(L, index);
			// Check if it's an integer
			if (num == floor(num) && num >= INT_MIN && num <= INT_MAX)
			{
				int intNum = static_cast<int>(num);
				if (key && parent.is<JsonObject>())
				{
					parent[key] = intNum;
				}
				else if (parent.is<JsonArray>())
				{
					parent.add(intNum);
				}
				else
				{
					parent.set(intNum);
				}
			}
			else
			{
				if (key && parent.is<JsonObject>())
				{
					parent[key] = num;
				}
				else if (parent.is<JsonArray>())
				{
					parent.add(num);
				}
				else
				{
					parent.set(num);
				}
			}
		}
		break;
		
	case LUA_TSTRING:
		{
			const char* str = lua_tostring(L, index);
			if (key && parent.is<JsonObject>())
			{
				parent[key] = (str ? str : "");
			}
			else if (parent.is<JsonArray>())
			{
				parent.add(str ? str : "");
			}
			else
			{
				parent.set(str ? str : "");
			}
		}
		break;
		
	case LUA_TTABLE:
		{
			// Check if it's an array or object
			// A Lua table is considered a JSON array ONLY if:
			// 1. It has only numeric keys
			// 2. All keys are positive integers
			// 3. Keys are sequential from 1 to n with no gaps
			bool isArray = false;
			int maxIndex = 0;
			bool hasNonNumericKeys = false;
			int keyCount = 0;
			
			const int tableNumber = retry ? ++retry->iTable : 0;
			bool replay = false;
			// First pass: check key types and find max index
			lua_pushnil(L);
			while (lua_next(L, index) != 0)
			{
				keyCount++;
				// Check key type
				if (lua_type(L, -2) == LUA_TNUMBER)
				{
					double keyNum = lua_tonumber(L, -2);
					
					// Check if it's a positive integer
					if (keyNum == floor(keyNum) && keyNum >= 1 && keyNum <= INT_MAX)
					{
						int keyInt = static_cast<int>(keyNum);
						if (keyInt > maxIndex) maxIndex = keyInt;
					}
				}
				else
				{
					// Non-numeric key found
					hasNonNumericKeys = true;
				}
				lua_pop(L, 1); // Pop value, keep key for next iteration
			}
			
			// A metamethod may change the candidate during a lookup.
			// Preserve its original size rather than reclassifying it on retry.
			if (retry)
			{
				std::map<int, int>::const_iterator held = retry->candidateSizes.find(tableNumber);
				if (held != retry->candidateSizes.end())
				{
					replay = true;
					keyCount = maxIndex = held->second;
					hasNonNumericKeys = false;
				}
				else if (!hasNonNumericKeys && maxIndex > 0 && keyCount == maxIndex && lua_getmetatable(L, index))
				{
					lua_pop(L, 1);
					retry->candidateSizes[tableNumber] = maxIndex;
					replay = true;
				}
			}
			// Only consider it an array if:
			// - No non-numeric keys
			// - Key count matches max index (no gaps)
			// - Max index is positive
			if (!hasNonNumericKeys && maxIndex > 0 && keyCount == maxIndex)
			{
				// Final check: verify all indices from 1 to maxIndex exist
				isArray = true;
				for (int i = 1; i <= maxIndex; i++)
				{
					ReadEventIndex(L, index, i, retry, replay);
					if (lua_isnil(L, -1))
					{
						isArray = false;
						lua_pop(L, 1);  // Pop the nil value - key was consumed by lua_gettable
						break;
					}
					lua_pop(L, 1);  // Pop the value - key was consumed by lua_gettable
				}
			}
			
			if (isArray && maxIndex > 0)
			{
				// Create JSON array
				JsonArray arr;
				if (key && parent.is<JsonObject>())
				{
					arr = parent.as<JsonObject>().createNestedArray(key);
				}
				else if (parent.is<JsonArray>())
				{
					arr = parent.as<JsonArray>().createNestedArray();
				}
				else
				{
					arr = parent.to<JsonArray>();
				}
				
				if (!arr)
				{
					if (retry)
						throw CAPTURE_POOL_FULL;
					service.Log(CvConnectionService::LOG_ERROR, "ConvertLuaToJsonValue - Failed to create JSON array!");
					if (key && parent.is<JsonObject>())
					{
						parent[key] = (char*)0;
					}
					else if (parent.is<JsonArray>())
					{
						parent.add((char*)0);
					}
					else
					{
						parent.set((char*)0);
					}
					break;
				}
				
				// Add elements in order (1 to maxIndex)
				for (int i = 1; i <= maxIndex; i++)
				{
					ReadEventIndex(L, index, i, retry, replay);
					
					// Convert directly into the array ((char*)0 key means add to array)
					ConvertLuaValue(service, L, -1, arr, (char*)0, retry);
					
					lua_pop(L, 1);
				}
			}
			else
			{
				// Create JSON object
				JsonObject obj;
				if (key && parent.is<JsonObject>())
				{
					obj = parent.as<JsonObject>().createNestedObject(key);
				}
				else if (parent.is<JsonArray>())
				{
					obj = parent.as<JsonArray>().createNestedObject();
				}
				else
				{
					obj = parent.to<JsonObject>();
				}
				
				if (!obj)
				{
					if (retry)
						throw CAPTURE_POOL_FULL;
					service.Log(CvConnectionService::LOG_ERROR, "ConvertLuaToJsonValue - Failed to create JSON object!");
					if (key && parent.is<JsonObject>())
					{
						parent[key] = (char*)0;
					}
					else if (parent.is<JsonArray>())
					{
						parent.add((char*)0);
					}
					else
					{
						parent.set((char*)0);
					}
					break;
				}
				
				int objectKeyCount = 0;

				lua_pushnil(L);
				while (lua_next(L, index) != 0)
				{
					// Save the value index
					int valueIndex = lua_gettop(L);
					int keyIndex = valueIndex - 1;
					
					// Get key as string
					const char* key = (char*)0;
					std::string keyStorage; // Storage for dynamically created keys (per iteration)
					
					if (lua_type(L, keyIndex) == LUA_TSTRING)
					{
						key = lua_tostring(L, keyIndex);
					}
					else if (lua_type(L, keyIndex) == LUA_TNUMBER)
					{
						// Convert number to string without modifying the stack
						double numKey = lua_tonumber(L, keyIndex);
						std::stringstream ss;
						if (numKey == floor(numKey))
						{
							ss << static_cast<int>(numKey);
						}
						else
						{
							ss << numKey;
						}
						keyStorage = ss.str();
						key = keyStorage.c_str();
					}
					else if (lua_type(L, keyIndex) == LUA_TBOOLEAN)
					{
						// Convert boolean to string
						key = lua_toboolean(L, keyIndex) ? "true" : "false";
					}
					else
					{
						// For other types, use type name as key
						std::stringstream ss;
						ss << "<" << lua_typename(L, lua_type(L, keyIndex)) << ">";
						keyStorage = ss.str();
						key = keyStorage.c_str();
					}
					
					if (key)
					{
						objectKeyCount++;
						// Add key-value pair to object
						// For dynamic keys, we need to store them in the JSON object first
						// to ensure the string remains valid during recursive calls
						if (!keyStorage.empty())
						{
							// Use the string directly with ArduinoJson to ensure it makes a copy
							obj[keyStorage] = JsonVariant();
							ConvertLuaValue(service, L, valueIndex, obj[keyStorage], (char*)0, retry);
						}
						else
						{
							// For string literals and lua strings, use the key directly
							ConvertLuaValue(service, L, valueIndex, obj, key, retry);
						}
					}
					else
					{
						// Log warning about skipped key
						service.Log(CvConnectionService::LOG_WARNING, "ConvertLuaToJsonValue - Skipped table entry with null key");
					}
					
					lua_pop(L, 1); // Pop value, keep key for next iteration
				}
			}
		}
		break;
		
	case LUA_TFUNCTION:
	case LUA_TUSERDATA:
	case LUA_TTHREAD:
	case LUA_TLIGHTUSERDATA:
		{
			// These types cannot be serialized to JSON - store as string description
			std::stringstream ss;
			ss << "<" << lua_typename(L, type) << ">";
			if (key && parent.is<JsonObject>())
			{
				parent[key] = ss.str();
			}
			else if (parent.is<JsonArray>())
			{
				parent.add(ss.str());
			}
			else
			{
				parent.set(ss.str());
			}
		}
		break;
		
	default:
		if (key && parent.is<JsonObject>())
		{
			parent[key] = (char*)0;
		}
		else if (parent.is<JsonArray>())
		{
			parent.add((char*)0);
		}
		else
		{
			parent.set((char*)0);
		}
		break;
	}
	if (retry)
		retry->Check(L);
}

// Non-event messages retain the existing general conversion behavior.
void CvConnectionService::ConvertLuaToJsonValue(lua_State* L, int index, JsonVariant parent, const char* key)
{
	ConvertLuaValue(*this, L, index, parent, key, NULL);
}


// Convert a JSON value to Lua and push it onto the stack
void CvConnectionService::ConvertJsonToLuaValue(lua_State* L, const JsonVariant& value)
{
	if (value.isNull())
	{
		lua_pushnil(L);
	}
	else if (value.is<bool>())
	{
		lua_pushboolean(L, value.as<bool>() ? 1 : 0);
	}
	else if (value.is<int>())
	{
		lua_pushnumber(L, value.as<int>());
	}
	else if (value.is<double>())
	{
		lua_pushnumber(L, value.as<double>());
	}
	else if (value.is<const char*>())
	{
		lua_pushstring(L, value.as<const char*>());
	}
	else if (value.is<JsonArray>())
	{
		JsonArray arr = value.as<JsonArray>();
		
		// Create a new table
		lua_newtable(L);
		
		// Add array elements
		int index = 1;
		for (JsonArray::iterator it = arr.begin(); it != arr.end(); ++it)
		{
			lua_pushnumber(L, index);
			ConvertJsonToLuaValue(L, *it);
			lua_settable(L, -3);
			index++;
		}
	}
	else if (value.is<JsonObject>())
	{
		JsonObject obj = value.as<JsonObject>();
		
		// Create a new table
		lua_newtable(L);
		
		// Add object properties
		for (JsonObject::iterator it = obj.begin(); it != obj.end(); ++it)
		{
			lua_pushstring(L, it->key().c_str());
			ConvertJsonToLuaValue(L, it->value());
			lua_settable(L, -3);
		}
	}
	else
	{
		// Unknown type, push nil
		lua_pushnil(L);
	}
}

//------------------------------------------------------------------------------
// Vox Deorum: Synchronous event capture. MCP registers "!CaptureGameEvent.<hook>" in
// gameplay Lua, and ForwardGameEvent runs it at the hook and sends its result with the
// event. See docs/developers/mcp-server/knowledge/events.md.
static const char s_szCapturePrefix[] = "!CaptureGameEvent.";
static const size_t s_uiCapturePrefixLength = sizeof(s_szCapturePrefix) - 1;
static const size_t s_uiEventBytes = 16 * 1024 * 1024;  // Escaped JSON bytes per event part
static const size_t s_uiEventPool = 32 * 1024 * 1024;   // Largest ArduinoJson pool per event part
static const size_t s_uiFirstEventPool = 128 * 1024;      // Initial pool for every event part
// The offset is signed and measured in slots, not bytes.
typedef char EventSlotOffsetWidth[(sizeof(ARDUINOJSON_NAMESPACE::VariantSlotDiff) == 4) ? 1 : -1];
typedef char EventSlotDistance[(s_uiEventPool / JSON_ARRAY_SIZE(1) <= INT_MAX) ? 1 : -1];

// Convert held inputs, retaining a successful document for serialization. Release
// failed pools before growing. A supplied document allows adding postprocessor
// results to the already converted schema payload on the first attempt.
template<class Conversion>
static EventResult GrowEventDocument(std::auto_ptr<DynamicJsonDocument>& doc, size_t& capacity,
	Conversion& conversion, bool failAllocation = false)
{
	try
	{
		for (;;)
		{
			if (!doc.get())
				doc.reset(new DynamicJsonDocument(capacity));
			if (doc->capacity() < capacity || failAllocation)
				return CAPTURE_ALLOCATION;
			EventResult result = conversion(*doc);
			if (result == CAPTURE_OK && doc->overflowed())
				result = CAPTURE_POOL_FULL;
			if (result != CAPTURE_POOL_FULL || capacity >= s_uiEventPool)
				return result;
			doc.reset();
			capacity = std::min(capacity * 2, s_uiEventPool);
		}
	}
	catch (const std::bad_alloc&)
	{
		return CAPTURE_ALLOCATION;
	}
	catch (...)
	{
		return CAPTURE_EXCEPTION;
	}
}

static const unsigned s_uiCaptureDepth = 32;               // Table levels allowed in a snapshot
static const size_t s_uiCaptureErrorBytes = 256;           // UTF-8 bytes kept from an error message

// Whether a registered function name is an event capture.
static bool IsCaptureName(const char* name)
{
	return strncmp(name, s_szCapturePrefix, s_uiCapturePrefixLength) == 0;
}

// High-resolution clock reading for capture timing.
static LONGLONG CaptureClock()
{
	LARGE_INTEGER kNow;
	QueryPerformanceCounter(&kNow);
	return kNow.QuadPart;
}

// Milliseconds between two capture clock readings, or 0 when either is missing.
static double CaptureMs(LONGLONG llFrom, LONGLONG llTo)
{
	LARGE_INTEGER kFrequency;
	if (!llFrom || llTo < llFrom || !QueryPerformanceFrequency(&kFrequency) || !kFrequency.QuadPart)
		return 0;
	return (double)(llTo - llFrom) * 1000.0 / (double)kFrequency.QuadPart;
}

CvConnectionService::CaptureStats::CaptureStats()
	: szOutcome("CAPTURE_FAILED")
	, szFault("")
	, uiPoolUsed(0)
	, uiPoolCapacity(0)
	, uiEncodedBytes(0)
	, llLookup(0), llLua(0), llConvert(0), llSerialize(0), llEnqueue(0), llThrottle(0), llEnd(0)
{
}

// Add a capture selection or reset it to the first pool size, or remove it.
void CvConnectionService::SelectEventCapture(const char* eventName, bool bSelected)
{
	for (size_t i = 0; i < m_eventCaptures.size(); ++i)
	{
		if (m_eventCaptures[i].strEvent == eventName)
		{
			if (bSelected)
				m_eventCaptures[i].uiCapacity = s_uiFirstEventPool;
			else
				m_eventCaptures.erase(m_eventCaptures.begin() + i);
			return;
		}
	}
	if (bSelected)
	{
		EventCapture kCapture;
		kCapture.strEvent = eventName;
		kCapture.uiCapacity = s_uiFirstEventPool;
		m_eventCaptures.push_back(kCapture);
	}
}

// Register a Lua function for external calling. Vox Deorum: An event capture belongs to
// gameplay Lua, where ForwardGameEvent runs it. On split VP64 a client state's attempt
// returns false before it can replace or announce anything.
bool CvConnectionService::RegisterLuaFunction(const char* name, lua_State* L, int stackIndex)
{
	const bool bCapture = IsCaptureName(name);
	lua_State* pOwner = RegistrationOwner(L);
	if (bCapture)
	{
		if (!m_pGameplayState || (m_pGameplayState != m_pLuaState && pOwner != m_pGameplayState))
			return false;
		// Single-state builds share one registry, so the gameplay state reaches the entry.
		pOwner = m_pGameplayState;
	}
	EnterCriticalSection(&m_csFunctions);

	// Check for existing registration and clear it from the old state's table, in case it
	// was registered from a state with a different registry
	std::map<std::string, LuaFunctionInfo>::iterator it = m_registeredFunctions.find(name);
	if (it != m_registeredFunctions.end())
	{
		ClearPrivateEntry(it->second.pLuaState, s_szFunctionsKey, name);

		char buffer[512];
		sprintf_s(buffer, sizeof(buffer), "Overwriting existing registration for function: %s", name);
		Log(LOG_INFO, buffer);
	}

	// Store the function in our private registry table under its name
	lua_pushvalue(L, stackIndex);
	SetPrivateEntry(L, s_szFunctionsKey, name);

	// A gameplay coroutine shares the registry but can disappear after registration.
	LuaFunctionInfo info;
	info.pLuaState = pOwner;
	info.strDescription = "Registered from Lua";  // Could be enhanced with optional description parameter

	m_registeredFunctions[name] = info;
	if (bCapture)
		SelectEventCapture(name + s_uiCapturePrefixLength, true);
	LeaveCriticalSection(&m_csFunctions);

	// Send registration notification to Bridge
	DynamicJsonDocument message(512);
	message["type"] = "lua_register";
	message["function"] = name;
	message["description"] = info.strDescription.c_str();
	SendMessage(message);

	char buffer[512];
	sprintf_s(buffer, sizeof(buffer), "Registered Lua function: %s (owner=%p)", name, info.pLuaState);
	Log(LOG_INFO, buffer);
	return true;
}

//------------------------------------------------------------------------------
// Unregister a specific function
void CvConnectionService::UnregisterLuaFunction(const char* name)
{
	EnterCriticalSection(&m_csFunctions);

	std::map<std::string, LuaFunctionInfo>::iterator it = m_registeredFunctions.find(name);
	if (it != m_registeredFunctions.end())
	{
		// Clear the function from our private registry table
		ClearPrivateEntry(it->second.pLuaState, s_szFunctionsKey, name);

		// Remove from map
		m_registeredFunctions.erase(it);
		if (IsCaptureName(name))
			SelectEventCapture(name + s_uiCapturePrefixLength, false);

		char buffer[512];
		sprintf_s(buffer, sizeof(buffer), "Unregistered Lua function: %s", name);
		Log(LOG_INFO, buffer);
	}

	LeaveCriticalSection(&m_csFunctions);

	// Send unregistration notification to Bridge
	DynamicJsonDocument message(512);
	message["type"] = "lua_unregister";
	message["function"] = name;
	SendMessage(message);
}\

// Vox Deorum: Inputs and results of one protected capture call.
struct CaptureCall
{
	CvConnectionService* pService;
	const char* szFunction;        // Registered name, "!CaptureGameEvent.<hook>"
	const char* szEvent;           // Hook name, the function's first argument
	const JsonVariant* pPayload;   // Event payload, the function's second argument
	const std::string* pBase;      // Complete base fallback frame
	size_t uiBasePrefix;           // Length before closing brace or added field
	std::auto_ptr<DynamicJsonDocument> doc;
	size_t uiCapacity;             // Pool to try first; the last pool tried on return
	EventResult eResult;
	const char* szReason;          // Fixed explanation of an unusable result
	std::string strFrame;          // Complete frame on success
	size_t uiPoolUsed;
	size_t uiEncodedBytes;
	LONGLONG llLua, llConvert, llSerialize;
	bool bFailAllocation;          // Test fault: report the first pool allocation as failed
	bool bFailSerialization;       // Test fault: throw once the snapshot is serialized
	bool bFaultFired;              // Set when a test fault took effect

	CaptureCall()
		: pService(NULL), szFunction(NULL), szEvent(NULL), pPayload(NULL), pBase(NULL), uiBasePrefix(0), uiCapacity(0)
		, eResult(CAPTURE_EXCEPTION), szReason(NULL), uiPoolUsed(0), uiEncodedBytes(0)
		, llLua(0), llConvert(0), llSerialize(0), bFailAllocation(false), bFailSerialization(false)
		, bFaultFired(false)
	{
	}
};

// Check a string for the snapshot and count it toward the byte limit. Its raw length is a
// lower bound on its escaped size, and every reference to it counts.
static EventResult CheckCaptureString(const char* text, size_t length, size_t& bytes, const char*& reason)
{
	if (length > s_uiEventBytes - bytes)
		return CAPTURE_BYTES_FULL;
	if (memchr(text, 0, length) != NULL
		|| (length > 0 && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, (int)length, NULL, 0) == 0))
	{
		reason = "Snapshot contains a string that is not valid UTF-8 or holds a NUL byte";
		return CAPTURE_INVALID;
	}
	bytes += length;
	return CAPTURE_OK;
}

// Store a finite number so that a JSON reader gets the same double back. Whole numbers up
// to 2^53 stay integers. Any other number is copied into the pool as raw JSON text with the
// fewest of 15, 16 or 17 significant digits that reads back exactly. ArduinoJson's own
// float output keeps nine decimals, which changes fractions and can round the largest
// finite values up to infinity.
static EventResult SetCaptureNumber(JsonVariant value, double number, const char*& reason)
{
	if (number == floor(number) && number >= -9007199254740992.0 && number <= 9007199254740992.0)
		return value.set((long long)number) ? CAPTURE_OK : CAPTURE_POOL_FULL;
	char text[40];
	for (int digits = 15; digits <= 17; ++digits)
	{
		const int length = sprintf_s(text, sizeof(text), "%.*g", digits, number);
		if (length > 0 && strtod(text, NULL) == number)
			return value.set(serialized((char*)text, (size_t)length)) ? CAPTURE_OK : CAPTURE_POOL_FULL;
	}
	reason = "Snapshot contains a number that cannot be written exactly";
	return CAPTURE_INVALID;
}

// Convert a capture result to JSON without coercion, metamethods or unbounded traversal.
// Dense keys 1..N make an array and any other table, including an empty one, an object.
// Each table's entries are allocated before any of their contents, so siblings stay in
// adjacent slots. Uses no
// Lua call that can raise an error. Strings are linked, not copied: the caller keeps the
// result rooted and the Lua lock held until the document is serialized.
static EventResult ConvertCapture(lua_State* L, int index, JsonVariant value, const void** ancestors,
	unsigned depth, size_t& bytes, size_t maxEntries, const char*& reason)
{
	if (value.isUnbound())
		return CAPTURE_POOL_FULL;
	switch (lua_type(L, index))
	{
	case LUA_TBOOLEAN:
		return value.set(lua_toboolean(L, index) != 0) ? CAPTURE_OK : CAPTURE_POOL_FULL;
	case LUA_TNUMBER:
	{
		const double number = (double)lua_tonumber(L, index);
		if (!_finite(number))
		{
			reason = "Snapshot contains a number that is not finite";
			return CAPTURE_INVALID;
		}
		return SetCaptureNumber(value, number, reason);
	}
	case LUA_TSTRING:
	{
		size_t length = 0;
		const char* text = lua_tolstring(L, index, &length);
		const EventResult result = CheckCaptureString(text, length, bytes, reason);
		if (result != CAPTURE_OK)
			return result;
		return value.set(text) ? CAPTURE_OK : CAPTURE_POOL_FULL;
	}
	case LUA_TTABLE:
		break;
	default:
		reason = "Snapshot contains a value that is not a boolean, number, string or table";
		return CAPTURE_INVALID;
	}

	if (depth >= s_uiCaptureDepth)
	{
		reason = "Snapshot nests more than 32 tables";
		return CAPTURE_INVALID;
	}
	if (lua_getmetatable(L, index))
	{
		lua_pop(L, 1);
		reason = "Snapshot contains a table with a metatable";
		return CAPTURE_INVALID;
	}
	// Only the tables on the current path count, so a repeated subtree is allowed.
	const void* identity = lua_topointer(L, index);
	for (unsigned i = 0; i < depth; ++i)
	{
		if (ancestors[i] == identity)
		{
			reason = "Snapshot contains a table that contains itself";
			return CAPTURE_INVALID;
		}
	}
	ancestors[depth] = identity;
	if (index < 0)
		index = lua_gettop(L) + index + 1;
	EventStack kStack(L);

	// First pass: count the entries and check the keys. Never convert a key in place,
	// which would break lua_next.
	size_t count = 0;
	bool dense = true;
	lua_Number largest = 0;
	lua_pushnil(L);
	while (lua_next(L, index))
	{
		if (++count > maxEntries)
			return CAPTURE_POOL_FULL;
		const int keyType = lua_type(L, -2);
		if (keyType == LUA_TNUMBER)
		{
			const lua_Number key = lua_tonumber(L, -2);
			if (!_finite((double)key) || floor((double)key) != (double)key)
			{
				reason = "Snapshot contains a table key that is not a string or whole number";
				return CAPTURE_INVALID;
			}
			if (key < 1)
				dense = false;
			else if (key > largest)
				largest = key;
		}
		else if (keyType == LUA_TSTRING)
			dense = false;
		else
		{
			reason = "Snapshot contains a table key that is not a string or whole number";
			return CAPTURE_INVALID;
		}
		lua_pop(L, 1);
	}

	// Distinct whole keys from 1 whose largest equals the count are exactly 1..N.
	if (dense && count > 0 && largest == (lua_Number)count)
	{
		JsonArray array = value.to<JsonArray>();
		if (array.isNull())
			return CAPTURE_POOL_FULL;
		for (size_t i = 0; i < count; ++i)
		{
			if (array.add().isUnbound())
				return CAPTURE_POOL_FULL;
		}
		JsonArray::iterator it = array.begin();
		for (size_t i = 1; i <= count; ++i, ++it)
		{
			lua_rawgeti(L, index, (int)i);
			const EventResult result = ConvertCapture(L, -1, *it, ancestors, depth + 1, bytes, maxEntries, reason);
			if (result != CAPTURE_OK)
				return result;
			lua_pop(L, 1);
		}
		return CAPTURE_OK;
	}

	JsonObject object = value.to<JsonObject>();
	if (object.isNull())
		return CAPTURE_POOL_FULL;
	lua_pushnil(L);
	while (lua_next(L, index))
	{
		if (lua_type(L, -2) == LUA_TSTRING)
		{
			size_t length = 0;
			const char* key = lua_tolstring(L, -2, &length);
			const EventResult result = CheckCaptureString(key, length, bytes, reason);
			if (result != CAPTURE_OK)
				return result;
			if (!object[key].set(false))
				return CAPTURE_POOL_FULL;
		}
		else
		{
			// A char array is copied into the pool. Enough for any whole finite double.
			char key[320];
			const double number = (double)lua_tonumber(L, -2);
			sprintf_s(key, sizeof(key), "%.0f", number == 0 ? 0.0 : number);
			const EventResult result = CheckCaptureString(key, strlen(key), bytes, reason);
			if (result != CAPTURE_OK)
				return result;
			if (!object[key].set(false))
				return CAPTURE_POOL_FULL;
		}
		lua_pop(L, 1);
	}
	// Lua keys are unique, but a number and a string can name the same JSON key.
	if (object.size() != count)
	{
		reason = "Snapshot contains table keys that are the same in JSON, such as 1 and \"1\"";
		return CAPTURE_INVALID;
	}
	// The table is unchanged, so lua_next visits the keys in the order they were added.
	JsonObject::iterator it = object.begin();
	lua_pushnil(L);
	while (lua_next(L, index))
	{
		const EventResult result = ConvertCapture(L, -1, it->value(), ancestors, depth + 1, bytes, maxEntries, reason);
		if (result != CAPTURE_OK)
			return result;
		lua_pop(L, 1);
		++it;
	}
	return CAPTURE_OK;
}

// Vox Deorum: Writes ArduinoJson output into a frame. It escapes the leading bang of every
// literal frame delimiter as \u0021, which is safe because the delimiter can only occur
// inside a JSON string, and any raw control byte. Output stops at the byte limit.
class EventWriter
{
	std::string& m_strFrame;
	size_t m_uiStart;
	size_t m_uiLimit;
	size_t m_uiMatch;  // Delimiter bytes seen and held back
	bool m_bFull;

	EventWriter(const EventWriter&);
	EventWriter& operator=(const EventWriter&);

	// Append only when the bytes fit within the limit.
	bool Append(const char* data, size_t count)
	{
		if (m_bFull || count > m_uiLimit - (m_strFrame.size() - m_uiStart))
		{
			m_bFull = true;
			return false;
		}
		m_strFrame.append(data, count);
		return true;
	}

public:
	EventWriter(std::string& frame, size_t limit)
		: m_strFrame(frame), m_uiStart(frame.size()), m_uiLimit(limit), m_uiMatch(0), m_bFull(false)
	{
	}

	// Called by ArduinoJson for each output byte.
	size_t write(uint8_t byte)
	{
		const char c = (char)byte;
		if (c == s_szFrameDelimiter[m_uiMatch])
		{
			if (++m_uiMatch < s_uiFrameDelimiterLength)
				return 1;
			// The final bang can begin an overlapping delimiter, so hold it back.
			m_uiMatch = 1;
			return Append("\\u0021@#$%^", 11) ? 1 : 0;
		}
		if (m_uiMatch > 0)
		{
			if (!Append(s_szFrameDelimiter, m_uiMatch))
				return 0;
			m_uiMatch = 0;
			if (c == s_szFrameDelimiter[0])
			{
				m_uiMatch = 1;
				return 1;
			}
		}
		if (byte < 0x20)
		{
			char escaped[8];
			sprintf_s(escaped, sizeof(escaped), "\\u%04x", (unsigned int)byte);
			return Append(escaped, 6) ? 1 : 0;
		}
		if (m_bFull || m_strFrame.size() - m_uiStart >= m_uiLimit)
		{
			m_bFull = true;
			return 0;
		}
		m_strFrame.push_back(c);
		return 1;
	}

	// Called by ArduinoJson for literal runs.
	size_t write(const uint8_t* data, size_t length)
	{
		size_t i = 0;
		while (i < length && write(data[i]))
			++i;
		return i;
	}

	// Write any held delimiter bytes. False when the output passed the limit.
	bool Finish()
	{
		if (m_uiMatch > 0 && !Append(s_szFrameDelimiter, m_uiMatch))
			return false;
		m_uiMatch = 0;
		return !m_bFull;
	}

	// Bytes written so far.
	size_t Written() const
	{
		return m_strFrame.size() - m_uiStart;
	}
};

// Append escaped JSON to an owned frame, enforcing the independent part limit.
static EventResult WriteEventJson(const DynamicJsonDocument& doc, std::string& frame, size_t& bytes)
{
	const size_t plain = measureJson(doc);
	if (plain > s_uiEventBytes)
		return CAPTURE_BYTES_FULL;
	frame.reserve(frame.size() + plain + plain / 64 + 32 + s_uiFrameDelimiterLength);
	EventWriter writer(frame, s_uiEventBytes);
	const size_t written = serializeJson(doc, writer);
	if (!writer.Finish())
		return CAPTURE_BYTES_FULL;
	if (written != plain)
		return CAPTURE_EXCEPTION;
	bytes = writer.Written();
	return CAPTURE_OK;
}

// Serialize a complete base, reserving the bounded snapshot error suffix if selected.
static EventResult SerializeBase(const DynamicJsonDocument& doc, bool selected, std::string& frame)
{
	try
	{
		size_t bytes = 0;
		EventResult result = WriteEventJson(doc, frame, bytes);
		if (result != CAPTURE_OK)
			return result;
		frame.reserve(frame.size() + s_uiFrameDelimiterLength + (selected ? 4096 : 0));
		frame.append(s_szFrameDelimiter, s_uiFrameDelimiterLength);
		return CAPTURE_OK;
	}
	catch (const std::bad_alloc&)
	{
		return CAPTURE_ALLOCATION;
	}
	catch (...)
	{
		return CAPTURE_EXCEPTION;
	}
}

// Serialize the snapshot separately, leaving the base fallback frame intact.
static EventResult SerializeCapture(const DynamicJsonDocument& doc, CaptureCall& call)
{
	if (measureJson(doc) > s_uiEventBytes)
		return CAPTURE_BYTES_FULL;
	call.strFrame.assign(call.pBase->data(), call.uiBasePrefix);
	call.strFrame.append(",\"snapshot\":");
	EventResult result = WriteEventJson(doc, call.strFrame, call.uiEncodedBytes);
	// The frame still lacks its closing brace, so the fault leaves partial output.
	if (call.bFailSerialization)
	{
		call.bFaultFired = true;
		throw std::exception();
	}
	if (result != CAPTURE_OK)
		return result;
	call.strFrame.push_back('}');
	call.strFrame.append(s_szFrameDelimiter, s_uiFrameDelimiterLength);
	call.llSerialize = CaptureClock();
	return CAPTURE_OK;
}

// Convert the snapshot held at one stable stack index.
struct CaptureConversion
{
	lua_State* L;
	int index;
	CaptureCall& call;

	CaptureConversion(lua_State* state, CaptureCall& capture)
		: L(state), index(lua_gettop(state)), call(capture) {}

	EventResult operator()(DynamicJsonDocument& doc)
	{
		const void* ancestors[s_uiCaptureDepth];
		size_t bytes = 0;
		EventResult result = ConvertCapture(L, index, doc.to<JsonVariant>(), ancestors, 0, bytes,
			call.uiCapacity / JSON_ARRAY_SIZE(1), call.szReason);
		call.uiPoolUsed = doc.memoryUsage();
		call.llConvert = CaptureClock();
		return result;
	}
};

// Convert the result of the one Lua call, then serialize the successful attempt.
static void EncodeCapture(lua_State* L, CaptureCall& call)
{
	try
	{
		CaptureConversion conversion(L, call);
		call.eResult = GrowEventDocument(call.doc, call.uiCapacity, conversion, call.bFailAllocation);
		if (call.bFailAllocation && call.eResult == CAPTURE_ALLOCATION)
			call.bFaultFired = true;
		if (call.eResult == CAPTURE_OK)
			call.eResult = SerializeCapture(*call.doc, call);
	}
	catch (const std::bad_alloc&)
	{
		call.eResult = CAPTURE_ALLOCATION;
	}
	catch (...)
	{
		call.eResult = CAPTURE_EXCEPTION;
	}
}

// Protected body of a capture, run by lua_cpcall on the gameplay state. A Lua error,
// including one raised while pushing the arguments, ends it with the error on the stack.
static int CaptureThunk(lua_State* L)
{
	CaptureCall& kCall = *static_cast<CaptureCall*>(lua_touserdata(L, 1));
	lua_settop(L, 0);
	// Two slots per table level for traversal, plus the call and its arguments.
	luaL_checkstack(L, (int)(s_uiCaptureDepth * 3 + 16), "event capture");
	if (!PushPrivateFunction(L, s_szFunctionsKey, kCall.szFunction))
	{
		kCall.eResult = CAPTURE_MISSING;
		return 0;
	}
	lua_pushstring(L, kCall.szEvent);
	kCall.pService->ConvertJsonToLuaValue(L, *kCall.pPayload);
	lua_call(L, 2, 1);
	kCall.llLua = CaptureClock();
	if (lua_isnil(L, -1))
	{
		kCall.eResult = CAPTURE_SKIPPED;
		return 0;
	}
	EncodeCapture(L, kCall);
	return 0;
}

// Keep at most 256 bytes of an error message, cut at a character boundary. Text that is
// empty, not valid UTF-8 or holds a NUL byte becomes the fixed reason.
static std::string SanitizeCaptureError(const std::string& message, const char* fallback)
{
	size_t cut = std::min(message.size(), s_uiCaptureErrorBytes);
	while (cut > 0 && cut < message.size() && ((unsigned char)message[cut] & 0xC0) == 0x80)
		--cut;
	if (cut == 0 || memchr(message.data(), 0, cut) != NULL
		|| MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, message.data(), (int)cut, NULL, 0) == 0)
		return fallback;
	return message.substr(0, cut);
}

// Replace only the reserved suffix of a complete fallback frame. No large
// allocation is needed on the error path, even if snapshot encoding ran out of memory.
static void SetCaptureSuffix(std::string& frame, size_t prefix, const char* suffix)
{
	frame.resize(prefix);
	frame.append(suffix);
	frame.append(s_szFrameDelimiter, s_uiFrameDelimiterLength);
}

// Build a bounded error suffix separately before replacing the fixed fallback.
static void SetCaptureError(size_t prefix, const char* code, const std::string& message,
	const char* fallback, std::string& frame)
{
	const std::string strMessage = SanitizeCaptureError(message, fallback);
	DynamicJsonDocument kError(256);
	kError["code"] = code;
	kError["message"] = strMessage.c_str();
	if (kError.capacity() < 256 || kError.overflowed())
		return;
	std::string suffix(",\"snapshotError\":");
	EventWriter writer(suffix, 4096);
	serializeJson(kError, writer);
	if (!writer.Finish())
		return;
	suffix.push_back('}');
	if (prefix + suffix.size() + s_uiFrameDelimiterLength <= frame.capacity())
		SetCaptureSuffix(frame, prefix, suffix.c_str());
}

// Run a selected capture. The caller already encoded the base and reserved its
// error suffix. Keep a complete fallback frame until snapshot encoding succeeds.
void CvConnectionService::CaptureEvent(const char* eventName, const JsonVariant& payload,
	size_t capacity, std::string& frame, CaptureStats& stats)
{
	static const char* const s_szFailed = "Capture failed";
	static const char* const s_szTooLarge = "Snapshot exceeds the supported size";
	const size_t prefix = frame.size() - s_uiFrameDelimiterLength - 1;
	SetCaptureSuffix(frame, prefix, ",\"snapshotError\":{\"code\":\"CAPTURE_FAILED\",\"message\":\"Capture failed\"}}");

	try
	{
		const std::string strFunction = std::string(s_szCapturePrefix) + eventName;
		lua_State* L = m_pGameplayState;
		EnterCriticalSection(&m_csFunctions);
		std::map<std::string, LuaFunctionInfo>::const_iterator it = m_registeredFunctions.find(strFunction);
		const bool bRegistered = it != m_registeredFunctions.end();
		const bool bGameplay = bRegistered && L != NULL && it->second.pLuaState == L;
		LeaveCriticalSection(&m_csFunctions);

		// Unregistered since the hook looked it up: send the event as if never selected.
		if (!bRegistered)
		{
			SetCaptureSuffix(frame, prefix, "}");
			stats.szOutcome = "unregistered";
			return;
		}
		if (!bGameplay)
		{
			SetCaptureError(prefix, "CAPTURE_FAILED", "Capture is not registered in gameplay Lua", s_szFailed, frame);
			return;
		}

		CaptureCall kCall;
		kCall.pService = this;
		kCall.szFunction = strFunction.c_str();
		kCall.szEvent = eventName;
		kCall.pPayload = &payload;
		kCall.pBase = &frame;
		kCall.uiBasePrefix = prefix;
		kCall.uiCapacity = capacity;
		// A test fault stays armed until a capture reaches the step it breaks.
		kCall.bFailAllocation = m_eCaptureFault == CAPTURE_FAULT_ALLOCATION;
		kCall.bFailSerialization = m_eCaptureFault == CAPTURE_FAULT_SERIALIZATION;
		std::string strLuaError;
		{
			BridgeLuaLock kLock(IsLocalGameplay(L));
			EventStack kStack(L);
			if (lua_cpcall(L, CaptureThunk, &kCall) != 0)
			{
				kCall.eResult = CAPTURE_LUA_ERROR;
				kCall.llLua = CaptureClock();
				// Copy the message before the stack is restored.
				if (lua_type(L, -1) == LUA_TSTRING)
					strLuaError = CleanLuaErrorMessage(lua_tostring(L, -1));
			}
		}
		if (kCall.bFaultFired)
		{
			m_eCaptureFault = CAPTURE_FAULT_NONE;
			stats.szFault = kCall.bFailAllocation ? "allocation" : "serialization";
		}
		stats.llLua = kCall.llLua;
		stats.llConvert = kCall.llConvert;
		stats.llSerialize = kCall.llSerialize;
		stats.uiPoolUsed = kCall.uiPoolUsed;
		stats.uiPoolCapacity = kCall.uiCapacity;
		stats.uiEncodedBytes = kCall.uiEncodedBytes;

		switch (kCall.eResult)
		{
		case CAPTURE_OK:
			frame.swap(kCall.strFrame);
			stats.szOutcome = "snapshot";
			// Start the next capture of this hook from the pool that worked.
			EnterCriticalSection(&m_csFunctions);
			for (size_t i = 0; i < m_eventCaptures.size(); ++i)
			{
				if (m_eventCaptures[i].strEvent == eventName)
					m_eventCaptures[i].uiCapacity = kCall.uiCapacity;
			}
			LeaveCriticalSection(&m_csFunctions);
			break;
		case CAPTURE_SKIPPED:
			SetCaptureSuffix(frame, prefix, "}");
			stats.szOutcome = "skip";
			break;
		case CAPTURE_POOL_FULL:
			SetCaptureSuffix(frame, prefix, ",\"snapshotError\":{\"code\":\"SNAPSHOT_TOO_LARGE\",\"message\":\"Snapshot exceeds the supported size\"}}");
			stats.szOutcome = "SNAPSHOT_TOO_LARGE (pool)";
			SetCaptureError(prefix, "SNAPSHOT_TOO_LARGE", "Snapshot exceeds the conversion pool", s_szTooLarge, frame);
			break;
		case CAPTURE_BYTES_FULL:
			SetCaptureSuffix(frame, prefix, ",\"snapshotError\":{\"code\":\"SNAPSHOT_TOO_LARGE\",\"message\":\"Snapshot exceeds the supported size\"}}");
			stats.szOutcome = "SNAPSHOT_TOO_LARGE (bytes)";
			SetCaptureError(prefix, "SNAPSHOT_TOO_LARGE", "Snapshot exceeds the JSON byte limit", s_szTooLarge, frame);
			break;
		case CAPTURE_MISSING:
			stats.szOutcome = "CAPTURE_FAILED (missing)";
			SetCaptureError(prefix, "CAPTURE_FAILED", "Capture function is missing from gameplay Lua", s_szFailed, frame);
			break;
		case CAPTURE_LUA_ERROR:
			stats.szOutcome = "CAPTURE_FAILED (Lua error)";
			SetCaptureError(prefix, "CAPTURE_FAILED", strLuaError, s_szFailed, frame);
			break;
		case CAPTURE_INVALID:
			stats.szOutcome = "CAPTURE_FAILED (invalid)";
			SetCaptureError(prefix, "CAPTURE_FAILED", kCall.szReason ? kCall.szReason : "", s_szFailed, frame);
			break;
		case CAPTURE_ALLOCATION:
			stats.szOutcome = "CAPTURE_FAILED (allocation)";
			SetCaptureError(prefix, "CAPTURE_FAILED", "Snapshot memory could not be allocated", s_szFailed, frame);
			break;
		default:
			stats.szOutcome = "CAPTURE_FAILED (exception)";
			SetCaptureError(prefix, "CAPTURE_FAILED", "Snapshot encoding failed", s_szFailed, frame);
			break;
		}
	}
	catch (...)
	{
		// frame still holds a complete event: the fixed error, or a finished result.
		stats.szOutcome = "CAPTURE_FAILED (exception)";
	}
}

// Held hook inputs are valid for the synchronous forwarding call. Build the
// schema payload exactly as before, and add held Lua results only after the
// callback has run on a complete payload.
struct HookConversion
{
	CvConnectionService& service;
	const char* eventName;
	unsigned long long eventId;
	ICvEngineScriptSystemArgs1* args;
	const char** propertyNames;
	unsigned int argCount, processed;
	lua_State* L;
	int extra, visibility;
	bool reuse;
	EventLuaConversion retry;

	HookConversion(CvConnectionService& svc, const char* name, unsigned long long id,
		ICvEngineScriptSystemArgs1* arguments, const char** schema)
		: service(svc), eventName(name), eventId(id), args(arguments), propertyNames(schema),
		  argCount(arguments ? arguments->Count() : 0), processed(0), L(NULL),
		  extra(0), visibility(0), reuse(false) {}

	// Rebuild the original schema fields on a larger document.
	void BuildPayload(DynamicJsonDocument& message)
	{
		message["id"] = eventId;
		message["type"] = "game_event";
		message["event"] = eventName;
		JsonObject payload = message.createNestedObject("payload");
		if (args != NULL)
		{
			if (propertyNames && argCount > 0)
			{
				// We have a schema - parse arguments directly into named properties
				unsigned int propIndex = 0;
				unsigned int argIndex = 0;

				while (!message.overflowed() && propertyNames[propIndex] != NULL && argIndex < argCount)
				{
					const char* propName = propertyNames[propIndex];

					// Skip type prefixes (* for array, ! for boolean) when creating JSON keys
					if (*propName == '*' || *propName == '!') propName++;

					// Arrays are represented by a count followed by items
					if (propertyNames[propIndex][0] == '*')
					{
						// This is an array property - first arg is the count
						int itemCount = 0;
						if (args->GetInt(argIndex, itemCount))
						{
							argIndex++;
							JsonArray arr = payload.createNestedArray(propName);

							// Check if we have object properties following the array property
							// The schema continues after the array property to define object fields
							propIndex++;
							bool hasObjectSchema = (propertyNames[propIndex] != NULL);

							if (hasObjectSchema)
							{
								// Count how many properties the object has
								int objectPropCount = 0;
								int tempPropIndex = propIndex;
								while (propertyNames[tempPropIndex] != NULL)
								{
									objectPropCount++;
									tempPropIndex++;
								}

								// Read array items as objects
								for (int i = 0; !message.overflowed() && i < itemCount && argIndex < argCount; i++)
								{
									JsonObject obj = arr.createNestedObject();

									// For each property in the object schema
									for (int objProp = 0; !message.overflowed() && objProp < objectPropCount && argIndex < argCount; objProp++)
									{
										const char* objPropName = propertyNames[propIndex + objProp];

										// Skip type prefixes when creating JSON keys
										if (*objPropName == '!' || *objPropName == '*') objPropName++;

										// Check if this is a boolean property
										bool isBoolProp = (propertyNames[propIndex + objProp][0] == '!');

										ICvEngineScriptSystemArgs1::ArgType argType = args->GetType(argIndex);

										switch (argType)
										{
										case ICvEngineScriptSystemArgs1::ARGTYPE_BOOL:
											{
												bool bValue;
												if (args->GetBool(argIndex, bValue))
													obj[objPropName] = bValue;
											}
											break;
										case ICvEngineScriptSystemArgs1::ARGTYPE_INT:
											{
												int iValue;
												if (args->GetInt(argIndex, iValue))
												{
													// If schema marks this as boolean but we got int, convert
													if (isBoolProp)
														obj[objPropName] = (iValue != 0);
													else
														obj[objPropName] = iValue;
												}
											}
											break;
										case ICvEngineScriptSystemArgs1::ARGTYPE_FLOAT:
											{
												float fValue;
												if (args->GetFloat(argIndex, fValue))
													obj[objPropName] = fValue;
											}
											break;
										case ICvEngineScriptSystemArgs1::ARGTYPE_STRING:
											{
												char* szValue;
												if (args->GetString(argIndex, szValue))
													obj[objPropName] = szValue;
											}
											break;
										case ICvEngineScriptSystemArgs1::ARGTYPE_NULL:
											obj[objPropName] = (char*)NULL;
											break;
										}
										argIndex++;
									}
								}

								// Skip past the object properties in the schema
								propIndex += objectPropCount - 1; // -1 because propIndex will be incremented at end of loop
							}
							else
							{
								// No object schema - read as simple array of values
								for (int i = 0; !message.overflowed() && i < itemCount && argIndex < argCount; i++)
								{
									// Add values based on their type
									ICvEngineScriptSystemArgs1::ArgType argType = args->GetType(argIndex);

									switch (argType)
									{
									case ICvEngineScriptSystemArgs1::ARGTYPE_BOOL:
										{
											bool bValue;
											if (args->GetBool(argIndex, bValue))
												arr.add(bValue);
										}
										break;
									case ICvEngineScriptSystemArgs1::ARGTYPE_INT:
										{
											int iValue;
											if (args->GetInt(argIndex, iValue))
												arr.add(iValue);
										}
										break;
									case ICvEngineScriptSystemArgs1::ARGTYPE_FLOAT:
										{
											float fValue;
											if (args->GetFloat(argIndex, fValue))
												arr.add(fValue);
										}
										break;
									case ICvEngineScriptSystemArgs1::ARGTYPE_STRING:
										{
											char* szValue;
											if (args->GetString(argIndex, szValue))
												arr.add(szValue);
										}
										break;
									case ICvEngineScriptSystemArgs1::ARGTYPE_NULL:
										arr.add((char*)NULL);
										break;
									}
									argIndex++;
								}
							}
						}
					}
					else
					{
						// Check if this is a boolean property (! prefix in schema)
						bool isBooleanProperty = (propertyNames[propIndex][0] == '!');

						ICvEngineScriptSystemArgs1::ArgType argType = args->GetType(argIndex);

						switch (argType)
						{
						case ICvEngineScriptSystemArgs1::ARGTYPE_BOOL:
							{
								bool bValue;
								if (args->GetBool(argIndex, bValue))
									payload[propName] = bValue;
							}
							break;
						case ICvEngineScriptSystemArgs1::ARGTYPE_INT:
							{
								int iValue;
								if (args->GetInt(argIndex, iValue))
								{
									// Convert integer to boolean if schema indicates boolean property
									if (isBooleanProperty)
									{
										payload[propName] = (iValue != 0);
									}
									else
									{
										payload[propName] = iValue;
									}
								}
							}
							break;
						case ICvEngineScriptSystemArgs1::ARGTYPE_FLOAT:
							{
								float fValue;
								if (args->GetFloat(argIndex, fValue))
									payload[propName] = fValue;
							}
							break;
						case ICvEngineScriptSystemArgs1::ARGTYPE_STRING:
							{
								char* szValue;
								if (args->GetString(argIndex, szValue))
									payload[propName] = szValue;
							}
							break;
						case ICvEngineScriptSystemArgs1::ARGTYPE_NULL:
							payload[propName] = (char*)NULL;
							break;
						}
						argIndex++;
					}

					propIndex++;
				}

				processed = argIndex;
			}
		}
	}

	// Fill one pool attempt, replaying held results instead of rerunning Lua.
	EventResult operator()(DynamicJsonDocument& message)
	{
		if (!reuse)
			BuildPayload(message);
		reuse = false;
		if (message.overflowed())
			return CAPTURE_POOL_FULL;
		if (L)
		{
			EventStack stack(L);
			retry.Begin(message);
			try
			{
				if (!lua_isnil(L, extra))
					ConvertLuaValue(service, L, extra, message.as<JsonObject>(), "extraPayload", &retry);
				if (!lua_isnil(L, visibility))
					ConvertLuaValue(service, L, visibility, message.as<JsonObject>(), "visibility", &retry);
			}
			catch (EventResult result)
			{
				return result;
			}
		}
		return CAPTURE_OK;
	}
};

// Own the postprocessor inputs, pool and frame outside the protected Lua call.
struct PostProcessCall
{
	HookConversion& conversion;
	std::auto_ptr<DynamicJsonDocument>& doc;
	size_t& capacity;
	std::string& frame;
	bool selected, missing, returned;
	EventResult result;

	PostProcessCall(HookConversion& convert, std::auto_ptr<DynamicJsonDocument>& document,
		size_t& size, std::string& output, bool capture)
		: conversion(convert), doc(document), capacity(size), frame(output),
		  selected(capture), missing(false), returned(false), result(CAPTURE_EXCEPTION) {}
};

// Call Lua once with the complete payload; keep both results rooted through
// growth and serialization on this protected frame.
static int PostProcessThunk(lua_State* L)
{
	PostProcessCall& call = *static_cast<PostProcessCall*>(lua_touserdata(L, 1));
	HookConversion& conversion = call.conversion;
	if (!PushPrivateFunction(L, s_szFunctionsKey, "!PostProcessGameEvent"))
	{
		call.missing = true;
		return 0;
	}
	lua_pushstring(L, conversion.eventName);
	conversion.service.ConvertJsonToLuaValue(L, (*call.doc)["payload"].as<JsonVariant>());
	lua_call(L, 2, 2);
	call.returned = true;
	conversion.L = L;
	conversion.extra = lua_gettop(L) - 1;
	conversion.visibility = lua_gettop(L);
	PrepareEventReplay(L, conversion.retry);
	conversion.reuse = true;
	call.result = GrowEventDocument(call.doc, call.capacity, conversion);
	if (call.result == CAPTURE_OK && conversion.propertyNames)
		call.result = SerializeBase(*call.doc, call.selected, call.frame);
	return 0;
}

// Describe final base failures, including both independent size bounds.
static const char* EventFailure(EventResult result)
{
	switch (result)
	{
	case CAPTURE_POOL_FULL: return "exceeds the 32 MiB event pool";
	case CAPTURE_BYTES_FULL: return "exceeds the 16 MiB encoded JSON limit";
	case CAPTURE_ALLOCATION: return "event memory could not be allocated";
	default: return "event encoding failed";
	}
}

// Report one final refusal, or the capacity of a successfully enlarged base.
static void LogBaseResult(CvConnectionService& service, const char* source, const char* event,
	bool hasId, unsigned long long id, EventResult result, size_t capacity)
{
	if (result == CAPTURE_OK && capacity <= s_uiFirstEventPool)
		return;
	char idText[40] = "";
	if (hasId)
		sprintf_s(idText, sizeof(idText), " id=%llu", id);
	char line[512];
	if (result == CAPTURE_OK)
		_snprintf_s(line, sizeof(line), _TRUNCATE, "%s - Grew event '%.200s'%s pool=%lu",
			source, event, idText, (unsigned long)capacity);
	else
		_snprintf_s(line, sizeof(line), _TRUNCATE, "%s - Refusing event '%.200s'%s: %s",
			source, event, idText, EventFailure(result));
	service.Log(result == CAPTURE_OK ? CvConnectionService::LOG_INFO : CvConnectionService::LOG_ERROR, line);
}

//------------------------------------------------------------------------------
// Forward game events to the Bridge Service
void CvConnectionService::ForwardGameEvent(const char* eventName, ICvEngineScriptSystemArgs1* args)
{
	const LONG connection = m_lConnectionCounter;
	// Check if we're connected and ready to send
	if (!m_bInitialized || !m_bClientConnected)
	{
		return;
	}

	// The scripting UID system fires this hook whenever a game object is destroyed, temporary copies included.
	// It is internal bookkeeping, so drop it before the blacklist, which would also process Bridge messages.
	if (strcmp(eventName, "INVALIDATE_OBJECT_SYNC") == 0)
		return;

	// Define blacklisted high-frequency/useless events
	// Since the goal here is to forward event - not to interfere with the game execution - for many kinds of events we only need one
	static const char* eventBlacklist[] = {
		"GameCoreUpdateBegin",
		"GameCoreUpdateEnd",
		"GameCoreTestVictory",
		"PlayerPreAIUnitUpdate",
		"BattleStarted",
		"BattleJoined",
		"BattleFinished",
		"GameCoreTestVictory",
		"PlayerEndTurnInitiated",
		"PlayerEndTurnCompleted",
		"UnitPrekill",
		"GatherPerTurnReplayStats",
		"TestEvent",
		"TerraformingPlot",
		"GameSave",
		"CityPrepared",
		"UnitGetSpecialExploreTarget",
		"PlayerCityFounded",
		"TeamSetHasTech",
		"CombatEnded",
		"BarbariansSpawnedUnit",
		"EspionageResult",
		"PlayerAdoptPolicyBranch",  // Vox Deorum: The store records branch unlocks from IdeologyAdopted under this name.
		"PietyChange",
		"PietyRateChange",
		NULL  // Null terminator
	};

	// Check if this event is blacklisted
	for (int i = 0; eventBlacklist[i] != NULL; i++)
	{
		if (strcmp(eventName, eventBlacklist[i]) == 0)
		{
			// Process messages from the Connection Service
			ProcessMessages();

			// Skip blacklisted events
			return;
		}
	}

	// Special handling for TileRevealed event - skip if from non-major civ
	if (strcmp(eventName, "TileRevealed") == 0 && args && args->Count() >= 6)
	{
		// TileRevealed parameters: (iPlotX, iPlotY, iTeam, iFromTeam, bFirst, iUnitOwner, iUnit)
		// The 6th parameter (index 5) is the unit owner (player ID)
		// Also ignore if no unit involved (iUnitOwner == -1)
		int iUnitOwner = -1;
		if (args->GetInt(5, iUnitOwner) && (iUnitOwner == -1 || iUnitOwner >= MAX_MAJOR_CIVS))
		{
			// Skip TileRevealed events from non-major civs
			return;
		}
	}

	unsigned long long eventId = 0;
	bool hasId = false;
	try
	{
		// Events arrive outside drains too. Serialize the lookup and call as one
		// operation so replacement or teardown cannot invalidate the saved state.
		DrainScope eventScope(m_csProcessing, m_iProcessingDepth);
		if (m_pGameplayState != m_pLuaState)
		{
			eventScope.Acquire();
			if (!m_bInitialized)
				return;
		}

		// Generate event ID based on turn and sequence
		eventId = GenerateEventId();
		hasId = true;

		// Retain the schema and caller-owned arguments throughout both growth stages.
		std::map<std::string, const char**> eventSchemas = GetEventSchemas();
		std::map<std::string, const char**>::iterator schemaIt = eventSchemas.find(eventName);
		const bool hasSchema = schemaIt != eventSchemas.end();
		HookConversion conversion(*this, eventName, eventId, args, hasSchema ? schemaIt->second : NULL);
		const unsigned int argCount = conversion.argCount;
		size_t baseCapacity = s_uiFirstEventPool;
		std::auto_ptr<DynamicJsonDocument> message;
		EventResult baseResult = GrowEventDocument(message, baseCapacity, conversion);
		if (baseResult == CAPTURE_OK && hasSchema && conversion.processed < argCount)
		{
			std::stringstream ss;
			ss << "ForwardGameEvent - Warning: Event '" << eventName << "' has "
				<< (argCount - conversion.processed) << " extra arguments not defined in schema (total: "
				<< argCount << ", processed: " << conversion.processed << ")";
			Log(LOG_WARNING, ss.str().c_str());
		}

		EnterCriticalSection(&m_csFunctions);
		std::map<std::string, LuaFunctionInfo>::iterator luaIt = m_registeredFunctions.find("!PostProcessGameEvent");
		bool hasPostProcessor = (luaIt != m_registeredFunctions.end());
		// Vox Deorum: A short in-place comparison, so an unselected hook allocates nothing.
		size_t captureCapacity = 0;
		LONGLONG llCaptureLookup = 0;
		for (size_t i = 0; i < m_eventCaptures.size(); ++i)
		{
			if (m_eventCaptures[i].strEvent == eventName)
			{
				captureCapacity = m_eventCaptures[i].uiCapacity;
				llCaptureLookup = CaptureClock();
				break;
			}
		}
		LuaFunctionInfo postProcessorInfo;
		if (hasPostProcessor)
		{
			postProcessorInfo = luaIt->second;
		}
		LeaveCriticalSection(&m_csFunctions);

		std::string frame;
		if (baseResult == CAPTURE_OK && hasPostProcessor)
		{
			lua_State* L = postProcessorInfo.pLuaState;
			BridgeLuaLock lock(IsLocalGameplay(L));
			EventStack stack(L);
			PostProcessCall call(conversion, message, baseCapacity, frame, captureCapacity != 0);
			const int status = lua_cpcall(L, PostProcessThunk, &call);
			if (call.missing)
			{
				Log(LOG_WARNING, "ForwardGameEvent - !PostProcessGameEvent is registered but missing from the Lua registry, skipping post-processing");
			}
			else if (status != 0 && !call.returned)
			{
				const char* error = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "Lua error";
				std::stringstream line;
				line << "ForwardGameEvent - !PostProcessEvent failed for event '" << eventName
					<< "': " << CleanLuaErrorMessage(error);
				Log(LOG_WARNING, line.str().c_str());
			}
			else
			{
				baseResult = status != 0 ? (status == LUA_ERRMEM ? CAPTURE_ALLOCATION : CAPTURE_LUA_ERROR) : call.result;
			}
			// On failure of the callback itself, the original schema document is still intact.
			if (baseResult == CAPTURE_OK && hasSchema && !call.returned)
				baseResult = SerializeBase(*message, captureCapacity != 0, frame);
		}
		else if (baseResult == CAPTURE_OK && hasSchema)
			baseResult = SerializeBase(*message, captureCapacity != 0, frame);

		LogBaseResult(*this, "ForwardGameEvent", eventName, true, eventId, baseResult, baseCapacity);
		// Never queue a partial base or run its capture.
		if (baseResult == CAPTURE_OK && hasSchema)
		{

			std::stringstream ss;
			ss << "ForwardGameEvent - Forwarding event '" << eventName << "' with arguments " << argCount << " id=" << eventId;
			Log(LOG_DEBUG, ss.str().c_str());

			// Vox Deorum: Send the event, or for a selected hook its captured frame, only on the
			// connection that was current when the hook began.
			CaptureStats kStats;
			bool bSend = true;
			if (captureCapacity)
			{
				// The section keeps Shutdown from tearing down Lua during the capture.
				DrainScope captureScope(m_csProcessing, m_iProcessingDepth);
				captureScope.Acquire();
				if (m_bInitialized && IsCurrentConnection(connection))
					CaptureEvent(eventName, (*message)["payload"].as<JsonVariant>(), captureCapacity, frame, kStats);
				else
				{
					bSend = false;
					std::stringstream kDropped;
					kDropped << "Capture " << eventId << " " << eventName << " dropped: its connection ended";
					Log(LOG_INFO, kDropped.str().c_str());
				}
			}
			if (bSend)
			{
				kStats.llEnqueue = captureCapacity ? CaptureClock() : 0;
				const size_t uiFrameBytes = frame.size() - s_uiFrameDelimiterLength;
				int queueSize = QueueOutgoingMessage(frame, connection);
				kStats.llThrottle = captureCapacity ? CaptureClock() : 0;
				if (queueSize >= 5) {
					// Vox Deorum: Release game core lock during throttle sleep to avoid
					// blocking the UI thread for 20ms (which increases lock contention)
					bool bHadLock = gDLL->HasGameCoreLock();
					if (bHadLock)
					{
						ReleaseBridgeGameCoreLock();
					}
					Sleep(20);
					if (bHadLock)
					{
						gDLL->GetGameCoreLock();
					}
				}
				if (captureCapacity)
				{
					// One line per capture: what the game waited for, from lookup to the end of
					// any throttle and lock reacquisition.
					kStats.llEnd = CaptureClock();
					const LONGLONG llLua = kStats.llLua ? kStats.llLua : kStats.llEnqueue;
					const LONGLONG llConvert = kStats.llConvert ? kStats.llConvert : llLua;
					const LONGLONG llSerialize = kStats.llSerialize ? kStats.llSerialize : llConvert;
					char szTiming[512];
					sprintf_s(szTiming, sizeof(szTiming),
						"Capture %llu %s %s%s%s queued=%d frame=%lu encoded=%lu pool=%lu/%lu "
						"lua=%.3f ms convert=%.3f ms serialize=%.3f ms enqueue=%.3f ms throttle=%.3f ms total=%.3f ms",
						eventId, eventName, kStats.szOutcome, kStats.szFault[0] ? " fault=" : "", kStats.szFault,
						queueSize, (unsigned long)uiFrameBytes,
						(unsigned long)kStats.uiEncodedBytes, (unsigned long)kStats.uiPoolUsed,
						(unsigned long)kStats.uiPoolCapacity,
						CaptureMs(llCaptureLookup, llLua), CaptureMs(llLua, llConvert), CaptureMs(llConvert, llSerialize),
						CaptureMs(kStats.llEnqueue, kStats.llThrottle), CaptureMs(kStats.llThrottle, kStats.llEnd),
						CaptureMs(llCaptureLookup, kStats.llEnd));
					Log(LOG_INFO, szTiming);
				}
			}
		}
		else if (baseResult == CAPTURE_OK)
		{
			// No schema found - skip it
			std::stringstream ss;
			ss << "ForwardGameEvent - Skipping event '" << eventName << "' with arguments " << argCount << " id=" << eventId;
			Log(LOG_DEBUG, ss.str().c_str());
		}
	}
	catch (const std::bad_alloc&)
	{
		LogBaseResult(*this, "ForwardGameEvent", eventName, hasId, eventId, CAPTURE_ALLOCATION, 0);
	}
	catch (...)
	{
		LogBaseResult(*this, "ForwardGameEvent", eventName, hasId, eventId, CAPTURE_EXCEPTION, 0);
	}

	// Process messages from the Connection Service
	ProcessMessages();
}

// Convert the caller-owned C++ payload into a new event envelope.
struct CppBroadcastConversion
{
	const char* event;
	const DynamicJsonDocument& payload;

	CppBroadcastConversion(const char* name, const DynamicJsonDocument& data)
		: event(name), payload(data) {}

	EventResult operator()(DynamicJsonDocument& doc)
	{
		doc["type"] = "game_event";
		doc["event"] = event;
		doc["payload"] = payload.as<JsonVariantConst>();
		return CAPTURE_OK;
	}
};

// Broadcast a custom event from C++ through the common event frame writer.
void CvConnectionService::BroadcastEvent(const char* eventName, const DynamicJsonDocument& payload)
{
	CppBroadcastConversion conversion(eventName, payload);
	std::auto_ptr<DynamicJsonDocument> doc;
	size_t capacity = s_uiFirstEventPool;
	EventResult result = GrowEventDocument(doc, capacity, conversion);
	std::string frame;
	if (result == CAPTURE_OK)
		result = SerializeBase(*doc, false, frame);
	LogBaseResult(*this, "BroadcastEvent", eventName, false, 0, result, capacity);
	if (result == CAPTURE_OK)
	{
		if (m_bInitialized)
			QueueOutgoingMessage(frame, s_lAnyConnection);
		else
			Log(LOG_WARNING, "SendMessage - Cannot send message, service not initialized");
	}
}

// Hold the ID and all native buffer owners outside the protected Lua frame.
struct LuaBroadcastConversion
{
	CvConnectionService& service;
	const char* event;
	bool hasId;
	unsigned long long id;
	lua_State* L;
	EventLuaConversion retry;
	std::auto_ptr<DynamicJsonDocument> doc;
	size_t capacity;
	std::string frame;
	EventResult result;

	LuaBroadcastConversion(CvConnectionService& svc, const char* name, bool numbered, unsigned long long eventId)
		: service(svc), event(name), hasId(numbered), id(eventId), L(NULL),
		  capacity(s_uiFirstEventPool), result(CAPTURE_EXCEPTION) {}

	// Convert the original payload in the protected call's second argument.
	EventResult operator()(DynamicJsonDocument& message)
	{
		EventStack stack(L);
		retry.Begin(message);
		message["type"] = "game_event";
		message["event"] = event;
		try
		{
			if (lua_istable(L, 2))
			{
				JsonObject payload = message.createNestedObject("payload");
				ConvertLuaValue(service, L, 2, payload, NULL, &retry);
			}
		}
		catch (EventResult failure)
		{
			return failure;
		}
		if (hasId)
			message["id"] = id;
		return CAPTURE_OK;
	}
};

// Keep Lua inputs and replay results rooted through all attempts and the frame write.
static int LuaBroadcastThunk(lua_State* L)
{
	LuaBroadcastConversion& call = *static_cast<LuaBroadcastConversion*>(lua_touserdata(L, 1));
	call.L = L;
	PrepareEventReplay(L, call.retry);
	call.result = GrowEventDocument(call.doc, call.capacity, call);
	if (call.result == CAPTURE_OK)
		call.result = SerializeBase(*call.doc, false, call.frame);
	return 0;
}

// Lua args: event name, optional table payload and optional truthy ID flag.
int CvConnectionService::BroadcastEventFromLua(lua_State* L)
{
	const char* eventName = luaL_checkstring(L, 1);
	const bool hasPayload = lua_istable(L, 2) != 0;
	const bool hasId = lua_toboolean(L, 3) != 0;
	const unsigned long long id = hasId ? GenerateEventId() : 0;
	// Create the protected entry point before acquiring native owners.
	luaL_checkstack(L, 4, "event broadcast");
	lua_pushcfunction(L, LuaBroadcastThunk);
	EventResult result;
	{
		LuaBroadcastConversion call(*this, eventName, hasId, id);
		lua_pushlightuserdata(L, &call);
		if (hasPayload)
			lua_pushvalue(L, 2);
		else
			lua_pushnil(L);
		const int status = lua_pcall(L, 2, 0, 0);
		result = status == 0 ? call.result : (status == LUA_ERRMEM ? CAPTURE_ALLOCATION : CAPTURE_LUA_ERROR);
		LogBaseResult(*this, "BroadcastEventFromLua", eventName, hasId, id, result, call.capacity);
		if (result == CAPTURE_OK)
		{
			if (m_bInitialized)
				QueueOutgoingMessage(call.frame, s_lAnyConnection);
			else
				Log(LOG_WARNING, "SendMessage - Cannot send message, service not initialized");
		}
	}
	// luaL_error can longjmp, so all native buffers have been destroyed here.
	if (result != CAPTURE_OK)
		return luaL_error(L, "Vox Deorum could not broadcast '%s': %s", eventName, EventFailure(result));
	return 0;
}

// Register an external function that can be called from Lua
void CvConnectionService::RegisterExternalFunction(const char* name, bool bAsync)
{
	if (!name || strlen(name) == 0)
	{
		Log(LOG_WARNING, "RegisterExternalFunction - Invalid function name");
		return;
	}

	EnterCriticalSection(&m_csExternalFunctions);
	
	// Check if already registered
	std::map<std::string, ExternalFunctionInfo>::iterator it = m_externalFunctions.find(name);
	if (it != m_externalFunctions.end())
	{
		// Update existing registration
		it->second.bAsync = bAsync;
		it->second.bRegistered = true;
		
		std::stringstream ss;
		ss << "RegisterExternalFunction - Updated existing registration for '" << name << "'";
		Log(LOG_DEBUG, ss.str().c_str());
	}
	else
	{
		// Add new registration
		ExternalFunctionInfo info;
		info.strName = name;
		info.bAsync = bAsync;
		info.bRegistered = true;
		
		m_externalFunctions[name] = info;
		
		std::stringstream ss;
		ss << "RegisterExternalFunction - Added new registration for '" << name << "'";
		Log(LOG_DEBUG, ss.str().c_str());
	}
	
	LeaveCriticalSection(&m_csExternalFunctions);
}

// Unregister an external function
void CvConnectionService::UnregisterExternalFunction(const char* name)
{
	if (!name || strlen(name) == 0)
	{
		Log(LOG_WARNING, "UnregisterExternalFunction - Invalid function name");
		return;
	}
	EnterCriticalSection(&m_csExternalFunctions);
	
	std::map<std::string, ExternalFunctionInfo>::iterator it = m_externalFunctions.find(name);
	if (it != m_externalFunctions.end())
	{
		// Remove the registration
		m_externalFunctions.erase(it);
		
		std::stringstream ss;
		ss << "UnregisterExternalFunction - Successfully unregistered '" << name << "'";
		Log(LOG_DEBUG, ss.str().c_str());
	}
	else
	{
		std::stringstream ss;
		ss << "UnregisterExternalFunction - Function '" << name << "' was not registered";
		Log(LOG_WARNING, ss.str().c_str());
	}
	
	LeaveCriticalSection(&m_csExternalFunctions);
}

// Check if an external function is registered
bool CvConnectionService::IsExternalFunctionRegistered(const char* name) const
{
	if (!name || strlen(name) == 0)
	{
		return false;
	}

	EnterCriticalSection(const_cast<CRITICAL_SECTION*>(&m_csExternalFunctions));
	
	bool bRegistered = false;
	std::map<std::string, ExternalFunctionInfo>::const_iterator it = m_externalFunctions.find(name);
	if (it != m_externalFunctions.end())
	{
		bRegistered = it->second.bRegistered;
	}
	
	LeaveCriticalSection(const_cast<CRITICAL_SECTION*>(&m_csExternalFunctions));
	
	return bRegistered;
}

// Generate a unique call ID for async external function calls
std::string CvConnectionService::GenerateCallId()
{
	// Use a combination of thread ID, tick count, and counter to ensure uniqueness
	std::stringstream ss;
	ss << "call_" << GetCurrentThreadId() << "_" << GetTickCount() << "_" << m_uiNextCallId++;
	return ss.str();
}

// Generate event ID based on turn and sequence
unsigned long long CvConnectionService::GenerateEventId()
{
	// Get current turn from the game
	unsigned int currentTurn = 0;
	currentTurn = GC.getGame().getGameTurn();
	
	// If turn has changed, reset event sequence
	if (currentTurn != m_uiCurrentTurn)
	{
		m_uiCurrentTurn = currentTurn;
		m_uiEventSequence = 1;
	}
	
	// Generate event ID: (turn * 1000000) + eventSequence
	unsigned long long eventId = (unsigned long long)m_uiCurrentTurn * 1000000ULL + m_uiEventSequence;
	
	// Increment sequence for next event
	m_uiEventSequence++;
	
	return eventId;
}

// Serialize m_uiEventSequence to database
void CvConnectionService::SerializeEventSequence()
{
	// Build Lua script to save event sequence
	std::stringstream script;
	script << "local saveDB = Modding.OpenSaveData();\n";
	script << "-- Create table if not exists\n";
	script << "for row in saveDB.Query('CREATE TABLE IF NOT EXISTS Deorum(\"ID\" INTEGER NOT NULL PRIMARY KEY, \"Key\" TEXT, \"Value\" TEXT)') do end\n";
	script << "-- Update or insert EventSequence value\n";
	script << "for row in saveDB.Query(\"DELETE FROM Deorum WHERE Key == 'EventSequence'\") do end\n";
	script << "for row in saveDB.Query(\"INSERT INTO Deorum (Key, Value) VALUES ('EventSequence', ?)\", tostring(" << m_uiEventSequence << ")) do end\n";

	// Vox Deorum: Must release game core lock before Lua execution to prevent
	// ABBA deadlock with the UI thread (which holds LuaLock and may need GameCoreLock)
	bool bHadLock = gDLL->HasGameCoreLock();
	if (bHadLock)
	{
		ReleaseBridgeGameCoreLock();
	}

	// Execute the script
	int result = luaL_dostring(m_pLuaState, script.str().c_str());

	if (result != 0)
	{
		const char* errorMsg = lua_tostring(m_pLuaState, -1);
		std::string cleanedError = CleanLuaErrorMessage(errorMsg);
		std::stringstream ss;
		ss << "SerializeEventSequence - Failed to save: " << cleanedError;
		Log(LOG_ERROR, ss.str().c_str());
		lua_pop(m_pLuaState, 1);
	}
	else
	{
		std::stringstream ss;
		ss << "SerializeEventSequence - Saved event sequence: " << m_uiEventSequence;
		Log(LOG_DEBUG, ss.str().c_str());
	}

	// Restore game core lock if we had it
	if (bHadLock)
	{
		gDLL->GetGameCoreLock();
	}
}

// Read the persisted game UUID from the Deorum save-data table for
// recording capture identity. Follows the same lock ordering as the event
// sequence helpers: the game core lock is released around Lua execution.
bool CvConnectionService::TryReadGameUuid(std::string& uuidText)
{
	uuidText.clear();
	if (m_pLuaState == NULL)
	{
		return false;
	}
	const char* script =
		"local saveDB = Modding.OpenSaveData();\n"
		"local gameId = nil;\n"
		"for row in saveDB.Query(\"SELECT Value FROM Deorum WHERE Key == 'GameID'\") do\n"
		"  gameId = row.Value;\n"
		"  break;\n"
		"end\n"
		"return gameId;\n";

	// Vox Deorum: Must release game core lock before Lua execution to prevent
	// ABBA deadlock with the UI thread (which holds LuaLock and may need GameCoreLock)
	bool bHadLock = gDLL->HasGameCoreLock();
	if (bHadLock)
	{
		ReleaseBridgeGameCoreLock();
	}

	int result = luaL_dostring(m_pLuaState, script);
	bool found = false;
	if (result != 0)
	{
		const char* errorMsg = lua_tostring(m_pLuaState, -1);
		std::string cleanedError = CleanLuaErrorMessage(errorMsg);
		std::stringstream ss;
		ss << "TryReadGameUuid - Failed to load: " << cleanedError;
		Log(LOG_ERROR, ss.str().c_str());
		lua_pop(m_pLuaState, 1);
	}
	else
	{
		if (lua_isstring(m_pLuaState, -1))
		{
			const char* valueStr = lua_tostring(m_pLuaState, -1);
			if (valueStr != NULL && valueStr[0] != '\0')
			{
				uuidText = valueStr;
				found = true;
			}
		}
		lua_pop(m_pLuaState, 1);
	}

	if (bHadLock)
	{
		gDLL->GetGameCoreLock();
	}
	return found;
}

// Deserialize m_uiEventSequence from database
void CvConnectionService::DeserializeEventSequence()
{
	// Build Lua script to load event sequence
	const char* script =
		"local saveDB = Modding.OpenSaveData();\n"
		"-- Create table if not exists\n"
		"for row in saveDB.Query('CREATE TABLE IF NOT EXISTS Deorum(\"ID\" INTEGER NOT NULL PRIMARY KEY, \"Key\" TEXT, \"Value\" TEXT)') do end\n"
		"-- Try to get existing EventSequence\n"
		"local eventSequence = nil;\n"
		"for row in saveDB.Query(\"SELECT Value FROM Deorum WHERE Key == 'EventSequence'\") do\n"
		"  eventSequence = row.Value;\n"
		"  break;\n"
		"end\n"
		"return eventSequence;\n";

	// Vox Deorum: Must release game core lock before Lua execution to prevent
	// ABBA deadlock with the UI thread (which holds LuaLock and may need GameCoreLock)
	bool bHadLock = gDLL->HasGameCoreLock();
	if (bHadLock)
	{
		ReleaseBridgeGameCoreLock();
	}

	// Execute the script
	int result = luaL_dostring(m_pLuaState, script);

	if (result != 0)
	{
		const char* errorMsg = lua_tostring(m_pLuaState, -1);
		std::string cleanedError = CleanLuaErrorMessage(errorMsg);
		std::stringstream ss;
		ss << "DeserializeEventSequence - Failed to load: " << cleanedError;
		Log(LOG_ERROR, ss.str().c_str());
		lua_pop(m_pLuaState, 1);
	}
	else
	{
		// Check if we got a result
		if (lua_isstring(m_pLuaState, -1))
		{
			const char* valueStr = lua_tostring(m_pLuaState, -1);
			if (valueStr)
			{
				unsigned int loadedValue = (unsigned int)atoi(valueStr);
				if (loadedValue > 0)
				{
					m_uiEventSequence = loadedValue;
				}
			}
		}
		lua_pop(m_pLuaState, 1);
	}

	// Restore game core lock if we had it
	if (bHadLock)
	{
		gDLL->GetGameCoreLock();
	}

	std::stringstream ss;
	ss << "DeserializeEventSequence - Loaded event sequence: " << m_uiEventSequence;
	Log(LOG_DEBUG, ss.str().c_str());
}

// Vox Deorum: Helper to clean Lua error messages by removing script location prefixes
std::string CvConnectionService::CleanLuaErrorMessage(const char* errorMsg)
{
	if (!errorMsg) return "Unknown Lua error";

	std::string cleanedError = errorMsg;

	// Remove script location prefix (e.g., "summaries:82:" from "summaries:82:error message")
	// Find the last colon in the string
	size_t lastColon = cleanedError.rfind(':');
	if (lastColon != std::string::npos && lastColon > 0) {
		// Find the second-to-last colon
		size_t secondLastColon = cleanedError.rfind(':', lastColon - 1);
		if (secondLastColon != std::string::npos) {
			// Keep everything after the second-to-last colon, trimming leading space
			cleanedError = cleanedError.substr(secondLastColon + 1);
			// Trim leading space if present
			if (!cleanedError.empty() && cleanedError[0] == ' ') {
				cleanedError = cleanedError.substr(1);
			}
		}
	}

	return cleanedError;
}

// Static callback function for external calls
void CvConnectionService::HandleExternalCallCallback(const ExternalCallResult& result, void* userData)
{
	LuaExternalCallbackData* pData = (LuaExternalCallbackData*)userData;
	if (pData && pData->L)
	{
		BridgeLuaLock lock(CvConnectionService::GetInstance().IsLocalGameplay(pData->L));

		// Get the callback function from our private registry table
		if (PushPrivateFunction(pData->L, s_szCallbacksKey, pData->strCallId.c_str()))
		{
			// Use shared post-processing
			CvConnectionService::GetInstance().ProcessExternalCallResult(pData->L, result);

			// Call the callback with 2 arguments (result/nil, error)
			if (lua_pcall(pData->L, 2, 0, 0) != 0)
			{
				// Log error but don't propagate
				const char* error = lua_tostring(pData->L, -1);
				std::stringstream logMsg;
				logMsg << "Error in external call callback: " << (error ? error : "unknown");
				CvConnectionService::GetInstance().Log(CvConnectionService::LOG_ERROR, logMsg.str().c_str());
				lua_pop(pData->L, 1);  // Remove error from stack
			}
		}
		else
		{
			std::stringstream logMsg;
			logMsg << "External call callback for " << pData->strCallId << " is missing from the Lua registry";
			CvConnectionService::GetInstance().Log(CvConnectionService::LOG_WARNING, logMsg.str().c_str());
		}

		// Clean up the callback entry
		ClearPrivateEntry(pData->L, s_szCallbacksKey, pData->strCallId.c_str());


		// Clean up the callback data
		delete pData;
	}
}

// Call an external function (callback extracted from Lua state if present)
int CvConnectionService::CallExternalFunction(lua_State* L)
{
	ExternalCallResult result;
	result.bSuccess = false;
	
	// Validate Lua state
	if (!L)
	{
		Log(LOG_ERROR, "CallExternalFunction - Invalid Lua state provided");
		return 0;
	}
	
	// Get function name from first argument
	if (!lua_isstring(L, 1))
	{
		Log(LOG_ERROR, "CallExternalFunction - First argument must be a function name string");
		lua_pushnil(L);
		lua_pushstring(L, "First argument must be a function name string");
		return 2;  // Pushed nil and error message
	}
	const char* functionName = lua_tostring(L, 1);
	
	// Check if last argument is a callback function (for async calls)
	int numArgs = lua_gettop(L);
	const int callbackIndex = numArgs;
	bool hasCallback = (numArgs >= 2 && lua_isfunction(L, numArgs));
	ExternalCallCallback callback = NULL;
	void* userData = NULL;

	if (hasCallback)
	{
		// Don't include callback in arguments count
		numArgs--;
	}

	// Validate the call
	if (!ValidateExternalCall(functionName, result))
	{
		// For async calls, call the callback with an error immediately, straight from the
		// stack. Validation fails whenever the service is not initialized, so nothing touches
		// the callback table before Setup has created it.
		if (hasCallback)
		{
			lua_pushvalue(L, callbackIndex);
			ProcessExternalCallResult(L, result);
			if (lua_pcall(L, 2, 0, 0) != 0)
			{
				const char* error = lua_tostring(L, -1);
				std::stringstream logMsg;
				logMsg << "Error in external call callback: " << (error ? error : "unknown");
				Log(LOG_ERROR, logMsg.str().c_str());
				lua_pop(L, 1);  // Remove error from stack
			}
			return 0;
		}
		// For sync calls, push error to Lua stack
		else
		{
			lua_pushnil(L);
			lua_pushstring(L, result.strError.c_str());
			return 2;  // Pushed nil and error message
		}
	}

	// Generate unique call ID (async callbacks are stored under it)
	std::string callId = GenerateCallId();

	if (hasCallback)
	{
		// Create callback data
		LuaExternalCallbackData* pCallbackData = new LuaExternalCallbackData;
		pCallbackData->L = RegistrationOwner(L);
		pCallbackData->strCallId = callId;

		// Store the callback function in our private registry table under the call ID
		lua_pushvalue(L, callbackIndex);
		SetPrivateEntry(L, s_szCallbacksKey, callId.c_str());

		// Set the callback function pointer
		callback = HandleExternalCallCallback;
		userData = pCallbackData;
	}

	// Create a pending call entry
	PendingExternalCall pendingCall;
	pendingCall.strCallId = callId;
	pendingCall.strFunctionName = functionName;
	pendingCall.pCallback = callback;
	pendingCall.pUserData = userData;
	pendingCall.dwTimestamp = GetTickCount();
	
	// Add to pending calls map
	EnterCriticalSection(&m_csPendingCalls);
	m_pendingExternalCalls[callId] = pendingCall;
	LeaveCriticalSection(&m_csPendingCalls);
	
	// Create the call request message
	DynamicJsonDocument request(8192);
	request["type"] = "external_call";
	request["id"] = callId;
	request["function"] = functionName;
	request["async"] = hasCallback;
	
	// Convert Lua arguments directly to JSON without intermediate string serialization
	// Important: numArgs was already decremented if there was a callback, so it doesn't include the callback
	// Arguments start at index 2 (after function name at index 1)
	int actualArgCount = numArgs - 1;  // Exclude function name
	if (actualArgCount > 0)
	{
		// Use the shared conversion function to convert Lua values directly to JsonVariant
		ConvertLuaValuesInDocument(L, 2, actualArgCount, request, "args");
	}
	
	// Send the request
	SendMessage(request);
	
	std::stringstream logMsg;
	logMsg << "CallExternalFunction - Sent request for '" << functionName << "' with ID " << callId;
	Log(LOG_DEBUG, logMsg.str().c_str());
	
	// For synchronous calls, wait for the result
	if (!hasCallback)
	{
		// Wait for the result to be available in m_syncCallResults
		const DWORD maxWaitTime = 1000; // 1 second timeout
		const DWORD startTime = GetTickCount();
		ExternalCallResult syncResult;
		bool resultFound = false;
		
		while (!resultFound && (GetTickCount() - startTime) < maxWaitTime)
		{
			// Vox Deorum: Drain reentrantly. A synchronous external call made from a Lua
			// function that the bridge itself invoked (lua_call -> handler -> CallExternal)
			// runs inside an active drain, and the ordinary guard would refuse this pump —
			// leaving the only code path that can route our external_response blocked until
			// the timeout below fires.
			DrainIncomingMessages(DRAIN_AWAIT);
			Sleep(10); // Wait 10ms before checking again

			EnterCriticalSection(&m_csPendingCalls);
			std::map<std::string, ExternalCallResult>::iterator resultIt = m_syncCallResults.find(callId);
			if (resultIt != m_syncCallResults.end())
			{
				syncResult = resultIt->second;
				m_syncCallResults.erase(resultIt); // Clean up the result
				resultFound = true;
			}
			LeaveCriticalSection(&m_csPendingCalls);
		}
		
		// Push result to Lua stack
		if (resultFound)
		{
			// Use shared post-processing which always pushes 2 values (result, error)
			ProcessExternalCallResult(L, syncResult);
			
			// Always return 2 (result and error/nil)
			return 2;
		}
		else
		{
			// Timeout occurred
			lua_pushnil(L);
			lua_pushstring(L, "CALL_TIMEOUT");
			
			// Clean up the pending call since it timed out
			EnterCriticalSection(&m_csPendingCalls);
			std::map<std::string, PendingExternalCall>::iterator pendingIt = m_pendingExternalCalls.find(callId);
			if (pendingIt != m_pendingExternalCalls.end())
			{
				// Clean up callback data if present (should not happen for sync calls, but be safe)
				if (pendingIt->second.pUserData && pendingIt->second.pCallback)
				{
					LuaExternalCallbackData* pCallbackData =
						static_cast<LuaExternalCallbackData*>(pendingIt->second.pUserData);
					if (pCallbackData && pCallbackData->L)
					{
						ClearPrivateEntry(pCallbackData->L, s_szCallbacksKey, pCallbackData->strCallId.c_str());
						delete pCallbackData;
					}
				}
				m_pendingExternalCalls.erase(pendingIt);
			}
			LeaveCriticalSection(&m_csPendingCalls);
			
			std::stringstream timeoutMsg;
			timeoutMsg << "CallExternalFunction - Timeout waiting for response to '" << functionName << "' (ID: " << callId << ")";
			Log(LOG_WARNING, timeoutMsg.str().c_str());
			
			return 2;  // Pushed nil and error message
		}
	}
	else
	{
		// Async call - callback will handle the result later
		// IMPORTANT: We must clean up the Lua stack since we're returning 0
		// The original arguments are still on the stack and need to be removed
		// We have: function_name, arg1, arg2, ..., argN (callback was already removed from count)
		// Total items to pop: numArgs (which includes function name but excludes callback)
		lua_pop(L, numArgs);
	}
	
	// Async call - no values pushed (callback will handle the result)
	return 0;
}

// Handle external call response from the Bridge Service
void CvConnectionService::HandleExternalCallResponse(const char* callId, bool bSuccess, const char* error, const char* data)
{
	if (!callId)
	{
		Log(LOG_ERROR, "HandleExternalCallResponse - Invalid call ID");
		return;
	}
	
	// Look up the pending call
	EnterCriticalSection(&m_csPendingCalls);
	
	std::map<std::string, PendingExternalCall>::iterator it = m_pendingExternalCalls.find(callId);
	if (it == m_pendingExternalCalls.end())
	{
		LeaveCriticalSection(&m_csPendingCalls);
		
		std::stringstream ss;
		ss << "HandleExternalCallResponse - No pending call found for ID: " << callId;
		Log(LOG_WARNING, ss.str().c_str());
		return;
	}
	
	// Get the pending call info
	PendingExternalCall pendingCall = it->second;
	
	// Prepare the result
	ExternalCallResult result;
	result.bSuccess = bSuccess;
	result.strError = error ? error : "";
	result.strData = data ? data : "";
	
	// Log the response
	std::stringstream logMsg;
	logMsg << "HandleExternalCallResponse - Received response for '" << pendingCall.strFunctionName 
	       << "' (ID: " << callId << ", Success: " << (bSuccess ? "true" : "false") << ", Error: " << result.strError << ")";
	Log(LOG_DEBUG, logMsg.str().c_str());
	
	// Check if this is a sync or async call
	if (pendingCall.pCallback)
	{
		// Async call - remove from pending and invoke callback
		m_pendingExternalCalls.erase(it);
		LeaveCriticalSection(&m_csPendingCalls);
		
		// Call the callback outside of critical section
		pendingCall.pCallback(result, pendingCall.pUserData);
	}
	else
	{
		// Sync call - store the result for the waiting thread
		m_syncCallResults[callId] = result;
		m_pendingExternalCalls.erase(it);
		LeaveCriticalSection(&m_csPendingCalls);
	}
}

// Helper function to validate external call parameters and state
bool CvConnectionService::ValidateExternalCall(const char* functionName, ExternalCallResult& result)
{
	// Check if service is initialized and connected
	if (!m_bInitialized || !m_bClientConnected)
	{
		result.bSuccess = false;
		result.strError = "DLL_DISCONNECTED";
		Log(LOG_WARNING, "ValidateExternalCall - Service not connected");
		return false;
	}
	
	// Check if function is registered
	EnterCriticalSection(&m_csExternalFunctions);
	std::map<std::string, ExternalFunctionInfo>::iterator it = m_externalFunctions.find(functionName);
	bool bRegistered = (it != m_externalFunctions.end() && it->second.bRegistered);
	LeaveCriticalSection(&m_csExternalFunctions);
	
	if (!bRegistered)
	{
		std::stringstream ss;
		result.bSuccess = false;
		result.strError = "INVALID_FUNCTION";
		ss << "External function '" << functionName << "' is not registered";
		Log(LOG_WARNING, result.strError.c_str());
		return false;
	}
	
	return true;
}

// Shared post-processing function for external call results
// IMPORTANT: This function ALWAYS pushes exactly 2 values to the Lua stack:
// 1. Result value (or nil on error)
// 2. Error message (or nil on success)
void CvConnectionService::ProcessExternalCallResult(lua_State* L, const ExternalCallResult& result)
{
	if (result.bSuccess)
	{
		// Parse JSON result and push to Lua
		if (!result.strData.empty())
		{
			DynamicJsonDocument doc(8192);
			DeserializationError error = deserializeJson(doc, result.strData,
				DeserializationOption::NestingLimit(s_iJsonNestingLimit));
			
			if (!error)
			{
				// Convert JSON to Lua value - push result and nil (no error)
				ConvertJsonToLuaValue(L, doc.as<JsonVariant>());
				lua_pushnil(L);  // No error
			}
			else
			{
				// JSON parsing failed - push nil and error message
				lua_pushnil(L);
				lua_pushstring(L, "SERIALIZATION_ERROR");
				std::stringstream errorMsg;
				errorMsg << "Failed to parse JSON result: " << error.c_str();
			}
		}
		else
		{
			// No data, push nil result and nil error
			lua_pushnil(L);
			lua_pushnil(L);  // No error
		}
	}
	else
	{
		// Call failed, push nil and error message
		lua_pushnil(L);
		lua_pushstring(L, result.strError.c_str());
	}
}

// Vox Deorum: Add a player to the paused players list
void CvConnectionService::AddPausedPlayer(int iPlayerID)
{
	EnterCriticalSection(&m_csPausedPlayers);
	m_pausedPlayers.insert(iPlayerID);
	LeaveCriticalSection(&m_csPausedPlayers);

	std::stringstream ss;
	ss << "AddPausedPlayer - Player " << iPlayerID << " added to paused list";
	Log(LOG_DEBUG, ss.str().c_str());
}

// Vox Deorum: Remove a player from the paused players list
void CvConnectionService::RemovePausedPlayer(int iPlayerID)
{
	EnterCriticalSection(&m_csPausedPlayers);
	m_pausedPlayers.erase(iPlayerID);
	LeaveCriticalSection(&m_csPausedPlayers);

	std::stringstream ss;
	ss << "RemovePausedPlayer - Player " << iPlayerID << " removed from paused list";
	Log(LOG_DEBUG, ss.str().c_str());
}

// Vox Deorum: Clear all paused players
void CvConnectionService::ClearPausedPlayers()
{
	EnterCriticalSection(&m_csPausedPlayers);
	m_pausedPlayers.clear();
	LeaveCriticalSection(&m_csPausedPlayers);

	Log(LOG_DEBUG, "ClearPausedPlayers - All players removed from paused list");
}

// Check the player's own pause even when the game is processing another player's turn.
bool CvConnectionService::IsPlayerPaused(int iPlayerID)
{
	if (!m_bInitialized || !m_bClientConnected)
		return false;

	EnterCriticalSection(&m_csPausedPlayers);
	const bool bPaused = m_pausedPlayers.count(iPlayerID) != 0;
	LeaveCriticalSection(&m_csPausedPlayers);
	return bPaused;
}

// Check if game core should be paused
bool CvConnectionService::ShouldPauseGameCore()
{
	// Double-check we're still initialized and connected
	if (!m_bInitialized || !m_bClientConnected) return false;
	
	// First check if there are any paused players
	EnterCriticalSection(const_cast<CRITICAL_SECTION*>(&m_csPausedPlayers));
	if (m_pausedPlayers.empty())
	{
		LeaveCriticalSection(const_cast<CRITICAL_SECTION*>(&m_csPausedPlayers));
		return false;
	}

	// Check all players who are currently active (handles both regular and simultaneous turns)
	for (int iPlayer = 0; iPlayer < MAX_MAJOR_CIVS; iPlayer++)
	{
		CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
		if (player.isAlive() && player.isTurnActive())
		{
			// Check if this active player is in the paused players list
			if (m_pausedPlayers.find(iPlayer) != m_pausedPlayers.end())
			{
				LeaveCriticalSection(const_cast<CRITICAL_SECTION*>(&m_csPausedPlayers));
				return true;  // Should pause
			}
		}
	}

	LeaveCriticalSection(const_cast<CRITICAL_SECTION*>(&m_csPausedPlayers));

	// Vox Deorum: AI turn cooldown — 5s delay between sequential AI turns in production mode
	if (m_bAICooldownActive)
	{
		DWORD elapsed = GetTickCount() - m_dwLastAITurnDeactivatedTime;
		if (elapsed >= AI_TURN_COOLDOWN_MS)
		{
			m_bAICooldownActive = false;
		}
		else
		{
			// Only block if there's an active non-human player
			for (int i = 0; i < MAX_MAJOR_CIVS; i++)
			{
				CvPlayer& player = GET_PLAYER((PlayerTypes)i);
				if (player.isAlive() && player.isTurnActive() && !player.isHuman())
					return true;  // Active AI during cooldown - pause
			}
			// No active AI (e.g., last AI finished, human turn next) - cancel cooldown
			m_bAICooldownActive = false;
		}
	}

	return false;  // No need to pause
}

// Vox Deorum: Called when a non-human player's turn is deactivated
void CvConnectionService::OnAITurnDeactivated()
{
	if (!m_bProductionMode) return;  // Only in production mode

	m_dwLastAITurnDeactivatedTime = GetTickCount();
	m_bAICooldownActive = true;
	Log(LOG_DEBUG, "OnAITurnDeactivated - AI turn cooldown started (5s)");
}

// Vox Deorum: Set production mode (called via IPC from bridge service)
void CvConnectionService::SetProductionMode(bool bEnabled)
{
	m_bProductionMode = bEnabled;
	if (!bEnabled)
		m_bAICooldownActive = false;  // Cancel active cooldown when leaving production mode

	Log(LOG_INFO, bEnabled ? "SetProductionMode - Production mode enabled" : "SetProductionMode - Production mode disabled");
}
