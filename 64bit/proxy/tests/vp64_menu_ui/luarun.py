"""Runs one Lua file in a ready-built lua51_x64.dll (stock Lua 5.1.4, from a build of the server), so without a compile.

    python -I -X utf8 proxy/tests/vp64_menu_ui/luarun.py <lua51_x64.dll> <file.lua>

Exit 0 when the file ran to its end, 1 on an error (its text on stderr), 2 when the library is not Lua 5.1.4.
"""
import ctypes
import sys
from pathlib import Path


def main():
    dll_path, script = Path(sys.argv[1]).resolve(), sys.argv[2]
    if b'Lua 5.1.4' not in dll_path.read_bytes():
        print(f'{dll_path} is not Lua 5.1.4', file=sys.stderr)
        return 2
    dll = ctypes.CDLL(str(dll_path))
    p, i = ctypes.c_void_p, ctypes.c_int
    dll.luaL_newstate.restype = p
    dll.luaL_openlibs.argtypes = [p]
    dll.luaL_loadfile.argtypes = [p, ctypes.c_char_p]
    dll.lua_pcall.argtypes = [p, i, i, i]
    dll.lua_tolstring.argtypes = [p, i, p]
    dll.lua_tolstring.restype = ctypes.c_char_p
    dll.lua_close.argtypes = [p]
    state = dll.luaL_newstate()
    dll.luaL_openlibs(state)
    rc = dll.luaL_loadfile(state, script.encode('mbcs')) or dll.lua_pcall(state, 0, 0, 0)
    message = (dll.lua_tolstring(state, -1, None) or b'(no text)').decode('utf-8', 'replace') if rc else ''
    dll.lua_close(state)   # writes out what print left in the buffer
    if rc:
        print('lua: ' + message, file=sys.stderr)
    return 1 if rc else 0


if __name__ == '__main__':
    sys.exit(main())
