"""Build the patch's installer .exe from take_release work folders (epic 2600, issue 2602).

    python -I tools/installer/build_installer.py --work <take_release work folder>
                                                 [--work43 <the --major-civs 43 work folder>] --out <dir>
                                                 [--test-build] [--release-name NAME] [--deps DIR]
                                                 [--install-inc install_stub.iss] [--stage-only]
                                                 [--version-table FILE (test builds only)]

It reads each work folder's state.json: the `pack` stage's outputs (the pack folder vp64pack/ and its manifest.json) and
the `build` stage's outputs (`proxy_dll`, whose folder also holds vp64helper.exe; the layout, for the compositor of an
i2 release; `x64_out`, for the toolset of the x64 build). It refuses a work folder whose build or pack stage is not ok,
a pack whose files differ from its manifest, a --work43 folder whose manifest is not `"major_civs": 43` (or a --work
folder that is), and two folders of different releases or configurations. The configuration (thin | i2 | i3) is the
pack manifest's `shell_config` (absent = thin; issue 2602, MC #3197); there is no switch for it. i3 (ticket 0574, D195)
is i2's payload plus the manifest's option set as VP64/release-options.txt, which install.iss writes into the player's
VP64Options.ini before `vp64helper on` (and the removal puts the file back by SHA-256); the two folders' option sets
must be equal.

Ticket 0837: without --test-build the pack must carry the compositor (manifest shell_config i2 or i3); a thin pack (the
key absent or "thin") is refused, exit 4, before the art-check: beta 5's first take was thin by accident and is the
product of no release since increment 2.

Without --test-build every work folder must pass `take_release.py <tag> --art-check --work <dir>` (D162), before
staging and again on the staged variant folder (--build-folder); --test-build skips that and marks the installer's
name (`-TEST`) and its welcome text as a test build.

It stages <out>/payload/<variant>/ (std, and m43 with --work43): exactly the files that go into the folder of Vox
Populi's DLL, `(1) Community Patch`:
    CvGameCore_Expansion2.dll   the 32-bit proxy (the build's proxy/bin)
    vp64helper.exe              the build's proxy/bin
    vpproxy.ini                 mode=on, fallback_dll=CvGameCore_Expansion2_x86.dll, x64_dir=VP64, pack=1 (CRLF; 0324)
    VP64-LICENSE.txt            GPL-3.0 (this repository's LICENSE, CRLF)
    VP64-NOTICE.txt             tools/installer/notices.py
    VP64/                       the pack (vp64pack/), byte for byte
    shell_composite.dll, shell_composite.sha256    i2 only: the build's compositor and a manifest naming it and the proxy
    shell_composite.ini         i2 only: the compositor's configuration from beside the build's compositor, byte for
                                byte (ticket 0490; the layout carries it since 0464); an i2 build without it is refused
                                (i3: the same three files)
    VP64/release-options.txt    i3 only (ticket 0574): the option set, "Section<TAB>Key<TAB>Value" rows
and, when the version table of Vox Populi's own Lua fixes (vp_lua_fixes.tsv, ticket 0638, D225) has rows for the
release whose 32-bit DLL a variant accepts, <out>/payload/vpfix/ (shared by both variants):
    vpfix.tsv                   the rows install.iss reads (the release, its DLLs, one line per file)
    <mod folder>/<path>         upstream's fixed file, taken from the Community-Patch-DLL clone (--vp-clone) with
                                vp_releases.blob_bytes (<commit>:<path>, checked against the blob's own name, ticket
                                5775), LF turned into CRLF as VP's installer lays it, and checked
                                against the table's SHA-256 (and the release's own file against its installed SHA-256)
                                at build time; nothing of Vox Populi's is in this repository
                                (ticket 0917: a fix of the patch's own, a row with commits own:<id>, is the release's
                                file from the clone with vp_own_fixes.py's edits made, CRLF, checked the same way;
                                vp_own_fixes.SHIPPED = False or --no-own-vp-fixes leaves such rows out)
then writes <out>/payload.iss (the generated include: release, VP version and link, configuration, the minimum VC++
runtime, the variants' accepted 32-bit DLLs, the payload's file list with SHA-256, the version table) and
<out>/notice.txt (the welcome notice), and compiles tools/installer/patch64.iss with Inno Setup 6.2.2's ISCC.exe
(pinned by SHA-256; another is refused; used as installed, nothing installed). Output: <out>/<name>.exe with <name> =
VP64-Patch-<release>-for-VP<x.y.z>[-TEST], <out>/SHA256SUMS.txt and <out>/build-record.json; then (ticket 5721)
tools/release/package.py writes <out>/vp64-package.json and the two VP64-Package-*.zip and adds their lines to
SHA256SUMS.txt after the .exe's (release-builds.md 37); a refusal there refuses the build (exit 4).
Ticket 5722: each variant's staged server.exe also runs --write-options-live (the options' live groups and multiplayer
rules for the package); a release build whose server lacks that verb is refused (exit 4) unless --no-live-fields "<why>"
names the reason (epic 5672, MC #54422: a hotfix on a take older than 5722 only, never a beta-10 or later take).

One-off 9081: the options page. After staging, each variant's STAGED VP64/server.exe runs as `server.exe
--write-options <ini> --write-options-schema <tsv>` (60 s, no window, working folder <out>/options/<variant>/, where
the two files stay); options_schema.py checks them against each other and derives the page, written into payload.iss
as procedure P64OptData; build-record.json gets `options_page`. A server.exe without the verbs, or outputs that do not
agree, refuse the build (exit 4). No option is listed by hand here.
Ticket 5388 (D392): an i3 manifest may carry "option_offers" {section: {key: int}} (pack.py --option-offers, from the
descriptor's "option_offers"): the value an "a to b" radio button's number box shows when the option's value lies
outside that range; an offer outside every such range of its option, or on a checkbox or text option, refuses the
build (exit 4); the variants must carry the same offers.

Every staged file gets the fixed modification time FIXED_MTIME, so that the same work folders give the same payload
and installer bytes (installer-notes 12). <out> must not exist or be empty.

Exit codes: 0 built; 1 failed (a tool or a file); 2 usage; 3 a gate refused the compile (perf/quietlock); 4 refused
(a work folder, a pack, a mismatch, D162). Python standard library only.
"""
from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
sys.path.insert(0, str(HERE))
import notices  # noqa: E402
import option_presets  # noqa: E402  (ticket 6121: the page's preset buttons, from the options menu's own definition)
import rebuilt_proxy  # noqa: E402  (ticket 6054: a proxy built again after the journeys, bound to its hashes)
import options_schema  # noqa: E402  (one-off 9081: the options page from the staged server.exe's own table)
import vp_releases  # noqa: E402  (ticket 5775: blob_bytes, the checked bytes of a file in the Vox Populi clone)
import vpui_check  # noqa: E402  (ticket 5096: Vox Populi's interface files, per release)

ISCC = Path('C:/Program Files (x86)/Inno Setup 6/ISCC.exe')
ISCC_SHA256 = '29856cf82d9a993afd7da8f99fb89f24d65ce3271c5b042cf387257c8fd7660f'   # Inno Setup 6.2.2 (MC #3196)
SCRIPT = HERE / 'patch64.iss'
VERSION_TABLE = HERE / 'vp_releases.tsv'
FIXED_MTIME = 1767225600          # 2026-01-01 00:00:00 UTC: every staged file's time (reproducible installer)
OK = 'ok'
VPPROXY_INI = ('# vpproxy.ini of the Vox Populi 64-bit patch, written by its installer.\r\n'
               '# mode=on: the 64-bit server runs the game. mode=off: Vox Populi\'s own 32-bit DLL\r\n'
               '# (CvGameCore_Expansion2_x86.dll beside this file) runs it, as without the patch.\r\n'
               'mode=on\r\n'
               'fallback_dll=CvGameCore_Expansion2_x86.dll\r\n'
               'x64_dir=VP64\r\n'
               'pack=1\r\n')
PROXY = 'CvGameCore_Expansion2.dll'
HELPER = 'vp64helper.exe'
COMPOSITE = 'shell_composite.dll'
COMPOSITE_SHA = 'shell_composite.sha256'
COMPOSITE_INI = 'shell_composite.ini'   # ticket 0490: shipped beside the compositor (its built-in defaults are the same values)
CONFIGS = ('thin', 'i2', 'i3')            # the manifest's shell_config (i3: ticket 0574)
COMPOSITE_CONFIGS = ('i2', 'i3')          # the configurations that ship the compositor
OPTION_SET = 'release-options.txt'        # ticket 0574: VP64\release-options.txt of an i3 payload (install.iss reads it)
VP_FIX_TABLE = HERE / 'vp_lua_fixes.tsv'  # ticket 0638 (D225): Vox Populi's own Lua fixes, by release
# Ticket 5625: the Community-Patch-DLL clone has NO default (it was a clone in the user's own GitHub folder, which beta 9's
# take found behind the fix table, 5569 G1a #44504): --vp-clone, else the setting C5_VP_CLONE (the tier stages pass
# --vp-clone, take_tier.py --vp-clone), else a build that places Vox Populi's own Lua fixes is refused
VP_CLONE_SETTING = 'C5_VP_CLONE'
VPFIX = 'vpfix'                           # the payload folder of the fixes (beside std/ and m43/)
# Ticket 0767: a Vox Populi release that cannot load the saves of an earlier one. {the build's VP version: (the earlier
# version whose refusal gets the sentence, the sentence)}. Upstream 0848d52cc (#13643, in Release-5.5) adds a field to
# CvPlayer::Serialize without a version guard, so 5.5 cannot load a game saved under 5.4.8 (found by 0766, 2026-11-25).
SAVE_NOTES = {
    '5.5': ('5.4.8', 'Games saved under Vox Populi 5.4.8 do not load under Vox Populi 5.5 (a change in Vox Populi '
                     'itself, not in the patch).'),
    # Ticket 5384 (D396): a 5.5.1 build refuses 5.4.8 too, and 5.4.8's saves do not load under 5.5.1 either (it
    # descends from 5.5). A 5.5 player gets no sentence: no DLL change from Release-5.5 to Release-5.5.1 touches what a
    # save writes or reads (5381's upstream-table.md H2; 5384's loads of the 5.5 saves G and L on a 5.5.1 copy).
    '5.5.1': ('5.4.8', 'Games saved under Vox Populi 5.4.8 do not load under Vox Populi 5.5.1 (a change in Vox Populi '
                       'itself, not in the patch).'),
}
NAME_RE = re.compile(r'^[A-Za-z0-9][A-Za-z0-9._-]*$')
UPSTREAM = 'https://github.com/VoxPopuliTeam/Vox-Populi/releases/tag/'   # D378 (was LoneGazebo/Community-Patch-DLL)
VARIANTS = (('std', 22), ('m43', 43))
# one-off 9081: run at build time with the options verbs (srv_write_options.h). Ticket 5135 (D366): VP64Server.exe; a
# pack made before 5135 has server.exe; a pack with both is refused (the old name would ship beside the new one)
SERVER_EXE = 'VP64/VP64Server.exe'
SERVER_EXE_OLD = 'VP64/server.exe'
SERVER_TIMEOUT_S = 60
CREATE_NO_WINDOW = 0x08000000


