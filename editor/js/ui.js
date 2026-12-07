// The editor's panels and dialogs: layers, tool options, tile palette,
// inspector (tile behaviors / objects / shapes), level settings, help.

import { api } from "./api.js";
import { image, objectPreview, ready } from "./project.js";
import { drawTile } from "./renderer.js";
import { makeStamp } from "./stamp.js";
import { TOOLS } from "./tools.js";
import { describeTile, makeTile } from "./tiles.js";
import { hydrateIcons, icon } from "./icons.js";

// Tiny DOM builder: h("button", { onclick, class: "x" }, "text", child...)
export function h(tag, props = {}, ...children) {
  const el = document.createElement(tag);
  for (const [key, value] of Object.entries(props || {})) {
    if (value === undefined || value === null || value === false) continue;
    if (key.startsWith("on")) el.addEventListener(key.slice(2), value);
    else if (key === "class") el.className = value;
    else if (key === "style") el.style.cssText = value;
    else if (key in el && typeof value !== "string") el[key] = value;
    else el.setAttribute(key, value === true ? "" : value);
  }
  for (const child of children.flat()) if (child !== null && child !== undefined && child !== false) el.append(child);
  return el;
}

const $ = (id) => document.getElementById(id);

const SLOPE_PRESETS = [
  { label: "45° up", line: [0, 16, 16, 0] },
  { label: "45° down", line: [0, 0, 16, 16] },
  { label: "Gentle up, low", line: [0, 16, 16, 8] },
  { label: "Gentle up, high", line: [0, 8, 16, 0] },
  { label: "Gentle down, high", line: [0, 0, 16, 8] },
  { label: "Gentle down, low", line: [0, 8, 16, 16] },
  { label: "Half-height flat", line: [0, 8, 16, 8] },
];

// Grid sizes offered in the top bar, in px.
const GRID_SIZES = [32, 16, 8, 4, 2, 1];

const SHORTCUTS = [
  ["Tools", "B brush · E eraser · R rectangle · F fill · I picker · M select · P shapes · H pan"],
  ["Brush / selection", "X mirror · Y flip · Z rotate clockwise · Shift+Z counter-clockwise"],
  ["Painting", "Left paints · right erases · Alt+click picks a tile from the map (drag picks a block)"],
  ["Selection", "Ctrl+C copy · Ctrl+X cut · Ctrl+V paste · Delete clears · Ctrl+A all · Esc / Enter drops · arrows nudge · Alt+drag copies"],
  ["Object layers: brush", "Click places · drag paints one per grid cell · right-drag deletes · Alt+click picks the type · Shift: no snapping"],
  ["Object layers: select", "Click selects · Ctrl+click adds · drag an object to move · drag empty space to box-select · Alt+drag copies · arrows nudge 1px (Shift: one grid step) · Ctrl+C / X / V · Delete"],
  ["Grid", "The size menu next to Grid sets what objects and shapes snap to (tiles are always 16 px)"],
  ["Shapes", "Click adds points · Enter / right-click / double-click finishes · Backspace removes a point · drag points to edit"],
  ["Layers", "[ and ] switch the active layer"],
  ["View", "Wheel zooms · Shift+wheel pans sideways · Space-drag or middle-drag pans · = / - zoom · 0 fits the level"],
  ["Toggles", "G grid · C collision overlay"],
  ["File", "Ctrl+S save · Ctrl+Z undo · Ctrl+Shift+Z / Ctrl+Y redo · F5 play · Shift+F5 play from the mouse"],
];

export class UI {
  constructor(editor) {
    this.editor = editor;
    this.paletteZoom = 2;
    this.paletteSelection = null; // { c, r, w, h } on the tileset
    this.paletteDrag = null;
    this.editBehaviors = false;
    this.bgFiles = null; // assets/bg images, loaded when first needed
    this.buildToolbar();
    this.bindTopbar();
    this.bindPalette();
  }

  // ------------------------------------------------------------- toasts

  toast(message, kind = "info", ms = 3500) {
    const el = h("div", { class: `toast ${kind}` }, message);
    $("toasts").append(el);
    setTimeout(() => el.classList.add("gone"), ms);
    setTimeout(() => el.remove(), ms + 400);
  }

  // ------------------------------------------------------------ top bar

  buildToolbar() {
    const bar = $("toolbar");
    bar.replaceChildren();
    for (const [name, tool] of Object.entries(TOOLS))
      bar.append(
        h(
          "button",
          { class: "tool", "data-tool": name, title: `${tool.label} (${tool.key})`, onclick: () => this.editor.setTool(name) },
          icon(name, 22),
          h("span", { class: "tool-key" }, tool.key),
        ),
      );
  }

  bindTopbar() {
    const editor = this.editor;
    hydrateIcons();
    $("level-select").addEventListener("change", (e) => editor.openLevel(e.target.value));
    $("new-level").onclick = () => this.newLevelDialog();
    $("save").onclick = () => editor.save();
    $("level-settings").onclick = () => this.levelDialog();
    $("undo").onclick = () => editor.undo();
    $("redo").onclick = () => editor.redo();
    $("play").onclick = () => editor.play();
    $("help").onclick = () => this.helpDialog();
    for (const option of ["grid", "collision", "dimOthers", "live"]) {
      const box = $(`opt-${option}`);
      box.checked = editor.options[option];
      box.onchange = () => editor.setOption(option, box.checked);
    }
    const snap = $("opt-snap");
    snap.replaceChildren(...GRID_SIZES.map((v) => h("option", { value: v }, `${v} px`)));
    snap.value = editor.options.snap;
    snap.onchange = () => editor.setOption("snap", Number(snap.value));
  }

  refreshOptions() {
    for (const option of ["grid", "collision", "dimOthers", "live"]) $(`opt-${option}`).checked = this.editor.options[option];
    $("opt-snap").value = this.editor.options.snap;
  }

