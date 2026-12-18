/*	-------------------------------------------------------------------------------------------------------
	© 1991-2012 Take-Two Interactive Software and its subsidiaries.  Developed by Firaxis Games.  
	Sid Meier's Civilization V, Civ, Civilization, 2K Games, Firaxis Games, Take-Two Interactive Software 
	and their respective logos are all trademarks of Take-Two interactive Software, Inc.  
	All other marks and trademarks are the property of their respective owners.  
	All rights reserved. 
	------------------------------------------------------------------------------------------------------- */
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//!	 \file		CvLuaSupport.cpp
//!  \brief     Private implementation of the Gamecore Lua framework.
//!
//!		This file includes methods for registering game data w/ Lua.
//!
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
#include "CvGameCoreDLLPCH.h"
#include "../CvGameCoreDLLPCH.h"
#include "../CustomMods.h"
#include "ICvDLLScriptSystem.h"
#include "CvLuaSupport.h"
#include "!CvLuaApi.h"
//#include "CvLuaGameInfo.h"
//#include "!CvLuaApiExec.h"
#include "!CvScriptingUID.h"
#include "!VpScriptingSupport.h"
// Vox Deorum: Local gameplay Lua owns its player and team arrays.
#include "CvLuaPlayer.h"
#include "CvLuaTeam.h"

#include "../CvConnectionService.h"

#pragma warning(disable:4800 ) //forcing value to bool 'true' or 'false'

namespace ScriptingSupport {
	
	ScriptingRegistryEntryCookie* gNext;
	
	ScriptingRegistryEntryCookie::ScriptingRegistryEntryCookie(const char* name,RegisterFunction func) : name(name), func(func), next(gNext) {
		gNext = this;
	}
	void registerApi(ScriptingApiCollection* coll) {
		for(ScriptingRegistryEntryCookie* it = gNext; it; it=it->next)
			it->func(coll);
	}
}


namespace UIDSystem {

	namespace {
		static const size_t PAGE_BITS = 16;
		static const size_t PAGE_NUM_RECORDS = 1 << PAGE_BITS;
		static const size_t INDEX_IN_PAGE_BITMASK = PAGE_NUM_RECORDS-1;
		static const size_t MAX_PAGES = 1 << (INDEX_BITS - PAGE_BITS);
		static const index_t MAX_INDEX = (index_t)INDEX_BITMASK;
		
		struct RecordPage { UID_RECORD data[PAGE_NUM_RECORDS]; };
		
		// Pages are allocated once and never move, so reading a record needs no lock:
		// a page pointer is always written before high_index is raised past it.
		// No constructor on purpose: the members are zero-initialized before any dynamic
		// initialization, so objects with static storage in other TUs can acquire UIDs safely.
		static struct PageTable {
			RecordPage* pages[MAX_PAGES];
			volatile index_t high_index;
			bool deleted;
			~PageTable() {
				deleted = true;
				for (size_t i = 0; i < MAX_PAGES; ++i) { delete pages[i]; pages[i] = NULL; }
			}
		} page_table;
		
		static serial_t serial_number = 0;
		static index_t unused_chain_start_index = 0;
		
		static ttag_t tag_counter = 0;
		
		UID_RECORD& idxToRecUnsafe(index_t index) { --index; return page_table.pages[index>>PAGE_BITS]->data[index&INDEX_IN_PAGE_BITMASK]; }
	}

	bool isShutdown() { return page_table.deleted; }
	
	const UID_RECORD* getRecordFromIndex(index_t index) {
		return (index && index <= page_table.high_index && !page_table.deleted) ? &idxToRecUnsafe(index) : NULL;
	}
	
	void* validObject(uid_t uid) {
		const UID_RECORD* rec = getRecordFromIndex((index_t)(uid&INDEX_BITMASK));
		return (rec && (*rec)==uid) ? rec->obj : NULL ;
	}
	
	void UIDObjectBase::syncRegisterType(ttag_t* tag, const char* name)
	{
		DLLLOCK_BEGIN();
		if(tag && !(*tag))
		{
			ASSERT(tag_counter != (ttag_t)-1, "UIDSystem: out of type tags");
			*tag = ++tag_counter;
		}
		DLLLOCK_END();
	}

