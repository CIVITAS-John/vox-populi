"""Every message box and every process end in a DLL source tree stands behind AreErrorPopupsSuppressed() or is listed
(ticket 5996), and the save header is read as it is written (ticket 6004). It reads text only: no build, no game.

    python -I -X utf8 tools/release/stages/dllgate.py --src <DLL source tree> [--listed <tsv>] [--all]
    python -I -X utf8 tools/release/stages/dllgate.py --fork <clone> --rev <commit> [--listed <tsv>] [--all]

Why: our server is a process nobody can answer a box in, and one that ends without a word reads as "server-death" to the
player (research/03-dll-engine-boundary/upstream-13947-load-prompt.md). The x64 DLL turns the switch on for good
(VP_OUT_OF_PROCESS), so a box behind it never shows there. series/layered.py runs this on each branch it makes (a FAIL
stops it) and series/reearn.py on each new base (a warning).

What counts as a site: any mention in code of a name of BOXES or ENDS below (a call, a pointer to it, or a string that is
exactly the name, as for GetProcAddress), in any file of the DLL's folders, also in code that only some configurations
compile. Left out: declarations, comments, member functions named exit, abort or terminate, and code that VP_OUT_OF_PROCESS or
`#if 0` takes out. #line numbers are not followed: file:line is the place in the file.

What "stands behind the switch" means here. The switch is one constant of the process, so once a path has seen it off it
stays off. Understood:
- `if (!SWITCH) ...`, `if (!SWITCH && x) ...`, the else of `if (SWITCH || x)`, and `!SWITCH && Box()` in one expression;
- the early way out: `if (SWITCH || x) { ...; return; }` (or throw) before the site, also in an enclosing block;
- the variable that AreErrorPopupsSuppressed() returns, in its own file;
- a plain function (wrapper: no member, not exported, not handed to Windows) whose every mention in the tree is its
  declaration or a call that stands behind the switch;
- a preprocessor block with an unknown condition: the site must stand behind the switch in its own branch or in code that
  is always compiled. A guard, a way out or an else in another conditional block does not count.
Not understood, and therefore FAIL: a function that returns the switch's value under another name, a copy of it in a local
variable, `SWITCH == false`, ?:, a site or a guard inside a #define, a label that a goto can reach, a conditional block
that opens or closes a brace the code around it needs, a guard that the caller of a member function or of a
function passed as a pointer holds. Such a site goes into the list with a line on how the server handles it, or the DLL is changed.
Not seen at all (no FAIL): an uncaught `throw`, a crash, assert() (nothing under NDEBUG), a library of the DLL that shows a
box itself, a window made with CreateWindow, raise(), a name put together by a macro (##) or by string pieces, uses of a listed macro, the order in which the
switch is read and a box is shown at start-up. Macros are not expanded: one that
hides a whole statement or an if can deceive the reader.

When a site relies on the switch, the switch itself is checked: AreErrorPopupsSuppressed() returns one variable and nothing
else, and the last assignment to it in the tree is `= true` in a block of `VP_OUT_OF_PROCESS`.

The list, dllgate-listed.tsv beside layered.py (columns in its header). `site` rows match by file, function and name, not
by line, and each allows `count` sites. `text` rows are what the server matches in a line the DLL logs before it
ends the process: a tree that holds the function must log these texts, or the server can no longer name the reason. A
`site` row with `needs` counts only while the text rows of that function hold.

The save header (ticket 6004). A `header` row names a class with its Write and Read. The fields each puts on or takes from
the stream, from the start of the body to the first place where the stream goes elsewhere (the visitor), must be the same
in number and order, and so must that place. A field is known by a `field` row (its name in Write = its name in Read), or
by one and the same single name on both sides. FAIL also for a field under a condition or in a conditional block, one no
row knows, and a function that is missing or there twice. Not compared: the types of a field, what the visitor does after
the header, and any other pair of functions without a row.
A `kept` row names what one function must go on using (the check of the major-civ count in CvGame::Read). A tree in which
only part of it is left FAILs; a tree with nothing of it FAILs when the row's `at` names a pin that held it. While `at` is
empty, a tree that holds the check says so in the last line: the pin move that takes it writes its commit there.

Exit 0 PASS, 11 FAIL (each site by file and line), 2 bad arguments, list or tree.
"""
import argparse
import bisect
import collections
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
LISTED = HERE.parent / "series" / "dllgate-listed.tsv"
EXIT_FAIL = 11
SWITCH = "AreErrorPopupsSuppressed"
SERVER_DEFINE = "VP_OUT_OF_PROCESS"
DLL_DIR = "CvGameCoreDLL_Expansion2/"
DIRS = (DLL_DIR, "CvGameCoreDLLUtil/", "CvGameDatabase/", "CvLocalization/", "CvWorldBuilderMap/", "FirePlace/",
        "ThirdPartyLibs/")
SUFFIX = (".cpp", ".h", ".inl", ".c", ".hpp", ".cc", ".cxx", ".hxx")
BOXES = r"(?:SH|Afx)?MessageBox(?:Ex|Indirect|Timeout|Check)?[AW]?|TaskDialog(?:Indirect)?|DialogBox(?:Indirect)?(?:Param)?[AW]?|CreateDialog(?:Indirect)?(?:Param)?[AW]?|" \
        r"FatalAppExit[AW]?|_CrtDbgReportW?|_wassert|_assert"
ENDS = r"TerminateProcess|NtTerminateProcess|ExitProcess|FatalExit|RaiseFailFastException|__fastfail|__debugbreak|DebugBreak|" \
       r"__builtin_trap|__builtin_debugtrap|__ud2|_exit|_Exit|quick_exit|_cexit|_c_exit"
