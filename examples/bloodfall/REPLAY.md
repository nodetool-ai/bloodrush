# Direct and review a Bloodfall fight

On macOS, press **Y** during a fight to freeze it and open the editor. Press **N** to start a comment at that exact frame. Before your first fight, **Y** opens the Wheel Throw sample. **Exit editor** returns to the game. Press **P** to resume a paused duel.

To go straight to the editor from the checkout, run the following.

```sh
scripts/build-bloodfall.sh
build/bloodfall --editor
```

## Try the same throw twice

1. Play the Wheel Throw sample through frame 118. Press **Space** to pause.
2. Click the **Grab 77** diamond and pick **Crane**. Press **Space**. Look for **Same frame** on the second landing. The badge appears after playing across a verified hit twice.
3. Press **A** to use **Auto camera**. It sets ordinary, editable keys inside the trim and starts playback. Press **⌘Z** to restore your earlier track.
4. To direct your own shot, pick a starting camera and press **K**. Move forward on the timeline and choose a new angle. After the first key, changing the camera creates or updates a key at that frame. Use **Cut** to hold the previous angle until the selected key, or **Smooth** for a continuous camera move.
5. Set **I** and **O**, then **R** for 1:1 if desired. **⌘E** exports the inclusive range as a clean 60 fps H.264 MP4 with stereo AAC. The export uses the current camera track, including unsaved edits. Playback speed only affects preview. Click **Cancel** to stop an export.

## Controls

| Task | Control |
|---|---|
| Play or pause | Space or P |
| Step one frame, or ten | Left / Right, or hold Shift |
| Go to a contact | [ / ] or click a contact diamond |
| Set trim boundaries | I / O or drag the gold handles |
| Jump to trim boundaries | Home / End |
| Zoom or fit the timeline | Scroll the ruler, + / −, or 0 |
| Change preview speed | S cycles through 1×, 2×, ¼× and ½× |
| Loop or mute | L or M. Sound plays at 1×. |
| Select a camera | 1 Duel, 2 Low blade, 3 Crane, 4 Orbit, 5 Reverse, 6 Shoulder, 7 Overhead, 8 Impact |
| Orbit, pan, zoom | Drag the image, Option-drag, scroll |
| Set or remove a camera key | K or X |
| Direct the selection automatically | A |
| Set export shape | R or the ratio button. Choose 1600 × 900 or 1080 × 1080. |
| Hide editor controls or fill the screen | H or F |
| Save edits, undo, redo | ⌘S, ⌘Z, ⇧⌘Z |
| Browse recordings | Open for recent fights and five samples, ⌘O for a file |
| Review or add feedback | C or N |
| Close a preview, thread or editor | Escape. Y exits the editor outside text entry. |

## Review a frame with an agent

Press **N** and type a comment. Click the image to pin the issue. Click again to move the pin. **Return** posts, **Shift + Return** inserts a new line and **Escape** cancels. Comments save immediately. **⌘S** saves the camera and trim separately.

Select a comment or its gold marker to load the recorded frame, camera, interpolation and aspect ratio. When the shot has changed, **View edit** and **View original** alternate between the two versions. Pins appear only on the view they were placed on. Use **Reply**, **Resolve** or **Reopen** to manage the thread. A notice opens incoming feedback without disturbing your current edit.

Choose **Copy for agent** and paste the context into your coding agent. The clipboard contains local file paths, the take ID, camera, contacts and any selected thread. The game makes no network requests. A local agent with access to the recording can use the Python 3 helper. Use the recording path in the copied context.

In the unpacked replay kit, run these commands from the folder containing **Open Replay.app** to inspect the two example comments and render the original pin on frame 99.

```sh
take="$PWD/Example/Wheel Throw.json"
./bloodfall-review.py "$take" list --open
./bloodfall-review.py "$take" render 63d5b387 "$PWD/Frame 99.png"
```

In the source checkout, the following commands make an independent sample.