	void UIDObjectBase::syncAcquireUID(UID_RECORD** rec, void* obj, ttag_t type_tag)
	{
		if (page_table.deleted) {*rec = NULL; return;}
		
		DLLLOCK_BEGIN();
		
		index_t index = 0;
		if (unused_chain_start_index)
		{
			index = unused_chain_start_index;
			*rec = &idxToRecUnsafe(index);
			unused_chain_start_index = (**rec).index();
		}
		else
		{
			index = page_table.high_index + 1;
			if (index > MAX_INDEX)
			{
				ASSERT(false, "UIDSystem: out of UID records");
				*rec = NULL;
				return;
			}
			RecordPage*& page = page_table.pages[(index-1) >> PAGE_BITS];
			if (!page) { page = new RecordPage; }
			*rec = &idxToRecUnsafe(index);
			// Make sure the page pointer is visible before readers can see the new high_index.
			MemoryBarrier();
			page_table.high_index = index;
		}
		UID_RECORD& record = **rec;
		record.obj = obj;
		record.setIndex(index);
		record.setTypeTag(type_tag);
		record.setSerial(++serial_number);
		
		DLLLOCK_END();
	}

	void UIDObjectBase::syncReleaseUID(UID_RECORD** rec)
	{
		if (!rec || !(*rec)) return;
		if (page_table.deleted) {*rec = NULL; return;}
		
		DLLLOCK_BEGIN();
		
		UID_RECORD& record = **rec;
		*rec = NULL;
		index_t index = unused_chain_start_index;
		unused_chain_start_index = record.index();
		record.invalidate(index);
		
		DLLLOCK_END();
		
		// Static objects are destroyed after DllMain has cleared gDLL (the support positions of the tactical AI hold plots).
		if (!gDLL) return;
		
		ICvEngineScriptSystem1* pkScriptSystem = gDLL->GetScriptSystem();
		if(pkScriptSystem)
		{
			CvLuaArgsHandle args;
			bool bResult = false;
			LuaSupport::CallHook(pkScriptSystem, "INVALIDATE_OBJECT_SYNC", args.get(), bResult);
		}
		
	}
}

//---------------------------//
// Implement luaVp functions //
//---------------------------//

namespace LuaSupport { namespace LuaVp {

	static int protectedWrapperAux( lua_State* L ) {
		try {
			const int args = lua_gettop(L);
			
			lua_pushvalue(L, lua_upvalueindex(1));
			for( int i = 1 ; i <= args ; ++i ) lua_pushvalue(L,i);
			const int errcode = lua_pcall(L,args,LUA_MULTRET,0);
			if( errcode == 0 ) return lua_gettop(L)-args;
			//TODO: Generate helpfull info on what went wrong using saved args and dbg_help/hint upvals
			lua_error(L); // Re-Throw 
		} catch (...) {}
		luaL_error(L,"A c++ exception was raised while executing lua!"); //This really shouldn't happen!
	}

	void luaVp_pushcclosure(lua_State* L, lua_CFunction func, int orig_upvals, lua_CVoidFunc dbg_help, const char* hint) {
		lua_pushcclosure_unsafe(L,func,orig_upvals);
		int upvals = 1 ;
		if( dbg_help ) { 
			lua_pushlightuserdata(L,(void*)dbg_help); ++upvals;
			if( hint ) { lua_pushstring(L,hint); ++upvals; }
		}
		lua_pushcclosure_unsafe(L,&protectedWrapperAux,upvals);
	}



	namespace {
		
		void pushInternalsTable(lua_State* L) { 
			lua_pushvalue(L, LUA_REGISTRYINDEX);
			lua_getfield(L,-1,"vpdllinternals");
			if( !lua_istable(L,-1) ) {
				lua_pop(L,1);
				lua_createtable(L,0,0);
				lua_pushvalue(L,-1);
				lua_setfield(L,-3,"vpdllinternals");
				lua_createtable(L,1000,0); // uidtable = newtable(1000,0)
				lua_rawseti(L,-2,1); // vpdllinternals[1] = uidtable
			}
			lua_replace(L,-2);
			return;
		}
		