PLAIN = r"exit|abort|terminate"          # words of everyday code too: only as a call, or behind std:: or ::
WATCH = re.compile(r"\b(?:(%s)|(%s)|(%s))\b" % (BOXES, ENDS, PLAIN))
NAME_ALONE = re.compile(r"(?:%s|%s|%s)\Z" % (BOXES, ENDS, PLAIN))
LEX = re.compile(r'//(?:[^\n\\]|\\\r?\n|\\.)*|/\*.*?\*/|(?:\b(?:u8|[uUL])?R"(?P<d>[^()\\\s]{0,16})\(.*?\)(?P=d)")|'
                 r'"(?:[^"\\\n]|\\\r?\n|\\.)*"|(?<![0-9A-Fa-f])\'(?:[^\'\\\n]|\\.)*\'', re.S)
HASH = re.compile(r"[ \t]*#[ \t]*(\w*)(.*)", re.S)
TOKEN = re.compile(r'"[^"]*"|<<|>>|[A-Za-z_~]\w*|\d[\w.]*|\'\s*\'|->|::|&&|\|\||[=!<>]=|\S')
OUTSIDE = {"extern", "__declspec", "__attribute__", "virtual", "__stdcall", "__cdecl", "WINAPI", "CALLBACK", "APIENTRY",
           "DLLEXPORT", "DLLCALL", "CIV_DLL_EXPORT", "operator"}
Tok = collections.namedtuple("Tok", "s pos sure hash")      # sure: always compiled with the site; hash: # line before it
Site = collections.namedtuple("Site", "file line func name guarded why")
KINDS = ("site", "text", "header", "field", "kept")
LISTED_HEAD = ["kind", "file", "function", "name", "count", "needs", "at", "how"]


class GateError(ValueError):
    pass


class Unreadable(Exception):
    pass


# ---------------------------------------------------------------------------------------------------- one file's text

class Source:
    """A file without comments and string contents (same length, same lines), its # lines and its conditional blocks."""

    def __init__(self, path, text):
        self.path, self.raw = path, text
        self.strings = {}
        self.text = LEX.sub(self._blank, text)
        self.starts = [0] + [m.end() for m in re.finditer("\n", text)]
        self.groups, self.defines = [], []      # group: [(condition or None, start, end)...] of its branches
        self.cut = []                           # spans of # lines
        self._directives()

    def _blank(self, m):
        s = m.group()
        if s[0] == "/":
            return re.sub(r"[^\n]", " ", s)
        if s[0] == "'":
            return "'".ljust(len(s) - 1) + "'"
        i = s.index('"')
        body = s[i + 1:-1]
        if m.group("d") is not None:
            body = body[body.index("(") + 1:body.rindex(")")]
        self.strings[m.start() + i] = re.sub(r"\\\r?\n", "", body)
        return " " * i + '"' + re.sub(r"[^\n]", " ", s[i + 1:-1]) + '"'

    def line(self, pos):
        return bisect.bisect_right(self.starts, pos)

    def _directives(self):
        stack, pos, t = [], 0, self.text
        while pos < len(t):
            end = t.find("\n", pos)
            end = len(t) if end < 0 else end
            m = HASH.match(t, pos, end)
            if not m:
                pos = end + 1
                continue
            while t[pos:end].rstrip().endswith("\\") and end < len(t):
                nxt = t.find("\n", end + 1)
                end = len(t) if nxt < 0 else nxt
            m = HASH.match(t, pos, end)
            word, rest = m.group(1), m.group(2).strip()
            self.cut.append((pos, min(end + 1, len(t))))
            if word in ("if", "ifdef", "ifndef"):
                cond = rest if word == "if" else ("" if word == "ifdef" else "!") + "defined(%s)" % rest
                stack.append([[cond, end, None]])
            elif word in ("elif", "else", "endif"):
                if not stack:
                    raise GateError("%s:%d: #%s without #if" % (self.path, self.line(pos), word))
                stack[-1][-1][2] = pos
                if word == "endif":
                    self.groups.append(stack.pop())
                else:
                    stack[-1].append([rest if word == "elif" else None, end, None])
            elif word == "define":
                self.defines.append((pos, end))
            pos = end + 1
        if stack:
            raise GateError("%s: an #if without #endif" % self.path)
        self.groups.sort(key=lambda g: g[0][1])


def known(cond):
    """True, False or None: a preprocessor condition of which only VP_OUT_OF_PROCESS and plain 0 and 1 are known."""
    t, i = re.findall(r"\w+|&&|\|\||[<>=!]=|<<|>>|\S", cond), 0

    def one():
        nonlocal i
        s = t[i] if i < len(t) else ""
        i += 1
        if s == "!":
            v = one()
            return None if v is None else not v
        if s == "(":
            v = ors()
            i += 1
            return v
        if s == "defined":
            br = t[i:i + 1] == ["("]
            name = t[i + br] if i + br < len(t) else ""
            i += 3 if br else 1
            return True if name == SERVER_DEFINE else None
        if t[i:i + 1] == ["("]:                     # a macro or an operator with brackets
            i += 1
            ors()
            i += 1
        return {"0": False, "1": True}.get(s)

    def term():
        nonlocal i
        v = one()
        while i < len(t) and t[i] not in ("&&", "||", ")"):
            i += 1                                  # an operator other than && and ||: unknown
            one()
            v = None
        return v

    def ands():
        nonlocal i
        v = [term()]
        while t[i:i + 1] == ["&&"]:
            i += 1
            v.append(term())
        return False if False in v else None if None in v else True

    def ors():
        nonlocal i
        v = [ands()]
        while t[i:i + 1] == ["||"]:
            i += 1
            v.append(ands())
        return True if True in v else None if None in v else False
    return ors()


def branches_of(group):
    """The group's branches that the server's build can compile: [(start, end)], and whether one is always taken."""
    out = []
    for cond, a, b in group:
        k = True if cond is None else known(cond)
        if k is False:
            continue
        out.append((a, b))
        if k:
            return out, True
    return out, False