class Refused(Exception):
    """A refusal of the inputs (exit 4)."""


class Failed(Exception):
    """A failure of a tool or a file (exit 1)."""


def sha256_file(p) -> str:
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def _load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def release_pack():
    return _load('release_pack_2602', REPO / 'tools' / 'release' / 'pack.py')


def release_package():
    """tools/release/package.py (ticket 5721): vp64-package.json and the package zips, after the .exe."""
    return _load('release_package_5721', REPO / 'tools' / 'release' / 'package.py')


def shell_manifest():
    return _load('shell_manifest_2602', REPO / 'proxy' / 'tools' / 'shell_manifest.py')


def release_descriptor():
    """tools/release/descriptor.py (ticket 0574: parse_options checks an i3 manifest's option set as the descriptor's).
    Loaded once and registered in sys.modules: its dataclasses look their module up there while the class is made."""
    name = 'release_descriptor_0574'
    if name not in sys.modules:
        spec = importlib.util.spec_from_file_location(name, REPO / 'tools' / 'release' / 'descriptor.py')
        mod = importlib.util.module_from_spec(spec)
        sys.modules[name] = mod
        try:
            spec.loader.exec_module(mod)
        except BaseException:
            sys.modules.pop(name, None)
            raise
    return sys.modules[name]


def option_set_text(options: dict) -> bytes:
    """VP64/release-options.txt of an i3 payload (ticket 0574): one row "Section<TAB>Key<TAB>Value" per option, sorted,
    CRLF; install.iss writes them into the player's VP64Options.ini before `vp64helper on`."""
    rows = ['# The option set of this release (configuration i3): written into VP64Options.ini by the installer.']
    for sec in sorted(options, key=str.lower):
        for key in sorted(options[sec], key=str.lower):
            rows.append(f'{sec}\t{key}\t{int(options[sec][key])}')
    return ('\r\n'.join(rows) + '\r\n').encode('ascii')


# ------------------------------------------------------------------------------------------------- the work folders

class Work:
    """One take_release work folder: its state, the pack and the build files the installer needs."""

    def __init__(self, path, want_major):
        self.path = Path(path)
        sp = self.path / 'state.json'
        if not sp.is_file():
            raise Refused(f'{self.path}: no state.json (not a take_release work folder)')
        try:
            self.state = json.loads(sp.read_text(encoding='utf-8'))
        except ValueError as e:
            raise Refused(f'{sp}: not readable JSON ({e})')
        self.state_sha = sha256_file(sp)
        self.tag = self.state.get('tag')
        st = {e.get('name'): e for e in self.state.get('stages') or []}
        for name in ('build', 'pack'):
            s = st.get(name)
            if not s or s.get('status') != OK:
                raise Refused(f'{self.path}: the {name} stage is {(s or {}).get("status", "missing")}, not ok: run '
                              f'take_release.py {self.tag} --work {self.path} first')
        self.build, self.packout = st['build'].get('outputs') or {}, st['pack'].get('outputs') or {}
        self.pack = Path(self.packout.get('pack') or '')
        mp = Path(self.packout.get('manifest') or self.pack / 'manifest.json')
        if not mp.is_file():
            raise Refused(f'{self.path}: the pack stage\'s manifest {mp} is missing')
        self.manifest_bytes = mp.read_bytes()
        self.manifest = json.loads(self.manifest_bytes.decode('utf-8'))
        self.major = int(self.manifest.get('major_civs', 22))
        if self.major != want_major:
            raise Refused(f'{self.path}: its pack is for {self.major} major civilizations (manifest major_civs), this '
                          f'option takes the {want_major} one')
        self.release = self.manifest.get('release')
        if self.release != self.tag:
            raise Refused(f'{self.path}: the manifest\'s release {self.release!r} is not the state\'s {self.tag!r}')
        self.config = self.manifest.get('shell_config', 'thin')
        if self.config not in CONFIGS:
            raise Refused(f'{mp}: shell_config {self.config!r}: one of {", ".join(CONFIGS)}')
        # ticket 0574: i3 carries its option set in the manifest ({} allowed); no other configuration has one
        self.options = self.manifest.get('options')
        if self.config == 'i3':
            if not isinstance(self.options, dict):
                raise Refused(f'{mp}: shell_config i3 without an "options" object')
            rd = release_descriptor()
            try:
                rd.parse_options(str(mp), 'options', self.options)
            except rd.DescriptorError as e:
                raise Refused(f'{mp}: {e}')
            if not any(self.options.values()):
                raise Refused(f'{mp}: shell_config i3 with an empty option set: an i3 release names the options it sets '
                              '(else it is i2)')
        elif self.options is not None:
            raise Refused(f'{mp}: an "options" set, but shell_config {self.config!r} (only i3 has one)')
        # ticket 5388 (D392): the option offers, {section: {key: int}}: the number box values of the options page
        # (options_schema.build_page checks them against the schema); i3 only, absent = none
        self.offers = self.manifest.get('option_offers')
        if self.offers is not None:
            if self.config != 'i3':
                raise Refused(f'{mp}: "option_offers", but shell_config {self.config!r} (only i3 has them)')
            rd = release_descriptor()
            try:
                rd.parse_options(str(mp), 'option_offers', self.offers)
            except rd.DescriptorError as e:
                raise Refused(f'{mp}: {e}')
        self.check_pack()
        self.proxy = Path(self.build.get('proxy_dll') or '')
        if not self.proxy.is_file():
            raise Refused(f'{self.path}: the build\'s proxy {self.proxy} is missing')
        self.helper = self.proxy.parent / HELPER
        if not self.helper.is_file():
            raise Refused(f'{self.path}: the build has no {HELPER} beside its proxy ({self.helper}): a build older than '
                          'issue 3520 cannot be installed')
        self.layout = Path(self.build.get('x64_layout') or self.proxy.parent.parent.parent)
        self.composite = None
        self.composite_ini = None
        if self.config in COMPOSITE_CONFIGS:
            comp = release_pack().build_composite(self.layout)
            if comp is None:
                raise Refused(f'{self.path}: the release is {self.config} (manifest shell_config) but its build {self.layout} '
                              'has no compositor (shell_composite.dll)')
            self.composite = comp
            # ticket 0490: the compositor's configuration goes with it (take_release lays it out beside the DLL, 0464)
            ini = Path(comp).parent / COMPOSITE_INI
            if not ini.is_file():
                raise Refused(f'{self.path}: the release is i2 but its build has no {COMPOSITE_INI} beside the '
                              f'compositor ({ini}): a layout older than ticket 0464 cannot be installed')
            self.composite_ini = ini

    def check_pack(self):
        m = self.manifest
        want = {m['x64_dll']['file']: m['x64_dll']['sha256'], m['purity']['file']: m['purity']['sha256']}
        want.update(m.get('files') or {})
        for f, h in want.items():
            p = self.pack / f
            if not p.is_file() or sha256_file(p) != h.lower():
                raise Refused(f'{self.path}: the pack file {p} is missing or differs from its manifest')
        names = {p.name for p in self.pack.iterdir()}
        extra = names - set(want) - {'manifest.json'}
        if extra:
            raise Refused(f'{self.path}: the pack {self.pack} holds files its manifest does not name: {sorted(extra)}')

    def x86_hashes(self):
        return [e['sha256'].lower() for e in self.manifest['x86_dlls']]

    def toolset(self):
        """(VCToolsVersion, the build-summary.json it came from) of the x64 build, or (None, None)."""
        out = self.build.get('x64_out')
        if not out or not Path(out).is_dir():
            return None, None
        for p in sorted(Path(out).rglob('build-summary.json')):
            try:
                v = (json.loads(p.read_text(encoding='utf-8')).get('versions') or {}).get('MSVC (VCToolsVersion)')
            except (OSError, ValueError):
                continue
            if v and re.match(r'^\d+\.\d+(\.\d+)*$', v):
                return v, str(p)
        return None, None


WAIVABLE_VARIANTS = ('m43',)       # ticket 0574 (D199): only the 43-civ variant's art-check can be waived
DECISION_RE = re.compile(r'\bD\d{2,4}\b')


