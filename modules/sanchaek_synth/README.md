# sanchaek_synth

This module belongs to the game SanChaek. It isn't part of Godot, and upstream has nothing like it.
It plays music and sound effects from text sheets in expanded MML. The other module of ours is [`sanchaek`](../sanchaek/README.md).

| Folder | What it is | Classes |
|---|---|---|
| (this folder) | What Godot sees | `AudioStreamMML` (also the type of `.mml` files), `AudioStreamPlaybackMML`, `ResourceFormatLoaderMML`, `SynthInstrument` |
| `synth/` | The synthesiser itself, in plain C++17 that knows nothing of the engine: the MML reader, the instruments and the renderer | |
| `cli/` | Builds `synth/` alone, as `mmlsynth.exe`. Not part of the engine | |
| `editor/` | The Play button in the Inspector, in the editor only | `SynthInstrumentEditorPlugin` |
| `tests/` | Doctests, tagged `[sanchaek][Synth]` | |

How to write sheets is in `docs/standards/sound.md`, in the game's repository.
