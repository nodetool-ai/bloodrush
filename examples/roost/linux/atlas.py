"""Bake the shared vector artwork at build time. No browser at runtime."""
from pathlib import Path
import base64
import subprocess
import sys
import tempfile

source = Path(__file__).resolve().parents[1] / 'graphics.mjs'
with tempfile.TemporaryDirectory() as tmp:
    page = Path(tmp) / 'atlas.html'
    page.write_text('<body><script>' + source.read_text().replace('export ', '') + """
const atlas = document.createElement('canvas');
atlas.width=2048;atlas.height=2048;
const ctx=atlas.getContext('2d');
ctx.drawImage(bodyArt(),0,0);
printLayers().forEach((img,i)=>ctx.drawImage(img,(i%4)*512,1024+Math.floor(i/4)*128));
document.body.textContent=atlas.toDataURL();
</script>""")
    html = subprocess.check_output(['chromium', '--headless', '--disable-gpu',
        '--no-first-run', '--disable-background-networking', '--user-data-dir='+tmp,
        '--dump-dom', page.as_uri()], text=True)
    data = html.split('<body>data:image/png;base64,')[1].split('<')[0]
    Path(sys.argv[1]).write_bytes(base64.b64decode(data))