  async refreshLevelList(selected) {
    const { levels, gameBuilt } = await api.levels();
    const select = $("level-select");
    select.replaceChildren(...levels.map((name) => h("option", { value: name, selected: name === selected }, name)));
    $("play").disabled = !gameBuilt;
    $("play").title = gameBuilt ? "F5 · Shift+F5 from the cursor" : "build/bin/smw isn't built";
    return levels;
  }

  updateTitle() {
    const editor = this.editor;
    const dirty = editor.isDirty();
    $("dirty").textContent = dirty ? "unsaved" : "";
    $("dirty").className = dirty ? "dirty" : "clean";
    document.title = `${dirty ? "● " : ""}${editor.levelName || "Level editor"}`;
    // (The editor application, if that's what this is running in.)
    if (dirty !== this.reportedDirty) window.editorAppSetDirty?.((this.reportedDirty = dirty));
    $("undo").disabled = !editor.history.undo.length && !editor.floating;
    $("redo").disabled = !editor.history.redo.length;
  }

  refreshTool() {
    // Only the tools that work on the active layer's kind are shown.
    for (const button of document.querySelectorAll(".tool")) {
      button.classList.toggle("active", button.dataset.tool === this.editor.tool);
      button.hidden = !TOOLS[button.dataset.tool].on.includes(this.editor.mode);
    }
    $("viewport").dataset.tool = this.editor.tool;
    this.updatePaletteVisibility();
    this.refreshToolPanel();
    this.refreshInspector();
  }

  refreshAll() {
    this.refreshLayers();
    this.refreshTool();
    this.refreshPalette();
    this.refreshOptions();
    this.updateTitle();
  }

  // ------------------------------------------------------------- layers

  refreshLayers() {
    const editor = this.editor;
    const list = $("layer-list");
    list.replaceChildren();
    if (!editor.level) return;
    // Front-most (lowest depth) at the top, like a layer stack.
    const order = editor.level.layers.map((l, i) => i).sort((a, b) => editor.level.layers[a].depth - editor.level.layers[b].depth || a - b);
    // Where the player draws (depth 0): layers above the line cover it.
    const playerLine = () => h("li", { class: "player-line" }, h("span", {}, "player"));
    let linePlaced = false;
    for (const i of order) {
      const layer = editor.level.layers[i];
      if (!linePlaced && layer.depth >= 0) {
        list.append(playerLine());
        linePlaced = true;
      }
      const meta =
        layer.kind === "image"
          ? layer.image.split("/").pop()
          : layer.kind === "objects"
            ? `${layer.objects.length} object${layer.objects.length === 1 ? "" : "s"}`
            : `${layer.tileset}${layer.collides ? " · solid" : ""}`;
      list.append(
        h(
          "li",
          { class: i === editor.activeLayer ? "active" : "", onclick: () => editor.setActiveLayer(i) },
          h("button", { class: `icon flat${layer.visible ? "" : " off"}`, onclick: (e) => (e.stopPropagation(), editor.toggleLayer(i, "visible")) }, icon(layer.visible ? "eye" : "eyeOff", 16)),
          h("button", { class: `icon flat${layer.locked ? " on" : " off"}`, onclick: (e) => (e.stopPropagation(), editor.toggleLayer(i, "locked")) }, icon(layer.locked ? "lock" : "unlock", 16)),
          h("span", { class: "layer-name" }, layer.name || "(unnamed)"),
          h("span", { class: "layer-meta" }, meta),
          h("span", { class: "layer-depth" }, String(layer.depth)),
        ),
      );
    }
    if (!linePlaced) list.append(playerLine());
    list.querySelector("li.active")?.scrollIntoView({ block: "nearest" });
    this.refreshLayerProps();
  }

  refreshLayerProps() {
    const editor = this.editor;
    const box = $("layer-props");
    box.replaceChildren();
    const layer = editor.currentLayer();
    if (!layer) {
      box.append(h("p", { class: "muted" }, "No layers. Add one."));
      return;
    }
    const { project, level } = editor;
    const change = (fn) => editor.editLayer(layer, fn);
    if (layer.kind === "image") return this.imageLayerProps(box, layer, change);
    if (layer.kind === "objects")
      return box.append(
        h("label", {}, "Name", h("input", { value: layer.name, onchange: (e) => change((l) => (l.name = editor.uniqueLayerName(e.target.value.trim() || "objects", l))) })),
        h("label", {}, "Depth", h("input", { type: "number", value: layer.depth, step: 1, onchange: (e) => change((l) => (l.depth = Math.round(Number(e.target.value) || 0))) })),
      );
    const themeSelect = h(
      "select",
      { onchange: (e) => change((l) => (l.theme = e.target.value || null)) },
      h("option", { value: "", selected: !layer.theme }, `${project.resolveTheme({ ...layer, theme: null }, level) || "?"} (level)`),
      ...project.themes(layer.tileset).map((t) => h("option", { value: t, selected: layer.theme === t }, t)),
    );
    box.append(
      h("label", {}, "Name", h("input", { value: layer.name, onchange: (e) => change((l) => (l.name = editor.uniqueLayerName(e.target.value.trim() || "layer", l))) })),
      h(
        "label",
        {},
        "Tileset",
        h(
          "select",
          { onchange: (e) => change((l) => (l.tileset = e.target.value)) },
          ...project.tilesetNames().map((n) => h("option", { value: n, selected: layer.tileset === n }, n)),
        ),
      ),
      h("label", {}, "Theme", themeSelect),
      h(
        "label",
        {},
        "Depth",
        h("input", { type: "number", value: layer.depth, step: 1, onchange: (e) => change((l) => (l.depth = Math.round(Number(e.target.value) || 0))) }),
      ),
      h(
        "label",
        { class: "check" },
        h("input", { type: "checkbox", checked: layer.collides, onchange: (e) => change((l) => (l.collides = e.target.checked)) }),
        "Collides",
      ),
    );
  }

