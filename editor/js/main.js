// The level editor: state, undo, input, load / save. See editor/README.md.

import { api } from "./api.js";
import { buildTileCollision } from "./collision.js";
import { formatJSON } from "./format.js";
import { ImageLayer, Layer, Level, ObjectLayer } from "./level.js";
import { Project, objectPreview, refreshImages, setImageLoadHandler } from "./project.js";
import { Renderer } from "./renderer.js";
import { singleTileStamp, transformStamp } from "./stamp.js";
import { makeTile, describeTile } from "./tiles.js";
import { TOOLS, Tools } from "./tools.js";
import { UI } from "./ui.js";

const ZOOMS = [0.25, 0.5, 1, 2, 3, 4, 5, 6, 8, 10, 12, 16];
const UNDO_LIMIT = 300;
const LIVE_SAVE_DELAY = 300;

const validGridSize = (size) => Number.isSafeInteger(size) && size > 0;

// The tool picked the first time a kind of layer is selected.
const DEFAULT_TOOL = { tiles: "brush", objects: "brush", image: "hand" };

class Editor {
  constructor() {
    this.project = null;
    this.level = null;
    this.levelName = "";
    this.tool = "brush";
    this.activeLayer = 0;
    this.brush = singleTileStamp(makeTile(0));
    this.clipboard = null;
    this.selection = null; // { c, r, w, h }
    this.floating = null; // { stamp, c, r }
    this.selectedObjects = []; // on the active object layer
    this.objectClipboard = null; // [{ ...object, x, y relative to the group's corner }]
    this.selectedShape = null;
    this.objectType = null;
    this.shapeKind = "polyline";
    this.view = { x: 0, y: 0, zoom: 2 };
    this.hover = null;
    const { snap, snapX, snapY, ...savedOptions } = JSON.parse(localStorage.getItem("editor.options") || "{}");
    const gridSize = validGridSize(snap) ? snap : 16;
    this.options = {
      grid: true,
      collision: false,
      dimOthers: false,
      allLayers: false,
      live: false,
      ...savedOptions,
      snapX: validGridSize(snapX) ? snapX : gridSize,
      snapY: validGridSize(snapY) ? snapY : gridSize,
    };
    this.history = { undo: [], redo: [] };
    this.pending = null;
    this.changed = false;
    this.version = 0;
    this.savedVersion = 0;
    this.versionCounter = 0;
    this.savedProject = "";
    this.collisionCache = null;
    this.saveTimer = null;
    this.saving = null;

    this.canvas = document.getElementById("view");
    this.renderer = new Renderer(this, this.canvas);
    this.tools = new Tools(this);
    this.ui = new UI(this);
    try {
      const saved = JSON.parse(localStorage.getItem("editor.clipboard") || "null");
      if (saved) this.clipboard = { ...saved, layers: saved.layers.map((l) => ({ name: l.name, tiles: Uint32Array.from(l.tiles) })) };
    } catch {
      this.clipboard = null;
    }
  }

  // The selected object when exactly one is selected (what the inspector edits).
  get selectedObject() {
    return this.selectedObjects.length === 1 ? this.selectedObjects[0] : null;
  }

  set selectedObject(object) {
    this.selectedObjects = object ? [object] : [];
  }

  // ------------------------------------------------------------ startup

