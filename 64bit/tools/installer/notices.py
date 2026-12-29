"""The installer's licence and notice texts (epic 2600, issue 2602; installer-notes 3, item 6).

The logic is the first playable build's (its staging script's `licence_texts()` and `notice()`, ticket 0324,
2026-11-15, kept with that ticket's evidence), made general: the commits come from the release's build
records instead of constants, the archives are found through `tools/x64-dll/thirdparty.py` (deps/third-party.lock,
SHA-256 checked, never downloaded here), MinHook's licence is added when the compositor ships (configuration i2), and
Inno Setup's own licence is added for the installer program itself (read from the installed compiler's folder).

None of these third-party texts is committed: they are read at build time from the archives, the repository's
`shell/third_party/minhook/LICENSE.txt` and the Inno Setup folder. Python standard library only.
"""
from __future__ import annotations

import importlib.util
import tarfile
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent.parent
MINHOOK_LICENSE = REPO / 'shell' / 'third_party' / 'minhook' / 'LICENSE.txt'
# D261 (the owner, 2026-11-25, ticket 0767): the notice's "Source code:" names the public branch that holds the patch
# (its 64bit/ folder) and the DLL's 64-bit changes, with the commit. Repository, branch and commit are
# build_installer.py's --source-* arguments (the repository's default is the release tools' fork_url setting); no
# address is written here. The branch is the fork's master since ticket 5114 (2026-12-01: the default branch, which
# outside pull requests go to; x64 is kept in lockstep with it until it is retired, so a notice naming master stays
# true after that). It was x64 from D261 to 5114; no upstream merge is coming (D344).
DEFAULT_SOURCE_BRANCH = 'master'
# where players report: ticket 0574 (D195) named the fork; D260 (ticket 0767, 2026-11-25) upstream's issues; D337 the
# fork again; D393/D394 (ticket 5382, 2026-12-08): the patch's repository in the VoxPopuliTeam organisation
PATCH_REPO = 'https://github.com/VoxPopuliTeam/VP64'
REPORT_URL = PATCH_REPO + '/issues/new'
COMPOSITE_CONFIGS = ('i2', 'i3')     # the configurations that ship the compositor (i3: ticket 0574)
# The folders of the export's 64bit/ that the notice names as the patch's source (source_text). The build record keeps
# this list ('notice_paths', ticket 0993), and tools/release/publish_check.py requires each of them at the release's
# export tag. tools/installer/ was dropped for beta 6 (0992: no export carried it) and is named again since 0993 exports
# it (tools/export/allowlist.txt).
NOTICE_PATHS = ('server', 'proxy', 'ipc', 'shell', 'tools/x64-dll', 'tools/installer')


class NoticeError(Exception):
    pass


def _thirdparty():
    spec = importlib.util.spec_from_file_location('thirdparty_2602', REPO / 'tools' / 'x64-dll' / 'thirdparty.py')
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def archive(name, deps_dir=None):
    """The verified path of the third-party archive NAME (lua, zlib): <deps_dir>/<file> when given, else the cache."""
    tp = _thirdparty()
    entry = tp.read_lock().get(name)
    if not entry:
        raise NoticeError(f'deps/third-party.lock has no [{name}]')
    explicit = Path(deps_dir) / entry['file'] if deps_dir else None
    try:
        return tp.ensure(name, explicit, offline=True)
    except tp.ThirdPartyError as e:
        raise NoticeError(str(e)) from None


def licence_texts(deps_dir=None):
    """(Lua 5.1.4's COPYRIGHT, zlib 1.2.3's licence block), read from the locked archives (0324's licence_texts)."""
    with tarfile.open(archive('lua', deps_dir)) as t:
        lua_txt = t.extractfile('lua-5.1.4/COPYRIGHT').read().decode('ascii')
    with tarfile.open(archive('zlib', deps_dir)) as t:
        z = t.extractfile('zlib-1.2.3/zlib.h').read().decode('latin-1')
    zlib_txt = z[z.index('  Copyright (C) 1995-2005'):z.index('  The data format used')].rstrip() + '\n'
    return lua_txt.replace('\r\n', '\n'), zlib_txt


