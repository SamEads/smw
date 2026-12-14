# Level editor

An editor for `assets/levels/*.json` (format: [docs/level-format.md](../docs/level-format.md)).

It's an application built with the game: the same CMake build makes `smw_editor` next to `smw`.

```
build/bin/smw_editor              # opens the editor in its own window
build/bin/smw_editor --browser    # opens it in the web browser instead
build/bin/smw_editor --serve --port 9000    # only serves it, on that port
```

The interface is a web page written in plain JavaScript in `editor/js/`. A local server in `editor/app/main.cpp` listens on 127.0.0.1 and checks levels with the game's loader. Reopen the editor to pick up JavaScript changes.

On Linux, CMake looks for an installed Chrome or Chromium to run the editor in its own window. On Wayland, this lets the compositor pace the editor on high-refresh displays. The window uses a dedicated editor profile for preferences such as the last level and zoom. The first launch with this engine starts with fresh view preferences.

WebKitGTK is the fallback window on Linux when its development files are installed at build time (`gtk4-devel webkitgtk6.0-devel` on Fedora or `libgtk-4-dev libwebkitgtk-6.0-dev` on Ubuntu). If neither window is available, the editor opens in the default browser.

## Working with the game

- **Save** (Ctrl+S) writes the level, and `project.json` if you changed tile behaviors. A running game reloads the level immediately and keeps the player where he was.
- **Live**: saves after every change, so the game updates as you paint.
- **Play** (F5) saves and launches the game (`smw`, next to the editor) on this level. **Shift+F5** starts the player at the mouse.
- After each save the level is loaded the way the game loads it, so a level the game can't load is reported straight away.
- Closing the window with unsaved edits prompts for confirmation. Cancel to keep editing or save with Ctrl+S.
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

Switching tools or layers clears the selection. If you’re moving or pasting tiles, the editor places them at their current position on the original layer before switching.

The grid's brightest lines mark screen edges: 256 × 224 px, which is 16 × 14 tiles.

The **X** and **Y** fields next to **Grid** set the horizontal and vertical spacing in pixels. Objects and collision shapes snap to that grid. Hold Shift while placing or dragging to move by single pixels. Tiles are always 16 px.

## Object layers

The same tools do different jobs when an object layer is active:

| key | tool | |
|---|---|---|
| B | Brush | Pick a type in the sidebar. Click places one; dragging paints one in every grid cell it crosses, and never two of the same type in the same spot. It never moves what's already there. Right-drag deletes; Alt+click picks the type under the pointer. |
| M | Select | Click an object to select it, Ctrl+click to add or remove one, or drag a box around several. Drag a selected object to move them all, Alt+drag to move a copy. Arrows nudge by 1 px (Shift: one grid step). Ctrl+C / X / V, Ctrl+A, Delete. With one object selected, the inspector edits its x, y and depth, the fields the game gives its type (a koopa's color, say; see [object types](../docs/level-format.md#object-types)), and any other properties as JSON. Objects are drawn in the colour they've picked. |
| E | Eraser | Click or drag over objects to delete them. |

Objects are shown as the game draws them: the application makes each kind of object with its fields, draws it once with the game's own code, and hands the page the picture, along with where its origin is. So a recoloured koopa, or anything else an object's drawing code does, shows up in the editor without any editor code. An object can also look different in the editor than in the game by overriding `GameObject::drawInEditor()` in C++: the orbiting block (`src/world/sineqblock.cpp`) uses it to show the circle it travels. Art edited elsewhere is picked up when you come back to the editor.

The list of object types, and the fields each one has, also comes from the game: the table in `src/world/objects.cpp` (see [object types](../docs/level-format.md#object-types)). Adding an entry there is all it takes for a new kind of object to appear in the editor, with its controls.

An object type with no sprite but a size, such as `pipe` and `door`, is drawn as a labelled box: its name inside, an arrow for the way in, and where it leads underneath. Fill in `name` and `to` in the inspector to connect areas (see [pipes and doors](../docs/level-format.md#pipes-and-doors)); the check after each save reports a `to` that leads nowhere.

## Tile behaviors

Tick **Behaviors** above the palette, select tiles, and choose None, Solid, Semisolid, Slope (one-way), Solid slope (solid below the line) or Ceiling slope (solid above it, for tiles drawn as an underside). For slopes, drag across the zoomed tile to draw the line, or use a preset. This edits `project.json`, so it applies to every level. The collision overlay (C) draws exactly what the game builds from the tiles. `js/collision.js` is a port of `src/world/tilecollision.cpp`; keep the two in step.

## Files

```
app/main.cpp      the application: window, static files, API (list / save levels, save project, play, check)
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
