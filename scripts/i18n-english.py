#!/usr/bin/env python3
"""Rewrites src/i18n/en.json from every qsTr()/tr() text in src/, skipping comments."""
import json, pathlib, re

src = pathlib.Path(__file__).resolve().parent.parent / "src"
token = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:[^"\\]|\\.)*"|\'(?:[^\'\\]|\\.)*\'|\b(?:qsTr|tr)\s*\(\s*"((?:[^"\\]|\\.)*)"', re.S)
texts = set()
for path in sorted(src.glob("*")):
    if path.suffix in {".qml", ".js", ".cpp", ".h"}:
        for m in token.finditer(path.read_text()):
            if m.group(1) is not None:
                texts.add(m.group(1).replace('\\"', '"'))
catalog = {t: t for t in sorted(texts)}
(src / "i18n" / "en.json").write_text(json.dumps(catalog, ensure_ascii=False, indent=2) + "\n")
print(len(catalog), "strings")