  async start() {
    setImageLoadHandler((what) => {
      // (An object's picture arriving only concerns objects.)
      if (what.startsWith("{")) {
        this.render();
        if (this.mode === "objects") this.ui.refreshToolPanel();
        return;
      }
      this.renderer.invalidateAll();
      this.render();
      this.ui.drawPalette();
      this.ui.refreshBrush();
      if (this.mode === "objects") this.ui.refreshToolPanel();
    });
    this.project = new Project(await api.loadProject());
    this.savedProject = JSON.stringify(this.project.data);
    try {
      const { tilesets } = await api.tilesets();
      const changes = await this.project.syncTilesets(tilesets);
      if (changes.length) this.ui.toast(`project.json: ${changes.join(", ")}. Save to keep.`, "info", 8000);
    } catch (error) {
      this.ui.toast(`Couldn't check tilesets: ${error.message}`, "error");
    }
    this.project.setObjects((await api.objects()).objects);
    // Ask for each type's picture now, so they're there when first needed.
    for (const type of this.project.objectTypes()) objectPreview({ type });
    this.objectType = this.project.objectTypes()[0] || null;

    this.bindInput();
    const levels = await this.ui.refreshLevelList();
    const wanted = decodeURIComponent(location.hash.slice(1)) || localStorage.getItem("editor.lastLevel");
    const name = levels.includes(wanted) ? wanted : levels[0];
    if (name) await this.openLevel(name, { force: true });
    else this.ui.newLevelDialog();
    this.ui.refreshAll();
    this.render();

    window.addEventListener("beforeunload", (e) => {
      if (this.isDirty()) e.preventDefault();
    });
    // In the editor application (editor/app) closing the window doesn't ask
    // that question, so the application calls this instead when there are
    // unsaved changes (it's kept told by ui.updateTitle).
    window.editorConfirmClose = () => this.ui.closeDialog();
    // Tileset PNGs edited elsewhere show up when you come back to the editor.
    window.addEventListener("focus", () => refreshImages());
  }

  // ------------------------------------------------------------- levels

  async openLevel(name, { force = false } = {}) {
    if (!force && this.isDirty() && !confirm(`Discard unsaved changes to '${this.levelName}'?`)) {
      this.ui.refreshLevelList(this.levelName);
      return;
    }
    try {
      const level = Level.fromJSON(await api.loadLevel(name));
      this.setLevel(level, name);
    } catch (error) {
      this.ui.toast(`Couldn't open '${name}': ${error.message}`, "error", 8000);
      this.ui.refreshLevelList(this.levelName);
    }
  }

  setLevel(level, name) {
    this.level = level;
    this.levelName = name;
    this.activeLayer = Math.max(0, level.layers.findIndex((l) => l.collides));
    this.selection = null;
    this.floating = null;
    this.selectedObject = null;
    this.selectedShape = null;
    this.tools.cancel();
    this.history = { undo: [], redo: [] };
    this.pending = null;
    this.version = this.savedVersion = ++this.versionCounter;
    this.collisionCache = null;
    location.hash = encodeURIComponent(name);
    localStorage.setItem("editor.lastLevel", name);
    const savedView = JSON.parse(localStorage.getItem(`editor.view.${name}`) || "null");
    if (savedView) this.view = savedView;
    else this.fitView();
    this.ui.refreshLevelList(name);
    this.ui.refreshAll();
    this.render();
  }

  async newLevel({ name, columns, rows, tileset, theme }) {
    if (!/^[A-Za-z0-9_-]+$/.test(name)) throw new Error("Level names are letters, digits, - and _");
    const { levels } = await api.levels();
    if (levels.includes(name)) throw new Error(`There's already a level '${name}'`);
    if (this.isDirty() && !confirm(`Discard unsaved changes to '${this.levelName}'?`)) return false;
    const level = Level.create({ columns, rows, theme, tileset });
    await api.saveLevel(name, formatJSON(level.toJSON()));
    this.setLevel(level, name);
    this.ui.toast(`Created levels/${name}.json`);
  }

  isDirty() {
    return this.version !== this.savedVersion || this.projectDirty();
  }

  projectDirty() {
    return !!this.project && JSON.stringify(this.project.data) !== this.savedProject;
  }

  async save({ quiet = false } = {}) {
    if (!this.level) return;
    if (this.floating) this.tools.dropFloating();
    if (this.saving) await this.saving;
    const version = this.version;
    const run = async () => {
      if (this.projectDirty()) {
        const text = JSON.stringify(this.project.data);
        await api.saveProject(formatJSON(this.project.data));
        this.savedProject = text;
      }
      const result = await api.saveLevel(this.levelName, formatJSON(this.level.toJSON()));
      this.savedVersion = version;
      const check = result.check;
      if (check && !check.ok) this.ui.toast(`Saved, but the game can't load it: ${check.message}`, "error", 12000);
      else if (check && check.ran && check.message && !/^OK:/.test(check.message)) this.ui.toast(`Saved. The game says: ${check.message}`, "info", 8000);
      else if (!quiet) this.ui.toast(`Saved levels/${this.levelName}.json`);
    };
    this.saving = run()
      .catch((error) => this.ui.toast(`Save failed: ${error.message}`, "error", 8000))
      .finally(() => {
        this.saving = null;
        this.ui.updateTitle();
      });
    await this.saving;
  }