		void pushCreateInternalTypeTable(lua_State* L,uid_ttag_t typeTag,const char* hint) {
			pushInternalsTable(L);
			lua_newtable(L);
			luaEx_pushtag(L,typeTag);
			lua_pushvalue(L,-2);
			lua_settable(L,-4);
			lua_replace(L,-2);
			if(hint) { luaEx_quickset(L,-1,"__hint",hint); }
		}
		
		void pushInternalTypeTable(lua_State* L,uid_ttag_t typeTag) {
			pushInternalsTable(L);
			luaEx_pushtag(L,typeTag);
			lua_rawget(L,-2);
			lua_replace(L,-2);
		}
		
		void pushUIDTable(lua_State* L) {
			pushInternalsTable(L);
			lua_rawgeti(L,-1,1);
			lua_replace(L,-2);
		}
		
		int fCFunctionExec(lua_State* L) {
			lua_CFunction f = (lua_CFunction)lua_touserdata(L,1);
			if(f) { lua_pop(L,1); f(L); return 0; }
			luaL_error(L,"??? - LuaSupport::LuaPCall");
		}
		
		int fCVoidFuncExec(lua_State* L) {
			lua_CVoidFunc f = (lua_CVoidFunc)lua_touserdata(L,1);
			if(f) { lua_pop(L,1); f(L); return 0; }
			luaL_error(L,"??? - LuaSupport::LuaPCall");
		}
		
		void handleCPCallError(lua_State*) { //TODO: ???
			ASSERT(true,"lua function failed!");
		}
	}

	int luaVp_pcall(lua_State* L, lua_CFunction f) {
		int code = lua_cpcall(L,fCFunctionExec,(void*)f) ;
		if( code!=0 ) handleCPCallError(L);
		return code ;
	}

	int luaVp_pcall(lua_State* L,lua_CVoidFunc f) {
		int code = lua_cpcall(L,fCVoidFuncExec,(void*)f) ;
		if( code!=0 ) handleCPCallError(L);
		return code ;
	}

	void luaVp_registerMetatable(lua_State* L, uid_ttag_t typeTag, const char* hint) {
		// [functable]
		pushCreateInternalTypeTable(L,typeTag,hint);
		lua_createtable(L,0,2);
		lua_pushvalue(L,-3);
		lua_setfield(L,-2,"__index");
		lua_pushboolean(L,false);
		lua_setfield(L,-2,"__metatable");
		lua_setfield(L,-2,"__meta");
		lua_pop(L,2);
	}

	void luaVp_applyMetatable(lua_State* L, int idx, uid_ttag_t typeTag) {
		lua_pushvalue(L,idx);
		pushInternalTypeTable(L,typeTag);
		lua_getfield(L,-1,"__meta");
		lua_setmetatable(L,-3);
		lua_pop(L,2);
	}

	void* luaVp_pushCreateUIDObject(lua_State* L, size_t size, uid_index_t index, uid_ttag_t opt_metatable_hint) {
		pushUIDTable(L);
		void* ret = lua_newuserdata(L,size);
		luaVp_applyMetatable(L,-1,opt_metatable_hint);
		lua_pushvalue(L,-1);
		lua_rawseti(L,-3,static_cast<int>(index));
		lua_replace(L,-2);
		return ret;
	}

	void* luaVp_tryPushUIDObject(lua_State* L, uid_index_t index) {
		pushUIDTable(L);
		lua_rawgeti(L,-1,static_cast<int>(index));
		if( void* ret = lua_touserdata(L,-1) ) { lua_replace(L,-2); return ret; }
		lua_pop(L,2);
		return NULL;
	}

}}


//----------------------------------//
// Implement Lua::Support functions //
//----------------------------------//
namespace LuaSupport {
	// Vox Deorum: preserve lua_tointeger coercion for missing and nonnumeric arguments.
	int ToGameInt(lua_State* L, int index)
	{
		const lua_Integer value = lua_tointeger(L, index);
		if (value < INT_MIN || value > INT_MAX)
			return luaL_error(L, "Game integer out of range");
		return static_cast<int>(value);
	}