  imageLayerProps(box, layer, change) {
    const editor = this.editor;
    const number = (value, step, set) =>
      h("input", { type: "number", value, step, onchange: (e) => change((l) => set(l, Number(e.target.value) || 0)) });
    const imageSelect = h(
      "select",
      { onchange: (e) => change((l) => (l.image = e.target.value)) },
      ...[...new Set([layer.image, ...(this.bgFiles || [])])].map((f) => h("option", { value: f, selected: f === layer.image }, f)),
    );
    // The list of images loads once; redraw when it arrives.
    if (!this.bgFiles) this.loadBgFiles().then(() => editor.currentLayer() === layer && this.refreshLayerProps());
    box.append(
      h("label", {}, "Name", h("input", { value: layer.name, onchange: (e) => change((l) => (l.name = editor.uniqueLayerName(e.target.value.trim() || "image", l))) })),
      h("label", {}, "Image", imageSelect),
      h(
        "div",
        { class: "row" },
        h("label", {}, "Depth", number(layer.depth, 1, (l, v) => (l.depth = Math.round(v)))),
        h("label", {}, "Parallax X", number(layer.parallax[0], 0.05, (l, v) => (l.parallax = [v, l.parallax[1]]))),
        h("label", {}, "Y", number(layer.parallax[1], 0.05, (l, v) => (l.parallax = [l.parallax[0], v]))),
      ),
      h(
        "div",
        { class: "row" },
        h("label", {}, "Offset X", number(layer.offset[0], 1, (l, v) => (l.offset = [Math.round(v), l.offset[1]]))),
        h("label", {}, "Y", number(layer.offset[1], 1, (l, v) => (l.offset = [l.offset[0], Math.round(v)]))),
      ),
      h(
        "div",
        { class: "row" },
        h(
          "label",
          { class: "check" },
          h("input", { type: "checkbox", checked: layer.repeat[0], onchange: (e) => change((l) => (l.repeat = [e.target.checked, l.repeat[1]])) }),
          "Repeat X",
        ),
        h(
          "label",
          { class: "check" },
          h("input", { type: "checkbox", checked: layer.repeat[1], onchange: (e) => change((l) => (l.repeat = [l.repeat[0], e.target.checked])) }),
          "Repeat Y",
        ),
      ),
    );
  }

  async loadBgFiles() {
    try {
      this.bgFiles = (await api.files("bg")).files;
    } catch {
      this.bgFiles = [];
    }
    return this.bgFiles;
  }

  // ------------------------------------------------------- tool options

  refreshToolPanel() {
    const editor = this.editor;
    const panel = $("tool-panel");
    panel.replaceChildren();
    const tool = editor.activeTool;
    const turnButtons = () =>
      h(
        "div",
        { class: "row" },
        h("button", { class: "icon", onclick: () => editor.turn("mirror"), title: "Mirror (X)" }, icon("mirror")),
        h("button", { class: "icon", onclick: () => editor.turn("flip"), title: "Flip (Y)" }, icon("flip")),
        h("button", { class: "icon", onclick: () => editor.turn("rotateCW"), title: "Rotate (Z)" }, icon("rotateCW")),
        h("button", { class: "icon", onclick: () => editor.turn("rotateCCW"), title: "Rotate back (Shift+Z)" }, icon("rotateCCW")),
      );

    if (["brush", "eraser", "rect", "fill", "picker"].includes(tool)) {
      const canvas = h("canvas", { class: "brush-preview" });
      panel.append(h("h2", {}, "Brush"), h("div", { class: "brush-row" }, canvas, h("div", { class: "brush-info" }, this.brushText())), turnButtons());
      this.drawBrushPreview(canvas);
    } else if (tool === "select") {
      panel.append(
        h("h2", {}, "Selection"),
        h(
          "label",
          { class: "check" },
          h("input", { type: "checkbox", checked: editor.options.allLayers, onchange: (e) => editor.setOption("allLayers", e.target.checked) }),
          "All layers + objects",
        ),
        h(
          "div",
          { class: "row" },
          h("button", { onclick: () => editor.tools.copySelection(false) }, "Copy"),
          h("button", { onclick: () => editor.tools.copySelection(true) }, "Cut"),
          h("button", { onclick: () => editor.tools.paste() }, "Paste"),
          h("button", { onclick: () => editor.tools.deleteSelection() }, "Delete"),
        ),
        turnButtons(),
      );
    } else if (tool === "object" || tool === "objectEraser") {
      const types = editor.project.objectTypes();
      panel.append(
        h("h2", {}, "Objects"),
        h(
          "div",
          { class: "object-types" },
          ...types.map((type) => {
            const button = h("button", { class: type === editor.objectType ? "active" : "", onclick: () => ((editor.objectType = type), this.refreshToolPanel(), editor.render()) });
            const icon = h("canvas", { width: 32, height: 32 });
            this.drawObjectIcon(icon, type);
            button.append(icon, h("span", {}, type));
            return button;
          }),
        ),
        h("p", { class: "muted" }, tool === "object" ? "Click places, drag paints one per grid cell. Right-drag deletes. To move objects, use Select (M)." : "Click or drag over objects to delete them."),
      );
    } else if (tool === "objectSelect") {
      panel.append(
        h("h2", {}, "Select objects"),
        h("p", { class: "muted" }, "Click an object, or drag a box around several. Drag a selected object to move them all; Alt+drag moves a copy. To add objects, use the Brush (B)."),
        h(
          "div",
          { class: "row" },
          h("button", { onclick: () => editor.tools.copyObjects(false) }, "Copy"),
          h("button", { onclick: () => editor.tools.copyObjects(true) }, "Cut"),
          h("button", { onclick: () => editor.tools.pasteObjects() }, "Paste"),
          h("button", { onclick: () => editor.deleteSelectedObjects() }, "Delete"),
        ),
      );
    } else if (tool === "shape") {
      const kinds = [
        ["polyline", "One-way line"],
        ["polygon", "Solid polygon"],
        ["rect", "Solid rectangle"],
      ];
      panel.append(
        h("h2", {}, "Collision shapes"),
        h(
          "div",
          { class: "row" },
          ...kinds.map(([kind, label]) =>
            h("button", { class: editor.shapeKind === kind ? "active" : "", onclick: () => ((editor.shapeKind = kind), editor.tools.cancel(), this.refreshToolPanel()) }, label),
          ),
        ),
      );
    }
  }