  scheduleLiveSave() {
    clearTimeout(this.saveTimer);
    this.saveTimer = setTimeout(() => this.save({ quiet: true }), LIVE_SAVE_DELAY);
  }

  async play(at = null) {
    if (!this.level) return;
    await this.save({ quiet: true });
    try {
      await api.play(this.levelName, at);
      this.ui.toast(at ? `Playing from ${Math.round(at.x)}, ${Math.round(at.y)}` : "Playing");
    } catch (error) {
      this.ui.toast(error.message, "error", 8000);
    }
  }

  // ------------------------------------------------------------ editing

  snapshot() {
    return {
      level: this.level.clone(),
      project: JSON.stringify(this.project.data),
      version: this.version,
      activeLayer: this.activeLayer,
      selection: this.selection && { ...this.selection },
    };
  }

  restore(snapshot, selection = null) {
    this.level = snapshot.level;
    if (snapshot.project !== JSON.stringify(this.project.data)) this.project.data = JSON.parse(snapshot.project);
    this.version = snapshot.version;
    this.activeLayer = Math.min(snapshot.activeLayer, this.level.layers.length - 1);
    this.selection = selection;
    this.floating = null;
    this.selectedObject = null;
    this.selectedShape = null;
    this.tools.cancel();
    this.collisionCache = null;
    this.renderer.invalidateAll();
    this.ui.refreshAll();
    this.render();
  }

  // Start of an edit; everything until commit() is one undo step.
  begin() {
    if (!this.pending) {
      this.pending = this.snapshot();
      this.changed = false;
    }
  }

  mark() {
    this.changed = true;
    this.collisionCache = null;
    this.render();
  }

  commit() {
    if (this.pending && this.changed) {
      this.history.undo.push(this.pending);
      if (this.history.undo.length > UNDO_LIMIT) this.history.undo.shift();
      this.history.redo = [];
      this.version = ++this.versionCounter;
      if (this.options.live) this.scheduleLiveSave();
    }
    this.pending = null;
    this.changed = false;
    this.ui.updateTitle();
  }

  // Throws away an edit in progress.
  cancel() {
    if (this.pending) this.restore(this.pending, this.pending.selection);
    this.pending = null;
    this.changed = false;
  }

  undo() {
    if (this.floating) {
      // Undoing a paste / move puts things back as they were.
      this.cancel();
      this.ui.updateTitle();
      return;
    }
    if (this.pending) this.commit();
    const previous = this.history.undo.pop();
    if (!previous) return;
    this.history.redo.push(this.snapshot());
    this.restore(previous);
    if (this.options.live) this.scheduleLiveSave();
  }

  redo() {
    if (this.floating) this.tools.dropFloating();
    const next = this.history.redo.pop();
    if (!next) return;
    this.history.undo.push(this.snapshot());
    this.restore(next);
    if (this.options.live) this.scheduleLiveSave();
  }

  setTile(layer, column, row, value) {
    if (layer.set(column, row, value)) {
      this.renderer.markTile(layer, column, row);
      this.mark();
    }
  }

  editLayer(layer, fn) {
    this.begin();
    fn(layer);
    this.renderer.invalidateLayer(layer);
    this.mark();
    this.commit();
    this.ui.refreshLayers();
    this.ui.refreshPalette();
    this.ui.refreshBrush();
  }

  editProject(fn) {
    this.begin();
    fn();
    this.mark();
    this.commit();
    this.ui.drawPalette();
  }

  // ------------------------------------------------------------- layers

  currentLayer() {
    return this.level?.layers[this.activeLayer] || null;
  }

  // The active layer if it holds tiles, else null.
  currentTileLayer() {
    const layer = this.currentLayer();
    return layer?.kind === "tiles" ? layer : null;
  }

  tileLayers() {
    return this.level.layers.filter((l) => l.kind === "tiles");
  }

