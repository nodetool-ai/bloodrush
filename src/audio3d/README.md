# Spatial audio in Blood

`game2d.audio3d` mixes 800 stereo frames at 48 kHz on each 60 Hz tick.
The package has no native dependencies. The Mac host streams a finished block
through `Metal.audio`. Offline hosts can concatenate the same blocks for WAV export.

## Minimal integration

Add dependencies on `game2d.audio3d`, `game2d.audio` and `game2d.math3d`.
Prepare the bank, mixer, room and master once. The example assumes a WAV byte
slice called `bytes` and a caller that handles `game2d.types.GameError`.

```blood
let mix = game2d.audio3d.SpatialMixer.new()
let fx = game2d.audio3d.Master.new()
let room = game2d.audio3d.Acoustics {}
let clip = mix.add(game2d.audio.decode_wav(bytes)?)
let emitter = game2d.audio3d.Emitter {
    position: game2d.math3d.Vec3.new(3.0,1.0,-6.0)
    radius: 2.0, range: 24.0, looping: true, bus: 1
}
let voice = mix.play(clip,emitter)
```

Update moving emitters and the listener before each block. Use metres and
metres per second. +Y is up and the default listener looks along −Z.

```blood
let listener = game2d.audio3d.Listener {}
let _ = mix.update(voice,emitter)
let block = mix.mix_scene(listener,room)
fx.process(mut block.dry,block.send,room.zone(listener.position))
game2d.metal.Metal.audio(block.dry)
```

The last line requires the Metal service. See [Skyward's integration](../../examples/skyward/sound.blood)
for camera orientation, impact thresholds, continuous emitters and pause handling.

## Voice and mix behavior

- `mono` accepts 48 kHz float samples. `add` accepts stereo PCM at 8–192 kHz.
  Both return zero on rejection. Register at most 256 clips. Assets reside in memory.
- `play_at` takes a start offset of 0–799 frames. A zero handle indicates rejection.
  At 64 active voices, a new voice can replace the oldest lowest-priority voice
  if its priority is at least as high. `stop` ramps down in one block. `clear`
  discards voices immediately while keeping clips and bus gains.
- Use `set_bus(index,gain)` for the 16 linear gain buses. Keep spatial mode
  fixed for each voice. A spatial source folds stereo to mono, applies cardioid
  directionality when supplied, inverse-distance attenuation, smooth range
  fade and Doppler. Supply velocity for pitch shift and position for motion.
- Headphone mode uses analytical interaural delays, head shadow and a
  height-dependent pinna filter. Set `binaural = false` for speaker panning.
  There are no measured individual HRTFs or surround channel outputs.
- `Layers` starts aligned nonspatial loops. Set `clips` in intensity order,
  call `start`, then `update` each tick with intensity and level in 0–1.
  Reserve consecutive buses from `first_bus` (default 8). Provide stems
  with identical durations and seamless boundaries. No music is bundled.
- Clone the mixer, master and layer state together at tick boundaries for
  deterministic rollback. A full mixer clone includes its sample bank.

## Acoustics and output

Populate `Acoustics.solids` with axis-aligned boxes and optionally provide
matching `surfaces`. Density controls obstruction and absorption controls
reflections. The mixer filters the direct sound and delays the strongest
visible first-order reflection by up to 60 ms. Use a small set of acoustic
proxies since testing reflection paths against all blockers can have quadratic
cost. There is no triangle-level acoustic ray tracer.

Use `zones` to blend reverb settings by distance inside each box. The master
uses stereo diffusion and four damped feedback delay lines. Set `wet`, `decay`
in seconds and `damping`. A three-band EQ, linked compressor and sample-peak
limiter process the result. Inspect `peak`, `rms` and `gain` after processing.
Leave headroom for intersample peaks and lossy encoding.

Run `blood test src/audio3d examples/skyward` to check spatial cues, acoustic
paths, reverb, limiting, layering, deterministic replay and sound effects.