  brushText() {
    const brush = this.editor.brush;
    if (brush.w === 1 && brush.h === 1) return describeTile(brush.layers[0].tiles[0]);
    return `${brush.w}×${brush.h} tiles`;
  }

  refreshBrush() {
    const canvas = document.querySelector("#tool-panel .brush-preview");
    if (canvas) {
      this.drawBrushPreview(canvas);
      document.querySelector("#tool-panel .brush-info").textContent = this.brushText();
    }
    this.drawPalette();
  }

  drawBrushPreview(canvas) {
    const editor = this.editor;
    const layer = editor.currentLayer();
    const brush = editor.brush;
    const size = editor.project.tileSize;
    const zoom = Math.max(1, Math.min(4, Math.floor(128 / (Math.max(brush.w, brush.h) * size))));
    canvas.width = brush.w * size * zoom;
    canvas.height = brush.h * size * zoom;
    const ctx = canvas.getContext("2d");
    ctx.imageSmoothingEnabled = false;
    if (!layer) return;
    const texture = editor.renderer.layerTexture(layer);
    for (let j = 0; j < brush.h; ++j)
      for (let i = 0; i < brush.w; ++i) {
        const value = brush.layers[0].tiles[j * brush.w + i];
        if (value) drawTile(ctx, texture.img, texture.columns, texture.rows, value, i * size + size / 2, j * size + size / 2, size, zoom, 0, 0);
      }
  }

  drawObjectIcon(canvas, type) {
    const sprite = this.editor.project.objectSprite(type);
    const ctx = canvas.getContext("2d");
    ctx.imageSmoothingEnabled = false;
    ctx.clearRect(0, 0, canvas.width, canvas.height);
    const preview = objectPreview({ type });
    if (preview) {
      // The game's picture of it, without anything only the editor shows.
      const { body, img, ox, oy } = preview;
      const scale = Math.min(canvas.width / body.w, canvas.height / body.h, 2);
      ctx.drawImage(img, ox + body.x, oy + body.y, body.w, body.h, (canvas.width - body.w * scale) / 2, (canvas.height - body.h * scale) / 2, body.w * scale, body.h * scale);
      return;
    }
    const zone = this.editor.project.objectZone(type);
    if (zone) {
      // A zone has no picture: show its shape.
      const scale = Math.min((canvas.width - 4) / zone.w, (canvas.height - 4) / zone.h);
      const w = zone.w * scale;
      const zh = zone.h * scale;
      ctx.fillStyle = "rgba(60, 200, 230, 0.35)";
      ctx.strokeStyle = "rgba(20, 110, 140, 0.95)";
      ctx.fillRect((canvas.width - w) / 2, (canvas.height - zh) / 2, w, zh);
      ctx.strokeRect((canvas.width - w) / 2 + 0.5, (canvas.height - zh) / 2 + 0.5, w - 1, zh - 1);
      return;
    }
    if (!sprite || !ready(sprite.img)) {
      ctx.fillStyle = "#f0f";
      ctx.fillRect(8, 8, 16, 16);
      return;
    }
    const scale = Math.min(canvas.width / sprite.w, canvas.height / sprite.h, 2);
    const w = sprite.w * scale;
    const h2 = sprite.h * scale;
    ctx.drawImage(sprite.img, sprite.sx, sprite.sy, sprite.w, sprite.h, (canvas.width - w) / 2, (canvas.height - h2) / 2, w, h2);
  }

  // ------------------------------------------------------------ palette

  paletteLayer() {
    return this.editor.currentTileLayer();
  }

  // Objects, shapes and panning don't use the tile palette, and image layers
  // have no tiles; give the inspector the room (unless tile behaviors are
  // being edited).
  updatePaletteVisibility() {
    const tileTool = !["shape", "hand"].includes(this.editor.tool);
    $("palette-panel").hidden = !this.paletteLayer() || (!tileTool && !this.editBehaviors);
  }

  refreshPalette() {
    const editor = this.editor;
    const layer = this.paletteLayer();
    this.updatePaletteVisibility();
    $("palette-title").textContent = layer ? `${layer.tileset} / ${editor.project.resolveTheme(layer, editor.level) || "?"}` : "Tiles";
    $("palette-zoom").value = String(this.paletteZoom);
    $("palette-behaviors").checked = this.editBehaviors;
    this.drawPalette();
    this.refreshInspector();
  }

  paletteTileset() {
    const layer = this.paletteLayer();
    return layer ? this.editor.project.tileset(layer.tileset) : null;
  }

