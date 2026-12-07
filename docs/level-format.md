# Level format

Two kinds of JSON file, both plain text that is easy to diff:

- `assets/project.json`: what exists. Tilesets, their themes and tile behaviors, and object types. The game and the level editor both read it.
- `assets/levels/<name>.json`: one level. Tile, image and object layers, music and extra collision shapes.

Edit them with the level editor (`python3 editor/server.py`, see [editor/README.md](../editor/README.md)) or by hand. The game reloads both while it runs. Saving either file swaps in the new level and keeps the player and camera where they were. If a file fails to load, the error is printed and the current level keeps running.

## Tilesets

One PNG per theme, in a folder per tileset:

```
assets/tilesets/<tileset>/<theme>.png
```

Every theme of a tileset has the same layout, so tile 155 is the same shape in `ground/grass.png` and `ground/ice.png`. Only the colours differ. Tiles are numbered left to right, then top to bottom, starting at 0.

## project.json

```json
{
  "tileSize": 16,
  "tilesets": {
    "ground": {
      "size": [20, 13],
      "themes": ["grass", "lime", "slate", "olive", "brown", "lavender", "ice"],
      "behaviors": {
        "1":   "semisolid",
        "155": { "surface": [0, 16, 16, 0] },
        "300": "solid"
      }
    }
  },
  "objects": {
    "qblock": { "sprite": "sprites/qblock.png", "origin": [0, 0], "size": [16, 16] }
  },
  "music": {
    "overworld": {
      "file": "music/overworld.ogg",
      "loop": [60.444444, 117.333333],
      "hurry": { "file": "music/overworld_hurry.ogg", "loop": [46.495726, 90.256410] }
    },
    "baci_perugina": { "file": "music/baci_perugina.ogg", "pitch": 1.1 }
  }
}
```

- `size`: the tileset's columns and rows of tiles.
- `themes`: the PNGs that exist for it. The first theme is the default.
- `behaviors`: what tiles do to actors. A tile that isn't listed is decoration only.

| behavior | meaning |
|---|---|
| `"solid"` | a full block |
| `"semisolid"` | stand on the top edge; pass through from below and the sides |
| `{ "surface": [x0, y0, x1, y1] }` | a line through the tile (for slopes), in tile pixels. It is one-way from above, like semisolid. |
| `{ "surface": [...], "solid": true }` | the same line, but everything below it is solid |
| `{ "surface": [...], "ceiling": true }` | the same line, but everything above it is solid: for a slope drawn as an underside |
| `"none"` | no collision (the same as not listing the tile) |

A surface line can't be vertical. Behaviors describe the tile as drawn in the PNG; the tile's orientation in a level (see below) is applied on top.

`music` lists the songs a level can name. A song plays from the start of `file`, then repeats from `loop[0]` to `loop[1]` (seconds). Without `loop[1]` it repeats until the end of the file; without `loop` the whole file repeats. When a level's time drops below 100 the music stops, the hurry-up jingle plays, and then `hurry` starts. It has its own file and loop, in the same format. A song without `hurry` plays its normal file 1.25× faster instead. `volume` (0–1, default 0.9) and `pitch` (default 1) are optional.