def view(src, at):
    """The file as the token list that a compiler sees which compiles the place AT, or None when the server never does."""
    text = src.text
    drop, doubt = list(src.cut), []

    def balance(a, b):
        """(net, lowest) brace depth of a branch, taking the first possible branch of each block in it."""
        t = list(text[a:b])
        for x, y in src.cut:
            for i in range(max(x, a), min(y, b)):
                t[i - a] = " "
        for g in src.groups:
            if a <= g[0][1] and g[-1][2] <= b and (g[0][1], g[-1][2]) != (a, b):
                live = branches_of(g)[0][:1]
                for _c, x, y in g:
                    if (x, y) not in live:
                        t[x - a:y - a] = " " * (y - x)
        n = low = 0
        for ch in t:
            n += (ch == "{") - (ch == "}")
            low = min(low, n)
        return n, low
    for g in src.groups:
        inside = [(a, b) for _c, a, b in g if a <= at < b]
        live, always = branches_of(g)
        if inside:
            if inside[0] not in live:
                return None
            drop += [(a, b) for _c, a, b in g if (a, b) != inside[0]]
            continue
        drop += [(a, b) for _c, a, b in g if (a, b) not in live[:1]]
        if live and not (always and len(live) == 1):
            doubt.append(live[0])
            # branches with one and the same effect on the braces harm only the function they stand in
            sums = {balance(a, b) for a, b in live} | (set() if always else {(0, 0)})
            if sums != {(0, 0)}:
                doubt.append(("braces", live[0][0], len(sums) > 1))
    broken = [d[1:] for d in doubt if d[0] == "braces"]
    doubt = [d for d in doubt if d[0] != "braces"]
    keep = bytearray(b"\1") * len(text)
    for a, b in drop:
        keep[a:b] = bytes(b - a)
    sure = bytearray(b"\1") * len(text)
    for a, b in doubt:
        sure[a:b] = bytes(b - a)
    hashes = sorted(p for p, _e in src.cut)
    toks, last = [], 0
    for m in TOKEN.finditer("".join(c if k else ("\n" if c == "\n" else " ") for c, k in zip(text, keep))):
        i = bisect.bisect_left(hashes, last)
        toks.append(Tok(m.group(), m.start(), bool(sure[m.start()]), i < len(hashes) and hashes[i] < m.start()))
        last = m.end()
    return toks, broken


# ------------------------------------------------------------------------------------------------ functions and guards

def closing(toks, i):
    """The index of the bracket that closes toks[i]."""
    pair = {"(": ")", "[": "]", "{": "}"}
    want, n = [pair[toks[i].s]], i
    while want:
        n += 1
        if n >= len(toks):
            raise Unreadable("a bracket is not closed")
        s = toks[n].s
        if s in pair:
            want.append(pair[s])
        elif s in ")]}":
            if s != want.pop():
                raise Unreadable("brackets do not match")
    return n


def head_name(head):
    """The function's name in the tokens before its body, or ''. Qualified as written: CvGame::Read."""
    i, depth = 0, 0
    while i < len(head):
        s = head[i].s
        if s in ("__declspec", "__attribute__", "alignas", "decltype", "template") and i + 1 < len(head):
            if head[i + 1].s == "(":
                i = closing(head, i + 1) + 1
                continue
        if s == "(" and i and (re.match(r"[A-Za-z_~]", head[i - 1].s) or any(t.s == "operator" for t in head[max(0, i - 4):i])):
            parts, j = [head[i - 1].s], i - 1
            while j >= 2 and head[j - 1].s == "::":
                parts, j = [head[j - 2].s, "::"] + parts, j - 2
            return "".join(parts)
        if s == "=" and depth == 0 and not any(t.s == "operator" for t in head[:i]):
            return ""
        i += 1
    return ""


def function_at(toks, at):
    """(name, first token, last token of the body, may be a wrapper) of the outermost function body that holds the
    token AT, or None. A wrapper is a plain function: no member, nothing exported or handed to Windows."""
    i, start, scopes = 0, 0, []
    while i < len(toks):
        s = toks[i].s
        if s in "([":
            i = closing(toks, i) + 1
            continue
        if s == "}":
            scopes = scopes[:-1]                # the end of a namespace or type we went into
            start = i + 1
        elif s == ";":
            start = i + 1
        elif s == ":" and i and toks[i - 1].s in ("public", "private", "protected"):
            start = i + 1
        elif s == "{":
            head = toks[start:i]
            words = {t.s for t in head}
            scope = "namespace" in words or ("extern" in words and '"' in {t.s[:1] for t in head}) or (
                words & {"class", "struct", "union"} and not any(t.s == "(" for t in strip_calls(head)))
            if scope and "=" not in words:
                scopes = scopes + ["namespace" in words]
                start = i + 1
            else:
                end = closing(toks, i)
                if i < at < end:
                    name = head_name(head)
                    return name, i, end, all(scopes) and "::" not in name and not words & OUTSIDE
                if at < i:
                    return None
                i = end
                nxt = toks[i + 1].s if i + 1 < len(toks) else ""
                if nxt not in (",", "{"):       # else: the member list of a constructor
                    start = i + 1
        i += 1
        if i > at + 1 and s != "{":
            return None
    return None


def strip_calls(head):
    """The head without __declspec(...) and the like, so that `class __declspec(x) A` is no function."""
    out, i = [], 0
    while i < len(head):
        if head[i].s in ("__declspec", "__attribute__", "alignas", "template") and i + 1 < len(head) and head[i + 1].s == "(":
            i = closing(head, i + 1) + 1
            continue
        out.append(head[i])
        i += 1
    return out


