# Dapple

A small puzzle game on sk-Tech-4, to see what else than Doom the engine can be.
Turn the sun around a floating garden until everybody has the light that they
like. The shadows are the puzzle, and they are the engine's own.

![A sheep and a mushroom that want shade](pictures/warm-wool.png)
![Everybody is happy](pictures/full-house.png)

Nine levels, some five minutes. Nothing of Doom 3 is needed or used: models,
textures, letters, sounds and music are made by the scripts in `make/`.

## Play

```sh
cmake --preset linux-release && cmake --build --preset linux-release

# from the top of the repository
build/linux-release/sktech4 +set fs_basepath samples/dapple +set fs_game dapple
```

`+set r_backend webgpu` draws with WebGPU instead of OpenGL. In a browser that has
WebGPU, on http://localhost:8080:

```sh
source .emsdk/emsdk_env.sh
cmake --preset web-dapple && cmake --build --preset web-dapple
node web/serve.mjs build/web-dapple/dapple-www
```

`build/web-dapple/dapple-www` is all of the page, 5 MB. Any web server can have it,
over https.

Drag with the left mouse button: the sun along its arc, and the sheep and
whatever has a pot over the grass. `Z` takes a step back, `R` starts the level again,
`M` is for silence, `Esc` goes to the title. The dots at the bottom are the levels.

## Look inside

- `game/`: the module, in C++. `Garden` has the rules and knows nothing of the
  engine's world, `GardenScene` shows it, `GardenGame` is what the engine talks to.
- `dapple/`: the content. `maps/` has a level as entities on a board, and its
  solution in `worldspawn`.
- `make/`: makes what isn't text in `dapple/`, and the levels. It needs Python with
  `numpy` and `Pillow`, and `ffmpeg`.
- `page/`: the page around the game.
- `tests/`: a robot that plays all levels, in `ctest` without a window, and in a
  browser with `page_test.mjs`.

It is a project for `sk4` and the editor:

```sh
export SKTECH4_DATA=$PWD
build/linux-release/sktech4-editor --project samples/dapple garden_4

# after a change in make/, or of a map
samples/dapple/make/make.py levels
build/linux-release/sk4 --project samples/dapple map compile garden_4
```

What this told about the engine is in
[docs/other-games.md](../../docs/other-games.md).