def helper_zlib_text(deps_dir=None):
    """Ticket 5456: zlib 1.3.1's licence block (deps/third-party.lock [zlib-helper], linked into vp64helper.exe for the
    bug report zip), read from the locked archive's zlib.h as licence_texts reads 1.2.3's."""
    tp = _thirdparty()
    e = tp.read_lock().get('zlib-helper')
    if not e:
        raise NoticeError('deps/third-party.lock has no [zlib-helper]')
    with tarfile.open(archive('zlib-helper', deps_dir)) as t:
        z = t.extractfile('zlib-%s/zlib.h' % e['version']).read().decode('latin-1')
    start = z.index('  Copyright (C) 1995-')
    return e['version'], z[start:z.index('  The data format used')].rstrip() + '\n'


def crlf(text):
    return text.replace('\r\n', '\n').replace('\n', '\r\n')


def licence_bytes():
    """VP64-LICENSE.txt: this repository's GPL-3.0 text with CRLF line ends (as 0324's LICENSE.txt)."""
    lic = (REPO / 'LICENSE').read_bytes()
    return lic.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')


UPSTREAM_REPO = 'https://github.com/VoxPopuliTeam/Vox-Populi'   # D378 (was LoneGazebo/Community-Patch-DLL)


def vp_fixes_text(vp_version, vp_fixes):
    """Ticket 0638 (D225): the notice's section on Vox Populi's own files that the installer may put in place, each with
    its origin, commit and pull request ('' when the build carries none)."""
    if not vp_fixes:
        return ''
    rows, own_rows = [], []
    for f in vp_fixes['files']:
        name = f"{f['mod']}\\{f['path'].replace('/', chr(92))}"
        if f.get('own'):   # ticket 0917: a change of the patch's own making
            fix = (vp_fixes.get('own') or {}).get(f['own']) or {}
            own_rows.append(f"- {name}: Vox Populi {vp_version}'s file ({f['release']}) changed by this patch: "
                            f"{fix.get('what', f['own'])}")
            continue
        authors = vp_fixes.get('authors') or {}   # ticket 5113 (D346): an outside author is named
        applied = f.get('applied') or []
        if any(applied):   # ticket 5131: commits made on top of the fixes before them (vp_lua_fixes.apply_chain)
            k = applied.index(True)
            more = f['commits'][k:]
            what = ((f"upstream commit {f['commits'][k - 1]} with" if k else f"Vox Populi {vp_version}'s file with")
                    + f" the change{'s' if len(more) > 1 else ''} of upstream commit{'s' if len(more) > 1 else ''} "
                    + (', '.join(more[:-1]) + ' and ' if len(more) > 1 else '') + more[-1]
                    + ' made on top of it in that order')
        else:
            what = f"upstream commit {f['commits'][-1]}"
        rows.append(f"- {name}: {what} "
                    f"(pull request{'s' if len(f['prs']) > 1 else ''} "
                    + ', '.join(f'#{p}' + (f' by {authors[p]}' if p in authors else '') for p in f['prs']) + ')')
    # ticket 5113: 0638's sentence while only its three crash fixes are in; otherwise what the fixes are for
    if vp_fixes.get('crash_only', True):
        lacks = 'three crash fixes that Vox Populi\'s developers made'
    else:
        lacks = f"Vox Populi's own {vp_fixes.get('words') or 'fixes'}, made"
    opened = vp_fixes.get('open') or []
    open_txt = '' if not opened else (
        f" Pull request{'s' if len(opened) > 1 else ''} "
        + (', '.join(f'#{p}' for p in opened[:-1]) + ' and ' if len(opened) > 1 else '') + f'#{opened[-1]}'
        + f" {'were' if len(opened) > 1 else 'was'} not yet merged into Vox Populi when this patch was built; "
        # ticket 5116: two open pull requests, so 'each file'
        + f"{'each' if len(opened) > 1 else 'the'} file is taken at the commit named, as its author wrote it. The files:")
    if any(any(f.get('applied') or []) for f in vp_fixes['files'] if not f.get('own')):   # ticket 5131
        merged = (" A file with changes made on top of a commit is that commit's file with each named commit's own change"
                  " merged in, in the order named, and nothing else.")
        open_txt = (open_txt[:-len(' The files:')] if open_txt else '') + merged + ' The files:'
    src = f'{UPSTREAM_REPO}.{open_txt}' if open_txt else f'{UPSTREAM_REPO}:'
    # ticket 5535: an upstream fix may be a .xml file (#13841's LoadScreen.xml): then 'files', not 'Lua files'
    up_kind = 'Lua ' if all(f['path'].endswith('.lua') for f in vp_fixes['files'] if not f.get('own')) else ''
    files = f"{len(rows)} {up_kind}file{'s' if len(rows) != 1 else ''}"
    up_txt = '' if not rows else f"""
Vox Populi {vp_version} lacks {lacks} after that release. Unless you
untick the box for it, the installer replaces your copies of the following {files} of Vox
Populi with Vox Populi's own fixed versions, each only where your file is exactly Vox Populi {vp_version}'s, and backs
each one up first; removing the patch puts them back. They are Vox Populi's files (the Community Patch Project,
GNU General Public License version 3, Vox Populi's License.rtf), taken unchanged from {src}
{chr(10).join(rows)}
"""
    # ticket 5476 (D411): an own change may be a text file (VPUI_tips_en_us.xml) and may change what the game shows (an
    # option's default, a tooltip): then the notice says 'files' and no longer that the game shows and does as it was
    own_files = [f for f in vp_fixes['files'] if f.get('own')]
    own_kind = 'Lua ' if all(f['path'].endswith('.lua') for f in own_files) else ''
    own_shows = any(((vp_fixes.get('own') or {}).get(f['own']) or {}).get('changes_game') for f in own_files)
    own_same = '' if own_shows else ', which leaves what the game shows and does as it was'
    own_txt = '' if not own_rows else f"""
Unless you untick the box for it, the installer replaces your copies of the following
{len(own_rows)} {own_kind}file{'s' if len(own_rows) != 1 else ''} of Vox Populi with a version changed by this patch, each only where your file is
exactly Vox Populi {vp_version}'s, and backs each one up first; removing the patch puts them back. Each is Vox
Populi's file (the Community Patch Project, GNU General Public License version 3, Vox Populi's License.rtf) with the
change described{own_same}; the change is in this patch's source
(tools/installer/vp_own_fixes.py), under the same licence:
{chr(10).join(own_rows)}
"""
    return f"""
Files of Vox Populi this installer can put in place
---------------------------------------------------
{up_txt}{own_txt}"""


