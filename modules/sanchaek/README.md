# sanchaek

This module belongs to the game SanChaek. It isn't part of Godot, and upstream has nothing like it.
It holds the game's own C++ code. The other module of ours is [`sanchaek_synth`](../sanchaek_synth/README.md).

| Folder | What it is | Classes |
|---|---|---|
| `player/` | **The game:** moving through a space, collision and the controls | `ReviewCamera3D` (the player, and the review camera), `SpaceCollision`, `PlayerActions` |
| `homes/` | **The game:** doors that open onto a home, another one each time | `HomeDoors3D`, `HomeStock` (keeps the next homes ready), `HomeSource` and `SceneHomeSource` (where homes come from) |
| `rendering/` | **Rendering features** of the game | `Mirror3D`, `WindowGlass3D`, `RoomProbe3D`, `ZoneVisibility3D`, `GraphicsOptions` |
| `app/` | **The start of the program,** and the project's fixed measures and names | `SanChaekSceneTree` (the main loop), `SanChaekConfig` |
| `review/` | **Tools** for review and testing, which players don't need | `ReviewHarness` (captures, movies, performance runs and play mode), `PlayStep` and `PlayRunner`, `ColourCycler`, `SpeedTest` |
| `editor/` | **Tools** in the editor only | `LightmapBakeEditorPlugin` (bakes from the command line) |
| `tests/` | Doctests, tagged `[sanchaek]` | |

Run the tests with `godot_console --headless --test "--test-case=*[sanchaek]*"`.

Changes to Godot's own files are few. They are listed with every other change in `docs/setup/engine-drift.md`, in the game's repository.
