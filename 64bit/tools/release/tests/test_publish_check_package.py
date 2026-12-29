"""Hermetic tests of publish_check.py's package check (ticket 5725, release-builds.md 37).

The build output is synthetic: test_package_writer.make_out (a fake .exe, payload, options files and build record,
5721's fixture) and tools/release/package.py run on it, as build_installer.py runs it; then the folder is checked
offline (--package-out) and as a release (release.json and the assets, and gh replaced by a fake that copies the
asset). Each FAIL has a negative test with its output and exit code. No network, no gh, nothing outside tmp_path.

    set PYTEST_DISABLE_PLUGIN_AUTOLOAD=1
    python -I -m pytest -q -p no:cacheprovider tools/release/tests/test_publish_check_package.py
"""
import hashlib
import io
import json
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

import pytest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE))
import publish_check as pc  # noqa: E402
import test_package_writer as tw  # noqa: E402  (5721's synthetic build output)

LABEL = tw.RELEASE
STD = f'VP64-Package-{LABEL}-for-VP{tw.VP}-std.zip'
M43 = f'VP64-Package-{LABEL}-for-VP{tw.VP}-m43.zip'
PROF = 'vp64-1234567.profdata'


def sha(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


@pytest.fixture
def out(tmp_path):
    o = tw.make_out(tmp_path)
    rc, txt = tw.run(o)
    assert rc == 0, txt
    return o


def check(o: Path, *extra, label=LABEL):
    buf = io.StringIO()
    rc = pc.run([label, '--package-out', str(o)] + list(extra), out=buf)
    return rc, buf.getvalue()


def sums_lines(o: Path) -> list:
    return (o / pc.SUMS).read_text(encoding='ascii').splitlines()


def write_sums(o: Path, lines: list):
    (o / pc.SUMS).write_text(''.join(ln + '\n' for ln in lines), encoding='ascii', newline='\n')


def resum(o: Path):
    """SHA256SUMS.txt's lines for the json and the zips made again from the files (the .exe's line kept)."""
    lines = sums_lines(o)
    write_sums(o, [ln if ln.split('  ', 1)[1] not in (pc.PACKAGE_JSON, STD, M43) else
                   f'{sha((o / ln.split("  ", 1)[1]).read_bytes())}  {ln.split("  ", 1)[1]}' for ln in lines])


def edit_json(o: Path, change, sums=True):
    p = o / pc.PACKAGE_JSON
    j = json.loads(p.read_text(encoding='utf-8'))
    change(j)
    p.write_text(json.dumps(j, indent=2, sort_keys=True) + '\n', encoding='utf-8', newline='\n')
    if sums:
        resum(o)


def rezip(o: Path, name: str, change):
    """The zip rebuilt with change(entries) applied; the json's size and SHA-256 of it and the sums follow."""
    with zipfile.ZipFile(o / name) as zf:
        e = {i.filename: zf.read(i) for i in zf.infolist()}
    change(e)
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w', zipfile.ZIP_DEFLATED) as zf:
        for n in sorted(e):
            zf.writestr(zipfile.ZipInfo(n, (1980, 1, 1, 0, 0, 0)), e[n])
    (o / name).write_bytes(buf.getvalue())

    def fix(j):
        p = next(x for x in j['packages'] if x['asset'] == name)
        p['sha256'], p['size'] = sha(buf.getvalue()), len(buf.getvalue())
    edit_json(o, fix)


def failed(rc, txt, *words):
    assert rc == 1, txt
    assert 'FAIL package: ' in txt, txt
    assert 'RESULT FAIL: 1 of 1 checks failed (package)' in txt, txt
    for w in words:
        assert w in txt, txt


# ---------------------------------------------------------------------------------------------------------------
# passing

def test_the_build_output_passes(out):
    rc, txt = check(out)
    assert rc == 0, txt
    assert f'PASS package: {pc.PACKAGE_JSON} format 1 ({LABEL}): 2 packages (std {STD}, m43 {M43})' in txt
    # the profile lies in the folder and the json names it; its sums line comes at publishing (D338): a note
    assert f'NOTE package: {PROF}: no line in {pc.SUMS} yet' in txt
    assert 'RESULT PASS: 1 check (package) (with a note)' in txt


def test_the_profile_line_when_there_passes_without_a_note(out):
    write_sums(out, sums_lines(out) + [f'{sha((out / PROF).read_bytes())}  {PROF}'])
    rc, txt = check(out)
    assert rc == 0, txt
    assert 'NOTE' not in txt and 'RESULT PASS: 1 check (package);' in txt


def test_a_build_with_no_live_fields_passes_with_a_note(out):
    # epic 5672 (MC #54422): build_installer --no-live-fields; the json says so and the check notes it
    def change(j):
        j['release']['live_fields'], j['release']['live_fields_why'] = False, 'hotfix on the 5686 takes'
    edit_json(out, change)
    rc, txt = check(out)
    assert rc == 0, txt
    assert (f'NOTE package: {pc.PACKAGE_JSON}: built with --no-live-fields (hotfix on the 5686 takes): the options '
            'carry no live and multiplayer fields') in txt, txt


def test_the_second_sums_file_form_passes(out):
    """37.1's first form: SHA256SUMS.txt one line, the json's and the zips' lines in VP64-PACKAGE-SHA256SUMS.txt."""
    lines = sums_lines(out)
    write_sums(out, lines[:1])
    (out / pc.PACKAGE_SUMS).write_text(''.join(ln + '\n' for ln in lines[1:]), encoding='ascii', newline='\n')
    rc, txt = check(out)
    assert rc == 0, txt
    assert f'lines of {pc.SUMS} and {pc.PACKAGE_SUMS} agree' in txt


def test_no_json_is_a_note_until_required(out):
    (out / pc.PACKAGE_JSON).unlink()
    rc, txt = check(out)
    assert rc == 0, txt
    assert f'NOTE package: no {pc.PACKAGE_JSON} among the assets: not checked, not counted' in txt
    assert 'PACKAGE_REQUIRED in tools/release/publish_check.py' in txt
    rc, txt = check(out, '--require-package')
    failed(rc, txt, f'no {pc.PACKAGE_JSON} among the assets, and the package is required (--require-package)')


def test_the_switch_makes_it_a_fail(out, monkeypatch):
    (out / pc.PACKAGE_JSON).unlink()
    monkeypatch.setattr(pc, 'PACKAGE_REQUIRED', True)
    rc, txt = check(out)
    failed(rc, txt, '(PACKAGE_REQUIRED)')


# ---------------------------------------------------------------------------------------------------------------
# a negative test per FAIL

def test_fail_format(out):
    edit_json(out, lambda j: j.update(format=2))
    failed(*check(out), f'{pc.PACKAGE_JSON}: format 2, this check reads format 1')


def test_fail_the_readers_json_checks(out):
    edit_json(out, lambda j: j['packages'][0]['files'].__setitem__(0, dict(j['packages'][0]['files'][0],
                                                                           path='..\\evil.dll')))
    failed(*check(out), "path '..\\\\evil.dll' is not valid")
    edit_json(out, lambda j: j.update(needs_reader=2))
    failed(*check(out), 'needs_reader 2', 'update the launcher')


def test_fail_label(out):
    failed(*check(out, label='0.9b2'), f'release.label {LABEL}, the release is 0.9b2')


def test_fail_a_package_asset_missing(out):
    (out / M43).unlink()
    failed(*check(out), f'{M43} (m43): {pc.PACKAGE_JSON} names it, it is not an asset')


def test_fail_a_zip_of_another_size_and_hash(out):
    other = (out / STD).read_bytes() + b'tail'
    (out / STD).write_bytes(other)
    j = json.loads((out / pc.PACKAGE_JSON).read_text(encoding='utf-8'))
    p = j['packages'][0]
    failed(*check(out), f'{STD}: {pc.PACKAGE_JSON} names size {p["size"]}, SHA-256 {p["sha256"]}; the asset has size '
                        f'{len(other)}, SHA-256 {sha(other)}')


def test_fail_a_zip_entry_of_another_hash(out):
    rezip(out, STD, lambda e: e.__setitem__('payload/VP64/VP64Server.exe', b'another server'))
    failed(*check(out), f'{STD}: the zip: entry payload/VP64/VP64Server.exe has SHA-256 {sha(b"another server")}')


def test_fail_a_zip_entry_the_json_does_not_list_and_one_missing(out):
    rezip(out, M43, lambda e: e.__setitem__('payload/extra.txt', b'x'))
    failed(*check(out), f'{M43}: the zip: entry payload/extra.txt is not named by the json')
    rezip(out, M43, lambda e: (e.pop('payload/extra.txt'), e.pop('payload/vp64helper.exe')))
    failed(*check(out), f'{M43}: the zip: no entry payload/vp64helper.exe, which the json names')


def test_fail_the_installer_entry(out):
    exe = out / tw.EXE
    edit_json(out, lambda j: j['release']['installer'].update(sha256='e' * 64, size=7))
    failed(*check(out), f'{tw.EXE}: {pc.PACKAGE_JSON} names size 7, SHA-256 {"e" * 64}; the asset has size '
                        f'{exe.stat().st_size}, SHA-256 {sha(exe.read_bytes())}')


def test_fail_another_exe_asset(out):
    shutil.copy(out / tw.EXE, out / 'VP64-Patch-0.9b1-for-VP5.5.1.exe')
    failed(*check(out), f'{pc.PACKAGE_JSON} names the installer {tw.EXE}, the release\'s VP64-Patch-*.exe assets are '
                        f'{tw.EXE}, VP64-Patch-0.9b1-for-VP5.5.1.exe')


def test_fail_a_sums_line_of_another_hash_and_a_missing_one(out):
    lines = sums_lines(out)
    good = sha((out / STD).read_bytes())
    write_sums(out, [ln.replace(good, 'f' * 64) for ln in lines])
    failed(*check(out), f'{STD}: {pc.SUMS} says {"f" * 64}, the json names {good}')
    write_sums(out, [ln for ln in lines if not ln.endswith(pc.PACKAGE_JSON)])
    failed(*check(out), f'{pc.PACKAGE_JSON}: no line in {pc.SUMS}')


def test_fail_the_json_changed_after_its_sums_line(out):
    edit_json(out, lambda j: j.update(extra_field=1), sums=False)
    jsha = sha((out / pc.PACKAGE_JSON).read_bytes())
    failed(*check(out), f'{pc.PACKAGE_JSON}: {pc.SUMS} says ', f'the file is {jsha}')


def test_fail_the_two_sums_files_disagree(out):
    lines = sums_lines(out)
    (out / pc.PACKAGE_SUMS).write_text(f'{"a" * 64}  {STD}\n', encoding='ascii', newline='\n')
    write_sums(out, lines)
    failed(*check(out), f'{STD}: {pc.SUMS} says {sha((out / STD).read_bytes())}, {pc.PACKAGE_SUMS} says {"a" * 64}')


def test_fail_no_sums_file(out):
    (out / pc.SUMS).unlink()
    failed(*check(out), f'{pc.SUMS} is not there or could not be read')


def test_fail_a_profile_of_another_hash(out):
    (out / PROF).write_bytes(b'another profile')
    failed(*check(out), f'{PROF}: {pc.PACKAGE_JSON} names SHA-256 ', f'the asset has {sha(b"another profile")}')


def test_usage(tmp_path):
    rc, txt = check(tmp_path / 'missing')
    assert rc == 2 and 'USAGE --package-out' in txt
    buf = io.StringIO()
    assert pc.run([LABEL, '--offline'], out=buf) == 2 and '--installer is required' in buf.getvalue()


# ---------------------------------------------------------------------------------------------------------------
# as a release: release.json and the assets (offline), and through gh (replaced by a fake)

def release_dir(o: Path, tmp: Path, with_profile_line=True) -> Path:
    d = tmp / 'rel'
    d.mkdir()
    names = [tw.EXE, pc.SUMS, pc.PACKAGE_JSON, STD, M43, PROF]
    for n in names:
        shutil.copy(o / n, d / n)
    if with_profile_line:
        (d / pc.SUMS).write_text((d / pc.SUMS).read_text() + f'{sha((o / PROF).read_bytes())}  {PROF}\n',
                                 encoding='ascii', newline='\n')
    (d / 'release.json').write_text(json.dumps({'tagName': LABEL, 'isDraft': True, 'body': '', 'assets': [
        {'name': n, 'size': (d / n).stat().st_size} for n in names]}), encoding='utf-8')
    return d


def check_release(rel):
    buf = io.StringIO()
    rep = pc.Report(buf)
    pc.check_package(rep, LABEL, rel.assets, rel.path_of, rel.sums_text, False, False)
    return rep, buf.getvalue()


def test_release_dir_passes_and_a_missing_profile_line_fails_there(out, tmp_path):
    d = release_dir(out, tmp_path)
    rep, txt = check_release(pc.release_from_dir(d, LABEL))
    assert rep.passed(), txt
    assert 'NOTE' not in txt
    (d / pc.SUMS).write_text(''.join(ln + '\n' for ln in (d / pc.SUMS).read_text().splitlines()[:-1]),
                             encoding='ascii', newline='\n')
    rep, txt = check_release(pc.release_from_dir(d, LABEL))
    assert not rep.passed() and f'{PROF}: no line in {pc.SUMS}' in txt, txt


def test_release_dir_with_only_a_digest_for_a_zip_fails_its_entries(out, tmp_path):
    d = release_dir(out, tmp_path)
    j = json.loads((d / 'release.json').read_text(encoding='utf-8'))
    for a in j['assets']:
        if a['name'] == STD:
            a['digest'] = 'sha256:' + sha((d / STD).read_bytes())
    (d / 'release.json').write_text(json.dumps(j), encoding='utf-8')
    (d / STD).unlink()
    rep, txt = check_release(pc.release_from_dir(d, LABEL))
    assert not rep.passed() and f'{STD}: could not be read to check its entries' in txt, txt


def test_through_gh_the_json_and_zips_are_downloaded(out, tmp_path, monkeypatch):
    src = release_dir(out, tmp_path)
    view = json.loads((src / 'release.json').read_text(encoding='utf-8'))
    for a in view['assets']:
        a['digest'] = 'sha256:' + sha((src / a['name']).read_bytes())
    calls = []

    def fake(gh, args):
        calls.append(args)
        if args[:2] == ['release', 'view']:
            return subprocess.CompletedProcess(args, 0, json.dumps(view), '')
        n = args[args.index('--pattern') + 1]
        shutil.copy(src / n, Path(args[args.index('--dir') + 1]) / n)
        return subprocess.CompletedProcess(args, 0, '', '')
    monkeypatch.setattr(pc, 'run_gh', fake)
    dl = tmp_path / 'dl'
    dl.mkdir()
    rel = pc.release_from_gh('gh', 'owner/repo', LABEL, dl)
    rep, txt = check_release(rel)
    assert rep.passed(), txt
    got = sorted(a[a.index('--pattern') + 1] for a in calls if a[1] == 'download')
    assert got == sorted([pc.SUMS, pc.PACKAGE_JSON, STD, M43]), got
    assert all(a[0] == 'release' and a[1] in ('view', 'download') for a in calls)   # read only