class Walk:
    """Walks one function body and notes for the token AT whether the switch is known to be off there."""

    def __init__(self, toks, at, switch):
        self.t, self.at, self.switch, self.found = toks, at, switch, None
        self.heads = []                                     # the state at the head of each switch around us

    # expressions: off(a, b, v) = "the expression being v proves the switch off"
    def split(self, a, b, op):
        parts, i, start = [], a, a
        while i < b:
            if self.t[i].s in ("(", "[", "{"):
                i = closing(self.t, i)
            elif self.t[i].s == op:
                parts.append((start, i))
                start = i + 1
            i += 1
        return parts + [(start, b)]

    def plain(self, a, b):
        return all(t.sure for t in self.t[a:b]) and not any(t.hash for t in self.t[a + 1:b])

    def off(self, a, b, v):
        if a >= b or not self.plain(a, b):
            return False
        t = self.t
        if len(self.split(a, b, "?")) > 1 or len(self.split(a, b, ",")) > 1 or len(self.split(a, b, "=")) > 1:
            return False
        for op, need in (("||", all if v else any), ("&&", any if v else all)):
            parts = self.split(a, b, op)
            if len(parts) > 1:
                return need(self.off(x, y, v) for x, y in parts)
        if t[a].s == "!":
            return self.off(a + 1, b, not v)
        if t[a].s == "(" and closing(t, a) == b - 1:
            return self.off(a + 1, b - 1, v)
        s = [x.s for x in t[a:b]]
        if s[0] == "::":
            s = s[1:]
        return not v and s in ([SWITCH, "(", ")"], [self.switch])

    def expression(self, a, b, off):
        """Finds AT in an expression; the right side of && and || is reached only with the left side's value."""
        if not a <= self.at < b:
            return
        t = self.t
        if self.plain(a, b) and len(self.split(a, b, "?")) == 1 and len(self.split(a, b, ",")) == 1 and \
                len(self.split(a, b, "=")) == 1:
            for op, v in (("||", False), ("&&", True)):
                parts = self.split(a, b, op)
                if len(parts) > 1:
                    for x, y in parts:
                        if x <= self.at < y:
                            return self.expression(x, y, off)
                        off = off or self.off(x, y, v)
        i = a
        while i < b:
            if t[i].s in ("(", "[", "{"):
                e = closing(t, i)
                if i < self.at < e:
                    if t[i].s == "{":
                        self.block(i + 1, e, off)       # a lambda's body or a local type: made only where we are
                        if self.found is None:
                            self.found = off
                        return None
                    return self.expression(i + 1, e, off)
                i = e
            i += 1
        self.found = off
        return None

    # statements: each returns (index after it, state after it); state None = never gets there
    def block(self, a, b, off):
        while a < b:
            a, off = self.statement(a, b, bool(off))        # code after a way out is reached by a label only
        return off

    def sub(self, a, b, off, granted):
        """The statement that belongs to an if or else head; a # line between them makes the bond doubtful."""
        if a >= b:
            raise Unreadable("a statement is missing")
        return self.statement(a, b, off or (granted and not self.t[a].hash))

    def statement(self, a, b, off):
        t, s = self.t, self.t[a].s
        if s == "{":
            e = closing(t, a)
            return e + 1, self.block(a + 1, e, off)
        if s == ";":
            return a + 1, off
        if s == "if":
            p = a + 1
            while t[p].s in ("constexpr", "__except", "likely", "unlikely"):
                p += 1
            if t[p].s != "(":
                raise Unreadable("an if without (")
            e = closing(t, p)
            c = self.split(p + 1, e, ";")[-1]
            self.expression(p + 1, e, off)
            sure = t[a].sure
            n, yes = self.sub(e + 1, b, off, sure and self.off(c[0], c[1], True))
            no = off or (sure and self.off(c[0], c[1], False))
            if n < b and t[n].s == "else":
                n, no = self.sub(n + 1, b, off, no and t[n].sure and not t[n].hash)
            if not sure:
                return n, off
            return n, self.both(yes, no)
        if s in ("for", "while", "switch"):
            e = closing(t, a + 1)
            self.expression(a + 2, e, off)
            if e + 1 < b and t[e + 1].s == ";" and s == "while":
                return e + 2, off
            self.heads.append(off if s == "switch" else self.heads[-1] if self.heads else False)
            n, _x = self.sub(e + 1, b, off, False)
            self.heads.pop()
            return n, off
        if s == "do":
            n, _x = self.sub(a + 1, b, off, False)
            if n >= b or t[n].s != "while":
                raise Unreadable("a do without while")
            e = closing(t, n + 1)
            self.expression(n + 2, e, off)
            return min(e + 2, b), off
        if s in ("try", "__try"):
            n, st = self.statement(a + 1, b, off)
            while n < b and t[n].s in ("catch", "__except", "__finally"):
                k = closing(t, n + 1) + 1 if t[n + 1].s == "(" else n + 1
                if t[n + 1].s == "(":
                    self.expression(n + 2, k - 1, off)
                n, x = self.statement(k, b, off)
                st = self.both(st, x)
            return n, st
        if s == "else":
            raise Unreadable("an else without if")
        if s in ("case", "default"):
            i = a
            while i < b and t[i].s != ":":
                i = closing(t, i) + 1 if t[i].s in "([{" else i + 1
            return i + 1, bool(self.heads and self.heads[-1])   # reached from the head too
        if re.match(r"[A-Za-z_]", s) and a + 1 < b and t[a + 1].s == ":" and s not in ("public", "private", "protected"):
            return a + 2, False                             # a label: a goto may come from anywhere
        if re.match(r"[A-Za-z_]", s) and s not in ("return", "sizeof", "decltype", "__declspec", "alignas", "throw") and \
                a + 1 < b and t[a + 1].s == "(":
            e = closing(t, a + 1)                           # MACRO(x) followed by the next statement
            if e + 1 < b and (re.match(r"[A-Za-z_]", t[e + 1].s) or t[e + 1].s in "{}"):
                self.expression(a, e + 1, off)
                return e + 1, off
        i = a
        while i < b and t[i].s != ";":
            i = closing(t, i) + 1 if t[i].s in ("(", "[", "{") else i + 1
        self.expression(a, min(i, b), off)
        out = s in ("return", "throw", "goto", "break", "continue") and t[a].sure and not t[a].hash
        return i + 1, None if out else off

    @staticmethod
    def both(x, y):
        return y if x is None else x if y is None else x and y


# ------------------------------------------------------------------------------------------------------ the whole tree