def art_check_waivers(a, works) -> dict:
    """{variant: reason} from --art-check-waiver VARIANT REASON (ticket 0574, the owner's D199: the 43-civ variant may ship on
    the standard variant's D162 pass and its own validated take when its journeys cannot be played). The reason must
    name a decision (D<number>); only WAIVABLE_VARIANTS; never with --test-build (it has no art-check); the variant
    must be in this build; the standard variant's check is never waived. Refused otherwise."""
    out = {}
    for variant, reason in (a.art_check_waiver or []):
        if variant not in WAIVABLE_VARIANTS:
            raise Refused(f'--art-check-waiver {variant}: only {", ".join(WAIVABLE_VARIANTS)} can be waived')
        if not DECISION_RE.search(reason or ''):
            raise Refused(f'--art-check-waiver {variant}: the reason must name the decision that allows it '
                          f'(D<number>), not {reason!r}')
        if a.test_build:
            raise Refused('--art-check-waiver with --test-build: a test build has no art-check to waive')
        if variant not in works:
            raise Refused(f'--art-check-waiver {variant}: this build has no {variant} variant')
        if variant in out:
            raise Refused(f'--art-check-waiver {variant} given twice')
        out[variant] = reason.strip()
    return out


def art_check(work: Work, folder=None):
    """D162: take_release.py <tag> --art-check --work <dir> [--build-folder <folder>]. Returns (exit code, lines)."""
    cmd = [sys.executable, '-I', str(REPO / 'tools' / 'release' / 'take_release.py'), work.tag, '--art-check',
           '--work', str(work.path)] + (['--build-folder', str(folder)] if folder else [])
    r = subprocess.run(cmd, capture_output=True, text=True)
    return r.returncode, [ln for ln in (r.stdout + r.stderr).splitlines() if ln.strip()]


# ------------------------------------------------------------------------------------------------- the version table

def read_table(path):
    rows = []
    for ln in Path(path).read_text(encoding='utf-8').splitlines():
        if not ln.strip() or ln.startswith('#'):
            continue
        parts = ln.split('\t')
        # ticket 5493: a sixth column, modinfo (the release's (1)/(2) .modinfo SHA-256s, comma-separated, or '-');
        # a five-column table (an older one, a test fixture) checks no .modinfo
        if len(parts) not in (5, 6) or not re.match(r'^[0-9a-f]{64}$', parts[0]) or (
                len(parts) == 6 and not re.match(r'^(-|[0-9a-f]{64}(,[0-9a-f]{64})*)$', parts[5])):
            raise Refused(f'{path}: a row that is not sha256<TAB>size<TAB>release<TAB>major_civs<TAB>link'
                          f'[<TAB>modinfo]: {ln[:80]!r}')
        rows.append({'sha256': parts[0], 'release': parts[2], 'major': int(parts[3]), 'link': parts[4],
                     'modinfo': parts[5] if len(parts) == 6 else '-'})
    return rows


def vp_of(std: Work, rows):
    """(x.y.z, link) of the Vox Populi release the standard pack fits: the version table's row of its first accepted
    32-bit DLL (the tag's), else the release name (Release-x.y.z) and upstream's tag page."""
    h = std.x86_hashes()[0]
    for r in rows:
        if r['sha256'] == h:
            return r['release'].replace('Release-', '', 1), r['link']
    return std.release.replace('Release-', '', 1), UPSTREAM + std.release


def min_vc(works):
    """(the minimum runtime version 'major.minor.build', where it came from, grade). The x64 files link the MSVC STL of
    the toolset they were built with (build.py's build-summary.json records VCToolsVersion); the runtime must be at least
    that toolset's version. Without a record, the build machine's installed runtime [I]."""
    found = [(w.toolset(), w) for w in works]
    vers = [(v, src) for (v, src), _w in found if v]
    if len(vers) == len(works):
        v, src = max(vers, key=lambda x: [int(n) for n in x[0].split('.')])
        return '.'.join(v.split('.')[:3]), f'VCToolsVersion of the x64 build ({src})', 'C'
    try:
        import winreg
        k = winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r'SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64', 0,
                           winreg.KEY_READ | winreg.KEY_WOW64_64KEY)
        maj, minor, bld = (winreg.QueryValueEx(k, n)[0] for n in ('Major', 'Minor', 'Bld'))
        return f'{maj}.{minor}.{bld}', ('the build machine\'s installed runtime (HKLM ...\\VC\\Runtimes\\x64): the x64 '
                                        'build left no build-summary.json'), 'I'
    except OSError as e:
        raise Refused(f'no toolset record in the x64 build and no runtime on this machine to fall back on ({e})')


# ------------------------------------------------------------------------------------------------- staging

def vp_reference(work: Work, rows):
    """Ticket 5494: the lines vpproxy.ini gets after pack=1 for the proxy's run-time check of Vox Populi's data files
    (proxy_report.cpp VpDataLine, 5493's rule): vp_release= the release of the first version-table row whose DLL the
    variant accepts (the manifest's x86_dlls, the tag's first) and vp_modinfo= the sorted union of the .modinfo SHA-256s
    of every such row. '' when no such row has hashes (a 5-column table, '-' rows, a DLL in no row) or no rows are given."""
    if not rows:
        return ''
    accepted = work.x86_hashes()
    hit = [r for h in accepted for r in rows if r['sha256'] == h and r['modinfo'] not in ('', '-')]
    if not hit:
        return ''
    hashes = sorted({x for r in hit for x in r['modinfo'].split(',')})
    return f"vp_release={hit[0]['release']}\r\nvp_modinfo={','.join(hashes)}\r\n"


def stage_variant(work: Work, dst: Path, notice_bytes: bytes, rows=()):
    dst.mkdir(parents=True)
    shutil.copyfile(work.proxy, dst / PROXY)
    shutil.copyfile(work.helper, dst / HELPER)
    (dst / 'vpproxy.ini').write_bytes((VPPROXY_INI + vp_reference(work, rows)).encode('ascii'))   # 5494: + the reference
    (dst / 'VP64-LICENSE.txt').write_bytes(notices.licence_bytes())
    (dst / 'VP64-NOTICE.txt').write_bytes(notice_bytes)
    (dst / 'VP64').mkdir()
    for p in sorted(work.pack.iterdir()):
        shutil.copyfile(p, dst / 'VP64' / p.name)
    if work.config == 'i3':   # ticket 0574: the option set the installer writes into VP64Options.ini
        (dst / 'VP64' / OPTION_SET).write_bytes(option_set_text(work.options))
    if work.config in COMPOSITE_CONFIGS:
        shutil.copyfile(work.composite, dst / COMPOSITE)
        shutil.copyfile(work.composite_ini, dst / COMPOSITE_INI)   # ticket 0490
        sm = shell_manifest()
        (dst / COMPOSITE_SHA).write_text(sm.manifest_text(sha256_file(dst / PROXY), sha256_file(dst / COMPOSITE),
                                                          'installer build, issue 2602'), encoding='ascii', newline='\n')
    if sha256_file(dst / 'VP64' / 'manifest.json') != hashlib.sha256(work.manifest_bytes).hexdigest():
        raise Failed(f'{dst}: the copied manifest differs from the pack\'s')


_VP_LUA_FIXES = []


def vp_lua_fixes_mod():
    """tools/installer/vp_lua_fixes.py (ticket 0638's table and its rules), loaded once."""
    if not _VP_LUA_FIXES:
        _VP_LUA_FIXES.append(_load('vp_lua_fixes_0638', HERE / 'vp_lua_fixes.py'))
    return _VP_LUA_FIXES[0]


def vp_fix_rows(works, table_path, own=True):
    """Ticket 0638 (D225): (release, dll hashes, file rows, left rows) of Vox Populi's own Lua fixes for the VP release
    whose 32-bit DLL a variant of this build accepts, or None when the table has no such release (a VP release the
    table does not know: no VP file is touched, MC #9044 (d)). own=False (ticket 0917: vp_own_fixes.SHIPPED False or
    --no-own-vp-fixes) leaves out the rows of fixes of the patch's own making."""
    vlf = vp_lua_fixes_mod()
    try:
        t = vlf.read(table_path)
    except (OSError, ValueError) as e:
        raise Refused(f'the fix table {table_path}: {e}')
    accepted = {h for w in works.values() for h in w.x86_hashes()}
    releases = sorted({d['release'] for d in t['dll'] if d['sha256'].lower() in accepted})
    if not releases:
        return None
    if len(releases) > 1:
        raise Refused(f'{table_path}: the build\'s DLLs belong to several releases of the fix table: {releases}')
    rel = releases[0]
    files = [f for f in t['file'] if f['release'] == rel and (own or not f.get('own'))]
    if not files:
        return None
    return rel, sorted(d['sha256'].lower() for d in t['dll'] if d['release'] == rel), files, \
        [f for f in t['left'] if f['release'] == rel]


def _git_show(clone: Path, rev: str, path: str) -> bytes:
    b = vp_releases.blob_bytes(clone, rev, path)   # ticket 5775: a damaged object ends the build
    if b is None:
        raise Refused(f'the clone {clone} has no {rev}:{path}: '
                      '--vp-clone names a Community-Patch-DLL clone that holds the fix commits')
    return b


_OWN_FIXES = []


def own_fixes_mod():
    """Ticket 0917: tools/installer/vp_own_fixes.py (the patch's own edits of Vox Populi's Lua files), loaded once."""
    if not _OWN_FIXES:
        _OWN_FIXES.append(_load('vp_own_fixes_0917', HERE / 'vp_own_fixes.py'))
    return _OWN_FIXES[0]


