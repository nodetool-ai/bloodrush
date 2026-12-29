# Bloodfall motion study

I reviewed the local **LEVEL 5 Hanzo Hattori VS Ukyo Tachibana** match
(`bXUwI_cw68U`) at its recorded 25 frames per second. The times below
identify useful parts of that recording. They are approximate to a source
frame, or 40 ms. Bloodfall simulates at 60 ticks per second. Its poses,
effects and sounds are built in the game and run without the video.

## What makes the motion readable

| Match time | What to watch | How to inspect it in Bloodfall |
|---|---|---|
| 0:38.56–0:41.12 | The attacker is already low before the cut. The contact pose holds while the spray travels. The feet come out before the back hits the ground. One bounce, a pause and a knee under the body make the recovery clear. | **U** cuts the lead shin. Watch the victim's shoulders, heels and supporting hand in that order. The player can jump over the same attack with **I**. |
| 0:57.52–1:00.48 | The defender changes the line of the attack, then alternates strokes. Contacts around 0:58.00, 0:58.60, 0:58.96 and 0:59.44 have different gaps. The last arc rises and opens the distance. | **H → J → J → L** starts point first, switches sides twice and ends in a rising knockdown. In the campaign the impacts are on frames 421, 442, 461 and 484. The middle two cuts are closest together. |
| 1:00.48–1:01.50 | The knees gather after takeoff. One leg opens ahead of the other to prepare for landing. | Compare **I → J** at the apex with **I → L** on descent. Watch both knees clear the sword on campaign frame 324. |
| 1:53.12 and 3:00.80–3:02.32 | A hand catches cloth, the partner leans toward the pull, then the shove creates a gap for a low attack. | Use **G → U** for the catch, shove and reap. Try **G → L** during the grip to take the other fighter over your shoulder instead. |
| 1:59.20–2:00.00 | The kick starts with a bent knee. The leg opens quickly, holds at contact, retracts and bends again on landing. | **D + I → O** in the drill. The heel targets the armor and the free arm balances the lean. Try **O → H** to see how the planted version sets up a thrust. |
| 2:02–2:13 | The large attack gives the preparation, lift and fall separate moments. The two bodies share a rhythm even when their paths are different. | **G → L** follows one pivot through the lift, inversion and drop. The grip releases before the fall. Opponents change sides and the camera keeps its heading. |

## Timing choices

- On a successful sword hit, the game briefly holds both fighters. The
  spray keeps moving. The stronger last strokes hold longer than a jab.
  The input buffer preserves a press for eight live ticks and waits
  through the impact pause.
- A jump has six ticks of compression, 34 in flight and five to settle.
  Attack timing is independent. A quick attack held until the top, a
  heavy cut aimed down and a kick extended early have different shapes.
- **C** lowers the hips and brings the sword outside the knee. A high
  thrust or light cut can pass over the hat during ticks 6 through 15.
  The four-frame pause on a clean evasion gives time to queue **J**
  for Willow Cut. A low attack still connects.
- A normal knockdown lasts 54 live ticks. Ground impact comes at tick 19.
  The hand supports the rise while one knee comes underneath the hips.
  Wheel Throw runs a 36-tick rotation and enters that recovery at impact.
  A fatal throw leaves the opponent down.

## Reproduce the checks

Run these commands from the repository root after building the app.

```sh
build/bloodfall --lesson CJ --capture build/under-the-blade.png --ticks 84
build/bloodfall --lesson GL --capture build/over-the-shoulder.png --ticks 103
scripts/capture-bloodfall-arts.sh build/footwork U I IO IL
scripts/capture-bloodfall.sh
~/.blood/bin/blood test examples/bloodfall
tests/bloodfall.sh
```

In the game, **Tab** opens the same lessons. **Return** toggles between
watching at half speed and practicing at normal speed. Pause a demonstration
with **P**, then use **A** and **D** to inspect adjacent frames. The campaign
[frame guide](README.md#showcase-and-tests) uses full-speed replay frames,
including the brief holds on contact.