```sh
take="$PWD/build/review-throw.json"
build/bloodfall --headless --take wheel --record "$take"
tool=scripts/bloodfall-review.py
"$tool" "$take" info
"$tool" "$take" add --frame 118 --pin .35 .729 --camera crane \
  --author Reviewer --text 'Check the shoulder at landing.'
"$tool" "$take" list --open
```

Use the ID of the selected comment or a unique prefix. Each render needs a new PNG path.

```sh
id=$("$tool" "$take" list --open | python3 -c 'import json,sys; print(json.load(sys.stdin)[0]["id"])')
"$tool" "$take" render "$id" build/review-pin.png
"$tool" "$take" render "$id" build/original.png --clean
"$tool" "$take" render "$id" build/edited.png --edited --clean
"$tool" "$take" reply "$id" --author Reviewer --text 'The shoulder touches down on 118.'
"$tool" "$take" resolve "$id" --author Reviewer
"$tool" "$take" reopen "$id" --author Reviewer
```

By default, new agent comments use the saved edit at that frame. `--camera` and `--aspect 1:1` override it. Pin coordinates run from 0 to 1 from the top left of the shot, independent of the window size. The game polls for new comments every 30 editor ticks. The helper uses a file lock so a reply can arrive while the editor is open.

## Recordings and reproducibility

Opening the editor during play saves a snapshot under `~/Library/Application Support/Bloodfall/Replays`. If you resume combat and review again, the longer recording gets its own file. Open **Recent fights** in the Open menu to find an earlier comment. **Folder** in the comment list reveals the recording in Finder.

Keep the following files together when moving a session.

| File | Contents |
|---|---|
| `Fight.json` | Starting match and 60 Hz input history, including ready poses, buffered moves, directions and a state check for each frame |
| `Fight.json.edit.json` | In and out frames, base camera, optional square format and ordered camera keys |
| `Fight.json.notes.jsonl` | Append-only comments, pinned views, replies and changes in resolution status |

Recordings cover the first 36,000 frames of a match, up to 10 minutes, including the ready pose. Pausing, browsing the roster or practising a drill suspends the fight. Recording stops after the post-fight hold. Frames start at 1 and include hit-stop. The time display starts at 00:00:00 on frame 1. Use the same game build to replay a recording. Gameplay changes that alter a recorded state check cause verification to fail.

The editor reconstructs the fight from the original inputs and checks the motion and combat state before showing **Verified**. Version 2 recordings store both a full pose/effects checksum (`check`) and an independent combat-state digest (`combat`). Version 1 recordings remain verifiable by automatically selecting legacy motion kinematics, preserving older camera edits and review comments. It keeps a checkpoint every 60 frames. Seeking restores a nearby checkpoint, advances to the requested tick and checks the state again. Camera edits, review effects and comments never enter the combat simulation.

## Capture and test from the source checkout

```sh
build/bloodfall --headless --record build/campaign.json
build/bloodfall --headless --replay build/campaign.json --wav build/campaign.wav
build/bloodfall --replay build/campaign.json --frame 109 --camera blade --clean --capture build/landing.png
build/bloodfall --take wheel --frame 118 --square --capture build/square-editor.png
build/bloodfall --take fox --frame 119 --square --clean --capture build/fox.png
blood test examples/bloodfall
tests/bloodfall_replay.sh
```

Sample codes are `wheel`, `steel`, `vault`, `frost` and `fox`. For raw BGRA frames use `--capture -`. Use `--square` for the compact 1080 × 1080 capture layout, and add `--clean` for the whole square image. A command-line capture takes its output dimensions from the flags. The in-game Export button takes them from the saved or current edit.

For a reproducible walkthrough, pass `--actions path.json --ticks N` to capture. Each JSON array entry has a zero-based output tick `at` and an operation `do`. Playback advances before the operations at that tick. A `seek` uses a one-based replay frame. A `rig` uses a preset and optional yaw, pitch, roll, zoom, pan or lift. A `button` invokes a named editor action. The pointer operations `move`, `down` and `up` take top-left pixel coordinates. Scripted capture leaves the documents untouched. In the checkout, `scripts/bloodrush-launch/direct.py` shows both camera paths and actual timeline interactions.