def _own_fix(fix_id: str, release: str, repo_path: str) -> dict:
    try:
        fix = own_fixes_mod().by_id(fix_id, release)   # ticket 5158: one entry per release
    except KeyError as e:
        raise Refused(f'the fix table names {e}')
    if fix['release'] != release or fix['path'] != repo_path:
        raise Refused(f'the own fix {fix_id} is for {fix["release"]}:{fix["path"]}, the fix table row for '
                      f'{release}:{repo_path}')
    return fix


def own_fixes_shipped() -> bool:
    """Ticket 0917: vp_own_fixes.SHIPPED, the one switch for the fixes of the patch's own making."""
    return bool(own_fixes_mod().SHIPPED)


def vpfix_texts(vp_version: str, count: int, prs, own_whats, lua_only: bool = True):
    """Ticket 0917: the installer's words about the Vox Populi files it can replace, as Pascal string text (quotes
    doubled) for payload.iss: report, caption, text, memo_on (3 lines), memo_off (head), finished (head). Upstream's
    fixes alone (0638's build for 5.4.8) give 0638's words unchanged. Ticket 5113: the upstream part is named by
    vp_lua_fixes.fix_words ('fixes for three crashes and slow map generation'); 0638's words while only its three
    crash fixes are in. Ticket 5476: lua_only False (a text file, VPUI_tips_en_us.xml, among the files) says 'files'
    for 'Lua files'."""
    v = vp_version
    kind = 'Lua ' if lua_only else ''
    vlf = vp_lua_fixes_mod()
    pr = f" (pull request{'s' if len(prs) != 1 else ''} {pr_words(prs)})" if prs else ''
    words = vlf.fix_words(prs) if prs else ''
    if prs and not own_whats:
        # ticket 5535: 'files' once an upstream .xml file (#13841's LoadScreen.xml) is among them (lua_only False)
        t = {'report': f"Vox Populi's own {words}{pr} can be put in place: up to {count} {kind}files "
                       f"of Vox Populi {v} (the box below).",
             'caption': f"Put in Vox Populi's own {words} (recommended)",
             'text': f"This replaces up to {count} {kind}files of Vox Populi {v} with Vox Populi's own later fixes{pr}, "
                     "only where your file is Vox Populi's own; each is backed up, and removing the patch puts them "
                     "back. Untick the box to leave Vox Populi's files untouched.",
             'memo_on': [f"Vox Populi's own {words}{pr}:",
                         f"up to {count} {kind}files of Vox Populi {v} are replaced by Vox Populi's fixed versions,",
                         "each only where it is Vox Populi's own file, backed up first; removing the patch puts them back"],
             'memo_off': f"Vox Populi's own {words}:",
             'finished': "Vox Populi's own crash fixes" if vlf.only_crash_fixes(prs) else "Vox Populi's own fixes"}
    else:
        files = f"{count} {kind}file{'s' if count != 1 else ''}"
        what = '; '.join(own_whats)
        up = ("crash fixes" if vlf.only_crash_fixes(prs) else words) if prs else ''
        short = ("The patch's own change" + ('s' if len(own_whats) > 1 else '') + " to Vox Populi's interface"
                 + (f" and Vox Populi's own {up}" if prs else ''))
        head = short + pr
        # ticket 5113: with upstream's files beside the own change, the text names both kinds of replacement
        by = (f"a changed version ({what})" + (f" or Vox Populi's own later {'fixes' if len(prs) != 1 else 'fix'}{pr}"
                                                if prs else ''))
        t = {'report': f"{head} can be put in place: up to {files} of Vox Populi {v} ({what}; the box below).",
             'caption': f"Put in {short[0].lower()}{short[1:]} (recommended)",
             'text': f"This replaces up to {files} of Vox Populi {v} with {by}, only where your "
                     "file is Vox Populi's own; each is backed up, and removing the patch puts it back. Untick the "
                     "box to leave Vox Populi's files untouched.",
             'memo_on': [f"{head}:", f"up to {files} of Vox Populi {v} replaced by the changed versions ({what}),",
                         "each only where it is Vox Populi's own file, backed up first; removing the patch puts them back"],
             'memo_off': f"{head}:",
             'finished': "Vox Populi files changed by the patch"}
    return t


def stage_vpfix(dst: Path, clone: Path, release: str, dlls, files):
    """<payload>/vpfix/: upstream's fixed files (installed form, CRLF) and vpfix.tsv for install.iss. Every file is
    checked against the table's SHA-256, and the release's own file against its installed SHA-256 (the table and the
    clone must agree)."""
    if not (clone / '.git').exists():
        raise Refused(f'--vp-clone {clone} is not a git clone (the fixes come from a Community-Patch-DLL clone)')
    # ticket 5113 (MC #26713): a fix of an open pull request only while the clone's ref of it is at the pinned head
    why = vp_lua_fixes_mod().open_pr_refused(clone, sorted({p for f in files for p in f.get('prs', [])}))
    if why:
        raise Refused(why)
    dst.mkdir(parents=True)
    lines = ['# vpfix.tsv: Vox Populi\'s own Lua fixes placed by the installer (ticket 0638); written by '
             'build_installer.py', f'release\t{release}']
    lines += [f'dll\t{h}' for h in dlls]
    for f in files:
        repo_path = f"{f['mod']}/{f['path']}"
        for rev, want, what in ((release, f['sha_installed'], 'installed'), (f['commits'][-1], f['sha_fixed'], 'fixed')):
            if what == 'installed' and want == vp_lua_fixes_mod().ABSENT:
                # ticket 5295 (MC #34915): a file the fixes ADD to the game folder (GAME_ADDED): the release has none
                if repo_path not in vp_lua_fixes_mod().GAME_ADDED or f.get('own'):
                    raise Refused(f'the fix table row {repo_path} has no installed hash but is not a file the fixes add')
                if subprocess.run(['git', '-C', str(clone), 'cat-file', '-e', f'{release}:{repo_path}'],
                                  capture_output=True).returncode == 0:
                    raise Refused(f'{release}:{repo_path} exists; the fix table row says the fixes add it')
                continue
            if f.get('own') and what == 'fixed':   # ticket 0917: the release's file with the patch's own edits
                own_fix = _own_fix(f['own'], release, repo_path)
                ofm = own_fixes_mod()
                try:
                    b = ofm.apply(own_fix, _git_show(clone, release, repo_path))
                except ofm.EditRefused as e:
                    raise Refused(f'the own fix {f["own"]}: {e}')
                rev = f'{release} + own fix {f["own"]}'
            elif what == 'fixed' and any(f.get('applied') or []):
                # ticket 5131: commits made on top of the fixes before them by a 3-way merge (apply:<commit> in the
                # table): the file is made again from the release's file the generator's way (vp_lua_fixes.apply_chain)
                vlf = vp_lua_fixes_mod()
                try:
                    b, _applied, why = vlf.apply_chain(clone, release, repo_path, list(zip(f['commits'], f['applied'])))
                except vlf.Refused as e:
                    raise Refused(str(e))
                if why:
                    raise Refused(f'{repo_path}: {why}')
                rev = f'{release} + ' + ','.join(c[:9] for c in f['commits'])
            else:
                b = _git_show(clone, rev, repo_path)
            if b'\r' in b:
                raise Refused(f'{rev}:{repo_path} holds a CR: its installed form is not known')
            b = b.replace(b'\n', b'\r\n')
            got = hashlib.sha256(b).hexdigest()
            if got != want:
                raise Refused(f'{rev}:{repo_path}: SHA-256 {got} of its {what} form, the fix table says {want}')
        out = dst.joinpath(f['mod'], *f['path'].split('/'))
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(b)
        rel_bs = f['mod'] + '\\' + f['path'].replace('/', '\\')
        lines.append('\t'.join(['file', rel_bs, f['sha_installed'], f['sha_fixed'], f['ui'] or '-',
                                'own' if f.get('own') else ','.join(str(p) for p in f['prs'])]))
    (dst / 'vpfix.tsv').write_bytes(('\r\n'.join(lines) + '\r\n').encode('ascii'))


def run_options_verbs(variant_dir: Path, run_dir: Path):
    """One-off 9081: runs the STAGED variant's VP64/server.exe --write-options <ini> --write-options-schema <tsv> in
    run_dir (its working folder; timeout 60 s, no window). Returns (ini text, schema text, server.exe SHA-256); Refused
    (exit 4) when it does not start, times out, exits non-zero or leaves a file missing or not UTF-8."""
    exe, old = variant_dir / SERVER_EXE, variant_dir / SERVER_EXE_OLD
    if exe.is_file() and old.is_file():
        raise Refused(f'{variant_dir / "VP64"} holds both {exe.name} and {old.name}: a pack has one server (ticket 5135)')
    if not exe.is_file() and old.is_file():
        exe = old   # ticket 5135: a pack made before the rename
    if not exe.is_file():
        raise Refused(f'{exe} is missing: the options page is made by the staged server')
    run_dir.mkdir(parents=True)
    ini, tsv = run_dir / 'VP64Options.default.ini', run_dir / 'options-schema.tsv'
    try:
        r = subprocess.run([str(exe), '--write-options', str(ini), '--write-options-schema', str(tsv)], cwd=str(run_dir),
                           capture_output=True, timeout=SERVER_TIMEOUT_S, creationflags=CREATE_NO_WINDOW)
    except subprocess.TimeoutExpired:
        raise Refused(f'{exe} --write-options did not end within {SERVER_TIMEOUT_S} s')
    except OSError as e:
        raise Refused(f'{exe} --write-options could not be started ({e}): not a server.exe of one-off 9081 or later')
    if r.returncode != 0:
        said = (r.stdout + r.stderr).decode('utf-8', 'replace').strip().splitlines()
        raise Refused(f'{exe} --write-options --write-options-schema exit {r.returncode}' +
                      (f' ({said[-1]})' if said else '') + ': a server.exe older than one-off 9081 has no such verb')
    try:
        return ini.read_bytes().decode('utf-8'), tsv.read_bytes().decode('utf-8'), sha256_file(exe)
    except (OSError, UnicodeDecodeError) as e:
        raise Refused(f'{exe} --write-options exit 0 but its files are missing or not UTF-8 ({e})')