  drawPalette() {
    const editor = this.editor;
    const canvas = $("palette");
    const layer = this.paletteLayer();
    const tileset = this.paletteTileset();
    const ctx = canvas.getContext("2d");
    if (!layer || !tileset) {
      canvas.width = canvas.height = 1;
      return;
    }
    const size = editor.project.tileSize;
    const z = this.paletteZoom;
    const [cols, rows] = tileset.size;
    canvas.width = cols * size * z;
    canvas.height = rows * size * z;
    ctx.imageSmoothingEnabled = false;
    ctx.fillStyle = "#2a2a30";
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    // checkerboard so transparent tiles read as empty
    ctx.fillStyle = "#33333a";
    for (let r = 0; r < rows * 2; ++r) for (let c = 0; c < cols * 2; ++c) if ((r + c) % 2) ctx.fillRect((c * size * z) / 2, (r * size * z) / 2, (size * z) / 2, (size * z) / 2);
    const texture = editor.renderer.layerTexture(layer);
    if (texture.img && ready(texture.img)) ctx.drawImage(texture.img, 0, 0, cols * size, rows * size, 0, 0, canvas.width, canvas.height);

    if (this.editBehaviors || $("palette-behaviors").checked) this.drawBehaviors(ctx, layer.tileset, cols, rows, size, z);

    ctx.strokeStyle = "rgba(255,255,255,0.08)";
    ctx.lineWidth = 1;
    ctx.beginPath();
    for (let c = 1; c < cols; ++c) ctx.moveTo(c * size * z + 0.5, 0), ctx.lineTo(c * size * z + 0.5, canvas.height);
    for (let r = 1; r < rows; ++r) ctx.moveTo(0, r * size * z + 0.5), ctx.lineTo(canvas.width, r * size * z + 0.5);
    ctx.stroke();

    const sel = this.paletteSelection;
    if (sel) {
      ctx.lineWidth = 2;
      ctx.strokeStyle = "#000";
      ctx.strokeRect(sel.c * size * z + 1, sel.r * size * z + 1, sel.w * size * z - 2, sel.h * size * z - 2);
      ctx.strokeStyle = "#ffd84a";
      ctx.setLineDash([4, 3]);
      ctx.strokeRect(sel.c * size * z + 1, sel.r * size * z + 1, sel.w * size * z - 2, sel.h * size * z - 2);
      ctx.setLineDash([]);
    }
  }

  drawBehaviors(ctx, tilesetName, cols, rows, size, z) {
    const project = this.editor.project;
    const s = size * z;
    for (let index = 0; index < cols * rows; ++index) {
      const b = project.behavior(tilesetName, index);
      if (b.kind === "none") continue;
      const x = (index % cols) * s;
      const y = Math.floor(index / cols) * s;
      if (b.kind === "solid") {
        ctx.fillStyle = "rgba(255,60,60,0.45)";
        ctx.fillRect(x, y, s, s);
      } else if (b.kind === "semisolid") {
        ctx.fillStyle = "rgba(80,255,120,0.9)";
        ctx.fillRect(x, y, s, Math.max(2, z));
      } else {
        const [x0, y0, x1, y1] = b.line;
        ctx.beginPath();
        ctx.moveTo(x + x0 * z, y + y0 * z);
        ctx.lineTo(x + x1 * z, y + y1 * z);
        if (b.solid || b.ceiling) {
          const edge = b.ceiling ? y : y + s;
          ctx.lineTo(x + Math.max(x0, x1) * z, edge);
          ctx.lineTo(x + Math.min(x0, x1) * z, edge);
          ctx.closePath();
          ctx.fillStyle = "rgba(255,150,40,0.5)";
          ctx.fill();
        } else {
          ctx.strokeStyle = "rgba(80,255,120,0.95)";
          ctx.lineWidth = Math.max(2, z);
          ctx.stroke();
        }
      }
    }
  }

  bindPalette() {
    const canvas = $("palette");
    const cell = (e) => {
      const tileset = this.paletteTileset();
      const s = this.editor.project.tileSize * this.paletteZoom;
      const rect = canvas.getBoundingClientRect();
      const c = Math.floor((e.clientX - rect.left) / s);
      const r = Math.floor((e.clientY - rect.top) / s);
      return { c: Math.max(0, Math.min(tileset.size[0] - 1, c)), r: Math.max(0, Math.min(tileset.size[1] - 1, r)) };
    };
    canvas.addEventListener("pointerdown", (e) => {
      if (!this.paletteTileset() || e.button !== 0) return;
      canvas.setPointerCapture(e.pointerId);
      const at = cell(e);
      this.paletteDrag = at;
      this.paletteSelection = { ...at, w: 1, h: 1 };
      this.drawPalette();
    });
    canvas.addEventListener("pointermove", (e) => {
      if (!this.paletteTileset()) return;
      const at = cell(e);
      const tileset = this.paletteTileset();
      const index = at.r * tileset.size[0] + at.c;
      const b = this.editor.project.behavior(this.paletteLayer().tileset, index);
      canvas.title = `#${index}${b.kind !== "none" ? ` · ${b.kind}${b.kind === "surface" ? ` [${b.line}]${b.ceiling ? " ceiling" : b.solid ? " solid" : ""}` : ""}` : ""}`;
      if (!this.paletteDrag) return;
      const a = this.paletteDrag;
      this.paletteSelection = { c: Math.min(a.c, at.c), r: Math.min(a.r, at.r), w: Math.abs(a.c - at.c) + 1, h: Math.abs(a.r - at.r) + 1 };
      this.drawPalette();
    });
    canvas.addEventListener("pointerup", () => {
      if (!this.paletteDrag) return;
      this.paletteDrag = null;
      this.pickFromPalette();
    });
    $("palette-zoom").onchange = (e) => {
      this.paletteZoom = Number(e.target.value);
      this.drawPalette();
    };
    $("palette-behaviors").onchange = (e) => {
      this.editBehaviors = e.target.checked;
      this.drawPalette();
      this.refreshInspector();
    };
  }

  pickFromPalette() {
    const sel = this.paletteSelection;
    const tileset = this.paletteTileset();
    if (!sel || !tileset) return;
    const tiles = new Uint32Array(sel.w * sel.h);
    for (let j = 0; j < sel.h; ++j) for (let i = 0; i < sel.w; ++i) tiles[j * sel.w + i] = makeTile((sel.r + j) * tileset.size[0] + sel.c + i);
    this.editor.setBrush(makeStamp(sel.w, sel.h, tiles), { fromPalette: true });
    this.refreshInspector();
  }

  // ---------------------------------------------------------- inspector

