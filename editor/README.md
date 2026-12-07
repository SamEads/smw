# Level editor

A browser-based editor for `assets/levels/*.json` (format: [docs/level-format.md](../docs/level-format.md)).

```
python3 editor/server.py          # opens http://127.0.0.1:8765
```

It needs only Python 3, with nothing to install and no build step. The editor is plain JavaScript in `editor/js/`; edit a file and refresh the page. The server only listens on 127.0.0.1.

## Working with the game

- **Save** (Ctrl+S) writes the level, and `project.json` if you changed tile behaviors. A running game reloads the level immediately and keeps the player where he was.
- **Live**: saves after every change, so the game updates as you paint.
- **Play** (F5) saves and launches `build/bin/smw` on this level. **Shift+F5** starts the player at the mouse.
- After each save the server runs `smw --check` on the file, so a level the game can't load is reported straight away.
- Tileset PNGs edited elsewhere, such as in Aseprite, reload when you switch back to the editor.
- New folders in `assets/tilesets/` (for example a `props` tileset) are added to `project.json` automatically, with their size read from the image. Save to keep them.

## Tools

| key | tool | |
|---|---|---|
| B | Brush | Paints the brush. Right-drag erases the brush's footprint; Alt+click picks tiles from the map. |
| E | Eraser | Erases single tiles. |
| R | Rectangle | Drag to fill with the brush (repeated); right-drag clears. |
| F | Fill | Flood-fills matching tiles; right-click clears them. |
| I | Picker | Click or drag on the map to pick tiles up as the brush. |
| M | Select | Drag to select. Drag the selection to move it, Alt+drag to copy. Ctrl+C / X / V, Delete. "All layers + objects" includes every visible layer and the objects inside. |
| P | Shapes | Hand-drawn collision: one-way lines, solid polygons, solid rectangles. |
| H | Pan | Space-drag or middle-drag pans with any tool. |

- **X / Y / Z** mirror, flip and rotate the brush, or the selection with the select tool. Multi-tile blocks turn as a whole.
- **[ ]** switch layers. **G** toggles the grid, **C** the collision overlay. Press **?** in the editor for the full list.

The grid's brightest lines mark screen edges: 256 × 224 px, which is 16 × 14 tiles.

The size menu next to **Grid** sets the grid size (32 to 1 px). Objects and collision shapes snap to it, and the grid is drawn at that size; hold Shift to place or move by single pixels. Tiles are always 16 px.

## Object layers

The same tools do different jobs when an object layer is active:

| key | tool | |
|---|---|---|
| B | Brush | Pick a type in the sidebar. Click places one; dragging paints one in every grid cell it crosses, and never two of the same type in the same spot. It never moves what's already there. Right-drag deletes; Alt+click picks the type under the pointer. |
| M | Select | Click an object to select it, Ctrl+click to add or remove one, or drag a box around several. Drag a selected object to move them all, Alt+drag to move a copy. Arrows nudge by 1 px (Shift: one grid step). Ctrl+C / X / V, Ctrl+A, Delete. With one object selected, the inspector edits its x, y and depth, the fields its type declares in `project.json` (a koopa's color, say; see [the level format](../docs/level-format.md)), and any other properties as JSON. Objects are drawn in the colour they've picked. |
| E | Eraser | Click or drag over objects to delete them. |

An object type with no sprite but a size, such as `pipe` and `door`, is drawn as a labelled box: its name inside, an arrow for the way in, and where it leads underneath. Fill in `name` and `to` in the inspector to connect areas (see [pipes and doors](../docs/level-format.md#pipes-and-doors)); the check after each save reports a `to` that leads nowhere.

## Tile behaviors

Tick **Behaviors** above the palette, select tiles, and choose None, Solid, Semisolid, Slope (one-way), Solid slope (solid below the line) or Ceiling slope (solid above it, for tiles drawn as an underside). For slopes, drag across the zoomed tile to draw the line, or use a preset. This edits `project.json`, so it applies to every level. The collision overlay (C) draws exactly what the game builds from the tiles. `js/collision.js` is a port of `src/world/tilecollision.cpp`; keep the two in step.

## Files

```
server.py         static files + API (list / save levels, save project, play, check)
index.html        layout
style.css
js/main.js        editor state, undo/redo, input, load/save
js/tools.js       the tools
js/ui.js          panels, palette, inspector, dialogs
js/renderer.js    level view (cached 16x16-tile chunks)
js/collision.js   tile collision, as the game builds it
js/level.js       level model <-> JSON
js/project.js     project.json, images
js/stamp.js       brushes / clipboard / floating selections and turning them
js/tiles.js       tile values and orientation flags
js/format.js      JSON layout (one line per tile row)
```