def source_text(source, tools_commit, fork_commit, fork_commit_43):
    """The "Source code:" lines. source (D261): None, or {'repo', 'branch', 'commit', 'dll_commit'} of the public
    branch; None only in a test build (build_installer.py refuses a release without it). Ticket 0884: 'tag'
    (export/x64-<rev7>) in place of 'commit' names the patch's part by the export tag, and the DLL's changes by
    'dll_commit' when given, else by the same tag."""
    if source is None:
        return ('Source code: this TEST build names no public source location. It was built from the patch\'s tools\n'
                f'commit {tools_commit} and the 64-bit DLL\'s commit {fork_commit}'
                + (f' ({fork_commit_43} for the 43-civilization variant)' if fork_commit_43 and
                   fork_commit_43 != fork_commit else '') + '.\n')
    where = f'{source["repo"]}, branch {source["branch"]}'
    tag = source.get('tag')
    patch = f'tag {tag}' if tag else f'commit {source["commit"]}'
    dll = (f'commit {source["dll_commit"]}' if source.get('dll_commit') else patch)
    m43 = ('\n  The 43-civilization variant\'s 64-bit DLL is built from the same source with '
           'MOD_GLOBAL_MAX_MAJOR_CIVS=43.' if fork_commit_43 else '')
    return (f'Source code ({where}):\n'
            f'- The patch: {patch}, folder 64bit/\n'
            '  (' + ', '.join(p + '/' for p in NOTICE_PATHS) + ').\n'
            '- The 64-bit game DLL (VP64/CvGameCore_Expansion2_x64.dll): Vox Populi\'s DLL (Community Patch Project,\n'
            f'  GPL-3.0; its License.rtf) built for 64-bit Windows, with the 64-bit changes of {dll}.{m43}\n')