  refreshInspector() {
    const editor = this.editor;
    const box = $("inspector");
    box.replaceChildren();
    if (!editor.level) return;
    if (this.editBehaviors && this.paletteLayer()) return this.behaviorInspector(box);
    if (editor.mode === "objects" && editor.selectedObject && editor.level.layerOf(editor.selectedObject)) return this.objectInspector(box);
    if (editor.mode === "objects" && editor.selectedObjects.length > 1) {
      box.append(h("h2", {}, "Objects"), h("p", { class: "muted" }, `${editor.selectedObjects.length} objects selected. Select one to edit its fields.`));
      return;
    }
    if (editor.tool === "shape" && editor.selectedShape !== null && editor.level.shapes[editor.selectedShape]) return this.shapeInspector(box);
    if (editor.selection) {
      const s = editor.selection;
      box.append(h("h2", {}, "Selection"), h("p", { class: "muted" }, `${s.w}×${s.h} tiles at ${s.c}, ${s.r}`));
    }
  }

  behaviorInspector(box) {
    const editor = this.editor;
    const layer = this.paletteLayer();
    const tileset = this.paletteTileset();
    const sel = this.paletteSelection;
    if (!layer || !tileset || !sel) return;
    box.append(h("h2", {}, "Tile behavior"));
    const indices = [];
    for (let j = 0; j < sel.h; ++j) for (let i = 0; i < sel.w; ++i) indices.push((sel.r + j) * tileset.size[0] + sel.c + i);
    const first = editor.project.behavior(layer.tileset, indices[0]);
    const mixed = indices.some((i) => JSON.stringify(editor.project.behavior(layer.tileset, i)) !== JSON.stringify(first));
    const apply = (behavior) => {
      editor.editProject(() => {
        for (const i of indices) editor.project.setBehavior(layer.tileset, i, behavior);
      });
      this.refreshInspector();
    };
    box.append(
      h("p", { class: "muted" }, indices.length === 1 ? `Tile #${indices[0]} of ${layer.tileset}` : `${indices.length} tiles of ${layer.tileset}${mixed ? " (mixed)" : ""}`),
    );
    const kinds = [
      ["none", "None"],
      ["solid", "Solid"],
      ["semisolid", "Semisolid"],
      ["slope", "Slope (one-way)"],
      ["solidSlope", "Solid slope"],
      ["ceilingSlope", "Ceiling slope"],
    ];
    const slopeKind = (b) => (b.ceiling ? "ceilingSlope" : b.solid ? "solidSlope" : "slope");
    const surface = (line, kind) => ({ kind: "surface", line, solid: kind === "solidSlope", ceiling: kind === "ceilingSlope" });
    const current = first.kind === "surface" ? slopeKind(first) : first.kind;
    const line = first.kind === "surface" ? first.line : [0, 16, 16, 0];
    box.append(
      h(
        "div",
        { class: "row wrap" },
        ...kinds.map(([kind, label]) =>
          h(
            "button",
            {
              class: !mixed && current === kind ? "active" : "",
              onclick: () => {
                if (kind === "slope" || kind === "solidSlope" || kind === "ceilingSlope") apply(surface(line, kind));
                else apply({ kind });
              },
            },
            label,
          ),
        ),
      ),
    );
    if (first.kind !== "surface" || mixed) return;

    // Slope line editor: drag on the zoomed tile to draw the line.
    const size = editor.project.tileSize;
    const zoom = 12;
    const canvas = h("canvas", { class: "slope-editor", width: size * zoom, height: size * zoom });
    const draw = (l) => {
      const ctx = canvas.getContext("2d");
      ctx.imageSmoothingEnabled = false;
      ctx.fillStyle = "#2a2a30";
      ctx.fillRect(0, 0, canvas.width, canvas.height);
      const texture = editor.renderer.layerTexture(layer);
      if (texture.img && ready(texture.img)) drawTile(ctx, texture.img, texture.columns, texture.rows, makeTile(indices[0]), size / 2, size / 2, size, zoom, 0, 0);
      ctx.setTransform(1, 0, 0, 1, 0, 0);
      ctx.strokeStyle = "rgba(255,255,255,0.12)";
      ctx.beginPath();
      for (let k = 1; k < size; ++k) ctx.moveTo(k * zoom + 0.5, 0), ctx.lineTo(k * zoom + 0.5, canvas.height), ctx.moveTo(0, k * zoom + 0.5), ctx.lineTo(canvas.width, k * zoom + 0.5);
      ctx.stroke();
      const [x0, y0, x1, y1] = l;
      if (first.solid || first.ceiling) {
        const edge = first.ceiling ? 0 : canvas.height;
        ctx.beginPath();
        ctx.moveTo(x0 * zoom, y0 * zoom);
        ctx.lineTo(x1 * zoom, y1 * zoom);
        ctx.lineTo(Math.max(x0, x1) * zoom, edge);
        ctx.lineTo(Math.min(x0, x1) * zoom, edge);
        ctx.closePath();
        ctx.fillStyle = "rgba(255,150,40,0.45)";
        ctx.fill();
      }
      ctx.strokeStyle = "#50ff78";
      ctx.lineWidth = 3;
      ctx.beginPath();
      ctx.moveTo(x0 * zoom, y0 * zoom);
      ctx.lineTo(x1 * zoom, y1 * zoom);
      ctx.stroke();
      ctx.fillStyle = "#fff";
      for (const [x, y] of [
        [x0, y0],
        [x1, y1],
      ])
        ctx.fillRect(x * zoom - 4, y * zoom - 4, 8, 8);
    };
    draw(line);
    let start = null;
    const point = (e) => {
      const rect = canvas.getBoundingClientRect();
      const k = (v, extent) => Math.max(0, Math.min(size, Math.round(((v / extent) * canvas.width) / zoom)));
      return [k(e.clientX - rect.left, rect.width), k(e.clientY - rect.top, rect.height)];
    };
    let draft = line;
    canvas.addEventListener("pointerdown", (e) => {
      canvas.setPointerCapture(e.pointerId);
      start = point(e);
    });
    canvas.addEventListener("pointermove", (e) => {
      if (!start) return;
      const end = point(e);
      draft = [...start, ...end];
      draw(draft);
    });
    canvas.addEventListener("pointerup", () => {
      if (!start) return;
      start = null;
      if (draft[0] === draft[2]) {
        this.toast("A surface can't be vertical", "error");
        draw(line);
        return;
      }
      apply(surface(draft, current));
    });
    box.append(
      canvas,
      h("p", { class: "muted mono" }, `[${line.join(", ")}]`),
      h(
        "div",
        { class: "row wrap" },
        ...SLOPE_PRESETS.map((preset) => h("button", { onclick: () => apply(surface(preset.line, current)) }, preset.label)),
      ),
    );
  }

