# Source from the repository root before a Blood browser build.
export PATH="$HOME/.blood/bin:$PATH"
if ! command -v wasm-ld >/dev/null && [[ -z "${BLOOD_WASM_LD:-}" ]]; then
  if command -v brew >/dev/null; then
    prefix="$(brew --prefix)"
    for linker in "$prefix/opt/lld/bin/wasm-ld" "$prefix/opt/emscripten/libexec/llvm/bin/wasm-ld"; do
      if [[ -x "$linker" ]]; then export BLOOD_WASM_LD="$linker"; break; fi
    done
  fi
  if [[ -z "${BLOOD_WASM_LD:-}" ]] && { command -v zig >/dev/null || [[ -x build/wasm-tools/zig ]]; }; then
    export BLOOD_WASM_LD="$PWD/scripts/zig-wasm-ld.sh"
  fi
fi