class Tree:
    def __init__(self, files):
        self.files, self._src, self._views = files, {}, {}
        self.switch, self.relies = None, False

    def src(self, path):
        if path not in self._src:
            self._src[path] = Source(path, self.files[path])
        return self._src[path]

    def mentions(self, word):
        """[(source, position)] of a name in code, # lines but defines left out."""
        rx = re.compile(r"\b%s\b" % re.escape(word))
        for path in sorted(self.files):
            if word not in self.files[path]:
                continue
            s = self.src(path)
            for m in rx.finditer(s.text):
                yield s, m.start()

    def in_define(self, s, pos):
        for a, b in s.defines:
            if a <= pos < b:
                m = re.match(r"\s*#\s*define\s+(\w+)", s.text[a:b])
                return m.group(1) if m else "?"
        return None

    def in_cut(self, s, pos):
        return any(a <= pos < b for a, b in s.cut)

    def place(self, s, pos):
        """(tokens, index, function or None, broken) of a position, or None when the server never compiles it."""
        key = (s.path, tuple(i for i, g in enumerate(s.groups) for _c, a, b in g if a <= pos < b),
               tuple(a for g in s.groups for _c, a, b in g if a <= pos < b))
        if key not in self._views:
            self._views[key] = view(s, pos)
        v = self._views[key]
        if v is None:
            return None
        toks, broken = v
        i = bisect.bisect_left([t.pos for t in toks], pos)
        return toks, i, function_at(toks, i), broken

    def judge(self, s, pos, seen=()):
        """(function name, stands behind the switch, why not) of a call, or None when the server never compiles it."""
        name = self.in_define(s, pos)
        if name:
            return "#define " + name, False, "in a macro's text"
        func = ""
        try:
            p = self.place(s, pos)
            if p is None:
                return None
            toks, i, f, broken = p
            if f is None:
                return "", False, "outside every function that can be read"
            func, a, e, free = f
            if any(x < toks[e].pos and (differ or x >= toks[a].pos) for x, differ in broken):
                return func, False, "a conditional block before it opens or closes braces: not readable"
            w = Walk(toks, i, self.alias(s))
            w.block(a + 1, e, False)
        except Unreadable as x:
            return func, False, "not readable: %s" % x
        if w.found is None:
            return func, False, "not readable: the place was not reached"
        if w.found:
            self.relies = True
            return func, True, ""
        ok, why = self.callers(func, seen) if free else (False, "not behind %s()" % SWITCH)
        return func, ok, why

    def alias(self, s):
        return self.switch[1] if self.switch and self.switch[0] == s.path else None

    def callers(self, func, seen):
        """Whether every mention of FUNC in the tree is a call behind the switch."""
        last = func.split("::")[-1]
        if not re.fullmatch(r"\w+", last) or last in ("main", "DllMain", "operator") or last in seen:
            return False, "not behind %s()" % SWITCH
        calls = 0
        for s, pos in self.mentions(last):
            if self.in_cut(s, pos) and not self.in_define(s, pos):
                continue
            try:
                p = None if self.in_define(s, pos) else self.place(s, pos)
            except Unreadable:
                return False, "not behind %s()" % SWITCH
            if p is None and not self.in_define(s, pos):
                continue
            if p and p[2] is None:
                if declares(p[0], p[1]) and not OUTSIDE & declared_with(p[0], p[1]):
                    continue
                return False, "not behind %s()" % SWITCH
            if not p or p[0][p[1] + 1].s != "(":
                return False, "not behind %s()" % SWITCH
            j = self.judge(s, pos, seen + (last,))
            if j is None:
                continue
            if not j[1]:
                return False, "not behind %s()%s" % (SWITCH, ", nor is the call of %s at %s:%d" % (
                    last, s.path, s.line(pos)) if calls or seen == () else "")
            calls += 1
        return calls > 0, "not behind %s()" % SWITCH

    def find_switch(self):
        """Sets self.switch = (file, variable); returns the reasons why the switch cannot be relied on."""
        bodies = []
        for s, pos in self.mentions(SWITCH):
            if self.in_cut(s, pos):
                continue
            m = re.compile(r"\s*\(\s*(?:void)?\s*\)\s*\{\s*return\s+(\w+)\s*;\s*\}").match(s.text, pos + len(SWITCH))
            n = re.compile(r"\s*\([^()]*\)\s*\{").match(s.text, pos + len(SWITCH))
            if m:
                bodies.append((s, m.group(1), pos))
            elif n and not re.search(r"\b(?:if|while|return)\b[^;{}]*\Z", s.text[max(0, pos - 200):pos]):
                bodies.append((s, None, pos))
        if len(bodies) != 1 or not bodies[0][1] or bodies[0][1] in ("true", "false"):
            return ["%s() is not one function that returns one variable (%d found)" % (SWITCH, len(bodies))]
        s, var, home = bodies[0]
        self.switch = (s.path, var)
        sets = []
        for q, pos in self.mentions(var):
            if self.in_cut(q, pos):
                continue
            m = re.compile(r"\s*(=(?!=)|[-+|&^]=)\s*([^;]*);").match(q.text, pos + len(var))
            amp = q.text[:pos].rstrip().endswith("&") and not q.text[:pos].rstrip().endswith("&&")
            if m or amp:
                sets.append((q, pos, m.group(2).strip() if m and m.group(1) == "=" else "?"))
        if any(q.path != s.path for q, _p, _v in sets):
            return ["%s is set in more than one file" % var]
        if not sets or sets[-1][2] != "true":
            return ["the last assignment to %s is not = true" % var]
        pos = sets[-1][1]
        for g in s.groups:
            for cond, a, b in g:
                if a <= pos < b and not a <= home < b:
                    if known(cond or "x") is not True:
                        return ["the assignment %s = true hangs on another condition than %s (%s:%d)" % (
                            var, SERVER_DEFINE, s.path, s.line(pos))]
                    if re.fullmatch(r"\s*(?:if\s*\(\s*!\s*%s\s*\)\s*\{?\s*)?" % re.escape(var), s.text[a:pos]):
                        return []
        return ["%s does not set %s = true at once, so the switch is not on in the server" % (SERVER_DEFINE, var)]

    def sites(self):
        res = []
        for path in sorted(self.files):
            if not WATCH.search(self.files[path]):
                continue
            s = self.src(path)
            found = [(m.start(), m.group(), m.group(3)) for m in WATCH.finditer(s.text)]
            found += [(p, v, None) for p, v in s.strings.items() if NAME_ALONE.match(v) and not re.fullmatch(PLAIN, v)]
            for pos, name, everyday in sorted(found):
                macro = self.in_define(s, pos)
                if self.in_cut(s, pos) and not macro:
                    continue
                before, after = s.text[:pos].rstrip(), s.text[pos + len(name):].lstrip()
                if s.text[pos] != '"':
                    if macro and re.match(r"\s*#\s*define\s+%s\b" % name, s.text[s.text.rfind("\n", 0, pos) + 1:]) and \
                            re.search(r"define\s*\Z", s.text[:pos]):
                        continue                                        # its own name
                    if everyday and re.search(r"(?:\.|->|\b(?!std::)[A-Za-z_]\w*::)\Z", before):
                        continue                                        # a member of something else
                    if everyday and not after.startswith("(") and not before.endswith("::"):
                        continue
                    if not macro:
                        try:
                            p = self.place(s, pos)
                        except Unreadable:
                            p = ()
                        if p is None or p and p[2] is None and declares(p[0], p[1]):
                            continue
                j = self.judge(s, pos)
                if j:
                    res.append(Site(path, s.line(pos), j[0], name, j[1], j[2]))
        return res