  // The layer a stamp part paints onto: the active layer, or the layer it
  // was copied from (by name) for multi-layer stamps. null if there's none.
  stampTarget(part) {
    if (part.name === null) return this.currentTileLayer();
    return this.tileLayers().find((l) => l.name === part.name) || null;
  }

  editableLayer() {
    const layer = this.currentTileLayer();
    if (!layer) this.status(this.currentLayer() ? "Image layer" : "No layer to paint on");
    else if (layer.locked) this.status(`Layer '${layer.name}' is locked`);
    else if (!layer.visible) this.status(`Layer '${layer.name}' is hidden`);
    else return layer;
    return null;
  }

  setActiveLayer(index) {
    if (!this.level || index === this.activeLayer || index < 0 || index >= this.level.layers.length) return;
    this.clearSelection();
    this.activeLayer = index;
    this.refreshActiveLayer();
  }

  refreshActiveLayer() {
    // Switch to the tool last used on this kind of layer (or its default),
    // unless the current one is pan or shapes, which work everywhere.
    const kind = this.mode;
    const remembered = this.toolForKind?.[kind] || DEFAULT_TOOL[kind] || "hand";
    if (!["hand", "shape"].includes(this.tool) || !TOOLS[this.tool]?.on.includes(kind)) {
      if (remembered !== this.tool) this.setTool(remembered);
    }
    this.ui.refreshTool();
    this.ui.paletteSelection = null;
    this.ui.refreshLayers();
    this.ui.refreshToolPanel();
    this.ui.refreshPalette();
    this.render();
  }

  // Next / previous layer in the displayed (depth) order.
  stepLayer(direction) {
    const layers = this.level.layers;
    const order = layers.map((l, i) => i).sort((a, b) => layers[a].depth - layers[b].depth || a - b);
    const at = order.indexOf(this.activeLayer);
    this.setActiveLayer(order[Math.max(0, Math.min(order.length - 1, at + direction))]);
  }

  toggleLayer(index, field) {
    const layer = this.level.layers[index];
    layer[field] = !layer[field];
    this.ui.refreshLayers();
    this.render();
  }

  uniqueLayerName(base, except = null) {
    const taken = new Set(this.level.layers.filter((l) => l !== except).map((l) => l.name));
    if (!taken.has(base)) return base;
    for (let i = 2; ; ++i) if (!taken.has(`${base} ${i}`)) return `${base} ${i}`;
  }

  addLayer() {
    const current = this.currentLayer();
    const tileset = (current?.kind === "tiles" && current.tileset) || this.tileLayers()[0]?.tileset || this.project.tilesetNames()[0];
    if (!tileset) return this.ui.toast("project.json has no tilesets", "error");
    const layer = new Layer({
      name: this.uniqueLayerName("layer"),
      tileset,
      depth: current ? current.depth - 1 : 0,
      columns: this.level.columns,
      rows: this.level.rows,
    });
    this.pushLayer(layer);
  }

  // Where new objects go: the active layer if it's an object layer, else the
  // front-most visible, unlocked object layer. With `create`, makes one if
  // there's none (call between begin() and commit()).
  objectTargetLayer({ create = false } = {}) {
    const current = this.currentLayer();
    if (current?.kind === "objects") {
      if (current.locked) return this.status(`Layer '${current.name}' is locked`), null;
      return current;
    }
    const usable = this.level.objectLayers().filter((l) => l.visible && !l.locked);
    usable.sort((a, b) => a.depth - b.depth);
    if (usable.length) return usable[0];
    if (!create) return null;
    const layer = new ObjectLayer({ name: this.uniqueLayerName("objects") });
    this.level.layers.push(layer);
    return layer;
  }

  addObjectLayer() {
    const current = this.currentLayer();
    const layer = new ObjectLayer({ name: this.uniqueLayerName("objects"), depth: current ? current.depth - 1 : 0 });
    this.pushLayer(layer);
  }

  async addImageLayer() {
    const files = await this.ui.loadBgFiles();
    if (!files.length) return this.ui.toast("No images in assets/bg", "error");
    const current = this.currentLayer();
    const layer = new ImageLayer({
      name: this.uniqueLayerName("image"),
      image: files[0],
      depth: current ? current.depth + 1 : 500,
      parallax: [0.5, 0.5],
    });
    this.pushLayer(layer);
  }