	// Anyonymous namespace for helper functions 
	namespace {
		struct LuaScriptingContext : ScriptingContext {
				virtual void notifyDatabaseCached() {
					LuaSupport::NotifyDatabaseCached();
				}
				virtual void notifyGamecoreDllUnload(bool processExit) {
					LuaSupport::NotifyDllUnload(processExit);
				}
		};
		LuaScriptingContext LUACONTEXT;
		//ScriptingContextHandle* LUACONTEXT_HANDLE = ScriptingSupport::registerContext(&LUACONTEXT);
		
		
		// Writes the API straight into L's globals while it is registered. Every object's table stays on L's stack
		// (Object::tableid) until the collection is destroyed, which restores L's stack.
		struct LuaScriptingCollection : ScriptingApiCollection {
			lua_State* L;
			int prev_top;
			LuaScriptingCollection(lua_State* L) : L(L), prev_top(lua_gettop(L)) {}
			
			struct Object : ScriptingApiCollection::Object, ScriptingApiCollection::Array {
				int tableid;
				lua_State* L;
				
				Object(int tableid, lua_State* L) : tableid(tableid), L(L) {}
				
				virtual void registerFunction( const char* name, functionType func ) {
					lua_pushcclosure(L,func,0);
					lua_setfield(L,tableid,name);
				}
				virtual void registerFunctionWithAux( const char* name, functionType func, functionType aux ) {
					lua_pushcclosure(L,aux,0);
					lua_pushcclosure(L,func,1);
					lua_setfield(L,tableid,name);
				}
				virtual void namedValue( const char* name, const char* val ) { luaEx_quickset(L,tableid,name,val); }
				virtual void namedValue( const char* name, int val ) { luaEx_quickset(L,tableid,name,val); }
				virtual void namedValue( const char* name, bool val ) { luaEx_quickset(L,tableid,name,val); }
				
				template<class T>
				void arrset( size_t row, const char* col, T val ) {
					lua_rawgeti(L,tableid,static_cast<int>(row));
					if(lua_isnil(L,-1))
					{
						lua_pop(L,1);
						lua_createtable(L,0,0);
						lua_pushvalue(L,-1);
						lua_rawseti(L,tableid,static_cast<int>(row));
					}
					luaEx_quickset(L,-1,col,val);
					lua_pop(L,1);
				}
				
				virtual void setVal( size_t row, const char* col, const char* val ) { if(!val) return; arrset(row,col,val); }
				virtual void setVal( size_t row, const char* col, int val ) { arrset(row,col,val); }
				virtual void setVal( size_t row, const char* col, bool val ) { arrset(row,col,val); }
			};
			
			std::list<Object> objlist;
			
			Object& getobj( const char* name, int rows_hint = 0 ) {
				// one slot stays for the table; the Object functions need up to 3 more on top
				luaL_checkstack(L,4,"LuaScriptingCollection: too many objects");
				lua_createtable(L,rows_hint,0);
				lua_pushvalue(L,-1);
				lua_setglobal(L,name);
				
				objlist.push_back(Object(lua_gettop(L),L));
				return objlist.back();
			}
			
			virtual Object& addUtility( const char* name ) { return getobj(name); }
			virtual Object& addGamecoreUtility( const char* name ) { return getobj(name); }
			//negative rows are UB
			virtual Array& addGamecoreArray( const char* name, int rows_hint ) { return getobj(name,rows_hint); }
			virtual Object& addGamecoreType( const char* name, uid_ttag_t type_tag ) {
				Object& gctype = getobj(name);
				
				lua_getglobal(L,"LuaTypes");
				if( lua_isnil(L,-1) ) {
					lua_pop(L,1);
					lua_createtable(L,0,0);
					lua_pushvalue(L,-1);
					lua_setglobal(L,"LuaTypes");
				}
				lua_pushvalue(L,gctype.tableid);
				lua_setfield(L,-2,name);
				lua_pop(L,1);
				
				lua_pushvalue(L,gctype.tableid);
				luaVp_registerMetatable(L,type_tag,name);
				
				return gctype;
			}
			
			~LuaScriptingCollection() { lua_settop(L,prev_top); }
			
		};
		
		void DoRegisterScriptDataNew(lua_State* L) {
			LuaScriptingCollection coll(L);
			ScriptingSupport::registerApi(&coll);
		}
		
		//-------------------------------------------------------------------------------------------------//
		
		void RegisterSupportStuff(lua_State* L) {}
		
