#!/usr/bin/env python3
"""Checks data/i18n/*.json: nothing missing, nothing unused, same placeholders."""
import glob, json, os, re, sys
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
STR = r'"((?:[^"\\\n]|\\.)*)"'
un = lambda s: s.replace("\\n", "\n").replace('\\"', '"')
src = {f: open(f).read() for f in glob.glob("src/*.cpp") + glob.glob("mac/*.cpp") + ["src/branding.h", "main.cpp"]}
used = {un(x) for s in src.values() for x in re.findall(r"\bL\(" + STR, s)}
# Tables that are translated when they are shown
same = set()
for line in src["src/settings.cpp"].splitlines():
    if re.match(r'\s+\{"', line):
        parts = re.findall(STR, line)
        same |= {un(p) for p in parts if re.search(r"[A-Za-z]{2}", p) and (p[0].isupper() or " " in p or not p.isascii())}
for f, pat in (("src/dirmodel.cpp", r'add\("[^"]*", ' + STR), ("src/dirmodel.cpp", r"static const char \*n\[\] = \{([^}]*)\}"), ("src/tags.cpp", r"\{" + STR + r', "#'), ("src/settingsdialog.cpp", r"\{" + STR + r', "(?:#|[a-z]+", "#)'), ("src/branding.h", r"(?:claim|note|made) = " + STR)):
    for m in re.findall(pat, src[f]):
        same |= set(re.findall(STR, m)) if m.startswith('"') else {m}
bad = 0
for path in sorted(glob.glob("data/i18n/*.json")):
    t = json.load(open(path))
    for k in sorted((used | same) - t.keys()): print(f"{path}: missing: {k!r}"); bad += k in used
    for k in sorted(t.keys() - used - same): print(f"{path}: unused: {k!r}")
    for k, v in t.items():
        if sorted(re.findall(r"%\d", k)) != sorted(re.findall(r"%\d", v)): print(f"{path}: placeholders differ: {k!r}"); bad += 1
sys.exit(bool(bad))