  pushLayer(layer) {
    this.clearSelection();
    this.begin();
    this.level.layers.push(layer);
    this.activeLayer = this.level.layers.length - 1;
    this.mark();
    this.commit();
    this.refreshActiveLayer();
  }

  duplicateLayer() {
    const current = this.currentLayer();
    if (!current) return;
    if (this.floating) this.tools.dropFloating();
    const copy = current.clone();
    copy.name = this.uniqueLayerName(`${current.name} copy`);
    copy._cache = null;
    this.pushLayer(copy);
  }

  deleteLayer() {
    const current = this.currentLayer();
    if (!current) return;
    if (this.floating) this.tools.dropFloating();
    if (current.kind === "tiles" && current.tiles.some((v) => v) && !confirm(`Delete layer '${current.name}' and its tiles?`)) return;
    this.clearSelection();
    this.begin();
    this.level.layers.splice(this.activeLayer, 1);
    this.activeLayer = Math.max(0, Math.min(this.activeLayer, this.level.layers.length - 1));
    this.mark();
    this.commit();
    this.refreshActiveLayer();
  }

  // ------------------------------------------------------ brush / tools

  // What the active layer holds: "tiles", "objects", "image", or null.
  get mode() {
    return this.currentLayer()?.kind ?? null;
  }

  // The tool as it behaves on the active layer: on an object layer the brush
  // is "object" (place), select "objectSelect" (select / move) and the eraser
  // "objectEraser".
  get activeTool() {
    if (this.mode === "objects") {
      if (this.tool === "brush") return "object";
      if (this.tool === "select") return "objectSelect";
      if (this.tool === "eraser") return "objectEraser";
    }
    return this.tool;
  }

  setTool(tool) {
    if (!TOOLS[tool] || tool === this.tool) return;
    if (!TOOLS[tool].on.includes(this.mode)) return this.status(`${TOOLS[tool].label} isn't for ${this.mode} layers`);
    this.clearSelection();
    this.tool = tool;
    // Each kind of layer remembers its own tool.
    (this.toolForKind ??= {})[this.mode] = tool;
    this.ui.refreshTool();
    this.render();
  }

  clearSelection() {
    if (this.floating) this.tools.dropFloating();
    else if (this.pending) this.commit();
    this.tools.cancel();
    this.selection = null;
    this.selectedObjects = [];
    this.selectedShape = null;
  }

  setBrush(stamp, { fromPalette = false } = {}) {
    this.brush = stamp;
    if (!fromPalette) this.ui.paletteSelection = null;
    if (!["brush", "rect", "fill"].includes(this.tool)) this.setTool("brush");
    this.ui.refreshBrush();
    this.render();
  }

  // Mirror / flip / rotate the floating selection, the selection (lifting
  // it first), or the brush.
  turn(op) {
    if (this.tool === "select" && (this.floating || this.selection)) {
      if (!this.floating) this.tools.liftSelection(false);
      this.floating.stamp = transformStamp(this.floating.stamp, op, this.project.tileSize);
      this.mark();
    } else {
      this.brush = transformStamp(this.brush, op, this.project.tileSize);
      this.ui.paletteSelection = null;
      this.ui.refreshBrush();
      this.render();
    }
    this.ui.updateTitle();
  }

  saveClipboard() {
    const c = this.clipboard;
    if (!c) return;
    try {
      localStorage.setItem("editor.clipboard", JSON.stringify({ ...c, layers: c.layers.map((l) => ({ name: l.name, tiles: Array.from(l.tiles) })) }));
    } catch {
      // too big to keep between sessions; fine
    }
  }

  // Snaps a world coordinate. `place`: floor to the cell (placing objects);
  // otherwise round to the nearest step (moving, shape points).
  snap(value, axis, free, place = false) {
    const step = free ? 1 : this.options[axis === "x" ? "snapX" : "snapY"];
    return place ? Math.floor(value / step) * step : Math.round(value / step) * step;
  }

