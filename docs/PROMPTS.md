# Build a game with your coding agent

Open the Bloodrush checkout in an AI coding agent that can edit files and run the game. Ask for one thing you can play. Once you have tried it, tell the agent what you want to feel different.

The native games require a Metal-capable Mac, Xcode command line tools and the Blood 0.0.25 toolchain. The agent can run the build scripts from this folder. The prompt boxes in the trailer illustrate what you ask your agent. Bloodrush provides the game engine.

## Make the first duel playable

> Make a 3D samurai game with Bloodrush. Start from the Bloodfall example. Build and launch a duel where I play Frost Wolf against the Ronin. Show me how to move, cut and freeze my opponent.

Try moving with **WASD** and cutting with **J**. Get close and press **V**, then **J** to strike the frozen opponent.

> Give the ice attack a longer follow-up window. Keep the damage the same. Add a test and let me play the change.

## Direct the throw in the trailer

> Open Bloodfall's Wheel Throw replay in the editor. Start just before the grab so I can see the full move.

Press **Space**, then pause after the shoulder hits the ground. Click **Grab 77**, pick **Crane** and play again. The impact lands on frame 118 both times. Try **A** to let the editor place the camera keys. Press **R** for square framing and **⌘E** to export.

## Ask for a change on the exact frame

Press **N**, click a point in the shot and describe what you want to change. Select **Post comment**, then **Copy for agent**. Paste the result into your coding agent with a request like this.

> Inspect this frame and leave a reply on my pin. Check the sword tip during the flip. Give it a little more room and show me the same frame before and after the camera change.

The local tool can read the thread and render the original view. Your agent needs access to the recording and its companion files to respond in the game. [Read the review guide](../examples/bloodfall/REPLAY.md#review-a-frame-with-an-agent)

## Try a different kind of game

**A dragon fight**

> Build and run Sunder. Show me how to aim a slash. Then make the first attack easier to dodge while keeping the final phase challenging.

**A floating-island platformer**

> Use Skyward to build a short jumping course over the clouds. Put a checkpoint after the first jump. Add a collectible above the last gap, then run the game so I can test the route.

**A new game of your own**

> Use Bloodrush to make a one-room game where I bounce a falling star back into the sky. Start with one button, a score and a restart. Choose the simplest existing example to build on. Keep the original example intact. Run it and tell me how to play.