LIVE_FILE = 'options-live.tsv'                     # ticket 5722: <out>/options/<variant>/, beside the schema
LIVE_CHECK_FILE = 'options-schema.live-check.tsv'   # the schema the server writes beside it (compared, then deleted)


def run_options_live(variant_dir: Path, run_dir: Path):
    """Ticket 5722: the STAGED variant's server.exe --write-options-schema <check> --write-options-live <tsv> in run_dir
    (after run_options_verbs). The new verb is always given beside the schema verb: a server.exe older than 5722 then
    answers exit 2 ("the options verbs take no other argument") instead of starting the game server. Returns the live
    text (UTF-8), or None for a server.exe without the verb; Refused on any other failure, or when the schema written
    beside it is not the options-schema.tsv of run_options_verbs."""
    exe = variant_dir / SERVER_EXE
    if not exe.is_file():
        exe = variant_dir / SERVER_EXE_OLD   # run_options_verbs has refused a pack with both or neither
    live, check = run_dir / LIVE_FILE, run_dir / LIVE_CHECK_FILE
    try:
        r = subprocess.run([str(exe), '--write-options-schema', str(check), '--write-options-live', str(live)],
                           cwd=str(run_dir), capture_output=True, timeout=SERVER_TIMEOUT_S, creationflags=CREATE_NO_WINDOW)
    except subprocess.TimeoutExpired:
        raise Refused(f'{exe} --write-options-live did not end within {SERVER_TIMEOUT_S} s')
    except OSError as e:
        raise Refused(f'{exe} --write-options-live could not be started ({e})')
    said = (r.stdout + r.stderr).decode('utf-8', 'replace').strip().splitlines()
    if r.returncode == 2 and any('take no other argument' in s for s in said):
        for p in (live, check):
            if p.exists():
                p.unlink()
        return None
    if r.returncode != 0:
        raise Refused(f'{exe} --write-options-schema --write-options-live exit {r.returncode}'
                      + (f' ({said[-1]})' if said else ''))
    try:
        same = check.read_bytes() == (run_dir / 'options-schema.tsv').read_bytes()
        text = live.read_bytes().decode('utf-8')
    except (OSError, UnicodeDecodeError) as e:
        raise Refused(f'{exe} --write-options-live exit 0 but its files are missing or not UTF-8 ({e})')
    if not same:
        raise Refused(f'{exe}: the schema written beside --write-options-live differs from {run_dir / "options-schema.tsv"}')
    check.unlink()
    return text


def options_live(payload: Path, works, out: Path, test_build: bool, no_live_why: str | None = None):
    """Ticket 5722: each variant's <out>/options/<variant>/options-live.tsv (run_options_live). A server.exe without the
    verb: a --test-build goes on with one LOUD line (the package manifest's options then carry no live and multiplayer
    fields), a release build is refused (exit 4) unless --no-live-fields names why (no_live_why; epic 5672, the MC's
    #54422: a hotfix built on a take older than 5722, never a beta-10 or later take). The variants must give the same
    file. Returns the build record's entry ({'sha256': ...} or None)."""
    texts = {v: run_options_live(payload / v, out / 'options' / v) for v in works}
    without = [v for v, t in texts.items() if t is None]
    if without and len(without) != len(texts):
        raise Refused(f'the staged server.exe of {", ".join(without)} has no --write-options-live, that of the other '
                      'variant has: one build of the server per installer')
    if no_live_why and not without:
        raise Refused('--no-live-fields, but the staged server.exe has --write-options-live: leave the switch out')
    if without:
        if no_live_why:
            print('build_installer: LOUD: --no-live-fields: the staged server.exe has no --write-options-live (older than '
                  f'ticket 5722), so the package manifest\'s options carry no live and multiplayer fields: {no_live_why}',
                  flush=True)
            return None
        if not test_build:
            raise Refused('the staged server.exe has no --write-options-live (ticket 5722): a release\'s package '
                          'manifest carries every option\'s live group and multiplayer rule (a hotfix on a take older '
                          'than 5722: --no-live-fields "<why>")')
        print('build_installer: LOUD: the staged server.exe has no --write-options-live (older than ticket 5722): the '
              'package manifest\'s options carry no live and multiplayer fields (a test build goes on)', flush=True)
        return None
    first = next(iter(texts))
    for v, t in texts.items():
        if t != texts[first]:
            raise Refused(f'the {v} variant\'s server.exe gives another {LIVE_FILE} than the {first} variant\'s')
    return {'file': LIVE_FILE, 'sha256': hashlib.sha256(texts[first].encode('utf-8')).hexdigest()}


def offer_keys(offers) -> dict:
    """Ticket 5388: the manifest's "option_offers" {section: {key: int}} as options_schema.build_page takes them,
    {(section, key) lower case: int} ({} for None)."""
    return {(s.lower(), k.lower()): int(v) for s, keys in (offers or {}).items() for k, v in keys.items()}


def options_page(payload: Path, works, out: Path, config: str):
    """One-off 9081: (the lines of procedure P64OptData, the build record's entry). Each variant's staged server.exe
    writes the default file and the schema into <out>/options/<variant>/; they must be equal across the variants and
    agree with each other (options_schema.build_page); the starting values take the release's option set from the
    staged VP64/release-options.txt; ticket 5388: the number boxes take the release's option offers (the first
    variant's manifest "option_offers"; main() refuses variants that differ)."""
    texts = {v: run_options_verbs(payload / v, out / 'options' / v) for v in works}
    first = next(iter(works))
    for v in works:
        if texts[v][:2] != texts[first][:2]:
            raise Refused(f'the {v} variant\'s server.exe gives another options schema or default file than the '
                          f'{first} variant\'s (both in {out / "options"})')
    ini, schema, _sha = texts[first]
    set_file = payload / first / 'VP64' / OPTION_SET
    offers = offer_keys(getattr(works[first], 'offers', None))
    try:
        opt_set = options_schema.parse_option_set(set_file.read_text(encoding='utf-8')) if set_file.is_file() else {}
        page = options_schema.build_page(schema, ini, opt_set, config, offers)
    except options_schema.SchemaError as e:
        raise Refused(f'the options page cannot be made from the staged server.exe\'s option table: {e}')
    try:   # ticket 6121
        options_schema.set_presets(page, option_presets.presets())
    except (OSError, ValueError) as e:   # SchemaError is a ValueError
        raise Refused(f'the options page\'s preset buttons cannot be made from {option_presets.HEADER.name}: {e}')
    rec = {'server_exe_sha256': {v: t[2] for v, t in texts.items()},
           'schema_sha256': hashlib.sha256(schema.encode('utf-8')).hexdigest(),
           'default_file_sha256': hashlib.sha256(ini.encode('utf-8')).hexdigest(),
           'option_set': OPTION_SET if set_file.is_file() else None,
           **({'option_offers': {f'{o.section}.{o.key}': o.offer for o in page.opts if o.offer is not None}}
              if offers else {}),   # ticket 5388
           'presets_header_sha256': sha256_file(option_presets.HEADER),   # ticket 6121
           'presets': {name: len(values) for _id, name, _text, values in page.presets},
           'options': len(page.opts), 'tree': options_schema.summary(page)}
    return options_schema.pascal(page) + [''] + options_schema.pascal_presets(page), rec


def pr_words(prs) -> str:
    """'#13463, #13467 and #13539'."""
    s = [f'#{p}' for p in prs]
    return s[0] if len(s) == 1 else ', '.join(s[:-1]) + ' and ' + s[-1]


def payload_files(root: Path):
    """[(variant, relative path with backslashes, sha256, size)] in a fixed order."""
    out = []
    for v in sorted(p.name for p in root.iterdir()):
        for p in sorted((root / v).rglob('*'), key=lambda q: q.relative_to(root / v).as_posix()):
            if p.is_file():
                out.append((v, str(p.relative_to(root / v)).replace('/', '\\'), sha256_file(p), p.stat().st_size))
    return out


def fix_times(root: Path):
    for p in sorted(root.rglob('*'), reverse=True):
        os.utime(p, (FIXED_MTIME, FIXED_MTIME))
    os.utime(root, (FIXED_MTIME, FIXED_MTIME))


def pas(s: str) -> str:
    """A Pascal string literal's content (quotes doubled)."""
    return s.replace("'", "''")


def iss_define(s: str) -> str:
    if '"' in s or '\n' in s:
        raise Refused(f'a value for the generated include holds a quote or a line break: {s!r}')
    return s


