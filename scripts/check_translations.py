#!/usr/bin/env python3
"""Comprueba que cada texto de la interfaz (i18n::tr("...") en Source/) tiene traducción al
español en Source/i18n/Spanish.cpp, y que la tabla no tiene entradas que ya no se usan."""
import pathlib
import re
import sys

root = pathlib.Path(__file__).resolve().parent.parent
literal = r'"((?:[^"\\]|\\.)*)"'


def decode(c_literal):
    # Secuencias de C (\xc2\xb7, \") a texto UTF-8
    raw = c_literal.encode("latin-1", "backslashreplace").decode("unicode_escape")
    return raw.encode("latin-1").decode("utf-8")


used = set()
for path in (root / "Source").rglob("*.[ch]*"):
    text = path.read_text(encoding="utf-8")
    for call in re.finditer(r"\btr\s*\(\s*((?:" + literal + r"\s*)+)", text):
        used.add(decode("".join(re.findall(literal, call.group(1)))))
# Los papeles de las secciones se traducen con tr (roleName (...))
roles = (root / "Source/analysis/SongAnalysis.h").read_text(encoding="utf-8")
used |= set(re.findall(r'case SectionRole::\w+:\s*return "([^"]+)"', roles))

table = (root / "Source/i18n/Spanish.cpp").read_text(encoding="utf-8")
translated = {k.replace('\\"', '"') for k in re.findall(r'^' + literal + r' = ', table, re.M)}

missing = sorted(used - translated)
unused = sorted(translated - used)
for text in missing:
    print(f"Sin traducir: {text}")
for text in unused:
    print(f"Sobra en la tabla: {text}")
print(f"{len(used)} textos, {len(translated)} traducciones")
sys.exit(1 if missing or unused else 0)
