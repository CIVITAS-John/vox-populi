// Map script metadata scan for --build-database (vd-1832).
//
// The config key map_scripts names a UTF-8 list of game-relative Assets\ Lua paths, one per line in scan order. Each
// script runs in its own fresh Lua state with the server's VFS includes and engine tables, then GetMapScriptInfo is
// read without generating a map. Helpers without that function are skipped. The four map tables are replaced in one
// transaction after every script has been scanned, so a missing input or scan failure leaves the database untouched.
#include "srv_common.h"
#include <memory>
#include <sstream>
#include <stdio.h>

namespace
{
	struct Value
	{
		enum Type { NIL, INT, REAL, TEXT } type;
		int i;
		double d;
		std::string s;
		Value() : type(NIL), i(0), d(0.0) {}
		static Value Int(int n)
		{
			Value v;
			v.type = INT;
			v.i = n;
			return v;
		}
		static Value Real(double x)
		{
			Value v;
			v.type = REAL;
			v.d = x;
			return v;
		}
		static Value Text(const std::string& text)
		{
			Value v;
			v.type = TEXT;
			v.s = text;
			return v;
		}
	};

	struct OptionValueRow
	{
		Value name;
		Value description;
	};

	struct OptionRow
	{
		std::string optionId;
		Value name;
		Value description;
		Value readOnly;
		Value hidden;
		Value defaultValue;
		Value sortPriority;
		std::vector<OptionValueRow> values;
	};

	struct ScriptRow
	{
		std::string fileName;
		Value name;
		Value description;
		Value isAdvancedMap;
		Value supportsSinglePlayer;
		Value supportsMultiplayer;
		Value defaultCityStates;
		Value hidden;
		Value iconIndex;
		Value iconAtlas;
		Value folderType;
		std::vector<OptionRow> options;
		std::string requiredDlc;	// empty: none
	};

	// A string or number at a stack slot as a text Value, accepted like lua_isstring does; anything else is nil.
	Value ReadText(lua_State* L, int index)
	{
		size_t len = 0;
		const char* s = lua_tolstring(L, index, &len);
		return s ? Value::Text(std::string(s, len)) : Value();
	}

	// Converts a Lua value at the top of the stack the way desktop's map scan binds it into SQLite.
	Value StackValue(lua_State* L, int index)
	{
		if(lua_type(L, index) == LUA_TBOOLEAN)
			return Value::Int(lua_toboolean(L, index) ? 1 : 0);
		if(lua_type(L, index) == LUA_TNUMBER)
		{
			const lua_Number d = lua_tonumber(L, index);
			if((lua_Number)(int)d == d)
				return Value::Int((int)d);
			return Value::Real((double)d);
		}
		if(lua_type(L, index) == LUA_TSTRING)
			return ReadText(L, index);
		return Value();
	}

	// Reads one named field from a Lua table (nil, booleans, integral/real numbers and strings); nil gives the fallback.
	Value ReadField(lua_State* L, int table, const char* field, const Value& fallback = Value())
	{
		lua_getfield(L, table, field);
		const Value v = StackValue(L, -1);
		lua_pop(L, 1);
		return v.type == Value::NIL ? fallback : v;
	}

	// Checks that a path is game-relative, under Assets\, ends in .lua, has no drive/traversal/ADS segments.
	bool NormalizeMapPath(const std::string& raw, std::string& normalized, std::string& why)
	{
		if(!SrvNormalizeGameTreePath(raw, normalized, why))
			return false;
		const std::string path = normalized + "\\";
		const bool bDotFirst = path.compare(0, 2, ".\\") == 0;
		if(!bDotFirst && _strnicmp(path.c_str(), "Assets\\", 7) != 0)
		{
			why = "must be under Assets\\";
			return false;
		}
		if(bDotFirst || path.find("\\\\") != std::string::npos || path.find("\\.\\") != std::string::npos)
		{
			why = "must be a plain game-relative path";
			return false;
		}
		if(normalized.size() < 4 || _stricmp(normalized.c_str() + normalized.size() - 4, ".lua") != 0)
		{
			why = "must be a .lua script";
			return false;
		}
		return true;
	}