		bool skipGamecoreCreation = false ;
		lua_State* supportState = NULL ;

		void executeSupportEvent(const char* event) {
			lua_getglobal(supportState,"_eventfunc");
			lua_pushstring(supportState,event);
			lua_pcall(supportState,1,0,0);
		}
		

		void DoRegisterScriptData(lua_State* L)
		{
			DoRegisterScriptDataNew(L);
			executeSupportEvent("gc_post");
		}
	}

	void NotifyDatabaseCached() {
		if( supportState == NULL ) {
			ICvEngineScriptSystem1* sys = gDLL->GetScriptSystem();
			skipGamecoreCreation = true;
			supportState = sys->CreateLuaThread("!VPDLL");
			skipGamecoreCreation = false;
			RegisterSupportStuff(supportState); 
			RunScript(supportState,"GamecoreInit.lua");
		}
		executeSupportEvent("gc_reset");
	}

	void NotifyDllUnload(bool bProcessExit) {
		// At process exit the EXE has already closed Lua: supportState is freed memory by then.
		if( bProcessExit || supportState == NULL ) return;
		executeSupportEvent("shutdown"); // engine's FreeLuaThread seems to not work at this point. Tell our lua context to manually clean up!
	}

	void LuaPCall(lua_State* L,lua_CFunction f) { luaVp_pcall(L,f); }
	void LuaPCall(lua_State* L,lua_CVoidFunc f) { luaVp_pcall(L,f); }

	// Vox Deorum: A local gameplay VM needs the DLL API without the engine's gc_post.
	int RegisterGameplayData(lua_State* L)
	{
		lua_settop(L, 0); // Discard lua_cpcall user data before registration.
		DoRegisterScriptDataNew(L);
		// GamecorePostProcess.lua builds these arrays only in the engine's VM.
		lua_createtable(L, MAX_PLAYERS, 0);
		for (int i = 0; i < MAX_PLAYERS; ++i)
		{
			CvLuaPlayer::Push(L, &GET_PLAYER((PlayerTypes)i));
			lua_rawseti(L, -2, i);
		}
		lua_setglobal(L, "Players");
		lua_createtable(L, MAX_TEAMS, 0);
		for (int i = 0; i < MAX_TEAMS; ++i)
		{
			CvLuaTeam::Push(L, &GET_TEAM((TeamTypes)i));
			lua_rawseti(L, -2, i);
		}
		lua_setglobal(L, "Teams");

		const char* required[] = { "Game", "Map", "GameInfo", "DB", "Locale", "UI" };
		for (size_t i = 0; i < sizeof(required) / sizeof(required[0]); ++i)
		{
			lua_getglobal(L, required[i]);
			if (!lua_istable(L, -1))
				return luaL_error(L, "Missing gameplay table %s", required[i]);
			lua_pop(L, 1);
		}
		return 0;
	}

	void RegisterScriptData( lua_State* L ) { if( !skipGamecoreCreation ) DoRegisterScriptData(L); }
	void RunScript(lua_State* L, const char* script) { gDLL->GetScriptSystem()->LoadFile(L,script); }


	namespace
	{
		struct DeferredHookArg
		{
			ICvEngineScriptSystemArgs1::ArgType eType;
			int iValue;
			float fValue;
			bool bValue;
			std::string strValue;
			DeferredHookArg() : eType(ICvEngineScriptSystemArgs1::ARGTYPE_NONE), iValue(0), fValue(0.f), bValue(false) {}
		};
		struct DeferredHook
		{
			std::string strName;
			std::vector<DeferredHookArg> vArgs;
		};
		// Vox Deorum: only the outer scope owns a queue. Other threads dispatch normally.
		typedef std::vector<DeferredHook> DeferredHooks;
		static __declspec(thread) DeferredHooks* s_pDeferredHooks = NULL;