def payload_iss(*, release, vp_version, vp_link, config, has_m43, mvc, test_build, output_base, notice_file, payload,
                x86, rows, files, vpfix=None, optdata=None, vpui=None):
    """vpfix (ticket 0638): None, or {'count': files, 'prs': words, 'dlls': [sha256]} of Vox Populi's own Lua fixes.
    optdata (one-off 9081): the lines of procedure P64OptData (options_schema.pascal).
    vpui (ticket 5096): None (no check), or the vpui_styles.tsv row of the build's Vox Populi version."""
    maj, minor = (int(n) for n in mvc.split('.')[:2])
    vpui = vpui or {'styles': 0, 'marker': '', 'where': ''}
    lines = ['; generated by tools/installer/build_installer.py (issue 2602): do not edit',
             f'#define P64Release "{iss_define(release)}"',
             f'#define P64VPVersion "{iss_define(vp_version)}"',
             f'#define P64VPLink "{iss_define(vp_link)}"',
             f'#define P64VPSaveFrom "{iss_define(SAVE_NOTES.get(vp_version, ("", ""))[0])}"',
             f'#define P64VPSaveNote "{iss_define(SAVE_NOTES.get(vp_version, ("", ""))[1])}"',
             f'#define P64Config "{config}"',
             f'#define P64HasM43 {int(has_m43)}',
             f'#define P64MinVC "{iss_define(mvc)}"',
             f'#define P64MinVCMajor {maj}',
             f'#define P64MinVCMinor {minor}',
             f'#define P64TestBuild {int(test_build)}',
             f'#define P64OutputBase "{iss_define(output_base)}"',
             f'#define P64NoticeFile "{iss_define(str(notice_file))}"',
             f'#define P64Payload "{iss_define(str(payload))}"',
             f'#define P64HasVpFix {int(bool(vpfix))}',
             f'#define P64VpFixCount {vpfix["count"] if vpfix else 0}',
             f'#define P64VpFixPRs "{iss_define(vpfix["prs"]) if vpfix else ""}"',
             # ticket 5384: 1 when a row ADDS a game-folder file (GAME_ADDED, 5.5's and, ticket 5381, 5.5.1's
             # LoadMenu.lua); the VPUI text names it
             f'#define P64VpFixAddsFile {int(bool((vpfix or {}).get("adds")))}',
             # ticket 5096: Assets\DLC\VPUI\Core\Highlights.xml of the Vox Populi found (0 styles: not checked)
             f'#define P64VpuiStyles {int(vpui["styles"])}',
             f'#define P64VpuiMarker "{iss_define(pas(vpui["marker"]))}"',
             f'#define P64VpuiWhere "{iss_define(pas(vpui["where"]))}"',
             ]
    # ticket 0917: the words about the replaced files (Pascal text, quotes doubled); patch64.iss uses them in its strings
    tx = (vpfix or {}).get('texts') or {}
    for name, key in (('Report', 'report'), ('Caption', 'caption'), ('Text', 'text'), ('MemoOff', 'memo_off'),
                      ('Finished', 'finished')):
        lines.append(f'#define P64VpFix{name} "{iss_define(pas(tx.get(key, "")))}"')
    for i in range(3):
        lines.append(f'#define P64VpFixMemoOn{i + 1} "{iss_define(pas((tx.get("memo_on") or ["", "", ""])[i]))}"')
    lines += ['',
             '[Code]',
             'procedure P64Data(X86Std, X86M43, VerRows, FileRows, VpFixDlls: TStringList);',
             'begin']
    for h in (vpfix or {}).get('dlls', []):
        lines.append(f"  VpFixDlls.Add('{h}');")
    for v, hashes in x86.items():
        for h in hashes:
            lines.append(f"  X86{'Std' if v == 'std' else 'M43'}.Add('{h}');")
    for r in rows:
        # ticket 5493: the fifth field is the release's .modinfo SHA-256s ('-': not checked)
        lines.append(f"  VerRows.Add('{r['sha256']}|{pas(r['release'])}|{r['major']}|{pas(r['link'])}|{r['modinfo']}');")
    for v, rel, h, _n in files:
        lines.append(f"  FileRows.Add('{v}|{pas(rel)}|{h}');")
    lines += ['end;', '']
    lines += list(optdata or []) + ['']
    return '\r\n'.join(lines)


# ------------------------------------------------------------------------------------------------- compile

def check_iscc(iscc: Path):
    if not iscc.is_file():
        raise Refused(f'Inno Setup 6.2.2 is not at {iscc} (MC #3196: use the installed compiler, install nothing)')
    got = sha256_file(iscc)
    if got != ISCC_SHA256:
        raise Refused(f'{iscc} has SHA-256 {got}, not Inno Setup 6.2.2\'s pinned {ISCC_SHA256}: refused')
    return got


def gate(what):
    """perf/quietlock/gate.require (COMMON 16): exit 3 when another team holds the lock or memory is short."""
    try:
        g = _load('quietlock_gate_2602', REPO / 'perf' / 'quietlock' / 'gate.py')
    except (OSError, ImportError) as e:
        print(f'build_installer: gate not loaded ({e}); going on', flush=True)
        return
    g.require(what)


def compile_iss(iscc, out, base, payload_inc, install_inc):
    cmd = [str(iscc), '/Q', f'/O{out}', f'/F{base}', f'/DP64PayloadInc={payload_inc}', f'/DP64InstallInc={install_inc}',
           str(SCRIPT)]
    r = subprocess.run(cmd, capture_output=True, text=True, errors='replace')
    (out / 'iscc.log').write_text('+ ' + ' '.join(cmd) + '\n' + r.stdout + r.stderr, encoding='utf-8')
    if r.returncode != 0:
        raise Failed(f'ISCC exit {r.returncode}: ' + ' | '.join((r.stdout + r.stderr).strip().splitlines()[-6:]))


SHA_RE = re.compile(r'^[0-9a-f]{40}$')
URL_RE = re.compile(r'^https://[A-Za-z0-9.-]+/[A-Za-z0-9._/-]+$')
# ticket 0884 (D306's release order): the export tag package.py makes, pushed to the fork on the export commit
EXPORT_TAG_RE = re.compile(r'^export/x64-[0-9a-f]{7}$')


def source_of(a):
    """D261 (the owner, 2026-11-25; ticket 0767): {'repo', 'branch', 'commit', 'dll_commit'} for the notice's "Source
    code:" lines, from --source-repo (default: the release tools' fork_url setting, a trailing .git dropped),
    --source-branch (default notices.DEFAULT_SOURCE_BRANCH, master since 5114), --source-commit and --source-dll-commit (default: --source-commit). None for a test
    build without --source-commit; a release build without it is refused.
    Ticket 0884: --source-tag export/x64-<rev7> names the patch's part instead of --source-commit (never both); the
    record then holds 'tag' in place of 'commit', and 'dll_commit' is --source-dll-commit or None (the notice then names
    the tag for the DLL's changes too: the export commit's tree outside 64bit/ is the public DLL part)."""
    tag = getattr(a, 'source_tag', None)
    if a.source_commit and tag:
        raise Refused('D261: --source-commit and --source-tag both name the patch\'s part: give one of them')
    if not a.source_commit and not tag:
        if a.test_build:
            return None
        raise Refused('D261: a release names its public source in the notice: --source-commit <the commit of the '
                      f'branch {a.source_branch} that holds this build\'s 64bit/ folder and DLL changes> or '
                      '--source-tag export/x64-<rev7> (the export tag pushed on it) '
                      '[--source-repo URL, default the setting fork_url] [--source-dll-commit SHA]')
    if tag and not EXPORT_TAG_RE.match(tag):
        raise Refused(f'D261: --source-tag {tag!r}: the form is export/x64-<7 lower-case hex digits>')
    repo = a.source_repo
    if not repo:
        try:
            spec = importlib.util.spec_from_file_location('settings_0767', REPO / 'tools' / 'release' / 'settings.py')
            st = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(st)
            repo = st.get('fork_url')
        except Exception as e:   # noqa: BLE001 (any failure of the settings file is the same refusal)
            raise Refused(f'D261: --source-repo not given and the setting fork_url could not be read ({e})')
        if not repo:
            raise Refused('D261: --source-repo not given and the setting fork_url is not set (tools/release/settings.py)')
    repo = str(repo).strip()
    if repo.endswith('.git'):
        repo = repo[:-4]
    if not URL_RE.match(repo):
        raise Refused(f'D261: --source-repo {repo!r} is not an https address')
    for name, v in (('--source-commit', a.source_commit), ('--source-dll-commit', a.source_dll_commit)):
        if v and not SHA_RE.match(v):
            raise Refused(f'D261: {name} {v!r}: 40 lower-case hex digits')
    if not re.match(r'^[A-Za-z0-9._/-]+$', a.source_branch):
        raise Refused(f'D261: --source-branch {a.source_branch!r}')
    if tag:
        return {'repo': repo, 'branch': a.source_branch, 'tag': tag, 'dll_commit': a.source_dll_commit or None}
    return {'repo': repo, 'branch': a.source_branch, 'commit': a.source_commit,
            'dll_commit': a.source_dll_commit or a.source_commit}


# ------------------------------------------------------------------------------------------------- main

