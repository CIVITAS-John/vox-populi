// Map script metadata scan for --build-database (vd-1832).
//
// The config key map_scripts names a UTF-8 list of game-relative Assets\ Lua paths, one per line in scan order. Each
// script runs in its own fresh Lua state with the server's VFS includes and engine tables, then GetMapScriptInfo is
// read without generating a map. Helpers without that function are skipped. The four map tables are replaced in one
// transaction after every script has been scanned, so a missing input or scan failure leaves the database untouched.
#include "srv_common.h"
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
		std::vector<std::string> requiredDlc;
	};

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
		{
			size_t len = 0;
			const char* s = lua_tolstring(L, index, &len);
			return Value::Text(std::string(s ? s : "", s ? len : 0));
		}
		return Value();
	}

	// Reads one named field from a Lua table (nil, booleans, integral/real numbers and strings).
	Value ReadField(lua_State* L, int table, const char* field)
	{
		lua_getfield(L, table, field);
		const Value v = StackValue(L, -1);
		lua_pop(L, 1);
		return v;
	}

	// Lua string conversion for a value already on the stack; numbers are accepted like lua_isstring does.
	bool ReadLuaString(lua_State* L, int index, std::string& out)
	{
		if(!lua_isstring(L, index))
			return false;
		size_t len = 0;
		const char* s = lua_tolstring(L, index, &len);
		out.assign(s ? s : "", s ? len : 0);
		return true;
	}

	// Checks that a path is game-relative, under Assets\, ends in .lua, has no drive/traversal/ADS segments.
	bool NormalizeMapPath(const std::string& raw, std::string& normalized, std::string& why)
	{
		if(!SrvNormalizeGameTreePath(raw, normalized, why))
			return false;
		if(normalized.empty())
		{
			why = "empty path";
			return false;
		}
		size_t start = 0;
		bool first = true;
		while(start <= normalized.size())
		{
			size_t end = normalized.find('\\', start);
			if(end == std::string::npos)
				end = normalized.size();
			const std::string part = normalized.substr(start, end - start);
			if(part.empty() || part == ".")
			{
				why = "must be a plain game-relative path";
				return false;
			}
			if(first && _stricmp(part.c_str(), "Assets") != 0)
			{
				why = "must be under Assets\\";
				return false;
			}
			first = false;
			if(end == normalized.size())
				break;
			start = end + 1;
		}
		if(normalized.size() < 4 || _stricmp(normalized.c_str() + normalized.size() - 4, ".lua") != 0)
		{
			why = "must be a .lua script";
			return false;
		}
		return true;
	}

	// Reads the UTF-8 map_scripts list file (one game-relative Assets\ Lua path per line, in scan order).
	bool ReadMapScriptArg(const std::string& rawArg, std::vector<std::string>& scripts, std::string& why)
	{
		if(rawArg.empty())
			return true;
		std::string data;
		if(!VfsReadFile(rawArg, data))
		{
			why = "cannot read map_scripts list '" + rawArg + "'";
			return false;
		}
		const char* p = data.data();
		size_t n = data.size();
		if(n >= 3 && (unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF)
		{
			p += 3;
			n -= 3;
		}
		size_t start = 0;
		while(start <= n)
		{
			size_t end = start;
			while(end < n && p[end] != '\n')
				++end;
			size_t len = end - start;
			if(len && p[start + len - 1] == '\r')
				--len;
			if(len)
				scripts.push_back(std::string(p + start, len));
			if(end == n)
				break;
			start = end + 1;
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

	// Reads RequiredDLC from GetMapScriptInfo; the schema stores one PackageID per row, so only a single string is
	// accepted and every other shape fails the scan.
	bool ReadRequiredDlc(lua_State* L, int info, const std::string& fileName, std::vector<std::string>& ids, std::string& why)
	{
		lua_getfield(L, info, "RequiredDLC");
		const int top = lua_gettop(L);
		bool ok = true;
		if(lua_isnil(L, top))
			ok = true;
		else if(lua_type(L, top) == LUA_TSTRING)
		{
			std::string id;
			ReadLuaString(L, top, id);
			if(id.empty())
			{
				why = fileName + ": RequiredDLC must not be empty";
				ok = false;
			}
			else
				ids.push_back(id);
		}
		else
		{
			why = fileName + ": RequiredDLC must be a PackageID string";
			ok = false;
		}
		lua_settop(L, top - 1);
		return ok;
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
		lua_State* L = LuaNewMapScanState(&db, fileName.c_str());
		if(!L)
		{
			why = fileName + ": cannot create isolated Lua state";
			return false;
		}
		bool ok = false;
		do
		{
			const int loadRc = LuaLoadFileChunk(L, full, fileName);
			if(loadRc == LUA_ERRFILE)
			{
				why = "cannot read map script: " + fileName;
				break;
			}
			if(loadRc != 0)
			{
				const char* e = lua_tostring(L, -1);
				why = fileName + ": " + (e ? e : "syntax error");
				break;
			}
			if(lua_pcall(L, 0, 0, 0) != 0)
			{
				const char* e = lua_tostring(L, -1);
				why = fileName + ": " + (e ? e : "runtime error");
				break;
			}
			lua_getglobal(L, "GetMapScriptInfo");
			if(lua_isnil(L, -1))
			{
				lua_pop(L, 1);
				bSkipped = true;
				ok = true;
				break;
			}
			if(lua_type(L, -1) != LUA_TFUNCTION)
			{
				why = fileName + ": GetMapScriptInfo is not a function";
				break;
			}
			if(lua_pcall(L, 0, 1, 0) != 0)
			{
				const char* e = lua_tostring(L, -1);
				why = fileName + ": GetMapScriptInfo: " + (e ? e : "runtime error");
				break;
			}
			if(!lua_istable(L, -1))
			{
				why = fileName + ": GetMapScriptInfo did not return a table";
				break;
			}
			const int info = lua_gettop(L);
			row.fileName = fileName;
			row.name = ReadField(L, info, "Name");
			row.description = ReadField(L, info, "Description");
			row.isAdvancedMap = ReadField(L, info, "IsAdvancedMap");
			if(row.isAdvancedMap.type == Value::NIL)
				row.isAdvancedMap = Value::Int(1);
			row.supportsSinglePlayer = ReadField(L, info, "SupportsSinglePlayer");
			if(row.supportsSinglePlayer.type == Value::NIL)
				row.supportsSinglePlayer = Value::Int(1);
			row.supportsMultiplayer = ReadField(L, info, "SupportsMultiplayer");
			if(row.supportsMultiplayer.type == Value::NIL)
				row.supportsMultiplayer = Value::Int(1);
			row.defaultCityStates = ReadField(L, info, "DefaultCityStates");
			row.hidden = ReadField(L, info, "Hidden");
			if(row.hidden.type == Value::NIL)
				row.hidden = Value::Int(0);
			row.iconIndex = ReadField(L, info, "IconIndex");
			if(row.iconIndex.type == Value::NIL)
				row.iconIndex = Value::Int(0);
			row.iconAtlas = ReadField(L, info, "IconAtlas");
			if(row.iconAtlas.type == Value::NIL)
				row.iconAtlas = Value::Text("WORLDTYPE_ATLAS");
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
					char id[32];
					sprintf_s(id, "%d", iOpt);
					o.optionId = id;
					o.name = ReadField(L, opt, "Name");
					o.description = ReadField(L, opt, "Description");
					o.readOnly = ReadField(L, opt, "ReadOnly");
					if(o.readOnly.type == Value::NIL)
						o.readOnly = Value::Int(0);
					o.hidden = ReadField(L, opt, "Hidden");
					if(o.hidden.type == Value::NIL)
						o.hidden = Value::Int(0);
					o.defaultValue = ReadField(L, opt, "DefaultValue");
					o.sortPriority = ReadField(L, opt, "SortPriority");
					if(o.sortPriority.type == Value::NIL)
						o.sortPriority = Value::Int(0);
					lua_getfield(L, opt, "Values");
					if(lua_istable(L, -1))
					{
						const int values = lua_gettop(L);
						const int nValues = (int)lua_objlen(L, values);
						for(int iVal = 1; iVal <= nValues; ++iVal)
						{
							lua_rawgeti(L, values, iVal);
							OptionValueRow vr;
							if(lua_isstring(L, -1))
							{
								ReadLuaString(L, -1, vr.name.s);
								vr.name.type = Value::TEXT;
							}
							else if(lua_istable(L, -1))
							{
								const int vt = lua_gettop(L);
								lua_rawgeti(L, vt, 1);
								if(lua_isstring(L, -1))
								{
									ReadLuaString(L, -1, vr.name.s);
									vr.name.type = Value::TEXT;
								}
								lua_pop(L, 1);
								lua_rawgeti(L, vt, 2);
								if(lua_isstring(L, -1))
								{
									ReadLuaString(L, -1, vr.description.s);
									vr.description.type = Value::TEXT;
								}
								lua_pop(L, 1);
								if(vr.name.type == Value::NIL)
									vr.name = ReadField(L, vt, "Name");
								if(vr.description.type == Value::NIL)
									vr.description = ReadField(L, vt, "Description");
							}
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

			if(!ReadRequiredDlc(L, info, fileName, row.requiredDlc, why))
				break;
			lua_pop(L, 1);	// info table
			ok = true;
		} while(false);
		LuaCloseMapScanState(L);
		if(!ok)
			return false;
		if(bSkipped)
			return true;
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

	// Replaces the four map tables with the scanned rows in one transaction.
	bool WriteRows(Database::Connection& db, const std::vector<ScriptRow>& scripts, std::string& why)
	{
		if(!db.Execute("BEGIN IMMEDIATE"))
		{
			why = std::string("cannot begin map table transaction: ") + (db.ErrorMessage() ? db.ErrorMessage() : "?");
			return false;
		}
		static const char* const kDeletes[] = {
			"DELETE FROM MapScriptRequiredDLC",
			"DELETE FROM MapScriptOptionPossibleValues",
			"DELETE FROM MapScriptOptions",
			"DELETE FROM MapScripts",
		};
		for(size_t i = 0; i < sizeof(kDeletes) / sizeof(kDeletes[0]); ++i)
		{
			if(!db.Execute(kDeletes[i]))
			{
				why = std::string("cannot clear map tables: ") + (db.ErrorMessage() ? db.ErrorMessage() : "?");
				db.Execute("ROLLBACK");
				return false;
			}
		}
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
		for(size_t i = 0; ok && i < scripts.size(); ++i)
		{
			const ScriptRow& s = scripts[i];
			Database::Results r;
			if(!db.Execute(r, kInsertScript))
			{
				why = std::string("cannot prepare MapScripts insert: ") + (db.ErrorMessage() ? db.ErrorMessage() : "?");
				ok = false;
				break;
			}
			const Value* scriptValues[] = {
				&s.name, &s.description, &s.isAdvancedMap, &s.supportsSinglePlayer, &s.supportsMultiplayer,
				&s.defaultCityStates, &s.hidden, &s.iconIndex, &s.iconAtlas, &s.folderType,
			};
			bool bound = r.Bind(1, s.fileName.c_str(), (int)s.fileName.size(), true);
			for(size_t k = 0; bound && k < sizeof(scriptValues) / sizeof(scriptValues[0]); ++k)
				bound = BindValue(r, (int)k + 2, *scriptValues[k]);
			if(!bound || !r.Execute())
			{
				why = "insert MapScripts " + s.fileName + ": " + (db.ErrorMessage() ? db.ErrorMessage() : "bind failed");
				ok = false;
				break;
			}
			for(size_t k = 0; ok && k < s.requiredDlc.size(); ++k)
			{
				Database::Results dr;
				if(!db.Execute(dr, kInsertDlc))
				{
					why = std::string("cannot prepare MapScriptRequiredDLC insert: ") + (db.ErrorMessage() ? db.ErrorMessage() : "?");
					ok = false;
					break;
				}
				if(!dr.Bind(1, s.fileName.c_str(), (int)s.fileName.size(), true) ||
				   !dr.Bind(2, s.requiredDlc[k].c_str(), (int)s.requiredDlc[k].size(), true) || !dr.Execute())
				{
					why = "insert MapScriptRequiredDLC " + s.fileName + ": " + (db.ErrorMessage() ? db.ErrorMessage() : "bind failed");
					ok = false;
					break;
				}
			}
			for(size_t k = 0; ok && k < s.options.size(); ++k)
			{
				const OptionRow& o = s.options[k];
				Database::Results orr;
				if(!db.Execute(orr, kInsertOption))
				{
					why = std::string("cannot prepare MapScriptOptions insert: ") + (db.ErrorMessage() ? db.ErrorMessage() : "?");
					ok = false;
					break;
				}
				const Value* optionValues[] = {&o.name, &o.description, &o.readOnly, &o.hidden, &o.defaultValue, &o.sortPriority};
				bool ob = orr.Bind(1, s.fileName.c_str(), (int)s.fileName.size(), true) &&
				          orr.Bind(2, o.optionId.c_str(), (int)o.optionId.size(), true);
				for(size_t v = 0; ob && v < sizeof(optionValues) / sizeof(optionValues[0]); ++v)
					ob = BindValue(orr, (int)v + 3, *optionValues[v]);
				if(!ob || !orr.Execute())
				{
					why = "insert MapScriptOptions " + s.fileName + " option " + o.optionId + ": " +
					      (db.ErrorMessage() ? db.ErrorMessage() : "bind failed");
					ok = false;
					break;
				}
				for(size_t v = 0; ok && v < o.values.size(); ++v)
				{
					Database::Results vr;
					if(!db.Execute(vr, kInsertValue))
					{
						why = std::string("cannot prepare MapScriptOptionPossibleValues insert: ") +
						      (db.ErrorMessage() ? db.ErrorMessage() : "?");
						ok = false;
						break;
					}
					const int idx = (int)v + 1;
					bool vb = vr.Bind(1, s.fileName.c_str(), (int)s.fileName.size(), true) &&
					          vr.Bind(2, o.optionId.c_str(), (int)o.optionId.size(), true) &&
					          BindValue(vr, 3, o.values[v].name) && BindValue(vr, 4, o.values[v].description) &&
					          vr.Bind(5, idx) && vr.Bind(6, idx);
					if(!vb || !vr.Execute())
					{
						why = "insert MapScriptOptionPossibleValues " + s.fileName + " option " + o.optionId + ": " +
						      (db.ErrorMessage() ? db.ErrorMessage() : "bind failed");
						ok = false;
						break;
					}
				}
			}
		}
		if(ok && !db.Execute("COMMIT"))
		{
			why = std::string("cannot commit map tables: ") + (db.ErrorMessage() ? db.ErrorMessage() : "?");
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
	if(!ReadMapScriptArg(strListPath, scripts, why))
		return false;
	std::vector<std::string> normalized;
	for(size_t i = 0; i < scripts.size(); ++i)
	{
		std::string path;
		if(!NormalizeMapPath(scripts[i], path, why))
		{
			why = "invalid map_scripts entry '" + scripts[i] + "': " + why;
			return false;
		}
		normalized.push_back(path);
	}
	std::vector<ScriptRow> rows;
	size_t nSkipped = 0;
	for(size_t i = 0; i < normalized.size(); ++i)
	{
		ScriptRow row;
		bool bSkipped = false;
		if(!ScanScript(db, normalized[i], row, bSkipped, why))
			return false;
		if(bSkipped)
		{
			++nSkipped;
			SrvLog("map scripts: skipped helper %s (no GetMapScriptInfo)", normalized[i].c_str());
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
		nDlc += rows[i].requiredDlc.size();
		for(size_t k = 0; k < rows[i].options.size(); ++k)
			nValues += rows[i].options[k].values.size();
	}
	SrvLog("map scripts: %zu scripts, %zu options, %zu possible values, %zu required DLC rows, %zu helpers skipped",
	       rows.size(), nOptions, nValues, nDlc, nSkipped);
	return true;
}
