#!/usr/bin/env python3
"""The Mac app's texts: every user-facing string in mac/Sources is written in Chinese inside
tr("…") and has its English and Japanese in mac/Sources/TouchUnlockCore/Translations.swift.

  tools/l10n.py check    fails when a tr("…") text has no translation (package-macos.sh runs it)
  tools/l10n.py keys     prints the keys in the sources
  tools/l10n.py wrap     wraps Chinese string literals that are not in tr(…) yet
"""
import glob, os, re, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "mac", "Sources")
TABLE = os.path.join(ROOT, "TouchUnlockCore", "Translations.swift")
CJK = re.compile(r"[぀-ヿ一-鿿]")


def literals(line):
    """(start, end, key) of each string literal in a line; key has %@ for each interpolation."""
    out, i, n = [], 0, len(line)
    while i < n:
        if line.startswith("//", i):
            break
        if line[i] != '"':
            i += 1
            continue
        start, i, key = i, i + 1, ""
        while i < n and line[i] != '"':
            if line.startswith("\\(", i):
                depth, i = 1, i + 2
                while i < n and depth:
                    if line[i] == '"':                      # a string inside the interpolation
                        i += 1
                        while i < n and line[i] != '"':
                            i += 2 if line[i] == "\\" else 1
                    elif line[i] == "(":
                        depth += 1
                    elif line[i] == ")":
                        depth -= 1
                    i += 1
                key += "%@"
            elif line[i] == "\\":
                key += line[i:i + 2]
                i += 2
            else:
                key += line[i]
                i += 1
        i += 1
        out.append((start, i, key))
    return out


def sources():
    return [p for p in sorted(glob.glob(os.path.join(ROOT, "**", "*.swift"), recursive=True)) if p != TABLE]


def keys():
    found = {}
    for path in sources():
        for number, line in enumerate(open(path, encoding="utf-8"), 1):
            for start, end, key in literals(line):
                if line[:start].endswith("tr("):
                    found.setdefault(key, f"{os.path.relpath(path, ROOT)}:{number}")
                elif CJK.search(key):
                    print(f"not in tr(): {os.path.relpath(path, ROOT)}:{number}: {key}", file=sys.stderr)
                    found.setdefault("\0unwrapped", "")
    return found


def table():
    return set(re.findall(r'^    "((?:[^"\\]|\\.)*)": \(', open(TABLE, encoding="utf-8").read(), re.M))


def main():
    command = sys.argv[1] if len(sys.argv) > 1 else "check"
    if command == "wrap":
        for path in sources():
            lines = open(path, encoding="utf-8").read().split("\n")
            for index, line in enumerate(lines):
                for start, end, key in reversed(literals(line)):
                    if CJK.search(key) and not line[:start].endswith("tr("):
                        line = line[:start] + "tr(" + line[start:end] + ")" + line[end:]
                lines[index] = line
            open(path, "w", encoding="utf-8").write("\n".join(lines))
    elif command == "keys":
        for key in keys():
            print(key)
    else:
        have, used = table(), keys()
        missing = [f"{where}: {key}" for key, where in used.items() if key not in have]
        unused = sorted(have - set(used))
        for line in missing:
            print("no translation: " + line, file=sys.stderr)
        for key in unused:
            print("not used any more: " + key, file=sys.stderr)
        sys.exit(1 if missing or unused else 0)


if __name__ == "__main__":
    main()
