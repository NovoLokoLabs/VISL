# slim.py: Luau source without comments and indentation; every line keeps its number, so errors still point to the right place
import re

TOK = re.compile(
    rb"""--\[(=*)\[.*?\]\1\]|--[^\n]*|\[(=*)\[.*?\]\2\]|"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*'|`(?:\\.|[^`\\])*`|\n[ \t]*|[ \t]+|[^\s"'`\[-]+|.""",
    re.S,
)


def slim(d):
    d = d.replace(b"\r", b"")
    out = []
    for m in TOK.finditer(d):
        t = m[0]
        if t.startswith(b"--"):
            out.append(b"\n" * t.count(b"\n") if not t.startswith(b"--!") else t)
        elif t[:1] == b"\n":
            out.append(b"\n")
        elif t[:1] in b" \t":
            out.append(b" ")
        else:
            out.append(t)
    return re.sub(rb" +\n", b"\n", b"".join(out))