  objectInspector(box) {
    const editor = this.editor;
    const object = editor.selectedObject;
    const layer = editor.level.layerOf(object);
    const change = (fn) => {
      editor.begin();
      fn(object);
      editor.mark();
      editor.commit();
      this.refreshInspector();
    };
    const moveTo = (name) => {
      const target = editor.level.objectLayers().find((l) => l.name === name);
      if (!target || target === layer) return;
      editor.begin();
      editor.level.removeObject(object);
      target.objects.push(object);
      editor.mark();
      editor.commit();
      this.refreshLayers();
      this.refreshInspector();
    };
    const { type, x, y, depth, ...rest } = object;
    // The type's own fields get a control each; anything else stays in the box below.
    const fields = editor.project.objectFields(type);
    for (const field of fields) delete rest[field.name];
    const restText = Object.keys(rest).length ? JSON.stringify(rest, null, 2) : "";
    // Only a value that differs from the default is written to the level.
    const setField = (field, value) =>
      change((o) => {
        if (value === field.default || value === "" || value === null) delete o[field.name];
        else o[field.name] = value;
      });
    const fieldControl = (field) => {
      const value = object[field.name] ?? field.default;
      if (field.options)
        return h(
          "select",
          { onchange: (e) => setField(field, e.target.value) },
          // (A value the type no longer offers still shows, so it can be changed.)
          ...[...new Set([...field.options, value])].map((option) => h("option", { value: option, selected: option === value }, option)),
        );
      if (typeof field.default === "boolean") return h("input", { type: "checkbox", checked: !!value, onchange: (e) => setField(field, e.target.checked) });
      if (typeof field.default === "number")
        return h("input", { type: "number", value: value ?? "", onchange: (e) => setField(field, e.target.value === "" ? null : Number(e.target.value)) });
      return h("input", { type: "text", value: value ?? "", onchange: (e) => setField(field, e.target.value) });
    };
    box.append(
      h("h2", {}, "Object"),
      h(
        "label",
        {},
        "Type",
        h(
          "select",
          { onchange: (e) => change((o) => (o.type = e.target.value)) },
          ...[...new Set([type, ...editor.project.objectTypes()])].map((t) => h("option", { value: t, selected: t === type }, t)),
        ),
      ),
      h(
        "div",
        { class: "row" },
        h("label", {}, "X", h("input", { type: "number", value: x, onchange: (e) => change((o) => (o.x = Number(e.target.value) || 0)) })),
        h("label", {}, "Y", h("input", { type: "number", value: y, onchange: (e) => change((o) => (o.y = Number(e.target.value) || 0)) })),
      ),
      h(
        "label",
        {},
        "Layer",
        h(
          "select",
          { onchange: (e) => moveTo(e.target.value) },
          ...editor.level.objectLayers().map((l) => h("option", { value: l.name, selected: l === layer }, l.name)),
        ),
      ),
      h(
        "label",
        {},
        "Depth",
        h(
          "input",
          {
            type: "number",
            value: depth ?? "",
            placeholder: String(layer.depth),
            onchange: (e) =>
              change((o) => {
                if (e.target.value === "") delete o.depth;
                else o.depth = Math.round(Number(e.target.value));
              }),
          },
        ),
      ),
      ...fields.map((field) =>
        typeof field.default === "boolean" && !field.options ? h("label", { class: "check" }, fieldControl(field), field.name) : h("label", {}, field.name, fieldControl(field)),
      ),
      h(
        "label",
        {},
        "Other properties (JSON)",
        h("textarea", {
          rows: 4,
          value: restText,
          onchange: (e) => {
            let parsed = {};
            try {
              parsed = e.target.value.trim() ? JSON.parse(e.target.value) : {};
              if (typeof parsed !== "object" || Array.isArray(parsed)) throw new Error("must be a JSON object");
            } catch (error) {
              this.toast(`Extra properties: ${error.message}`, "error");
              return;
            }
            change((o) => {
              const kept = ["type", "x", "y", "depth", ...fields.map((field) => field.name)];
              for (const key of Object.keys(o)) if (!kept.includes(key)) delete o[key];
              Object.assign(o, parsed);
            });
          },
        }),
      ),
      h("button", { class: "danger", onclick: () => editor.deleteSelectedObjects() }, "Delete object"),
    );
  }

  shapeInspector(box) {
    const editor = this.editor;
    const shape = editor.level.shapes[editor.selectedShape];
    const names = { polyline: "One-way line", polygon: "Solid polygon", rect: "Solid rectangle" };
    box.append(
      h("h2", {}, names[shape.kind] || shape.kind),
      h("p", { class: "muted mono" }, shape.kind === "rect" ? `at ${shape.position.join(", ")} size ${shape.size.join(" × ")}` : shape.points.map((p) => `(${p.join(", ")})`).join(" ")),
      h("button", { class: "danger", onclick: () => editor.deleteSelectedShape() }, "Delete shape"),
    );
  }

  // ------------------------------------------------------------ dialogs

  // The application's window is being closed with unsaved changes.
  closeDialog() {
    const editor = this.editor;
    const close = () => window.editorAppClose?.();
    this.dialog("Unsaved changes", h("p", {}, `'${editor.levelName}' has changes that aren't saved.`), [
      ["Cancel", null],
      ["Close without saving", close, "danger"],
      [
        "Save and close",
        async () => {
          await editor.save();
          if (editor.isDirty()) return false;
          close();
        },
        "primary",
      ],
    ]);
  }

