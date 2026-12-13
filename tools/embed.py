#!/usr/bin/env python3
"""Mengubah sebuah file teks ASCII menjadi header C berisi satu string konstan.

Pemakaian: embed.py INPUT OUTPUT NAMA_VARIABEL
"""
import sys


def c_escape(line: str) -> str:
    out = []
    for ch in line:
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "\n":
            out.append("\\n")
        elif ch == "\t":
            out.append("\\t")
        elif ch == "\r":
            continue
        elif ord(ch) < 32 or ord(ch) > 126:
            raise SystemExit(f"{sys.argv[1]}: karakter non-ASCII/kontrol tidak didukung: {ch!r}")
        else:
            out.append(ch)
    return "".join(out)


def main() -> None:
    if len(sys.argv) != 4:
        raise SystemExit(__doc__)
    src, dst, name = sys.argv[1:]
    try:
        with open(src, encoding="ascii") as f:
            lines = f.readlines()
    except UnicodeDecodeError as e:
        raise SystemExit(f"{src}: hanya ASCII yang didukung ({e.reason} pada byte {e.start})")

    with open(dst, "w", encoding="ascii") as out:
        out.write(f"/* Dihasilkan dari {src} oleh tools/embed.py; jangan diedit. */\n")
        out.write(f"static const char {name}[] =\n")
        if not lines:
            out.write('    ""\n')
        for line in lines:
            out.write(f'    "{c_escape(line)}"\n')
        out.write(";\n")


if __name__ == "__main__":
    main()
