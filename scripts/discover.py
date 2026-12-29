"""Search Bloodrush packages, flags, scripts, docs and browser controls without building."""
import argparse
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def inventory(api):
    workspace = (ROOT / "workspace.blood").read_text()
    members = re.search(r'members:\s*\[([^]]*)\]', workspace).group(1)
    for folder in re.findall(r'"([^"]+)"', members):
        manifest = ROOT / folder / "package.blood"
        name = re.search(r'name:\s*"([^"]+)"', manifest.read_text()).group(1)
        yield "package", manifest, 1, name
        seen = set()
        for path in sorted(manifest.parent.glob("*.blood")):
            for n, line in enumerate(path.read_text().splitlines(), 1):
                for flag in re.findall(r'"(--[\w-]+)(?=[" =])', line):
                    if flag not in seen:
                        yield "option", path, n, flag
                        seen.add(flag)
                if api and re.match(r'^pub\s+', line):
                    yield "api", path, n, line.strip()
    for path in sorted((ROOT / "src/metal").glob("*.inc")):
        for n, line in enumerate(path.read_text().splitlines(), 1):
            for name in re.findall(r'"(G3_[A-Z_0-9]+)"', line):
                yield "environment", path, n, name
    for pattern in ("scripts/*.sh", "scripts/live.py", "platforms/apple/*.sh",
                    "tests/*.sh", "platforms/*/test.cjs"):
        for path in sorted(ROOT.glob(pattern)):
            yield "script", path, 1, path.stem
            for n, line in enumerate(path.read_text().splitlines(), 1):
                for name in re.findall(r'[$][{]([A-Z_][A-Z_0-9]*):-', line):
                    yield "environment", path, n, name
                if "choices=" in line:
                    yield "actions", path, n, line.strip()
    for pattern in ("README.md", "examples/*/README.md", "src/*/README.md",
                    "platforms/*/README.md", "docs/*.md", "AGENTS.md"):
        for path in sorted(ROOT.glob(pattern)):
            for n, line in enumerate(path.read_text().splitlines(), 1):
                if re.match(r'^#{1,4} ', line):
                    yield "guide", path, n, line.lstrip("# ")
    path = ROOT / "platforms/web3d/features.json"
    for key, value in json.loads(path.read_text()).items():
        yield "web3d", path, 1, {key: value}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("query", nargs="?", default="", help="case-insensitive substring")
    parser.add_argument("--api", action="store_true", help="include public Blood declarations")
    parser.add_argument("--json", action="store_true", help="emit a JSON array with source locations")
    args = parser.parse_args()
    rows = []
    for kind, path, line, value in inventory(args.api):
        source = str(path.relative_to(ROOT))
        text = value if isinstance(value, str) else json.dumps(value, ensure_ascii=False)
        if args.query.casefold() in f"{kind} {source} {text}".casefold():
            rows.append(dict(kind=kind, source=source, line=line, value=value))
            if not args.json:
                print(f"{kind:8} {source}:{line}  {text}")
    if args.json:
        print(json.dumps(rows, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