  deleteSelectedObjects() {
    if (!this.selectedObjects.length) return;
    this.begin();
    for (const object of this.selectedObjects) this.level.removeObject(object);
    this.selectedObjects = [];
    this.mark();
    this.commit();
    this.ui.refreshInspector();
    this.ui.refreshLayers();
  }

  deleteSelectedShape() {
    if (this.selectedShape === null) return;
    this.begin();
    this.level.shapes.splice(this.selectedShape, 1);
    this.selectedShape = null;
    this.mark();
    this.commit();
    this.ui.refreshInspector();
  }

  setOption(name, value) {
    if ((name === "snapX" || name === "snapY") && !validGridSize(value)) {
      this.ui.refreshOptions();
      return;
    }
    this.options[name] = value;
    localStorage.setItem("editor.options", JSON.stringify(this.options));
    if (name === "live" && value && this.isDirty()) this.save({ quiet: true });
    this.ui.refreshOptions();
    this.ui.drawPalette();
    this.render();
  }

  collision() {
    if (!this.collisionCache) {
      this.collisionCache = [];
      for (const layer of this.level.layers) if (layer.collides) this.collisionCache.push(...buildTileCollision(layer, this.project));
    }
    return this.collisionCache;
  }

  status(message) {
    document.getElementById("status-msg").textContent = message;
    clearTimeout(this.statusTimer);
    this.statusTimer = setTimeout(() => (document.getElementById("status-msg").textContent = ""), 4000);
  }

  // --------------------------------------------------------------- view

  render() {
    this.renderer.requestRender();
  }

  fitView() {
    if (!this.level) return;
    const size = this.project.tileSize;
    const width = this.canvas.clientWidth || 800;
    const height = this.canvas.clientHeight || 600;
    const fit = Math.min(width / this.level.widthPx(size), height / this.level.heightPx(size));
    this.view.zoom = [...ZOOMS].reverse().find((z) => z <= Math.max(fit, height / (224 * 1.05))) || ZOOMS[0];
    // Show the bottom-left, where levels usually start.
    this.view.x = -16;
    this.view.y = this.level.heightPx(size) - height / this.view.zoom + 16;
    this.saveView();
  }

  zoomAt(direction, cssX, cssY) {
    const old = this.view.zoom;
    const i = ZOOMS.findIndex((z) => z >= old);
    const next = ZOOMS[Math.max(0, Math.min(ZOOMS.length - 1, (i < 0 ? ZOOMS.length - 1 : i) + direction))];
    if (next === old) return;
    // Keep the world point under the cursor still.
    this.view.x += cssX / old - cssX / next;
    this.view.y += cssY / old - cssY / next;
    this.view.zoom = next;
    this.saveView();
    this.updateStatus();
    this.render();
  }

  saveView() {
    if (this.levelName) localStorage.setItem(`editor.view.${this.levelName}`, JSON.stringify(this.view));
  }

  updateStatus() {
    const parts = [];
    const hover = this.hover;
    if (hover && this.level) {
      parts.push(`x ${Math.floor(hover.x)}  y ${Math.floor(hover.y)}`, `tile ${hover.c}, ${hover.r}`);
      const layer = this.currentTileLayer();
      if (layer) parts.push(describeTile(layer.at(hover.c, hover.r)));
    }
    parts.push(`${Math.round(this.view.zoom * 100)}%`);
    document.getElementById("status-pos").textContent = parts.join("   ·   ");
  }

  // -------------------------------------------------------------- input

  pointerInfo(event) {
    const rect = this.canvas.getBoundingClientRect();
    const cssX = event.clientX - rect.left;
    const cssY = event.clientY - rect.top;
    const x = this.view.x + cssX / this.view.zoom;
    const y = this.view.y + cssY / this.view.zoom;
    const size = this.project.tileSize;
    return {
      x,
      y,
      c: Math.floor(x / size),
      r: Math.floor(y / size),
      cssX,
      cssY,
      button: event.button,
      shift: event.shiftKey,
      alt: event.altKey,
      ctrl: event.ctrlKey || event.metaKey,
    };
  }

