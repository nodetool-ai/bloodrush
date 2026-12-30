# Bloodfall · The Hollow Shrine

An eight-fighter, single-player 3D sword game written in Blood, rendered with
WebGPU (`wgpu-native`, backed by Metal on macOS) and SDL3. Each fighter has a
distinct stance, speed, signature and finisher. Blood from cuts collects on
the rain-slicked paving and ages to oxblood throughout a run.

| Deflection Spark | Nine Tails Finisher |
| :---: | :---: |
| [![The Ronin deflecting the Ash Guard in the courtyard](../../docs/images/bloodfall-clash.webp)](../../docs/images/bloodfall-clash.webp) | [![Shrine Fox cutting through the Lord of Cinders with Nine Tails](../../docs/images/bloodfall-fox.webp)](../../docs/images/bloodfall-fox.webp) |
| **Eight-Fighter Roster** | **Replay Editor** |
| [![Fighter select screen showing Frost Wolf and Gauntlet mode](../../docs/images/bloodfall-roster.webp)](../../docs/images/bloodfall-roster.webp) | [![Verified 60 Hz Replay Editor framing Jade Viper's Wheel Throw](../../docs/images/bloodfall-editor.webp)](../../docs/images/bloodfall-editor.webp) |

```sh
scripts/build-bloodfall.sh
open build/Bloodfall.app
```

## Replay editor

Press **Y** during a fight for a replay or **N** to pause and comment on
the current shot. At fighter select, **Y** opens a sample before your first
duel. You can also launch `build/bloodfall --editor` from the checkout.

Play through the throw with **Space**. Click the **Grab** diamond, press
**3** for Crane and play it again. The same shoulder lands on frame 118.
Press **A** to place camera keys automatically, **R** to frame a square
and **⌘E** to export. The [editor guide](REPLAY.md) covers manual cuts,
time controls, saved recordings, pins and replies from a coding agent.

To package the game and a sample with camera keys and pinned feedback, run
`scripts/bloodfall-kit/build.zsh build/My-Replay` on macOS. Open
`build/My-Replay/Open Replay.app` or move the entire kit using the ZIP.

## Pick a fighter

Use **W/S** to choose your fighter and **A/D** to choose a match. The arrow
keys also work. **V** previews the signature and **L** previews the finisher.
From a preview, **Return** lets you try the move and **Tab** returns to the
roster.

Press **Return** on the roster to start the match. Move or strike to engage.
Your fighter faces the opponent between actions. Movement, jumps and dashes
follow the camera. **B** reopens fighter select and holds the match. Press
**B** again to go back without losing your place, or **Return** to start a
fresh match with the new selections.

| Match | Starting focus | Rules |
|---|---|---|
| Gauntlet | 1 | Defeat all seven other fighters. Each successive rival has more health. Recover up to 30 health between duels. |
| VS a named CPU fighter | 3 | One duel. Start with your finisher ready. |
| The Hollow Shrine | 0 | Three duels with up to 24 health restored between them. The Ronin plays the original campaign. The Ronin takes your place if you choose one of the three shrine opponents. |

## Powers

Press **V** to use your signature. The colored bar below its name refills
over 1.6–2.7 seconds of combat. It keeps filling through a Wheel Throw
and pauses during hit-stop. **L** from the ground with three
focus diamonds triggers a finisher. Each deflection and every third combo hit
earn a diamond. A missed or parried finisher keeps your focus. Automatic
follow-ups require a clean hit.

| Fighter | V · Signature | L · Full focus |
|---|---|---|
| The Ronin (`ronin`) | **Red Lotus** links a quick slash into a reverse cut. | **Blood Art** rushes through a waist-high draw cut. |
| Ash Guard (`ash`) | **Iron Ward** catches an incoming blade and counters automatically. A sweep beats the guard. | **Sundown** withstands a light hit during windup and knocks the opponent flat. |
| Night Heron (`heron`) | **Wing Cut** vaults over a sweep and springs back on contact. | **Sky Burial** launches the opponent and follows them into the air for a diving slam. |
| Lord of Cinders (`cinders`) | **Fire Wave** travels in a straight line. Sidestep it, dash through it or deflect at the leading edge. | **Eruption** launches the opponent in a column of fire. |
| Frost Wolf (`wolf`) | **Ice Fang** freezes the opponent. Tap **J** when **J CUT** appears. | **Whiteout** crosses two diagonal strokes and finishes with a horizontal cut. |
| Thunder Monk (`monk`) | **Earth Bell** sends out a low ring. Jump over it to stay on your feet. | **Storm Call** leaps into a lightning strike that leaves an opening for a follow-up. |
| Jade Viper (`viper`) | **Fang Hook** pulls the opponent into reach. Tap **G** on **G GRAB**, then **L** for a throw. | **Soul Siphon** restores half the damage actually dealt, up to 22 health. |
| Shrine Fox (`fox`) | **Veil Step** slips behind the opponent on hit. | **Nine Tails** switches sides and cuts the opponent down on the return stroke. |

## Sword Arts

Press **Tab** before or during a duel. Pick any of the 28 drills with WASD
or the arrow keys. **Return** plays a half-speed demonstration with the
inputs highlighted. Press **Return** again to try it at combat speed.
The red key gets a gold border when you can enter the next action.
Defensive drills have a live attacker who repeats the swing after a miss.
**R** resets the drill. **Tab** goes back to the list, then back to the
exact point in your duel. You keep your health, focus and pause state.

To study a move, press **P** during the demonstration. Tap **A** or **D**
to go back or forward by one frame, or hold to scrub. The left and right
arrows work too. Press **P** again to resume, or **Return** to try it.

In the tables, + means press together. An arrow means tap the next key
when the previous action connects or the prompt appears.

| Input | Action |
|---|---|
| WASD or arrows | Move across the courtyard |
| J or left mouse | Quick cut |
| K or Q | Timed deflection |
| L or E | Heavy strike, or your fighter's finisher at full focus |
| V | Signature move |
| H | Piercing Point, a long thrust |
| U | Low Reap, a cut to the supporting leg that takes the opponent off their feet |
| I | Jump in the current movement direction, or straight up from rest |
| O | Heel Strike, a close kick that drives the opponent back |
| G | Guard Break, a lapel catch and shove at arm's reach |
| C | Low Slip, a timed duck under a light horizontal cut or thrust |
| Space | Dash in the movement direction, or backstep from rest |
| Tab | Open or leave Sword Arts |
| B | Browse fighters or cancel a change |
| Y, N | Review the duel or start a frame comment |
| P, M, F | Pause, mute, fullscreen |
| F3 | Toggle live CPU/GPU profiler HUD overlay |
| R, Esc | Restart the chosen match or current drill, quit |

| Sequence | Timing |
|---|---|
| H → J → J → L | **Red Moon** starts with a thrust. Alternate Cross Cut and Reverse Draw, then lift the opponent into a knockdown. |
| J → J → L | **Sky Break** launches on the second cut. Tap L on **PURSUE** to follow into the air. |
| C → J | **Willow Cut** opens only when the high blade passes overhead. Press J during the blue flash. |
| K → J | **Riposte** after the last deflection of a volley. |
| K → L | **Focus Reversal** earns the third charge on a deflection. Strike during the opponent's recovery. |
| G → L | **Wheel Throw** turns the opponent over your shoulder and switches sides. Press L during the grab, before the shove. |
| G → U, G → H | Allow the shove to land, then reap the legs or chase with a thrust. |
| O → H | Follow a kick with a thrust before the opponent recovers. |
| J → U, H → U | Change from a high attack into a sweep. |
| I → J, I → L | Cut across at the top of the jump with **Crescent** or descend with **Falling Edge**. |
| Forward + I → O | Jump toward the opponent and extend into a **Flying Kick**. D is forward in the drill. |
| Forward + Space → J | Press J during the dash for a **Rush Cut**. |

Watch the diamond above the opponent. Press K as it flares horizontally.
Red warns of a heavy blow. When **K AGAIN** appears, wait for the next
flare and tap K again. Later opponents can chain up to three attacks.
Sweeps and kicks bypass deflection. Watch for **I JUMP** or **SPACE DASH**.
Low Slip cannot evade an overhead cut, a kick or a sweep.

Queue the next katana cut during the impact pause. If a heavy attack resists
the launcher, dash out. A clean **J → J → L** chain deals 71 damage, or 87
when Sky Break spends all three focus diamonds. A riposte can add 9 damage
to the opening cut. Red Moon saves your focus for the next exchange.

In the Ronin's Shrine campaign the Ash Guard teaches timing, the Night Heron
circles as he closes, and the Lord of Cinders attacks faster below 65 health.
The later opponents can finish winding up a heavy strike through a quick cut.
In the Gauntlet and single duels each CPU fighter can use their own signature
and try one finisher. An opening rush can draw a parry from the Ronin, a
sidestep from Shrine Fox or Iron Ward from Ash Guard. Walk in to change the
timing. When **GET READY** appears, wait for the counter prompt. For a
traveling wave, the timing depends on how far away you are. If the first
strike stuns you through the next blow, the counter prompt stays off.

## Showcase and tests

Run from the project root with the workspace toolchain installed.

```sh
build/bloodfall --showcase
build/bloodfall --headless
build/bloodfall --fighter wolf --versus fox
build/bloodfall --fighter monk --gauntlet --showcase
build/bloodfall --fighter viper --shrine
build/bloodfall --roster --fighter wolf --capture build/bloodfall-roster.png --ticks 34
build/bloodfall --fighter ash --lesson V
build/bloodfall --fighter heron --lesson ART
build/bloodfall --fighter cinders --lesson KL
build/bloodfall --lesson HJJL
build/bloodfall --lesson GL --headless
build/bloodfall --lesson LIST --capture build/bloodfall-controls.png --ticks 1
build/bloodfall --capture build/bloodfall.png --ticks 109
build/bloodfall --capture build/ronin.png --portrait hero --ticks 11
build/bloodfall --capture build/heron.png --portrait foe --ticks 201
scripts/capture-bloodfall.sh
scripts/capture-bloodfall-arts.sh
scripts/capture-bloodfall-arts.sh --roster
~/.blood/bin/blood test examples/bloodfall
tests/bloodfall.sh
tests/bloodfall_replay.sh
```

The showcase uses ordinary game commands. Move or strike to take over.
`--fighter` starts the selected fighter in the Gauntlet by default. Choose a
different rival with `--versus`, or use `--shrine` for the shorter campaign.
`--roster` opens fighter select with your choices highlighted. Without any
fighter or match flags, showcase, capture and headless replays use the Ronin's
original Shrine run. The frame numbers below refer to that run.
Use `--portrait hero` or `--portrait foe` with `--capture` for a close-up of
the selected fighter in the replay pose, without the HUD or opponent.
The capture argument counts displayed frames including impact pauses.
For `--lesson`, concatenate the action keys in capitals. Omit movement
directions, use `SPACEJ` for Rush Cut and `ART` for the full-focus finisher.
`--lesson LIST` opens the move list. A headless drill with no frame limit
runs once and reports whether the move landed.

| Frame | What to look for |
|---|---|
| 1, 201, 838 | Sun disc, silver feathers and flame crests on the three opponents |
| 53 | Two curved edges meeting at the deflection spark |
| 67, 79, 86 | Riposte and rising cut, then blood leaving the moving blade |
| 89, 94 | The opponent loses the off-hand grip before Sky Break |
| 109, 111, 130 | Descent, landing, dropped sword and secondary splash on the stone |
| 149 | The ronin flicks blood from the blade |
| 211, 227 | Rush Cut into Low Reap |
| 324, 345 | Knees tuck above the sweep, then Falling Edge lands |
| 421, 442, 461, 484 | The four strokes of Red Moon |
| 598, 619, 637 | Lapel catch, inversion and Wheel Throw landing |
| 871, 1073 | Flying Kick and Crescent against the Lord of Cinders |
| 1124, 1144 | Shove into Low Reap |
| 1257, 1279, 1300, 1319, 1342 | Heel Strike into the four-cut sequence |
| 1437, 1457, 1477, 1497 | Three deflections and the final Blood Art |

Both capture scripts use ffmpeg. The campaign script writes a 27-second
1600×900 MP4 at 60 fps with stereo audio plus a separate WAV. Pass an
output stem and frame count to change the defaults. Each display frame
has 800 stereo samples at 48 kHz.

The [Sword Arts capture script](../../scripts/capture-bloodfall-arts.sh)
records ten drills from the same practice simulator, with a video chapter
for each move. It keeps one of each pair of half-speed frames for a 30 fps
movie. To choose the chapters, run
`scripts/capture-bloodfall-arts.sh build/counters CJ KJ IL`. Prefix a
chapter with a fighter code to mix different styles in the same video, as in
`scripts/capture-bloodfall-arts.sh build/pair fox:V wolf:ART`. The
`--roster` preset records eight animated portraits and all 16 powers in
`build/bloodfall-powers.mp4`.

## How motion and contact work

The [Level 5 timing study](MOTION_STUDY.md) connects moments in the
reference match to the moves and the frames to inspect in this game.

The animation is procedural. [Duel](duel.blood) advances the combat state
and chooses when an attack connects. [Choreography](choreography.blood)
blends from the interrupted pose through the windup, strike and recovery.
The hips start turning before the shoulders, and the hands accelerate last.
[Footwork](footwork.blood) holds planted feet in world space and uses the
actual positions of the boots to drive weight transfer and torso rotation.

[Techniques](techniques.blood) sets attack reach, braking, recovery and
the input buffer. [Kata](kata.blood) defines the cutting poses.
[Acrobatics](acrobatics.blood) handles tucks, kicks, breakfalls and the
braced rise. [Low Slip](slip.blood) opens a counter on a clean evasion.
[Guard Break](bind.blood) targets the moving lapel. [Wheel Throw](throw.blood)
keeps both fighters on one pivot and applies damage on landing.

The [roster](roster.blood) assigns a power pair to each fighter.
[Rivals](rivals.blood) chooses attacks for the CPU. [Powers](powers.blood)
tracks the cooldown, follow-up strikes, traveling waves and side switches.
[Power forms](power_forms.blood) defines the poses, while [casts](power_wake.blood),
[impacts](power_impacts.blood) and [trails](power_trails.blood) draw their effects.

[Motion](motion.blood) solves two-bone arms and legs, a shared grip, head
tracking and camera framing. [Contact](contact.blood) steers the hilt during
the approach and solves the final position on the curved blade. Both
blades aim at the same point during a parry. [Release](release.blood)
lets the sword tumble independently when a fighter falls. On defeat, the
ronin's [straw hat](hat.blood) spins free and settles on the paving.

The simulation clock pauses briefly on impact. The [sword trails](wake.blood)
hold their shapes during that pause with face-aware ribbon attenuation while
the [spray](spatter.blood) advances more slowly. The spray samples the wound
on the torso or shin, records successive blade positions for sleek droplets
leaving the steel, and ages pooled blood on the stone to oxblood over time.
[Footprints and secondary splashes](traces.blood) use landing and recovery
events. [Sound](sound.blood) uses the same events to place footsteps,
armor impacts and the blade flick in the [3D mix](../../src/audio3d/README.md).

## Characters, rendering and profiling

- [GPU-skinned garments](skin.blood) use WebGPU compute skinning
  (`Metal.skin3d` / `g2_skin3d`) to weld the torso/haori, trapezius/neck
  bridge, shoulders/clavicles and sleeves into one watertight upper mesh, and
  the pleated hakama waist/apron and divided thighs into a continuous lower
  mesh with joint-driven fold compression and diagonal sleeve gathers.
- [Fighters](actors.blood), [limbs](limbs.blood) and [tailoring](tailoring.blood)
  assemble the body, gloves, boots and armor layers. The WGSL 3D shaders
  (`src/metal/shaders3d.wgsl.inc`, `src/metal/post3d.wgsl.inc`) add fabric
  sheen, fold crease contrast, skin subsurface scattering (SSS), cool shadow
  rim lighting and post-tonemap lantern hierarchy.
- [Faces](faces.blood) builds seven jaw positions per fighter. [Expressions](expression.blood)
  control the eyes, brow, mouth and flinch. [Hair](hair.blood) follows head turns.
- [Cloth](cloth.blood) runs a 16-link, 3-column Verlet simulation for the
  coat skirts and scarf tails with billowing, body/leg/scabbard/tasset
  capsule collision, smooth-normal strip rendering and a post-collision bend
  guard.
- [Tassets](tassets.blood) articulate eight overlapping *kusazuri* lamellar
  hip-armor panels around the pelvis belt with damped hinge inertia, flaring
  over raised thighs and high knees and settling across four armor lame rows.
- [Fittings](fittings.blood) handles suspended shoulder armor and scabbards.
  [Armory](armory.blood) builds the helmets, shoulder plates and curved katana.
  [Regalia](regalia.blood) adds the wolf's fur mantle, prayer beads, scaled
  armor and masks.
- [Courtyard](shrine.blood) builds the shrine, maples, lanterns, rain and
  grass. Nearby props fade as the camera circles the fighters.
- **CPU/GPU profiler:** Press **F3** in-game (or set `G2_PROF_HUD=1`) to
  display live frame timing, per-stage Bloodfall CPU scopes (`sim`, `audio`,
  `form`, `skin_lower`, `skin_upper`, `cloth`, `arms_weapon`), GPU render
  passes and draw/skinning counters. Run
  `python3 scripts/profile.py run bloodfall --html` to capture JSON
  benchmarks, Perfetto traces (`G2_PROFILE_TRACE`) and standalone HTML
  reports, or `python3 scripts/profile.py compare before.json after.json` to
  diff performance changes.

The [motion tests](motion_tests.blood) cover contact, planted feet, sole
clearance, bone lengths, clothing, airborne recovery, camera bounds and
particle timing. The [technique tests](technique_tests.blood) cover
attack links, grip, impact, recovery and corner pressure. The
[practice tests](dojo_tests.blood) play the [lessons](lessons.blood)
through the [dojo](dojo.blood), including all 224 full-speed combinations.
The [roster tests](roster_tests.blood) check selection, counterplay, power
effects, healing, cooldowns and position changes in a corner.
The [combat balance tests](balance_tests.blood) replay the rush opener in
all 56 single duels and check prompt timing, damage and throw recharge.
The [smoke test](../../tests/bloodfall.sh) checks the
campaign outcome, image exports and agreement between rendered and
headless audio. Run it after rebuilding the executable.
