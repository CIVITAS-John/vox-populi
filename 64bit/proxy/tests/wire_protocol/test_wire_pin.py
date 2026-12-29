"""Ticket 5283: the wire protocol version must be raised with every change to the wire. No build, no game, seconds.

    python -I proxy/tests/wire_protocol/test_wire_pin.py            check (exit 0 = pass, 1 = fail)
    python -I proxy/tests/wire_protocol/test_wire_pin.py --repin   write wire_pin.json from the files as they are

The proxy and the server agree on the wire through a few files (WIRE_FILES below): the runtime methods and their argument
and RETURN layouts (proxy/include/vp_wire.h), the stream push (vp_stream_push.h), the Lua raise (vp_luaraise.h), the
database ops (vp_dbfp.h) and the generator of every generated call's marshalling (proxy/gen/gen_runtime.py; ticket
5248's push token on every Write* was a change there and in vp_wire.h that nobody versioned: a 0.1b7 proxy beside a newer
server rejected every save write). wire_pin.json pins the pair (kWireProtocol, SHA-256 of those files); kWireProtocol's own
definition line and vp_wire.h's "// History:" line are left out of the hash, so raising the number changes only the
number. The check fails when
  - the files changed and kWireProtocol did not (FIX: raise kWireProtocol in vp_wire.h by one, add the number to its
    History line, run --repin, commit wire_pin.json with the change); when the change does not alter what crosses the
    wire (a comment, a name), run --repin alone and say so in the commit message;
  - kWireProtocol changed and the pin did not (run --repin);
  - kWireProtocol went down or a file is missing.
Line endings do not count (CRLF and LF hash the same). Self-test: every failure above is provoked on in-memory copies.
"""
import argparse
import hashlib
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
PIN = HERE / 'wire_pin.json'
WIRE_FILES = ['proxy/include/vp_wire.h', 'proxy/include/vp_stream_push.h', 'proxy/include/vp_luaraise.h',
              'proxy/include/vp_dbfp.h', 'proxy/gen/gen_runtime.py',
              'proxy/include/vp_lualean.h']  # ticket 5605: the lean Lua crossing's record
VERSION_RE = re.compile(r'^const uint32_t kWireProtocol = (\d+)u;', re.M)


def read_files(root=REPO):
    out = {}
    for rel in WIRE_FILES:
        p = Path(root) / rel
        out[rel] = p.read_bytes().decode('utf-8') if p.exists() else None
    return out


def version_of(texts):
    m = VERSION_RE.search((texts.get('proxy/include/vp_wire.h') or '').replace('\r\n', '\n'))
    return int(m.group(1)) if m else None


def wire_hash(texts):
    h = hashlib.sha256()
    for rel in WIRE_FILES:
        t = texts.get(rel)
        if t is None:
            return None
        lines = t.replace('\r\n', '\n').split('\n')
        if rel == 'proxy/include/vp_wire.h':
            lines = [ln for ln in lines if not VERSION_RE.match(ln) and not ln.startswith('// History:')]
        h.update(rel.encode('ascii') + b'\0' + '\n'.join(lines).encode('utf-8') + b'\0')
    return h.hexdigest()


def verdict(texts, pin):
    """(ok, message) for these file texts against a pin {'kWireProtocol': n, 'sha256': hex}."""
    missing = [rel for rel in WIRE_FILES if texts.get(rel) is None]
    if missing:
        return False, 'FAIL: wire file(s) missing: %s (WIRE_FILES in this test lists them)' % ', '.join(missing)
    v, hx = version_of(texts), wire_hash(texts)
    if v is None:
        return False, 'FAIL: no "const uint32_t kWireProtocol = <n>u;" line in proxy/include/vp_wire.h'
    if v < pin['kWireProtocol']:
        return False, ('FAIL: kWireProtocol went DOWN (%d, pinned %d): the number only ever rises' %
                       (v, pin['kWireProtocol']))
    if v == pin['kWireProtocol'] and hx != pin['sha256']:
        return False, ('FAIL: the wire files changed but kWireProtocol is still %d. A proxy and a server built from '
                       'before and after this change would talk past each other without the handshake noticing. '
                       'FIX: raise kWireProtocol in proxy/include/vp_wire.h to %d, add it to the "// History:" line, '
                       'then run "python -I proxy/tests/wire_protocol/test_wire_pin.py --repin" and commit '
                       'wire_pin.json. If the change does not alter what crosses the wire (a comment, a name), run '
                       '--repin alone and say so in the commit message. (hash now %s, pinned %s)' %
                       (v, v + 1, hx[:16], pin['sha256'][:16]))
    if v != pin['kWireProtocol']:
        return False, ('FAIL: kWireProtocol is %d but wire_pin.json pins %d: run "python -I '
                       'proxy/tests/wire_protocol/test_wire_pin.py --repin" and commit wire_pin.json' %
                       (v, pin['kWireProtocol']))
    return True, 'PASS: kWireProtocol %d, wire files hash %s (pinned)' % (v, hx[:16])


