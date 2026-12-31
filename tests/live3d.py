"""Integration test for the native Linux racing host. Requires a built player."""
from pathlib import Path
import os
import shutil
import signal
import subprocess
import tempfile
import time

root = Path(__file__).resolve().parents[1]
host = root / 'build/roost-linux/roost'


def wait_for(message):
    deadline = time.monotonic() + 90
    while message not in log.read_text():
        if player.poll() is not None or time.monotonic() > deadline:
            raise AssertionError(log.read_text()[-2000:])
        time.sleep(.1)


with tempfile.TemporaryDirectory(dir=root / 'build') as temp:
    work = Path(temp)
    for folder in ('src', 'examples', 'tests'):
        shutil.copytree(root / folder, work / folder, ignore=shutil.ignore_patterns('vendor','node_modules'))
    for name in ('workspace.blood', 'package.lock'):
        shutil.copy(root / name, work)
    (work / 'scripts').mkdir()
    (work / 'build').mkdir()
    shutil.copy(root / 'scripts/live3d.py', work / 'scripts')
    log = work / 'log'
    source = work / 'examples/roost/wheels.blood'
    original = source.read_text()
    bridge = work / 'examples/roost/bridge.blood'
    with log.open('w') as stream, subprocess.Popen(
            ['python3','scripts/live3d.py','--host',host,'--','--watch','--cinematic','--ticks','185'],
            cwd=work, stdout=stream, stderr=subprocess.STDOUT, start_new_session=True) as player:
        try:
            wait_for('live3d: installed')
            source.write_text(original + '\nfn invalid(\n')
            wait_for('build failed')
            source.write_text(original.replace('0xffc42c','0x00ff28'))
            directory = next((work/'build').glob('live3d-*'))
            wait_for('live3d: installed ' + str(directory/'game-3.so'))
            old = bridge.read_text()
            bridge.write_text(old.replace('game2d.racing.layout(mut out)', 'false'))
            wait_for('live3d: rejected')
            source.write_text(original)
            bridge.write_text(old)
            wait_for('live3d: installed ' + str(directory/'game-5.so'))
            # Compare identical race ticks against the original and modified meshes.
            def capture(generation):
                manifest = work / 'capture-manifest'
                manifest.write_text(f"{directory}/game-{generation}.so\n")
                image = work / 'capture.png'
                subprocess.run([host,'--watch','--ticks','185','--capture',image],
                               env=dict(os.environ,BLOODRUSH_LIVE3D=str(manifest)), check=True)
                return image.read_bytes()

            before = capture(1)
            assert before != capture(3), 'coil colour did not change'
            assert before == capture(5), 'restored source changed the frame'
            ticks = [int(line.split()[3].strip(',')) for line in log.read_text().splitlines()
                     if 'live3d: restored tick' in line]
            assert len(ticks)==3 and ticks[0]>=185 and ticks[0]<ticks[1]<ticks[2], ticks
            print('Game survived failed builds and incompatible modules. Restored ticks', ticks)
        finally:
            if player.poll() is None:
                os.killpg(player.pid, signal.SIGTERM)