		// Copies a hook's arguments for later. Anything that cannot be read back
		// exactly is not deferred: the hook then runs at once, as before.
		bool DeferHook(const char* szName, ICvEngineScriptSystemArgs1* args)
		{
			if (!s_pDeferredHooks)
				return false;
			DeferredHook kHook;
			kHook.strName = szName;
			const unsigned int uiCount = args ? args->Count() : 0;
			// The engine's argument indices may start at 0 or 1; detect which.
			const unsigned int uiFirst = (uiCount > 0 && args->GetType(0) == ICvEngineScriptSystemArgs1::ARGTYPE_NONE) ? 1 : 0;
			for (unsigned int i = 0; i < uiCount; ++i)
			{
				DeferredHookArg kArg;
				kArg.eType = args->GetType(uiFirst + i);
				bool bRead = true;
				switch (kArg.eType)
				{
				case ICvEngineScriptSystemArgs1::ARGTYPE_NULL:
					break;
				case ICvEngineScriptSystemArgs1::ARGTYPE_BOOL:
					bRead = args->GetBool(uiFirst + i, kArg.bValue);
					break;
				case ICvEngineScriptSystemArgs1::ARGTYPE_INT:
					bRead = args->GetInt(uiFirst + i, kArg.iValue);
					break;
				case ICvEngineScriptSystemArgs1::ARGTYPE_FLOAT:
					bRead = args->GetFloat(uiFirst + i, kArg.fValue);
					break;
				case ICvEngineScriptSystemArgs1::ARGTYPE_STRING:
				{
					char* szValue = NULL;
					bRead = args->GetString(uiFirst + i, szValue) && szValue;
					if (bRead)
						kArg.strValue = szValue;
					break;
				}
				default:
					bRead = false;
				}
				if (!bRead)
				{
					return false;
				}
				kHook.vArgs.push_back(kArg);
			}
			s_pDeferredHooks->push_back(kHook);
			return true;
		}
	}

	DeferredHookScope::DeferredHookScope() : m_bActive(!s_pDeferredHooks)
	{
		if (m_bActive)
			s_pDeferredHooks = new DeferredHooks;
	}

	DeferredHookScope::~DeferredHookScope()
	{
		Flush();
	}

	void DeferredHookScope::Flush()
	{
		if (!m_bActive)
			return;
		m_bActive = false;
		DeferredHooks vHooks;
		vHooks.swap(*s_pDeferredHooks);
		delete s_pDeferredHooks;
		s_pDeferredHooks = NULL;
		ICvEngineScriptSystem1* pkScriptSystem = gDLL->GetScriptSystem();
		if (!pkScriptSystem)
			return;
		for (size_t iHook = 0; iHook < vHooks.size(); ++iHook)
		{
			const DeferredHook& kHook = vHooks[iHook];
			CvLuaArgsHandle args;
			for (size_t i = 0; i < kHook.vArgs.size(); ++i)
			{
				const DeferredHookArg& kArg = kHook.vArgs[i];
				switch (kArg.eType)
				{
				case ICvEngineScriptSystemArgs1::ARGTYPE_BOOL: args->Push(kArg.bValue); break;
				case ICvEngineScriptSystemArgs1::ARGTYPE_INT: args->Push(kArg.iValue); break;
				case ICvEngineScriptSystemArgs1::ARGTYPE_FLOAT: args->Push(kArg.fValue); break;
				case ICvEngineScriptSystemArgs1::ARGTYPE_STRING: args->Push(kArg.strValue.c_str(), kArg.strValue.size()); break;
				default: args->PushNULL(); break;
				}
			}
			bool bResult = false;
			LuaSupport::CallHook(pkScriptSystem, kHook.strName.c_str(), args.get(), bResult);
		}
	}

	//------------------------------------------------------------------------------
	bool CallHook(ICvEngineScriptSystem1* pkScriptSystem, const char* szName, ICvEngineScriptSystemArgs1* args, bool& value)
	{
		// Vox Deorum: bridge callbacks can also release the lock. Forward once on flush.
		if ((!MOD_API_DISABLE_LUA_HOOKS || MOD_IPC_CHANNEL) && DeferHook(szName, args))
			return false;

		// Vox Deorum: Forward the event to the Bridge Service (non-blocking)
		// This happens before the Lua hook to ensure we capture all events
		if (MOD_IPC_CHANNEL) {
			CvConnectionService::GetInstance().ForwardGameEvent(szName, args);
		}

		if (MOD_API_DISABLE_LUA_HOOKS)
			return false;

		// Must release our lock so that if the main thread has the Lua lock and is waiting for the Game Core lock, we don't freeze
		bool bHadLock = gDLL->HasGameCoreLock();
#if defined(VP64_SPEED_TRADE)
		if (bHadLock)
			VP64Trade::LockYield(); // the trade package (ticket 4808): another thread may change game state while we wait
#endif
		if(bHadLock)
			gDLL->ReleaseGameCoreLock();
		bool bResult = pkScriptSystem->CallHook(szName, args, value);
		if(bHadLock)
			gDLL->GetGameCoreLock();
		return bResult;
	}