	// Reads the UTF-8 map_scripts list file (one game-relative Assets\ Lua path per line, in scan order) and returns the
	// normalized paths, so every entry is checked before any script runs.
	bool ReadMapScriptList(const std::string& listPath, std::vector<std::string>& scripts, std::string& why)
	{
		std::string data;
		if(!VfsReadFile(listPath, data))
		{
			why = "cannot read map_scripts list '" + listPath + "'";
			return false;
		}
		if(data.compare(0, 3, "\xEF\xBB\xBF") == 0)
			data.erase(0, 3);
		std::istringstream lines(data);
		std::string line;
		while(std::getline(lines, line))
		{
			if(!line.empty() && line.back() == '\r')
				line.pop_back();
			if(line.empty())
				continue;
			std::string path;
			if(!NormalizeMapPath(line, path, why))
			{
				why = "invalid map_scripts entry '" + line + "': " + why;
				return false;
			}
			scripts.push_back(path);
		}
		return true;
	}

	// Binds one Value at the given 1-based SQL parameter; nil binds NULL.
	bool BindValue(Database::Results& r, int idx, const Value& v)
	{
		switch(v.type)
		{
		case Value::INT: return r.Bind(idx, v.i);
		case Value::REAL: return r.Bind(idx, v.d);
		case Value::TEXT: return r.Bind(idx, v.s.c_str(), (int)v.s.size(), true);
		default: return r.BindNULL(idx);
		}
	}

	// Scans one map script in an isolated Lua state; bSkipped is true for helpers without GetMapScriptInfo.
	bool ScanScript(Database::Connection& db, const std::string& fileName, ScriptRow& row, bool& bSkipped, std::string& why)
	{
		bSkipped = false;
		const std::string full = std::string(SrvGameDir()) + "\\" + fileName;
		const DWORD attrs = GetFileAttributesA(full.c_str());
		if(attrs == INVALID_FILE_ATTRIBUTES)
		{
			why = "map script not found in staged game tree: " + fileName;
			return false;
		}
		if(attrs & FILE_ATTRIBUTE_DIRECTORY)
		{
			why = "map script is a directory: " + fileName;
			return false;
		}
		const std::unique_ptr<lua_State, void (*)(lua_State*)> state(LuaNewMapScanState(&db, fileName.c_str()), lua_close);
		lua_State* const L = state.get();
		if(!L)
		{
			why = fileName + ": cannot create isolated Lua state";
			return false;
		}
		// Fails with the Lua error on top of the stack, or the fallback text when that is not a string.
		const auto luaError = [&](const char* context, const char* fallback)
		{
			const char* e = lua_tostring(L, -1);
			why = fileName + ": " + context + (e ? e : fallback);
			return false;
		};
		const int loadRc = LuaLoadFileChunk(L, full, fileName);
		if(loadRc == LUA_ERRFILE)
		{
			why = "cannot read map script: " + fileName;
			return false;
		}
		if(loadRc != 0)
			return luaError("", "syntax error");
		if(lua_pcall(L, 0, 0, 0) != 0)
			return luaError("", "runtime error");
		lua_getglobal(L, "GetMapScriptInfo");
		if(lua_isnil(L, -1))
		{
			bSkipped = true;
			return true;
		}
		if(lua_type(L, -1) != LUA_TFUNCTION)
		{
			why = fileName + ": GetMapScriptInfo is not a function";
			return false;
		}
		if(lua_pcall(L, 0, 1, 0) != 0)
			return luaError("GetMapScriptInfo: ", "runtime error");
		if(!lua_istable(L, -1))
		{
			why = fileName + ": GetMapScriptInfo did not return a table";
			return false;
		}
		const int info = lua_gettop(L);
		row.fileName = fileName;
		row.name = ReadField(L, info, "Name");
		row.description = ReadField(L, info, "Description");
		row.isAdvancedMap = ReadField(L, info, "IsAdvancedMap", Value::Int(1));
		row.supportsSinglePlayer = ReadField(L, info, "SupportsSinglePlayer", Value::Int(1));
		row.supportsMultiplayer = ReadField(L, info, "SupportsMultiplayer", Value::Int(1));
		row.defaultCityStates = ReadField(L, info, "DefaultCityStates");
		row.hidden = ReadField(L, info, "Hidden", Value::Int(0));
		row.iconIndex = ReadField(L, info, "IconIndex", Value::Int(0));
		row.iconAtlas = ReadField(L, info, "IconAtlas", Value::Text("WORLDTYPE_ATLAS"));
		row.folderType = ReadField(L, info, "FolderType");
		if(row.folderType.type == Value::NIL)
			row.folderType = ReadField(L, info, "Folder");

		lua_getfield(L, info, "CustomOptions");
		if(lua_istable(L, -1))
		{
			const int options = lua_gettop(L);
			const int nOptions = (int)lua_objlen(L, options);
			for(int iOpt = 1; iOpt <= nOptions; ++iOpt)
			{
				lua_rawgeti(L, options, iOpt);
				if(!lua_istable(L, -1))
				{
					lua_pop(L, 1);
					continue;
				}
				const int opt = lua_gettop(L);
				OptionRow o;
				o.optionId = std::to_string(iOpt);
				o.name = ReadField(L, opt, "Name");
				o.description = ReadField(L, opt, "Description");
				o.readOnly = ReadField(L, opt, "ReadOnly", Value::Int(0));
				o.hidden = ReadField(L, opt, "Hidden", Value::Int(0));
				o.defaultValue = ReadField(L, opt, "DefaultValue");
				o.sortPriority = ReadField(L, opt, "SortPriority", Value::Int(0));
				lua_getfield(L, opt, "Values");
				if(lua_istable(L, -1))
				{
					const int values = lua_gettop(L);
					const int nValues = (int)lua_objlen(L, values);
					for(int iVal = 1; iVal <= nValues; ++iVal)
					{
						lua_rawgeti(L, values, iVal);
						OptionValueRow vr;
						if(lua_istable(L, -1))
						{
							const int vt = lua_gettop(L);
							lua_rawgeti(L, vt, 1);
							vr.name = ReadText(L, -1);
							lua_pop(L, 1);
							lua_rawgeti(L, vt, 2);
							vr.description = ReadText(L, -1);
							lua_pop(L, 1);
							if(vr.name.type == Value::NIL)
								vr.name = ReadField(L, vt, "Name");
							if(vr.description.type == Value::NIL)
								vr.description = ReadField(L, vt, "Description");
						}
						else
							vr.name = ReadText(L, -1);
						lua_pop(L, 1);
						o.values.push_back(vr);
					}
				}
				lua_pop(L, 1);	// Values
				lua_pop(L, 1);	// option
				row.options.push_back(o);
			}
		}
		lua_pop(L, 1);	// CustomOptions

		// The schema stores one PackageID per row, so only a single string is accepted.
		lua_getfield(L, info, "RequiredDLC");
		if(!lua_isnil(L, -1))
		{
			if(lua_type(L, -1) != LUA_TSTRING)
			{
				why = fileName + ": RequiredDLC must be a PackageID string";
				return false;
			}
			row.requiredDlc = ReadText(L, -1).s;
			if(row.requiredDlc.empty())
			{
				why = fileName + ": RequiredDLC must not be empty";
				return false;
			}
		}

		if(row.name.type == Value::NIL)
		{
			why = fileName + ": MapScripts.Name is required";
			return false;
		}
		for(size_t i = 0; i < row.options.size(); ++i)
		{
			const OptionRow& o = row.options[i];
			if(o.name.type == Value::NIL)
			{
				why = fileName + ": option " + o.optionId + " Name is required";
				return false;
			}
			if(o.defaultValue.type == Value::NIL)
			{
				why = fileName + ": option " + o.optionId + " DefaultValue is required";
				return false;
			}
			for(size_t k = 0; k < o.values.size(); ++k)
			{
				if(o.values[k].name.type == Value::NIL)
				{
					why = fileName + ": option " + o.optionId + " possible value " + std::to_string(k + 1) + " Name is required";
					return false;
				}
			}
		}
		return true;
	}