  dialog(title, body, buttons) {
    const dialog = $("dialog");
    dialog.replaceChildren(
      h("h2", {}, title),
      body,
      h(
        "div",
        { class: "row end" },
        ...buttons.map(([label, action, cls]) =>
          h(
            "button",
            {
              class: cls || "",
              onclick: async () => {
                try {
                  if ((await action?.()) !== false) dialog.close();
                } catch (error) {
                  this.toast(error.message, "error");
                }
              },
            },
            label,
          ),
        ),
      ),
    );
    dialog.showModal();
  }

  allThemes() {
    const project = this.editor.project;
    return [...new Set(project.tilesetNames().flatMap((n) => project.themes(n)))];
  }

  newLevelDialog() {
    const editor = this.editor;
    const project = editor.project;
    const name = h("input", { placeholder: "level2", pattern: "[A-Za-z0-9_-]+" });
    const columns = h("input", { type: "number", value: 96, min: 16 });
    const rows = h("input", { type: "number", value: 28, min: 14 });
    const tileset = h("select", {}, ...project.tilesetNames().map((n) => h("option", { value: n }, n)));
    const theme = h("select", {}, ...this.allThemes().map((t) => h("option", { value: t }, t)));
    this.dialog(
      "New level",
      h(
        "div",
        { class: "form" },
        h("label", {}, "Name", name),
        h("div", { class: "row" }, h("label", {}, "Width (tiles)", columns), h("label", {}, "Height (tiles)", rows)),
        h("label", {}, "First layer's tileset", tileset),
        h("label", {}, "Theme", theme),
      ),
      [
        ["Cancel"],
        [
          "Create",
          () =>
            editor.newLevel({
              name: name.value.trim(),
              columns: Math.max(1, Math.round(Number(columns.value))),
              rows: Math.max(1, Math.round(Number(rows.value))),
              tileset: tileset.value,
              theme: theme.value,
            }),
          "primary",
        ],
      ],
    );
    name.focus();
  }

  async levelDialog() {
    const editor = this.editor;
    const level = editor.level;
    if (!level) return;
    const columns = h("input", { type: "number", value: level.columns, min: 1 });
    const rows = h("input", { type: "number", value: level.rows, min: 1 });
    let anchor = [0, 1];
    const anchorGrid = h("div", { class: "anchor-grid" });
    const drawAnchor = () => {
      anchorGrid.replaceChildren(
        ...[0, 0.5, 1].flatMap((ay) =>
          [0, 0.5, 1].map((ax) =>
            h("button", { class: anchor[0] === ax && anchor[1] === ay ? "active" : "", onclick: (e) => (e.preventDefault(), (anchor = [ax, ay]), drawAnchor()) }, "■"),
          ),
        ),
      );
    };
    drawAnchor();
    const theme = h(
      "select",
      {},
      h("option", { value: "" }, "—"),
      ...this.allThemes().map((t) => h("option", { value: t, selected: level.theme === t }, t)),
    );
    const songs = editor.project.songNames();
    const music = h(
      "select",
      { onchange: () => stopPreview() },
      h("option", { value: "" }, "—"),
      ...[...new Set([...(level.music ? [level.music] : []), ...songs])].map((s) => h("option", { value: s, selected: level.music === s }, s)),
    );
    let preview = null;
    const previewButton = h("button", { class: "icon", title: "Listen", onclick: (e) => (e.preventDefault(), togglePreview()) }, icon("play", 16));
    const stopPreview = () => {
      preview?.pause();
      preview = null;
      previewButton.classList.remove("active");
    };
    const togglePreview = () => {
      if (preview) return stopPreview();
      const file = editor.project.songFile(music.value);
      if (!file) return;
      preview = new Audio(`/assets/${file}`);
      preview.loop = true;
      preview.play().catch((error) => (this.toast(error.message, "error"), stopPreview()));
      previewButton.classList.add("active");
    };
    $("dialog").addEventListener("close", stopPreview, { once: true });
    const time = h("input", { type: "number", min: 0, step: 10, value: level.time || 0, title: "0 = none" });
    const color = h("input", { type: "color", value: (level.background.color || "#000000").slice(0, 7) });
    this.dialog(
      editor.levelName,
      h(
        "div",
        { class: "form" },
        h("div", { class: "row" }, h("label", {}, "Width (tiles)", columns), h("label", {}, "Height (tiles)", rows), h("label", {}, "Anchor", anchorGrid)),
        h("label", {}, "Theme", theme),
        h("div", { class: "row" }, h("label", { class: "grow" }, "Music", h("div", { class: "row" }, music, previewButton)), h("label", {}, "Time", time)),
        h("label", {}, "Background color", color),
      ),
      [
        ["Cancel"],
        [
          "Apply",
          () => {
            const c = Math.max(1, Math.round(Number(columns.value)));
            const r = Math.max(1, Math.round(Number(rows.value)));
            editor.begin();
            if (c !== level.columns || r !== level.rows) {
              level.resize(c, r, anchor, editor.project.tileSize);
              editor.selection = null;
            }
            level.theme = theme.value;
            level.music = music.value;
            level.time = Math.max(0, Math.round(Number(time.value) || 0));
            const alpha = (level.background.color || "").length === 9 ? level.background.color.slice(7) : "";
            level.background.color = color.value + alpha;
            editor.mark();
            editor.commit();
            editor.renderer.invalidateAll();
            this.refreshAll();
            editor.render();
          },
          "primary",
        ],
      ],
    );
  }

  helpDialog() {
    this.dialog(
      "Shortcuts",
      h(
        "table",
        { class: "shortcuts" },
        ...SHORTCUTS.map(([what, keys]) => h("tr", {}, h("th", {}, what), h("td", {}, keys))),
      ),
      [["Close", null, "primary"]],
    );
  }
}