def declared_with(toks, i):
    k = i
    while k > 0 and toks[k - 1].s not in (";", "{", "}"):
        k -= 1
    words = {t.s for t in toks[k:i]}
    return words | ({"extern"} if k > 1 and toks[k - 1].s == "{" and toks[k - 2].s[0] == '"' else set())


def declares(toks, i):
    """Whether the name at toks[i], outside every body, is a declaration or the head of a definition: a type before it."""
    if i + 1 >= len(toks) or toks[i + 1].s != "(" or i == 0:
        return False
    j = i - 1
    while j > 1 and toks[j].s == "::":
        j -= 2
    if not (re.match(r"[A-Za-z_]", toks[j].s) or toks[j].s in ("*", "&", ">", "~")) and j == i - 1:
        return False
    k = j
    while k >= 0 and toks[k].s not in (";", "{", "}"):
        if toks[k].s in ("=", "return"):
            return False
        k -= 1
    e = closing(toks, i + 1)
    return e + 1 < len(toks) and toks[e + 1].s in (";", "{", "const", "noexcept", "override", ":", "=", "throw")


# --------------------------------------------------------------------------------------------------- the list, the gate

def read_listed(path):
    rows = []
    for n, ln in enumerate(Path(path).read_text(encoding="utf-8").split("\n"), 1):
        if not ln.strip() or ln.startswith("#"):
            continue
        c = ln.rstrip("\r").split("\t")
        if c == LISTED_HEAD:
            continue
        if len(c) != len(LISTED_HEAD):
            raise GateError("%s:%d: %d columns, not %d" % (path, n, len(c), len(LISTED_HEAD)))
        r = dict(zip(LISTED_HEAD, c), line=n)
        if r["kind"] not in KINDS or not r["how"].strip() or not r["function"]:
            raise GateError("%s:%d: kind must be one of %s, with a function and a word on the handling" % (
                path, n, ", ".join(KINDS)))
        if r["kind"] in ("field", "header") and not re.fullmatch(r"\w+=\w+", r["name"]) or \
                r["kind"] == "kept" and not re.fullmatch(r"\w+(,\w+)*", r["name"]):
            raise GateError("%s:%d: name %r" % (path, n, r["name"]))
        if r["kind"] == "site" and not re.fullmatch(r"[1-9]\d*", r["count"]):
            raise GateError("%s:%d: count %r" % (path, n, r["count"]))
        rows.append(r)
    return rows


def statements_with_text(tree, func):
    """[(file, line, joined string)] of the statements with a text (a string with a space in it; the call of a box, with its
    caption, left out) in the bodies of FUNC, or None when it has no body; and whether it writes to the log."""
    out, logs, body = [], False, False
    for s, pos in tree.mentions(func):
        if tree.in_cut(s, pos):
            continue
        p = tree.place(s, pos)
        if p is None or p[2] is not None:
            continue
        toks, i = p[0], p[1]
        e = closing(toks, i + 1) if toks[i + 1].s == "(" else i
        if e + 1 >= len(toks) or toks[e + 1].s != "{":
            continue
        body, end = True, closing(toks, e + 1)
        logs = logs or any(t.s == "CUSTOMLOG" and t.sure for t in toks[e + 1:end])
        cur, at, box = "", None, False
        for t in toks[e + 1:end + 1]:
            if t.s[0] == '"':
                at = at or t.pos
                cur += s.strings.get(t.pos, "")
            elif t.s in (";", "{", "}"):
                if at and " " in cur.strip() and not box:
                    out.append((s.path, s.line(at), cur))
                cur, at, box = "", None, False
            elif NAME_ALONE.match(t.s):
                box = True
    return (out if body else None), logs