def build(a):
    out = Path(a.out).resolve()
    if out.exists() and (not out.is_dir() or any(out.iterdir())):
        raise Refused(f'--out {out} exists and is not an empty folder')
    if a.version_table and not a.test_build:
        raise Refused('--version-table is for test builds only (--test-build): a release uses tools/installer/vp_releases.tsv')
    if a.vp_fix_table and not a.test_build:   # ticket 0638
        raise Refused('--vp-fix-table is for test builds only (--test-build): a release uses tools/installer/vp_lua_fixes.tsv')
    if a.vpui_table and not a.test_build:   # ticket 5096
        raise Refused('--vpui-table is for test builds only (--test-build): a release uses tools/installer/vpui_styles.tsv')
    if a.no_live_fields is not None:   # epic 5672 (MC #54422)
        if a.test_build:
            raise Refused('--no-live-fields is for release builds only: a --test-build goes on without the fields anyway')
        if not a.no_live_fields.strip():
            raise Refused('--no-live-fields needs the reason ("<why>")')
    install_inc = a.install_inc
    if not (HERE / install_inc).is_file():
        raise Refused(f'--install-inc {install_inc}: no such file in {HERE}')
    if a.release_name and not NAME_RE.match(a.release_name):
        raise Refused(f'--release-name {a.release_name!r}: letters, digits, . _ - only')
    iscc_sha = None if a.stage_only else check_iscc(Path(a.iscc))
    works = {'std': Work(a.work, 22)}
    if a.work43:
        works['m43'] = Work(a.work43, 43)
    std = works['std']
    for v, w in works.items():
        if w.release != std.release:
            raise Refused(f'{w.path} is release {w.release}, {std.path} is {std.release}: one release per installer')
        if w.config != std.config:
            raise Refused(f'{w.path} is configuration {w.config}, {std.path} is {std.config}')
        if w.options != std.options:   # ticket 0574
            raise Refused(f'{w.path} has the option set {w.options}, {std.path} has {std.options}')
        if w.offers != std.offers:   # ticket 5388
            raise Refused(f'{w.path} has the option offers {w.offers}, {std.path} has {std.offers}')
    config = std.config
    # ticket 0837: an installer for players carries the compositor; a thin pack (no shell_config i2/i3 in its manifest,
    # beta 5's first take) is the product of no release since increment 2: only a --test-build may be made from it
    if config not in COMPOSITE_CONFIGS and not a.test_build:
        raise Refused(f'{std.path}: the pack\'s manifest says shell_config {config!r}'
                      f'{" (absent = thin)" if "shell_config" not in std.manifest else ""}: a pack without the '
                      f'compositor (shell_config {"/".join(COMPOSITE_CONFIGS)}) is not the shipped product, and an '
                      'installer for players is refused (ticket 0837); take the release from a descriptor with '
                      'shell_config i3 and its option set, or build a --test-build')
    art = {}
    waivers = art_check_waivers(a, works)   # ticket 0574 (D199): {} unless --art-check-waiver
    if not a.test_build:
        for v, w in works.items():
            rc, lines = art_check(w)
            art[v] = {'before': {'exit': rc, 'lines': lines}}
            if rc != 0 and v in waivers:
                art[v]['waived'] = waivers[v]
                print(f'build_installer: LOUD: D162 art-check of the {v} variant WAIVED ({waivers[v]}): '
                      f'take_release.py {w.tag} --art-check --work {w.path} exit {rc}: ' + ' | '.join(lines[-3:]),
                      flush=True)
                continue
            if rc != 0:
                raise Refused(f'D162: take_release.py {w.tag} --art-check --work {w.path} exit {rc}: '
                              + ' | '.join(lines[-3:]) + ' (a build for anybody but the owner: --test-build)')
    rows = read_table(a.version_table or VERSION_TABLE)
    vp_version, vp_link = vp_of(std, rows)
    if not NAME_RE.match(vp_version):
        raise Refused(f'the Vox Populi version {vp_version!r} cannot name a file')
    release = a.release_name or Path(std.layout).name
    try:   # ticket 6054: None without --rebuilt-proxy; the D162 checks above and below stay on the build that was played
        rebuilt = rebuilt_proxy.read(a.rebuilt_proxy, a.rebuilt_proxy_dll, release, {v: w.proxy for v, w in works.items()}, a.test_build)
    except rebuilt_proxy.Refused as e:
        raise Refused(str(e))
    base = f'VP64-Patch-{release}-for-VP{vp_version}' + ('-TEST' if a.test_build else '')
    mvc, mvc_src, mvc_grade = min_vc(list(works.values()))
    # ticket 5096: the reference for Vox Populi's interface files of this VP release (None: the installer does not check)
    vpui_table = Path(a.vpui_table) if a.vpui_table else vpui_check.TABLE
    vpui = vpui_check.read_table(vpui_table).get(vp_version)
    if vpui is None:
        print(f'build_installer: LOUD: {vpui_table} has no row for Vox Populi {vp_version}: this installer does not '
              f'check Assets\\DLC\\VPUI (add the row with tools/installer/vpui_check.py)', flush=True)
    # ticket 0638 (D225): Vox Populi's own Lua fixes for the VP release this build is for (None: no row, nothing touched)
    # ticket 0917: the fixes of the patch's own making only when vp_own_fixes.SHIPPED and not --no-own-vp-fixes
    own_on = own_fixes_shipped() and not a.no_own_vp_fixes
    fixes = vp_fix_rows(works, a.vp_fix_table or VP_FIX_TABLE, own=own_on)
    if fixes and not a.vp_clone:   # ticket 5625: before anything is staged; never a fallback to the user's folders
        raise Refused(f'--vp-clone is needed: this build places Vox Populi\'s own Lua fixes of {fixes[0]} and reads '
                      f'them from a Community-Patch-DLL clone; name it with --vp-clone CLONE (or {VP_CLONE_SETTING}); '
                      'there is no default (ticket 5625)')
    vp_fix_notice = None
    if fixes:
        fix_release, fix_dlls, fix_files, fix_left = fixes
        fix_prs = sorted({p for f in fix_files for p in f['prs']})
        fix_own = [own_fixes_mod().by_id(f['own'], fix_release) for f in fix_files if f.get('own')]
        vlf = vp_lua_fixes_mod()
        vp_fix_notice = {'release': fix_release, 'files': fix_files,
                         'own': {f['id']: f for f in fix_own},
                         # ticket 5113: what upstream's fixes are for, their authors outside Vox Populi's team (D346)
                         # and the pull requests taken before upstream merged them
                         'words': vlf.fix_words(fix_prs) if fix_prs else '',
                         'crash_only': vlf.only_crash_fixes(fix_prs),
                         'authors': {p: a for p, a in vlf.PR_AUTHORS.items() if p in fix_prs},
                         'open': sorted(p for p in vlf.OPEN_PRS if p in fix_prs)}
        fix_texts = vpfix_texts(vp_version, len(fix_files), fix_prs, [f['label'] for f in fix_own],
                                lua_only=all(f['path'].endswith('.lua') for f in fix_files))   # ticket 5476
    fork43 = works['m43'].build.get('x64_commit') if 'm43' in works else None
    source = source_of(a)    # D261 (ticket 0767): the public source the notice names; a release refuses without it
    notice_bytes = notices.notice(source=source,release_name=release, vp_version=vp_version,
                                  tools_commit=std.build.get('tools_commit', 'unknown'),
                                  fork_commit=std.build.get('x64_commit', 'unknown'), fork_commit_43=fork43,
                                  shell_config=config, inno_licence=(Path(a.iscc).parent / 'license.txt').read_text(
                                      encoding='utf-8', errors='replace') if Path(a.iscc).parent.joinpath(
                                      'license.txt').is_file() else 'Inno Setup licence: https://jrsoftware.org/files/is/license.txt\n',
                                  deps_dir=a.deps, test_build=a.test_build, vp_fixes=vp_fix_notice,
                                  rebuilt=rebuilt['binding']['notice'] if rebuilt else None)
    out.mkdir(parents=True, exist_ok=True)
    payload = out / 'payload'
    for v, w in works.items():
        stage_variant(w, payload / v, notice_bytes, rows)
    if fixes:
        stage_vpfix(payload / VPFIX, Path(a.vp_clone), fix_release, fix_dlls, fix_files)
    if not a.test_build:
        for v, w in works.items():
            rc, lines = art_check(w, payload / v)
            art[v]['staged'] = {'exit': rc, 'lines': lines}
            if rc != 0 and v in waivers:   # the waived variant's staged check is recorded, not enforced (D199)
                continue
            if rc != 0:
                raise Refused(f'D162: the staged {payload / v} is not the build the journeys passed on (exit {rc}): '
                              + ' | '.join(lines[-3:]))
    rebuilt_rec = None
    if rebuilt:   # ticket 6054: only now, after the staged check has passed on the played build
        try:
            rebuilt_rec = rebuilt_proxy.exchange(rebuilt, payload, lambda p, c: shell_manifest().manifest_text(
                p, c, 'installer build, issue 2602'))
        except rebuilt_proxy.Refused as e:
            raise Refused(str(e))
        print(f'build_installer: LOUD: {rebuilt_rec["says"]}', flush=True)
    optdata, opt_rec = options_page(payload, works, out, config)   # one-off 9081
    live_rec = options_live(payload, works, out, a.test_build, a.no_live_fields)     # ticket 5722; 5672's switch
    notice_file = out / 'notice.txt'
    notice_file.write_bytes(notice_bytes)
    fix_times(payload)
    os.utime(notice_file, (FIXED_MTIME, FIXED_MTIME))
    files = payload_files(payload)
    x86 = {v: w.x86_hashes() for v, w in works.items()}
    inc = out / 'payload.iss'
    inc.write_text(payload_iss(release=release, vp_version=vp_version, vp_link=vp_link, config=config,
                               has_m43='m43' in works, mvc=mvc, test_build=a.test_build, output_base=base,
                               notice_file=notice_file, payload=payload, x86=x86, rows=rows, files=files,
                               vpfix={'count': len(fix_files), 'prs': pr_words(fix_prs) if fix_prs else '',
                                      'dlls': fix_dlls, 'texts': fix_texts,
                                      'adds': any(f['sha_installed'] == '-' for f in fix_files)}
                               if fixes else None, optdata=optdata, vpui=vpui),
                   encoding='utf-8', newline='')
    record = {
        'format': 1, 'issue': '2602', 'release': release, 'vp_version': vp_version, 'vp_link': vp_link,
        'shell_config': config, **({'options': std.options} if config == 'i3' else {}),
        **({'option_offers': std.offers} if std.offers is not None else {}),   # ticket 5388
        'test_build': bool(a.test_build), 'install_inc': install_inc,
        'min_vc_runtime': {'version': mvc, 'source': mvc_src, 'grade': mvc_grade},
        'works': {v: {'path': str(w.path), 'tag': w.tag, 'state_sha256': w.state_sha,
                      'manifest_sha256': hashlib.sha256(w.manifest_bytes).hexdigest(), 'major_civs': w.major,
                      'x86_dlls': w.x86_hashes(), 'tools_commit': w.build.get('tools_commit'),
                      'x64_commit': w.build.get('x64_commit'), 'proxy_sha256': sha256_file(w.proxy),
                      'helper_sha256': sha256_file(w.helper),
                      'composite_sha256': sha256_file(w.composite) if w.composite else None}
                  for v, w in works.items()},
        'd162': art or 'not checked (--test-build)',
        **({'art_check_waivers': waivers} if waivers else {}),   # ticket 0574 (D199)
        **({'rebuilt_proxy': rebuilt_rec} if rebuilt_rec else {}),   # ticket 6054; works' proxy_sha256 is the played one
        'payload': [{'variant': v, 'path': rel, 'sha256': h, 'size': n} for v, rel, h, n in files],
        'payload_iss_sha256': sha256_file(inc), 'notice_sha256': sha256_file(notice_file),
        'version_table': str(a.version_table or VERSION_TABLE), 'version_table_rows': len(rows),
        'source': source,   # D261 (ticket 0767): what the notice names as the public source (None: a test build)
        # ticket 0993: the folders of 64bit/ the notice names (publish_check.py requires each at the export tag)
        'notice_paths': list(notices.NOTICE_PATHS) if source is not None else [],
        # ticket 0638 (D225): Vox Populi's own Lua fixes in payload/vpfix (None: no row for this VP release)
        'vp_fixes': {'table': str(a.vp_fix_table or VP_FIX_TABLE), 'clone': str(a.vp_clone), 'release': fix_release,
                     'dlls': fix_dlls, 'prs': fix_prs,
                     'files': [{'mod': f['mod'], 'path': f['path'], 'commit': f['commits'][-1],
                                'sha_installed': f['sha_installed'], 'sha_fixed': f['sha_fixed'],
                                **({'own': f['own']} if f.get('own') else {})} for f in fix_files],
                     'left': [{'mod': f['mod'], 'path': f['path'], 'why': f['why']} for f in fix_left]}
        if fixes else None,
        'vp_own_fixes': own_on,   # ticket 0917: the switch as this build had it (SHIPPED and not --no-own-vp-fixes)
        # ticket 5096: what the installer expects of Assets\DLC\VPUI\Core\Highlights.xml (None: no check)
        'vpui_check': ({'table': str(vpui_table), **vpui} if vpui else None),
        'iscc': {'path': str(a.iscc), 'sha256': iscc_sha},
        'options_page': opt_rec,   # one-off 9081: server.exe's and the schema's SHA-256, the tree the page shows
        'options_live': live_rec,  # ticket 5722: options/<variant>/options-live.tsv's SHA-256 (None: no such verb)
        'no_live_fields': a.no_live_fields,   # epic 5672 (MC #54422): the reason a release build has no live fields
    }
    if a.stage_only:
        record['exe'] = None
        (out / 'build-record.json').write_text(json.dumps(record, indent=1) + '\n', encoding='utf-8')
        print(f'build_installer: STAGED {payload} ({len(files)} files; --stage-only, nothing compiled)')
        return 0
    gate('installer build (ISCC) ' + base)
    compile_iss(Path(a.iscc), out, base, inc, install_inc)
    exe = out / (base + '.exe')
    if not exe.is_file():
        raise Failed(f'ISCC exit 0 but {exe} is missing')
    eh = sha256_file(exe)
    record['exe'] = {'file': exe.name, 'sha256': eh, 'size': exe.stat().st_size}
    (out / 'SHA256SUMS.txt').write_text(f'{eh}  {exe.name}\n', encoding='ascii', newline='\n')
    (out / 'build-record.json').write_text(json.dumps(record, indent=1) + '\n', encoding='utf-8')
    # ticket 5721 (epic 5672, D426): vp64-package.json and the two package zips (release-builds.md 37), made from what
    # is written above; the .exe, its SHA256SUMS.txt line and the payload stay as they are (the manifest's and the
    # zips' lines are added after the .exe's). A refusal of the package refuses the build (exit 4).
    pkg = release_package()
    try:
        pkg.write_package(out)
    except pkg.Refused as e:
        raise Refused(f'the package manifest (tools/release/package.py): {e}')
    except pkg.Failed as e:
        raise Failed(f'the package manifest (tools/release/package.py): {e}')
    print(f'build_installer: OK {exe} sha256 {eh} ({exe.stat().st_size} bytes; release {release}, VP {vp_version}, '
          f'{config}, variants {"+".join(works)}{", TEST BUILD" if a.test_build else ""})')
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--work', required=True, help='the take_release work folder of the standard (22) release')
    ap.add_argument('--work43', help='the take_release work folder of the --major-civs 43 take of the same release')
    ap.add_argument('--out', required=True, help='a new or empty folder')
    ap.add_argument('--test-build', action='store_true', help='no D162 check; the name and welcome text say TEST')
    ap.add_argument('--release-name', help='the patch release\'s name (default: the standard build\'s layout name)')
    ap.add_argument('--deps', help='a folder with lua-5.1.4.tar.gz, zlib-1.2.3.tar.gz and zlib-1.3.1.tar.gz (default: the deps cache)')
    ap.add_argument('--install-inc', default='install.iss',
                    help='the include with P64Install & co. in tools/installer/: install.iss (issue 2603), or the '
                         'stand-in install_stub.iss of the tests')
    ap.add_argument('--iscc', default=str(ISCC), help=argparse.SUPPRESS)
    ap.add_argument('--version-table', help='test builds only: a version table instead of tools/installer/vp_releases.tsv')
    ap.add_argument('--stage-only', action='store_true', help='stage the payload and the include, compile nothing')
    ap.add_argument('--vp-clone', default=os.environ.get(VP_CLONE_SETTING) or None,
                    help='ticket 0638: the Community-Patch-DLL clone the fixed Lua files are taken from (read only); '
                         f'ticket 5625: no default: --vp-clone, else the setting {VP_CLONE_SETTING}; a build that '
                         'places the fixes refuses without one')
    ap.add_argument('--vp-fix-table', help='test builds only: a fix table instead of tools/installer/vp_lua_fixes.tsv')
    ap.add_argument('--vpui-table', help='ticket 5096, test builds only: a table instead of tools/installer/vpui_styles.tsv')
    ap.add_argument('--no-own-vp-fixes', action='store_true',
                    help='ticket 0917: leave out the fixes of the patch\'s own making (vp_own_fixes.py) in this build; '
                         'vp_own_fixes.SHIPPED = False does it for every build')
    ap.add_argument('--source-repo', help='D261: the public repository the notice names as the source (default: the '
                                          'setting fork_url of tools/release/settings.py, .git dropped)')
    ap.add_argument('--source-branch', default=notices.DEFAULT_SOURCE_BRANCH,
                    help='D261: the branch of --source-repo that holds the 64bit/ folder and the DLL changes')
    ap.add_argument('--source-commit', help='D261: that branch\'s commit for this build (required without --test-build '
                                            'unless --source-tag is given)')
    ap.add_argument('--source-tag', help='ticket 0884: the export tag export/x64-<rev7> pushed on that branch\'s export '
                                         'commit, named instead of --source-commit (never both)')
    ap.add_argument('--source-dll-commit', help='D261: the commit named for the 64-bit DLL (default: --source-commit, '
                                                'or with --source-tag the tag)')
    ap.add_argument('--no-live-fields', metavar='WHY',
                    help='epic 5672 (MC #54422): a release build whose staged server.exe predates ticket 5722 goes on '
                         'without the live and multiplayer fields (LOUD; the reason goes into build-record.json and '
                         'vp64-package.json); for a hotfix on an older take only, never a beta-10 or later take')
    ap.add_argument('--art-check-waiver', nargs=2, action='append', metavar=('VARIANT', 'REASON'),
                    help='ticket 0574 (D199): record a failing D162 art-check of VARIANT (m43 only) as waived; '
                         'REASON must name the decision (e.g. "D199: ..."); written into the build record; used only '
                         'on the MC\'s word')
    ap.add_argument('--rebuilt-proxy', nargs=2, metavar=('BINDING', 'DECISION'),
                    help='ticket 6054: after the D162 checks have passed on the played build, exchange the proxy for one built again, '
                         'for the one pair of hashes the binding file names (rebuilt_proxy.py); used only on the MC\'s word')
    ap.add_argument('--rebuilt-proxy-dll', nargs=2, action='append', metavar=('VARIANT', 'DLL'),
                    help='with --rebuilt-proxy: the proxy built again, once for every variant of this build')
    try:
        a = ap.parse_args(argv)
    except SystemExit as e:
        return 2 if e.code not in (0, None) else 0
    try:
        return build(a)
    except Refused as e:
        print(f'build_installer: REFUSED: {e}', flush=True)
        return 4
    except notices.NoticeError as e:
        print(f'build_installer: FAILED: notices: {e}', flush=True)
        return 1
    except (Failed, OSError, KeyError, ValueError) as e:
        print(f'build_installer: FAILED: {type(e).__name__}: {e}', flush=True)
        return 1
    except SystemExit as e:   # gate.require refuses with exit 3
        if e.code == 3:
            print('build_installer: the gate refused the compile (exit 3): wait with quietlock.py wait, then run again',
                  flush=True)
            return 3
        raise


if __name__ == '__main__':
    sys.exit(main())