  bindInput() {
    const canvas = this.canvas;
    let panning = null;
    let spaceHeld = false;

    canvas.addEventListener("contextmenu", (e) => e.preventDefault());
    canvas.addEventListener("pointerdown", (e) => {
      if (!this.level) return;
      canvas.setPointerCapture(e.pointerId);
      const p = this.pointerInfo(e);
      if (e.button === 1 || spaceHeld || this.tool === "hand") {
        panning = { x: e.clientX, y: e.clientY, view: { ...this.view } };
        canvas.classList.add("panning");
        e.preventDefault();
        return;
      }
      this.tools.down(p);
      this.updateStatus();
      this.render();
    });
    canvas.addEventListener("pointermove", (e) => {
      if (!this.level) return;
      if (panning) {
        this.view.x = panning.view.x - (e.clientX - panning.x) / this.view.zoom;
        this.view.y = panning.view.y - (e.clientY - panning.y) / this.view.zoom;
        this.render();
        return;
      }
      const p = this.pointerInfo(e);
      const moved = !this.hover || this.hover.c !== p.c || this.hover.r !== p.r || this.mode === "objects" || this.tool === "shape";
      this.hover = p;
      // Every sample the browser batched into this event, so quick strokes
      // stay continuous (tools also join successive cells with a line).
      const samples = this.tools.drag && e.getCoalescedEvents ? e.getCoalescedEvents() : [];
      for (const sample of samples) this.tools.move({ ...this.pointerInfo(sample), button: p.button });
      this.tools.move(p);
      this.updateStatus();
      if (moved || this.tools.drag) this.render();
    });
    const up = (e) => {
      if (panning) {
        panning = null;
        canvas.classList.remove("panning");
        this.saveView();
        return;
      }
      if (!this.level) return;
      this.tools.up(this.pointerInfo(e));
      this.render();
    };
    canvas.addEventListener("pointerup", up);
    canvas.addEventListener("pointercancel", up);
    canvas.addEventListener("pointerleave", () => {
      if (!this.tools.drag) {
        this.hover = null;
        this.render();
        this.updateStatus();
      }
    });
    canvas.addEventListener(
      "wheel",
      (e) => {
        if (!this.level) return;
        e.preventDefault();
        const p = this.pointerInfo(e);
        if (e.shiftKey) {
          this.view.x += (e.deltaY || e.deltaX) / this.view.zoom;
          this.saveView();
          this.render();
        } else if (!e.ctrlKey && Math.abs(e.deltaX) > Math.abs(e.deltaY)) {
          this.view.x += e.deltaX / this.view.zoom;
          this.render();
        } else this.zoomAt(e.deltaY < 0 ? 1 : -1, p.cssX, p.cssY);
      },
      { passive: false },
    );
    new ResizeObserver(() => this.render()).observe(canvas);

    window.addEventListener("keyup", (e) => {
      if (e.code === "Space") {
        spaceHeld = false;
        canvas.classList.remove("pan-ready");
      }
      if (e.key === "Alt" && this.hover) {
        this.hover.alt = false;
        this.render();
      }
    });
    window.addEventListener("keydown", (e) => {
      const typing = e.target.closest?.("input, textarea, select, dialog");
      if (typing) return;
      if (e.code === "Space") {
        spaceHeld = true;
        canvas.classList.add("pan-ready");
        e.preventDefault();
        return;
      }
      if (e.key === "Alt" && this.hover) {
        this.hover.alt = true;
        this.render();
        e.preventDefault();
      }
      if (this.handleKey(e)) {
        e.preventDefault();
        this.render();
        this.ui.updateTitle();
      }
    });

    document.getElementById("layer-add").onclick = () => this.addLayer();
    document.getElementById("layer-add-image").onclick = () => this.addImageLayer();
    document.getElementById("layer-add-objects").onclick = () => this.addObjectLayer();
    document.getElementById("layer-duplicate").onclick = () => this.duplicateLayer();
    document.getElementById("layer-delete").onclick = () => this.deleteLayer();
  }