def check_texts(tree, rows):
    """({function: holds}, failures): what the DLL logs before it ends must be what the server matches."""
    holds, bad = {}, []
    for func in sorted({r["function"] for r in rows if r["kind"] == "text"}):
        mine = [r for r in rows if r["kind"] == "text" and r["function"] == func]
        want = [r["name"].split("|") for r in mine]
        place = "; the server: " + ", ".join(sorted({r["at"] for r in mine if r["at"]})) if any(r["at"] for r in mine) else ""
        used = [(s, p) for s, p in tree.mentions(func) if not tree.in_cut(s, p)]
        if not used:
            holds[func] = False                     # the tree does not have it: nothing to match, and nothing to lean on
            continue
        said, logs = statements_with_text(tree, func)
        fails = []
        if not said:
            fails.append("%s:%d: %s is used here, but no body with a text was found" % (
                used[0][0].path, used[0][0].line(used[0][1]), func))
        for path, line, text in said or ():
            if not any(text.startswith(w[0]) and all(x in text for x in w[1:]) for w in want):
                fails.append("%s:%d: a text of %s that no text row names%s" % (path, line, func, place))
        for w in want:
            if said and not any(text.startswith(w[0]) and all(x in text for x in w[1:]) for _p, _l, text in said):
                fails.append("%s: %s no longer says: %s%s" % (
                    said[0][0], func, " ... ".join(x for x in w if x), place))
        if said and not logs:
            fails.append("%s: %s does not write its text with CUSTOMLOG, where the server reads it" % (said[0][0], func))
        holds[func] = not fails
        bad += fails
    return holds, bad


def bodies_of(tree, func):
    """[(source, tokens, first, last token of the body, not readable)] of the definitions of Class::Name."""
    cls, name = func.split("::")
    res = []
    for s, pos in tree.mentions(name):
        if tree.in_cut(s, pos) or not re.search(r"\b%s\s*::\s*\Z" % re.escape(cls), s.text[:pos]):
            continue
        p = tree.place(s, pos)
        if p is None or p[2] is not None or p[0][p[1] + 1].s != "(":
            continue
        toks, i = p[0], p[1]
        a = e = closing(toks, i + 1)
        while a < len(toks) and toks[a].s not in ("{", ";"):
            a += 1
        if a < len(toks) and toks[a].s == "{":
            end = closing(toks, a)
            broken = any(x < toks[end].pos and (differ or x >= toks[i].pos) for x, differ in p[3])
            res.append((s, toks, i, a, end, broken, toks[e - 1].s))
    return res


def stream_fields(body, op):
    """([(line, names in the field's expression)], (line, names) of the place where the stream goes elsewhere, or None)."""
    s, t, _i, a, end, broken, var = body
    if broken:
        raise Unreadable("a conditional block opens or closes braces")
    fields, plain, i = [], [True], a + 1
    while i < end:
        x = t[i]
        if x.s == "{":
            plain.append(plain[-1] and t[i - 1].s in ";{}")
        elif x.s == "}":
            plain.pop()
        elif x.s == var and t[i - 1].s not in (".", "->", "::"):
            line = s.line(x.pos)
            if t[i + 1].s not in ("<<", ">>"):
                b = i
                while t[b - 1].s not in (";", "{", "}"):
                    b -= 1
                e = i
                while t[e].s != ";" and e < end:
                    e += 1
                return fields, (line, {w.s for w in t[b:e] if w.s != var})
            if t[i + 1].s != op:
                raise Unreadable("line %d: %s in the wrong direction" % (line, t[i + 1].s))
            if not plain[-1] or t[i - 1].s not in (";", "{", "}") or not x.sure:
                raise Unreadable("line %d: a field under a condition" % line)
            i += 2
            names = []
            while i < end:
                e = closing(t, i) if t[i].s in ("(", "[", "{") else i
                if t[i].s in (op, ";"):
                    fields.append((line, names))
                    names = []
                    if t[i].s == ";":
                        break
                else:
                    names += [w.s for w in t[i:e + 1]]
                    if not all(w.sure for w in t[i:e + 1]):
                        raise Unreadable("line %d: a field in a conditional block" % line)
                i = e + 1
        i += 1
    return fields, None


def check_headers(tree, rows):
    """The save header: written and read in the same number, order and names."""
    bad = []
    for r in (r for r in rows if r["kind"] == "header"):
        cls, (wn, rn) = r["function"], r["name"].split("=")
        pairs = [x["name"].split("=") for x in rows if x["kind"] == "field" and x["function"] == cls]
        w, d = bodies_of(tree, "%s::%s" % (cls, wn)), bodies_of(tree, "%s::%s" % (cls, rn))
        if not w and not d and not any(re.search(r"\b%s\s*::" % cls, t) for t in tree.files.values()):
            continue                                    # a tree without the class: nothing to compare
        if len(w) != 1 or len(d) != 1:
            bad.append("%s::%s is there %d times and %s::%s %d times: the save header cannot be compared" % (
                cls, wn, len(w), cls, rn, len(d)))
            continue

        def key(names, side):
            k = ["=".join(p) for p in pairs if p[side] in names]
            if len(k) == 1:
                return k[0]
            return names[0] if not k and len(names) == 1 and re.match(r"[A-Za-z_]", names[0]) else None
        sides, stop = [], False
        for side, (body, op) in enumerate(((w[0], "<<"), (d[0], ">>"))):
            try:
                fields, last = stream_fields(body, op)
            except Unreadable as e:
                bad.append("%s: %s::%s: the save header is not readable: %s" % (body[0].path, cls, (wn, rn)[side], e))
                stop = True
                continue
            seq = [(ln, key(n, side), n) for ln, n in fields]
            if last:
                seq.append((last[0], key(sorted(last[1]), side), ["the", "end", "of", "the", "header"]))
            for ln, k, n in seq:
                if k is None:
                    bad.append("%s:%d: a field of %s::%s that no field row knows: %s" % (
                        body[0].path, ln, cls, (wn, rn)[side], " ".join(x for x in n if re.match(r"[A-Za-z_]", x))))
                    stop = True
            sides.append(seq)
        if stop:
            continue
        wp, rp = w[0][0].path, d[0][0].path
        for i in range(max(len(sides[0]), len(sides[1]))):
            x, y = (z[i] if i < len(z) else None for z in sides)
            if x and y and x[1] == y[1]:
                continue
            say = [("%s:%d %s" % (p, z[0], z[1].split("=")[n] if "=" in z[1] else z[1])) if z else
                   "%s nothing more" % p for n, (p, z) in enumerate(((wp, x), (rp, y)))]
            bad.append("the save header is not read as it is written, field %d: %s::%s writes %s, %s::%s reads %s" % (
                i + 1, cls, wn, say[0], cls, rn, say[1]))
            break
    return bad


