#!/usr/bin/env python3
"""Stage a local ES module graph. Optionally bundle CSS and Wasm for file://."""
import argparse
import base64
import json
from pathlib import Path
import re

# Browser sources use static relative imports with explicit extensions. Preserve
# the same modules for Node tests, HTTP debugging and offline import maps.
IMPORT = re.compile(r"""(\b(?:from|import)\s*)(['"])(\.{1,2}/[\w./-]+\.(?:mjs|js))\2""")


def data(mime, content):
    return f"data:{mime};base64," + base64.b64encode(content).decode("ascii")


def modules(entries):
    pending = list(entries)
    sources = {}
    output = {}
    while pending:
        source = pending.pop().resolve()
        name = source.name
        if name in sources:
            if source != sources[name]:
                raise ValueError(f"Conflicting module names: {source} and {sources[name]}")
            continue
        sources[name] = source

        def local(match):
            dep = source.parent / match[3]
            pending.append(dep)
            return f"{match[1]}'./{dep.name}'"

        output[name] = IMPORT.sub(local, source.read_text())
    return output


def offline(directory, scripts, entry, wasm, out):
    html = (directory / "index.html").read_text()
    binary = data("application/wasm", (directory / wasm).read_bytes())
    imports = {}
    embedded = False
    for name, contents in scripts.items():
        js = IMPORT.sub(lambda m: f"{m[1]}'{Path(m[3]).name}'", contents)
        for quote in ("'", '"'):
            key = f"{quote}./{wasm}{quote}"
            if key in js:
                js = js.replace(key, f"'{binary}'")
                embedded = True
        imports[name] = data("text/javascript", js.encode())
    tag = f'<script type="module" src="./{entry}"></script>'
    if not embedded or tag not in html:
        raise ValueError(f"Expected a relative Wasm reference and a module tag for {entry}")

    def stylesheet(match):
        return "<style>" + (directory / match[1]).read_text() + "</style>"

    html = re.sub(r'<link rel="stylesheet" href="./([\w.-]+\.css)">', stylesheet, html)
    mapping = json.dumps({"imports": imports}, separators=(",", ":"))
    html = html.replace(tag, f'<script type="importmap">{mapping}</script>\n'
                             f'<script type="module">import "{entry}"</script>')
    out.write_text(html)
    print(f"Offline build in {out} ({out.stat().st_size // 1024} KiB)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("entries", type=Path, nargs="+")
    parser.add_argument("--offline", metavar=("WASM", "HTML"), nargs=2)
    args = parser.parse_args()
    args.directory.mkdir(exist_ok=True, parents=True)
    scripts = modules(args.entries)
    for name, js in scripts.items():
        (args.directory / name).write_text(js)
    if args.offline:
        wasm, output = args.offline
        offline(args.directory, scripts, args.entries[0].name, wasm, args.directory / output)


if __name__ == "__main__":
    main()