  handleKey(e) {
    if (!this.level) return false;
    const ctrl = e.ctrlKey || e.metaKey;
    const key = e.key.toLowerCase();

    if (ctrl) {
      if (key === "z" && !e.shiftKey) return this.undo(), true;
      if ((key === "z" && e.shiftKey) || key === "y") return this.redo(), true;
      if (key === "s") return this.save(), true;
      if (this.mode === "objects") {
        if (key === "c") return this.tools.copyObjects(false), true;
        if (key === "x") return this.tools.copyObjects(true), true;
        if (key === "v") return this.tools.pasteObjects(), true;
        if (key === "a") {
          this.setTool("select");
          this.selectedObjects = this.currentLayer().locked ? [] : [...this.currentLayer().objects];
          this.ui.refreshInspector();
          return true;
        }
        if (key === "d") return this.clearSelection(), this.ui.refreshInspector(), true;
        return false;
      }
      if (key === "c") return this.tools.copySelection(false), true;
      if (key === "x") return this.tools.copySelection(true), true;
      if (key === "v") return this.tools.paste(), true;
      if (key === "a") {
        this.setTool("select");
        if (this.floating) this.clearSelection();
        this.selection = { c: 0, r: 0, w: this.level.columns, h: this.level.rows };
        this.ui.refreshInspector();
        return true;
      }
      if (key === "d") return this.clearSelection(), this.ui.refreshInspector(), true;
      return false;
    }
    if (this.tools.key(e)) return true;

    if (e.key === "F5") {
      this.play(e.shiftKey && this.hover ? { x: this.hover.x, y: this.hover.y } : null);
      return true;
    }
    if (e.key === "Escape") {
      this.clearSelection();
      this.ui.refreshInspector();
      return true;
    }
    if (e.key === "Enter" && this.floating) return this.tools.dropFloating(), true;
    if (e.key === "Delete" || e.key === "Backspace") {
      if (this.floating || this.selection) this.tools.deleteSelection();
      else if (this.mode === "objects" && this.selectedObjects.length) this.deleteSelectedObjects();
      else if (this.tool === "shape" && this.selectedShape !== null) this.deleteSelectedShape();
      else return false;
      return true;
    }
    if (e.key.startsWith("Arrow")) {
      const dx = e.key === "ArrowLeft" ? -1 : e.key === "ArrowRight" ? 1 : 0;
      const dy = e.key === "ArrowUp" ? -1 : e.key === "ArrowDown" ? 1 : 0;
      if (this.floating) {
        this.floating.c += dx;
        this.floating.r += dy;
      } else if (this.mode === "objects" && this.selectedObjects.length) {
        this.begin();
        for (const object of this.selectedObjects) {
          object.x += dx * (e.shiftKey ? this.options.snapX : 1);
          object.y += dy * (e.shiftKey ? this.options.snapY : 1);
        }
        this.mark();
        this.commit();
        this.ui.refreshInspector();
      } else {
        const step = (e.shiftKey ? 256 : 64) / Math.max(1, this.view.zoom / 2);
        this.view.x += dx * step;
        this.view.y += dy * step;
        this.saveView();
      }
      return true;
    }
    if (key === "x") return this.turn("mirror"), true;
    if (key === "y") return this.turn("flip"), true;
    if (key === "z") return this.turn(e.shiftKey ? "rotateCCW" : "rotateCW"), true;
    if (key === "g") return this.setOption("grid", !this.options.grid), true;
    if (key === "c") return this.setOption("collision", !this.options.collision), true;
    if (e.key === "[") return this.stepLayer(-1), true;
    if (e.key === "]") return this.stepLayer(1), true;
    if (e.key === "=" || e.key === "+") return this.zoomAt(1, this.canvas.clientWidth / 2, this.canvas.clientHeight / 2), true;
    if (e.key === "-") return this.zoomAt(-1, this.canvas.clientWidth / 2, this.canvas.clientHeight / 2), true;
    if (e.key === "0") return this.fitView(), this.updateStatus(), true;
    for (const [name, tool] of Object.entries(TOOLS)) if (key === tool.key.toLowerCase()) return this.setTool(name), true;
    return false;
  }
}

const editor = new Editor();
window.editor = editor; // handy from the devtools console
editor.start().catch((error) => {
  console.error(error);
  editor.ui.toast(`Editor failed to start: ${error.message}`, "error", 60000);
});