	// Prepares, binds and runs one insert; table and what name the row in the error message.
	bool Insert(Database::Connection& db, const char* table, const std::string& what, const char* sql,
	            std::initializer_list<Value> values, std::string& why)
	{
		Database::Results r;
		if(!db.Execute(r, sql))
		{
			why = std::string("cannot prepare ") + table + " insert: " + db.ErrorMessage();
			return false;
		}
		int idx = 0;
		bool bound = true;
		for(const Value* v = values.begin(); bound && v != values.end(); ++v)
			bound = BindValue(r, ++idx, *v);
		if(!bound || !r.Execute())
		{
			why = std::string("insert ") + table + " " + what + ": " + db.ErrorMessage();
			return false;
		}
		return true;
	}

	// Replaces the four map tables with the scanned rows in one transaction.
	bool WriteRows(Database::Connection& db, const std::vector<ScriptRow>& scripts, std::string& why)
	{
		if(!db.Execute("BEGIN IMMEDIATE"))
		{
			why = std::string("cannot begin map table transaction: ") + db.ErrorMessage();
			return false;
		}
		static const char* const kDeletes[] = {
			"DELETE FROM MapScriptRequiredDLC",
			"DELETE FROM MapScriptOptionPossibleValues",
			"DELETE FROM MapScriptOptions",
			"DELETE FROM MapScripts",
		};
		static const char kInsertScript[] =
			"INSERT INTO MapScripts(FileName, Name, Description, IsAdvancedMap, SupportsSinglePlayer, SupportsMultiplayer, "
			"DefaultCityStates, Hidden, IconIndex, IconAtlas, FolderType) VALUES(?,?,?,?,?,?,?,?,?,?,?)";
		static const char kInsertOption[] =
			"INSERT INTO MapScriptOptions(FileName, OptionID, Name, Description, ReadOnly, Hidden, DefaultValue, SortPriority) "
			"VALUES(?,?,?,?,?,?,?,?)";
		static const char kInsertValue[] =
			"INSERT INTO MapScriptOptionPossibleValues(FileName, OptionID, Name, Description, Value, SortIndex) "
			"VALUES(?,?,?,?,?,?)";
		static const char kInsertDlc[] = "INSERT INTO MapScriptRequiredDLC(FileName, PackageID) VALUES(?,?)";
		bool ok = true;
		for(size_t i = 0; ok && i < sizeof(kDeletes) / sizeof(kDeletes[0]); ++i)
		{
			ok = db.Execute(kDeletes[i]);
			if(!ok)
				why = std::string("cannot clear map tables: ") + db.ErrorMessage();
		}
		for(size_t i = 0; ok && i < scripts.size(); ++i)
		{
			const ScriptRow& s = scripts[i];
			const Value file = Value::Text(s.fileName);
			ok = Insert(db, "MapScripts", s.fileName, kInsertScript,
			            {file, s.name, s.description, s.isAdvancedMap, s.supportsSinglePlayer, s.supportsMultiplayer,
			             s.defaultCityStates, s.hidden, s.iconIndex, s.iconAtlas, s.folderType}, why);
			if(ok && !s.requiredDlc.empty())
				ok = Insert(db, "MapScriptRequiredDLC", s.fileName, kInsertDlc, {file, Value::Text(s.requiredDlc)}, why);
			for(size_t k = 0; ok && k < s.options.size(); ++k)
			{
				const OptionRow& o = s.options[k];
				const Value id = Value::Text(o.optionId);
				const std::string what = s.fileName + " option " + o.optionId;
				ok = Insert(db, "MapScriptOptions", what, kInsertOption,
				            {file, id, o.name, o.description, o.readOnly, o.hidden, o.defaultValue, o.sortPriority}, why);
				for(size_t v = 0; ok && v < o.values.size(); ++v)
				{
					const Value idx = Value::Int((int)v + 1);
					ok = Insert(db, "MapScriptOptionPossibleValues", what, kInsertValue,
					            {file, id, o.values[v].name, o.values[v].description, idx, idx}, why);
				}
			}
		}
		if(ok && !db.Execute("COMMIT"))
		{
			why = std::string("cannot commit map tables: ") + db.ErrorMessage();
			ok = false;
		}
		if(!ok)
			db.Execute("ROLLBACK");
		return ok;
	}
}

