#!/bin/sh
# Blood accepts a linker path. Zig exposes LLD as a subcommand.
set -eu
if command -v zig >/dev/null; then
  exec zig wasm-ld "$@"
fi
exec "$(dirname "$0")/../build/wasm-tools/zig" wasm-ld "$@"
