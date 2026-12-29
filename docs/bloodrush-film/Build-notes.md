# What the duel must demonstrate

These are production notes for Opus. The storyboard is a proposal. All the dialogue can change in response to what happens in the builds.

Start with an empty game package in the local Bloodrush workspace. Bloodrush supplies [geometry](../../src/render3d/mesh.blood), [poses and rendering](../../src/render3d/scene.blood), [joint solving](../../src/render3d/ik.blood), [input and presentation](../../src/metal/metal.blood) and [audio](../../src/audio3d/README.md). The coding agent writes the new game in Blood. Preserve the actual requests and a runnable version after each material change.

| Stage | What to check in the game |
|---|---|
| First playable build | An early or late parry can miss. A timed parry can succeed. Let the player attack, take a hit and try again. |
| Two model revisions | The new joints and grip work, then the two fighters become distinct. Repeat an attack from the same distance. Check that the time to impact stays unchanged. |
| Anticipation | Count the ticks from the first movement a player can read to the damaging contact. Verify that the player gains real time to react. Save the actual Blood edit behind that change. |
| Body movement | Check the planted foot against the floor and follow the turn through the hips, shoulders and sword. Keep the impact in sync with the game’s damage event. |
| Recovery | Try the same counter before and after the stumble. The change should prevent the attacker from striking again during the opening. |
| Payoff | Keep a continuous attempt with real gameplay input. Let the outcome determine the words. If a predicted failure never happens, drop or rewrite that reaction. |
| Blood | Verify that the extra spray responds to a landed cut. The parry alone should draw no blood. |

## Existing game used to check feasibility

Bloodfall is a separate project. Its [duel](../../examples/bloodfall/duel.blood), [motion](../../examples/bloodfall/choreography.blood) and [footwork](../../examples/bloodfall/footwork.blood) show that the engine supports this kind of combat. They are references for feasibility only.

I ran the following checks on the existing local Bloodfall build.

```sh
build/bloodfall --lesson KJ --headless
tmp=$(mktemp -d)
build/bloodfall --headless --ticks 150 --record "$tmp/duel.json"
build/bloodfall --replay "$tmp/duel.json" --headless
```

The riposte drill succeeded. The automated showcase replay verified a parry on frame 53 and a return hit on frame 67. Those numbers belong to Bloodfall. Use the new duel’s own inputs and timing in production.

At the time of this review, the [public workspace](https://github.com/nodetool-ai/bloodrush/blob/main/workspace.blood) lists the 2D engine. The [local workspace](../../workspace.blood) also contains the 3D packages. Verify availability again before promising a playable download.