def check_kept(tree, rows):
    """(failures, remarks): what a function had to go on using."""
    bad, say = [], []
    for r in (r for r in rows if r["kind"] == "kept"):
        names, bodies = r["name"].split(","), bodies_of(tree, r["function"])
        used = {t.s for b in bodies for t in b[1][b[3]:b[4]] if t.sure}
        lost = [n for n in names if n not in used]
        if not lost:
            if not r["at"]:
                say.append("%s holds %s, but the list's kept row names no pin yet" % (r["function"], " and ".join(names)))
            continue
        rest = next(("%s at %s:%d" % (n, s.path, s.line(p)) for n in names for s, p in tree.mentions(n)), None)
        if rest or r["at"]:
            bad.append("%s no longer uses %s: %s; last held in %s" % (
                r["function"], " and ".join(lost), "the tree still has " + rest if rest else "nothing of it is left",
                r["at"] or "no pin of ours (upstream's own check)"))
    return bad, say


def gate(files, rows, base_only=False):
    """{ok, sites, failures, notes, text}. base_only: a bare upstream tree, whose switch is not ours yet."""
    files = {p: t for p, t in files.items() if p.startswith(DIRS) and p.lower().endswith(SUFFIX) or p == "clang.cpp"}
    if not any(p.startswith(DLL_DIR) for p in files):
        raise GateError("no source files under %s" % DLL_DIR)
    tree, bad, notes = Tree(files), [], []
    why = tree.find_switch()
    sites = tree.sites()
    if tree.relies and why and not base_only:
        bad += ["the switch: " + w for w in why]
    holds, texts = check_texts(tree, rows)
    bad += texts
    try:
        bad += check_headers(tree, rows)
        kept, say = check_kept(tree, rows)
        bad += kept
    except Unreadable as e:
        bad, say = bad + ["the save header is not readable: %s" % e], []
    left = {}
    for r in rows:
        if r["kind"] == "site":
            ok = not r["needs"] or holds.get(r["needs"], False)
            k = (r["file"], r["function"], r["name"])
            left[k] = left.get(k, 0) + (int(r["count"]) if ok else 0)
    listed = 0
    for x in sites:
        if x.guarded:
            continue
        k = (x.file, x.func, x.name)
        if left.get(k, 0) > 0:
            left[k] -= 1
            listed += 1
        else:
            bad.append("%s:%d: %s in %s: %s, and %s" % (x.file, x.line, x.name, x.func or "?", x.why,
                                                       "more of them than the list allows" if k in left else "not listed"))
    notes += ["the list's row %s, %s, %s: %d not found in this tree" % (*k, n) for k, n in left.items() if n]
    text = "%d boxes and process ends in %d files: %d behind the switch, %d listed, %d neither" % (
        len(sites), len(files), sum(x.guarded for x in sites), listed, sum(not x.guarded for x in sites) - listed) + "".join("; " + x for x in say)
    return {"ok": not bad, "sites": sites, "failures": bad, "notes": notes, "text": text}


# ----------------------------------------------------------------------------------------------------------- the inputs

def from_folder(root):
    root = Path(root)
    return {p.relative_to(root).as_posix(): p.read_bytes().decode("latin-1") for d in DIRS for p in (root / d).rglob("*")
            if p.is_file() and p.suffix.lower() in SUFFIX}


def from_git(raw, rev):
    """The DLL's sources of a commit. RAW(*args, input=) runs git and gives an object with bytes in .stdout."""
    ids = []
    for e in raw("ls-tree", "-r", "-z", rev).stdout.decode("utf-8", "replace").split("\0"):
        meta, _, path = e.partition("\t")
        if path.startswith(DIRS) and path.lower().endswith(SUFFIX) and meta.split()[1] == "blob":
            ids.append((meta.split()[2], path))
    data = raw("cat-file", "--batch", input=("".join(i + "\n" for i, _p in ids)).encode()).stdout if ids else b""
    files, pos = {}, 0
    for _i, path in ids:
        end = data.index(b"\n", pos)
        size = int(data[pos:end].split()[2])
        files[path] = data[end + 1:end + 1 + size].decode("latin-1")
        pos = end + 2 + size
    return files


def git_raw(repo):
    def raw(*args, input=None):
        p = subprocess.run(["git", "-C", str(repo), *args], input=input, capture_output=True)
        if p.returncode:
            raise GateError("git %s: %s" % (args[0], p.stderr.decode("utf-8", "replace").strip()))
        return p
    return raw


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--src", help="a DLL source tree on disk")
    g.add_argument("--fork", help="a clone; only read (with --rev)")
    ap.add_argument("--rev", help="the commit to read in --fork")
    ap.add_argument("--listed", default=str(LISTED))
    ap.add_argument("--all", action="store_true", help="also print every site and how it stands")
    a = ap.parse_args(argv)
    try:
        if bool(a.fork) != bool(a.rev):
            raise GateError("--fork and --rev go together")
        rec = gate(from_folder(a.src) if a.src else from_git(git_raw(a.fork), a.rev), read_listed(a.listed))
    except (OSError, GateError) as e:
        print("dllgate: %s" % e, file=sys.stderr)
        return 2
    if a.all:
        for x in rec["sites"]:
            print("  %s:%d: %s in %s: %s" % (x.file, x.line, x.name, x.func or "?", "behind the switch" if x.guarded else x.why))
    for x in rec["notes"]:
        print("  note: " + x)
    for x in rec["failures"]:
        print("  FAIL " + x)
    print("dllgate: %s: %s" % ("PASS" if rec["ok"] else "FAIL", rec["text"]))
    return 0 if rec["ok"] else EXIT_FAIL


if __name__ == "__main__":
    sys.exit(main())