`objects` lists the object types a level can place. The game uses the names and the fields (below). `sprite`, `origin` (the image pixel placed at the object's x,y) and `size` (the frame size, for multi-frame images) tell the editor how to draw each type.

An object type can also declare `fields`: settings each placed object of that type can have. The editor shows a control for each one when an object is selected.

```json
"koopa": {
  "sprite": "sprites/koopa/walk_strip2.png",
  "origin": [8, 32],
  "fields": {
    "color": {
      "options": ["green", "red", "blue", "yellow"],
      "default": "green",
      "palette": "sprites/palettes/koopa.png"
    }
  }
}
```

- `options`: the choices, for a pick-one field (a dropdown in the editor). Without it the field takes any value: the editor shows a checkbox if the default is true or false, a number box if it's a number, and a text box otherwise.
- `default`: what an object has when it doesn't set the field. Without it, the first option.
- `palette`: for a pick-one field that recolours the object. It names a palette image (one palette per row, see `src/render/palette.h`) with one row per option, in the same order: here row 0 is green and row 1 red. The game and the editor both draw the object with the row of the option it picked. To add a colour, add an option and a row; no code changes.

In a level, a field is one more key on the object, written only when it differs from the default: `{ "type": "koopa", "x": 272, "y": 320, "color": "red" }`. The game refuses a level in which a pick-one field has a value that isn't one of its options.

In the game's code, `Project::get().field("koopa", "color")` gives the field, and its `valueOf(object)` or `optionOf(object)` gives a placed object's value (see `colored()` in `src/world/level.cpp`).

## Level files

```json
{
  "version": 1,
  "size": [96, 28],
  "theme": "grass",
  "music": "overworld",
  "time": 300,
  "background": { "color": "#f8e0b0" },
  "layers": [
    { "name": "hills", "image": "bg/hills_light.png", "parallax": [0.5, 0.5], "depth": 500 },
    { "name": "ground", "tileset": "ground", "theme": "grass", "depth": 10, "collides": true,
      "tiles": [ [0, 0, 2, ...], ... ] },
    { "name": "objects", "depth": 0, "objects": [
      { "type": "player_start", "x": 48, "y": 400 },
      { "type": "qblock", "x": 256, "y": 320, "depth": 5 }
    ] }
  ],
  "shapes": [
    { "kind": "polyline", "points": [[304, 400], [368, 336]] },
    { "kind": "polygon",  "points": [[0, 0], [16, 0], [16, 16]] },
    { "kind": "rect", "position": [0, 432], "size": [64, 16] }
  ]
}
```

- `version`: always 1 for now. The game refuses any other value.
- `size`: in tiles. Every layer has exactly this many rows and columns.
- `theme`: the default theme for layers that don't name one.
- `music`: a song from `project.json`. Without it, the level is silent.
- `time`: the time limit in seconds. Without it, or with 0, there's no limit and the HUD shows no timer.
- `background.color`: `#RRGGBB` or `#RRGGBBAA`. It fills the level behind every layer.
- `layers`: tile layers, image layers and object layers, drawn by `depth`, so any kind can sit behind or in front of the player.
  - A **tile layer** has `tileset`. It uses one tileset in one theme. `tiles` holds rows from top to bottom, one array of numbers per row. With `collides: true`, the layer's tile behaviors become collision. Without it, the layer is decoration only.
  - An **image layer** has `image`, a path under `assets/`. Its settings:
    - `parallax: [x, y]`: how the image follows the camera. 0 scrolls with the level and 1 stays fixed on screen. 0.5 moves at half speed (far away), and a negative value moves faster than the level, for close foreground.
    - `repeat: [x, y]`: whether the image tiles across and down. The default is `[true, false]`.
    - `offset: [x, y]`: pixels to shift the image from its default spot, where its bottom-left sits on the level's bottom-left while the camera is there. The default is `[0, 0]`.
  - An **object layer** has `objects`. Objects draw at the layer's depth unless one sets its own `depth`.
  - Older files listed images under `background.images` and objects in a top-level `objects` list. The game refuses both; the editor converts them to layers when it opens the file.
- Objects: x and y are in pixels. An unknown `type` is skipped with a warning. `player_start` places the player; without one the player starts at (48, 48). The player always draws at depth 0, whichever layer holds `player_start`.
- `shapes`: extra collision for anything the tiles can't express. Points are in level pixels.

### Pipes and doors

A level file is one **area**. A level with a bonus room or an underground section is several files, joined by `pipe` and `door` objects:

```json
{ "type": "pipe", "x": 160, "y": 160, "name": "a", "to": "pipes_bonus:b" }
```

- `name`: what other pipes and doors call this one. Names are unique within a file.
- `to`: where it leads. `"pipes_bonus:b"` is the entrance named `b` in `levels/pipes_bonus.json`; `":b"` is the entrance named `b` in this file; `"pipes_bonus"` alone is that area's `player_start`. Without `to`, it's only a way in.
- `direction` (pipes): the way the player travels into it. `down` (the default) is an upright pipe entered from its top by holding Down; `up` is a hanging pipe entered from below with Up; `left` and `right` are pipes in a wall, entered by walking into the mouth. A door is entered with Up.

For a two-way pipe, each end names the other.

A pipe's x, y is the top-left of the 32 x 32 end of the pipe that has the mouth; a door's is the top-left of its 16 x 32. Neither is drawn: the pipe or door itself is tiles, and the pipe's tiles should be solid.

The player comes out of the destination the opposite way: up out of a `down` pipe, down out of an `up` pipe. While they're on the way, the rest of the room waits. They can't go in while carrying something.

When the player arrives in another area, that area's `theme`, `music` and `background` apply, but the clock carries on from where it was: its `time` only counts when the level is started there (as the editor's Play does).

The game refuses a level in which a `to` names an area with no file, or an entrance that isn't there. `assets/levels/pipes.json` and `pipes_bonus.json` are a small working example.

### Depth

`depth` works as in GameMaker: higher numbers are drawn further back. The player has depth 0, so a layer at depth 10 is behind the player and a layer at -10 is in front. Objects default to 0. Use any numbers; only their order matters.

### Tile values

Each tile in `tiles` is a 32-bit number:

```
value = (tile index + 1) | flags        0 = empty
```

| flag | bit | hex | decimal |
|---|---|---|---|
| mirror (flip horizontally) | 28 | `0x10000000` | 268435456 |
| flip (flip vertically) | 29 | `0x20000000` | 536870912 |
| rotate 90° clockwise | 30 | `0x40000000` | 1073741824 |

The flags apply in this order: **rotate, then mirror, then flip**. Together they give all 8 orientations of a square tile: 0°, 90°, 180° and 270°, each with or without a mirror. For example:

- 180° = mirror + flip;
- 270° = rotate + mirror + flip;
- rotate + mirror = a transpose (flip across the top-left to bottom-right diagonal).

Example: tile 155 mirrored is `156 + 268435456 = 268435612`.

Orientation applies to collision as well as looks. A mirrored rising slope falls. A flipped solid slope becomes a ceiling, and a flipped ceiling becomes ground. A one-way line that ends up not facing up (a semisolid rotated onto its side or flipped upside down) can't be stood on, so it adds no collision.

### How tile collision is built

When a level loads, each layer with `collides: true` is turned into collision:

- **Solid tiles:** merged into as few rectangles as possible.
- **Semisolid tops and one-way surfaces:** joined into continuous lines wherever neighbouring tiles' lines meet, so a hill made of slope tiles is one smooth line.
- **Solid surfaces:** one shape per tile.

Collision never needs to be drawn by hand for tiles. Use `shapes` only for one-off geometry.