	//------------------------------------------------------------------------------
	bool CallTestAll(ICvEngineScriptSystem1* pkScriptSystem, const char* szName, ICvEngineScriptSystemArgs1* args, bool& value)
	{
		if (MOD_API_DISABLE_LUA_HOOKS)
			return false;

		// Must release our lock so that if the main thread has the Lua lock and is waiting for the Game Core lock, we don't freeze
		bool bHadLock = gDLL->HasGameCoreLock();
#if defined(VP64_SPEED_TRADE)
		if (bHadLock)
			VP64Trade::LockYield(); // the trade package (ticket 4808): another thread may change game state while we wait
#endif
		if(bHadLock)
			gDLL->ReleaseGameCoreLock();
		bool bResult = pkScriptSystem->CallTestAll(szName, args, value);
		if(bHadLock)
			gDLL->GetGameCoreLock();
		return bResult;
	}

	//------------------------------------------------------------------------------
	bool CallTestAny(ICvEngineScriptSystem1* pkScriptSystem, const char* szName, ICvEngineScriptSystemArgs1* args, bool& value)
	{
		if (MOD_API_DISABLE_LUA_HOOKS)
			return false;

		// Must release our lock so that if the main thread has the Lua lock and is waiting for the Game Core lock, we don't freeze
		bool bHadLock = gDLL->HasGameCoreLock();
#if defined(VP64_SPEED_TRADE)
		if (bHadLock)
			VP64Trade::LockYield(); // the trade package (ticket 4808): another thread may change game state while we wait
#endif
		if(bHadLock)
			gDLL->ReleaseGameCoreLock();
		bool bResult = pkScriptSystem->CallTestAny(szName, args, value);
		if(bHadLock)
			gDLL->GetGameCoreLock();
		return bResult;
	}

	//------------------------------------------------------------------------------
	bool CallAccumulator(_In_ ICvEngineScriptSystem1* pkScriptSystem, _In_z_ const char* szName, _In_opt_ ICvEngineScriptSystemArgs1* args, int& value)
	{
		if (MOD_API_DISABLE_LUA_HOOKS)
			return false;

		// Must release our lock so that if the main thread has the Lua lock and is waiting for the Game Core lock, we don't freeze
		bool bHadLock = gDLL->HasGameCoreLock();
#if defined(VP64_SPEED_TRADE)
		if (bHadLock)
			VP64Trade::LockYield(); // the trade package (ticket 4808): another thread may change game state while we wait
#endif
		if(bHadLock)
			gDLL->ReleaseGameCoreLock();
		bool bResult = pkScriptSystem->CallAccumulator(szName, args, value);
		if(bHadLock)
			gDLL->GetGameCoreLock();
		return bResult;
	}

	//------------------------------------------------------------------------------
	bool CallAccumulator(_In_ ICvEngineScriptSystem1* pkScriptSystem, _In_z_ const char* szName, _In_opt_ ICvEngineScriptSystemArgs1* args, float& value)
	{
		if (MOD_API_DISABLE_LUA_HOOKS)
			return false;

		// Must release our lock so that if the main thread has the Lua lock and is waiting for the Game Core lock, we don't freeze
		bool bHadLock = gDLL->HasGameCoreLock();
#if defined(VP64_SPEED_TRADE)
		if (bHadLock)
			VP64Trade::LockYield(); // the trade package (ticket 4808): another thread may change game state while we wait
#endif
		if(bHadLock)
			gDLL->ReleaseGameCoreLock();
		bool bResult = pkScriptSystem->CallAccumulator(szName, args, value);
		if(bHadLock)
			gDLL->GetGameCoreLock();
		return bResult;
	}

	//------------------------------------------------------------------------------
}