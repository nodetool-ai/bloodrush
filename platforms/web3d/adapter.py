"""Extract portable Skyward routines into a disposable Blood build directory."""
from pathlib import Path
import sys
dest = Path(sys.argv[1])
src = Path("examples/skyward")
def between(text, first, last):
    start = text.index(first)
    return text[start:text.index(last,start)]
main = (src/"main.blood").read_text()
(dest/"camera.blood").write_text("namespace game2d.skyward\n"+between(main,"fn axis(","priv fn present("))
sound = (src/"sound.blood").read_text()
sound = sound.replace(between(sound,"fn Soundscape.prepare(", '    for name in ["wind"'),
                      'fn Soundscape.prepare(mut s: Soundscape) -> bool {\n')
sound = sound.replace('std.sys.Stdio.eprintln("Cannot register $name"); ', '')
(dest/"sound.blood").write_text(sound)
manifest = (src/"package.blood").read_text()
manifest = '\n'.join(line for line in manifest.splitlines() if 'entry:' not in line and 'game2d.metal' not in line)
(dest/"package.blood").write_text(manifest.rstrip()[:-1]+'    ffi: Ffi { symbols: ["web3d_*"] }\n}\n')