def notice(*, release_name, vp_version, tools_commit, fork_commit, fork_commit_43=None, shell_config, inno_licence,
           deps_dir=None, test_build=False, vp_fixes=None, source=None, report_url=REPORT_URL, rebuilt=None):
    """VP64-NOTICE.txt (CRLF): what the patch is, its licence, where its source is, the third-party notices.
    vp_fixes (ticket 0638): None, or {'release', 'files'} of Vox Populi's own Lua fixes the installer may place.
    source (D261): see source_text. rebuilt (ticket 6054): None, or what a file with a proxy built again after the release
    journeys says about it (rebuilt_proxy.py's binding)."""
    lua_txt, zlib_txt = licence_texts(deps_dir)
    hz_version, hz_txt = helper_zlib_text(deps_dir)   # ticket 5456
    fixes_txt = vp_fixes_text(vp_version, vp_fixes)
    # ticket 5476: 'fixed files' once a text file (VPUI_tips_en_us.xml) is among them
    lua_only = not vp_fixes or all(f['path'].endswith('.lua') for f in vp_fixes['files'])
    not_included = (f"no file of Civilization V or of its EXE, and no file of Vox Populi other than the fixed "
                    f"{'Lua ' if lua_only else ''}files named below" if vp_fixes
                    else 'no file of Civilization V or of its EXE, and no file of Vox Populi')
    mh = ''
    if shell_config in COMPOSITE_CONFIGS:
        mh =('\nMinHook (linked into shell_composite.dll, the compositor of this configuration):\n\n'
              + MINHOOK_LICENSE.read_text(encoding='utf-8-sig').replace('\r\n', '\n').rstrip() + '\n')
    src = source_text(source, tools_commit, fork_commit, fork_commit_43)
    test =('THIS IS A TEST BUILD. It is not a release and was not checked with the release journeys.\n\n'
            if test_build else '')
    how = f'How this file was checked: {rebuilt.strip()}\n\n' if rebuilt else ''
    t = f"""Vox Populi 64-bit patch {release_name}, for Vox Populi {vp_version}
{'=' * (len('Vox Populi 64-bit patch ') + len(release_name) + len(', for Vox Populi ') + len(vp_version))}

{test}{how}What this is: an add-on to an installed Vox Populi {vp_version}. The game's own 32-bit EXE stays as it is and draws
the game; Vox Populi's game DLL runs in a separate 64-bit program (VP64Server.exe), so the game's 32-bit address space
no longer holds the DLL's game state. The installer keeps your own Vox Populi DLL beside the patch and can remove the
patch again, putting back every file it replaced.

Reporting problems: {report_url} (say what you did just before, and attach the report folder the patch names when
it shows its error window).

Licence: the patch (the proxy CvGameCore_Expansion2.dll, vp64helper.exe, VP64Server.exe, CvGameDatabase_x64.dll,
CvLocalization_x64.dll{', shell_composite.dll' if shell_config in COMPOSITE_CONFIGS else ''} and the tools that made them) is free
software under the GNU General Public License, version 3 or (at your option) any later version; the text is
VP64-LICENSE.txt. There is NO WARRANTY, to the extent permitted by law.

{src}
Not included: {not_included}. The game, Vox Populi {vp_version}
and the Microsoft Visual C++ 2015-2022 x64 runtime are needed and are installed separately.
{fixes_txt}
Third-party code compiled into the patch's files
------------------------------------------------

Lua 5.1.4 (lua51_x64.dll, built from the unmodified lua.org source archive):

{lua_txt}
zlib 1.2.3 (linked into VP64Server.exe):

{zlib_txt}
zlib {hz_version} (linked into vp64helper.exe, which writes the bug report zip):

{hz_txt}
SQLite 3.7.17 (linked into CvGameDatabase_x64.dll) is in the public domain (https://www.sqlite.org/copyright.html).
SQLite 3.54.1 (linked into VP64Server.exe; the amalgamation in the patch's source, deps/sqlite/) is in the public domain
(https://www.sqlite.org/copyright.html).
{mh}
"""
    # Vox Deorum: a standalone patch ZIP contains no Inno Setup program.
    if inno_licence is not None:
        t += f"""
The installer program
---------------------

This installer was made with Inno Setup 6.2.2 (https://jrsoftware.org/isinfo.php), whose licence follows:

{inno_licence.replace(chr(13) + chr(10), chr(10)).rstrip()}
"""
    return crlf(t).encode('utf-8')