def self_test(texts):
    """Every failure provoked on in-memory copies; returns the list of self-test failures."""
    bad = []
    v, hx = version_of(texts), wire_hash(texts)
    pin = {'kWireProtocol': v, 'sha256': hx}
    ok, _ = verdict(texts, pin)
    if not ok:
        bad.append('the files as they are do not pass against their own pin')
    w = 'proxy/include/vp_wire.h'
    changed = dict(texts)
    changed[w] = texts[w].replace('kRt_Boot = 0xFFF00001u,', 'kRt_Boot = 0xFFF00001u, kRt_Extra = 0xFFF000FFu,', 1)
    if changed[w] == texts[w]:
        bad.append('self-test could not find kRt_Boot to perturb')
    ok, msg = verdict(changed, pin)
    if ok or 'raise kWireProtocol' not in msg:
        bad.append('a new runtime method without a raised number passed: %s' % msg)
    gen = dict(texts)
    gen['proxy/gen/gen_runtime.py'] = texts['proxy/gen/gen_runtime.py'] + '\n# a marshalling change\n'
    ok, msg = verdict(gen, pin)
    if ok:
        bad.append('a change to gen_runtime.py without a raised number passed')
    raised = dict(changed)
    raised[w] = VERSION_RE.sub('const uint32_t kWireProtocol = %du;' % (v + 1), changed[w], count=1)
    ok, msg = verdict(raised, pin)
    if ok or '--repin' not in msg:
        bad.append('a raised number without a re-pin passed: %s' % msg)
    ok, msg = verdict(raised, {'kWireProtocol': v + 1, 'sha256': wire_hash(raised)})
    if not ok:
        bad.append('the raised number with its re-pin failed: %s' % msg)
    if wire_hash(raised) != wire_hash(changed):
        bad.append('the number itself changed the hash (its line must be left out)')
    hist = dict(texts)
    hist[w] = re.sub(r'^// History:.*$', '// History: 1 = x; 2 = y.', texts[w], count=1, flags=re.M)
    if wire_hash(hist) != hx:
        bad.append('the History line changed the hash (it must be left out)')
    crlf = {k: t.replace('\r\n', '\n').replace('\n', '\r\n') for k, t in texts.items()}
    if wire_hash(crlf) != hx:
        bad.append('CRLF and LF hash differently')
    down = dict(texts)
    down[w] = VERSION_RE.sub('const uint32_t kWireProtocol = %du;' % (v - 1), texts[w], count=1)
    ok, msg = verdict(down, pin)
    if ok or 'DOWN' not in msg:
        bad.append('a lowered number passed: %s' % msg)
    gone = dict(texts)
    gone['proxy/include/vp_dbfp.h'] = None
    ok, msg = verdict(gone, pin)
    if ok or 'missing' not in msg:
        bad.append('a missing file passed: %s' % msg)
    return bad


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--repin', action='store_true', help='write wire_pin.json from the files as they are')
    a = ap.parse_args()
    texts = read_files()
    if a.repin:
        v, hx = version_of(texts), wire_hash(texts)
        if v is None or hx is None:
            print('test_wire_pin: --repin FAILED: kWireProtocol or a wire file is missing')
            return 1
        PIN.write_text(json.dumps({'kWireProtocol': v, 'sha256': hx, 'files': WIRE_FILES}, indent=1) + '\n',
                       encoding='ascii')
        print('test_wire_pin: pinned kWireProtocol %d, hash %s' % (v, hx))
        return 0
    bad = self_test(texts)
    for b in bad:
        print('SELF-TEST FAIL: ' + b)
    pin = json.loads(PIN.read_text(encoding='ascii')) if PIN.exists() else None
    if pin is None:
        print('FAIL: %s is missing: run --repin' % PIN)
        return 1
    if pin.get('files') != WIRE_FILES:
        print('FAIL: wire_pin.json lists other files than WIRE_FILES: run --repin')
        return 1
    ok, msg = verdict(texts, pin)
    print(msg)
    print('test_wire_pin: %s (self-test %d failure(s))' % ('PASS' if ok and not bad else 'FAILED', len(bad)))
    return 0 if ok and not bad else 1


if __name__ == '__main__':
    sys.exit(main())