// Reads the map_scripts list, scans every script and replaces the four map tables in one transaction.
bool SrvScanMapScripts(Database::Connection& db, const std::string& strListPath, std::string& why)
{
	std::vector<std::string> scripts;
	if(!ReadMapScriptList(strListPath, scripts, why))
		return false;
	std::vector<ScriptRow> rows;
	size_t nSkipped = 0;
	for(size_t i = 0; i < scripts.size(); ++i)
	{
		ScriptRow row;
		bool bSkipped = false;
		if(!ScanScript(db, scripts[i], row, bSkipped, why))
			return false;
		if(bSkipped)
		{
			++nSkipped;
			SrvLog("map scripts: skipped helper %s (no GetMapScriptInfo)", scripts[i].c_str());
			continue;
		}
		rows.push_back(row);
	}
	if(!WriteRows(db, rows, why))
		return false;
	size_t nOptions = 0, nValues = 0, nDlc = 0;
	for(size_t i = 0; i < rows.size(); ++i)
	{
		nOptions += rows[i].options.size();
		nDlc += !rows[i].requiredDlc.empty();
		for(size_t k = 0; k < rows[i].options.size(); ++k)
			nValues += rows[i].options[k].values.size();
	}
	SrvLog("map scripts: %zu scripts, %zu options, %zu possible values, %zu required DLC rows, %zu helpers skipped",
	       rows.size(), nOptions, nValues, nDlc, nSkipped);
	return true;
}
