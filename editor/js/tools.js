// The tools that act on the level view. Each gets pointer events in world
// coordinates ({ x, y, c, r, button, shift, alt, ctrl }) from main.js.

import { cloneStamp, makeStamp, stampIsEmpty } from "./stamp.js";
import { shapeHandles } from "./renderer.js";

// `on`: the kinds of layer a tool works on. On an object layer the brush
// places and moves objects and the eraser deletes them.
export const TOOLS = {
  brush: { key: "B", label: "Brush", on: ["tiles", "objects"] },
  eraser: { key: "E", label: "Eraser", on: ["tiles", "objects"] },
  rect: { key: "R", label: "Rectangle", on: ["tiles"] },
  fill: { key: "F", label: "Fill", on: ["tiles"] },
  picker: { key: "I", label: "Picker", on: ["tiles"] },
  select: { key: "M", label: "Select", on: ["tiles"] },
  shape: { key: "P", label: "Shapes", on: ["tiles", "objects", "image", null] },
  hand: { key: "H", label: "Pan", on: ["tiles", "objects", "image", null] },
};

const rectFrom = (a, b) => ({
  c: Math.min(a.c, b.c),
  r: Math.min(a.r, b.r),
  w: Math.abs(a.c - b.c) + 1,
  h: Math.abs(a.r - b.r) + 1,
});

const inRect = (rect, c, r) => rect && c >= rect.c && r >= rect.r && c < rect.c + rect.w && r < rect.r + rect.h;

// Cells on the line between two cells (so fast drags don't leave gaps).
function* cellsBetween(c0, r0, c1, r1) {
  const dc = Math.abs(c1 - c0);
  const dr = Math.abs(r1 - r0);
  const sc = c0 < c1 ? 1 : -1;
  const sr = r0 < r1 ? 1 : -1;
  let err = dc - dr;
  for (;;) {
    yield [c0, r0];
    if (c0 === c1 && r0 === r1) return;
    const e2 = 2 * err;
    if (e2 > -dr) {
      err -= dr;
      c0 += sc;
    }
    if (e2 < dc) {
      err += dc;
      r0 += sr;
    }
  }
}

function distanceToSegment(px, py, [ax, ay], [bx, by]) {
  const dx = bx - ax;
  const dy = by - ay;
  const length2 = dx * dx + dy * dy;
  const t = length2 ? Math.max(0, Math.min(1, ((px - ax) * dx + (py - ay) * dy) / length2)) : 0;
  return Math.hypot(px - (ax + t * dx), py - (ay + t * dy));
}

function pointInPolygon(px, py, points) {
  let inside = false;
  for (let i = 0, j = points.length - 1; i < points.length; j = i++) {
    const [xi, yi] = points[i];
    const [xj, yj] = points[j];
    if (yi > py !== yj > py && px < ((xj - xi) * (py - yi)) / (yj - yi) + xi) inside = !inside;
  }
  return inside;
}

export class Tools {
  constructor(editor) {
    this.editor = editor;
    this.drag = null;
    this.draft = null; // shape being drawn
  }

  get size() {
    return this.editor.project.tileSize;
  }

  // ------------------------------------------------------------ painting

  // Paints a stamp with its top-left at (c, r). Empty cells are skipped.
  paintStamp(stamp, c, r, { objects = false } = {}) {
    const editor = this.editor;
    for (const part of stamp.layers) {
      const layer = editor.stampTarget(part);
      if (!layer || layer.locked) continue;
      for (let j = 0; j < stamp.h; ++j)
        for (let i = 0; i < stamp.w; ++i) {
          const value = part.tiles[j * stamp.w + i];
          if (value) editor.setTile(layer, c + i, r + j, value);
        }
    }
    if (objects)
      for (const { __layer, ...object } of stamp.objects) {
        // Back into the layer it came from, if it's still there.
        const named = editor.level.objectLayers().find((l) => l.name === __layer && !l.locked);
        const layer = named || editor.objectTargetLayer();
        if (!layer) continue;
        layer.objects.push({ ...structuredClone(object), x: object.x + c * this.size, y: object.y + r * this.size });
        editor.mark();
      }
  }

  // Fills a rectangle with the brush repeated from the rectangle's corner.
  fillRect(rect, erase) {
    const editor = this.editor;
    const layer = editor.editableLayer();
    if (!layer) return;
    const brush = editor.brush.layers[0];
    const { w, h } = editor.brush;
    for (let j = 0; j < rect.h; ++j)
      for (let i = 0; i < rect.w; ++i)
        editor.setTile(layer, rect.c + i, rect.r + j, erase ? 0 : brush.tiles[(j % h) * w + (i % w)]);
  }

  floodFill(c, r, erase) {
    const editor = this.editor;
    const layer = editor.editableLayer();
    if (!layer || !layer.inside(c, r)) return;
    const target = layer.at(c, r);
    const brush = editor.brush.layers[0];
    const { w, h } = editor.brush;
    const valueAt = (cc, rr) => {
      if (erase) return 0;
      const i = (((cc - c) % w) + w) % w;
      const j = (((rr - r) % h) + h) % h;
      return brush.tiles[j * w + i];
    };
    if (w === 1 && h === 1 && valueAt(c, r) === target) return;
    const seen = new Uint8Array(layer.columns * layer.rows);
    const stack = [[c, r]];
    let count = 0;
    while (stack.length) {
      const [cc, rr] = stack.pop();
      if (!layer.inside(cc, rr)) continue;
      const k = rr * layer.columns + cc;
      if (seen[k] || layer.tiles[k] !== target) continue;
      seen[k] = 1;
      ++count;
      stack.push([cc + 1, rr], [cc - 1, rr], [cc, rr + 1], [cc, rr - 1]);
    }
    for (let k = 0; k < seen.length; ++k)
      if (seen[k]) editor.setTile(layer, k % layer.columns, Math.floor(k / layer.columns), valueAt(k % layer.columns, Math.floor(k / layer.columns)));
    editor.status(`Filled ${count} tiles`);
  }

  // Tiles (and, for all layers, objects) inside a tile rectangle.
  extract(rect, allLayers) {
    const editor = this.editor;
    const size = this.size;
    const take = (layer) => {
      const tiles = new Uint32Array(rect.w * rect.h);
      for (let j = 0; j < rect.h; ++j) for (let i = 0; i < rect.w; ++i) tiles[j * rect.w + i] = layer.at(rect.c + i, rect.r + j);
      return tiles;
    };
    if (!allLayers) {
      const layer = editor.currentTileLayer();
      return makeStamp(rect.w, rect.h, layer ? take(layer) : new Uint32Array(rect.w * rect.h));
    }
    const stamp = {
      w: rect.w,
      h: rect.h,
      layers: editor.tileLayers().filter((l) => l.visible).map((l) => ({ name: l.name, tiles: take(l) })),
      objects: [],
    };
    for (const { object, layer } of this.objectsIn(rect))
      stamp.objects.push({ ...structuredClone(object), x: object.x - rect.c * size, y: object.y - rect.r * size, __layer: layer.name });
    return stamp;
  }

  // Objects of visible object layers inside a tile rectangle: [{ object, layer }].
  objectsIn(rect) {
    const size = this.size;
    const inside = (o) => o.x >= rect.c * size && o.y >= rect.r * size && o.x < (rect.c + rect.w) * size && o.y < (rect.r + rect.h) * size;
    return this.editor.level
      .objectLayers()
      .filter((l) => l.visible)
      .flatMap((layer) => layer.objects.filter(inside).map((object) => ({ object, layer })));
  }

  clearRect(rect, allLayers) {
    const editor = this.editor;
    const layers = allLayers ? editor.tileLayers().filter((l) => l.visible) : [editor.currentTileLayer()];
    for (const layer of layers) {
      if (!layer || layer.locked) continue;
      for (let j = 0; j < rect.h; ++j) for (let i = 0; i < rect.w; ++i) editor.setTile(layer, rect.c + i, rect.r + j, 0);
    }
    if (allLayers) {
      const doomed = this.objectsIn(rect).filter(({ layer }) => !layer.locked);
      for (const { object } of doomed) editor.level.removeObject(object);
      if (doomed.length) {
        editor.selectedObject = null;
        editor.mark();
      }
    }
  }

  // ------------------------------------------------------- selection ops

  liftSelection(copy) {
    const editor = this.editor;
    const rect = editor.selection;
    if (!rect || editor.floating) return;
    editor.begin();
    const stamp = this.extract(rect, editor.options.allLayers);
    if (!copy) this.clearRect(rect, editor.options.allLayers);
    editor.floating = { stamp, c: rect.c, r: rect.r };
    // The floating stamp has its own outline; the selection comes back where it's dropped.
    editor.selection = null;
    editor.mark();
  }

  dropFloating() {
    const editor = this.editor;
    const floating = editor.floating;
    if (!floating) return;
    editor.begin();
    this.paintStamp(floating.stamp, floating.c, floating.r, { objects: true });
    editor.selection = { c: floating.c, r: floating.r, w: floating.stamp.w, h: floating.stamp.h };
    editor.floating = null;
    editor.mark();
    editor.commit();
  }

  copySelection(cut) {
    const editor = this.editor;
    if (editor.floating) {
      editor.clipboard = cloneStamp(editor.floating.stamp);
      if (cut) {
        editor.floating = null;
        editor.selection = null;
        editor.mark();
        editor.commit();
      }
    } else if (editor.selection) {
      editor.clipboard = this.extract(editor.selection, editor.options.allLayers);
      if (cut) {
        editor.begin();
        this.clearRect(editor.selection, editor.options.allLayers);
        editor.commit();
      }
    } else return false;
    editor.saveClipboard();
    const { w, h } = editor.clipboard;
    editor.status(`${cut ? "Cut" : "Copied"} ${w}x${h}${editor.clipboard.layers.length > 1 ? ` on ${editor.clipboard.layers.length} layers` : ""}`);
    return true;
  }

  paste() {
    const editor = this.editor;
    if (!editor.clipboard || stampIsEmpty(editor.clipboard)) return;
    this.dropFloating();
    editor.begin();
    const hover = editor.hover || { c: 0, r: 0 };
    editor.floating = { stamp: cloneStamp(editor.clipboard), c: hover.c, r: hover.r };
    editor.selection = null;
    editor.mark();
    editor.setTool("select");
  }

  deleteSelection() {
    const editor = this.editor;
    if (editor.floating) {
      editor.floating = null;
      editor.mark();
      editor.commit();
      return;
    }
    if (!editor.selection) return;
    editor.begin();
    this.clearRect(editor.selection, editor.options.allLayers);
    editor.commit();
  }

  // ------------------------------------------------------------ pointer

  down(p) {
    const editor = this.editor;
    const tool = editor.activeTool;

    if (tool === "brush" || tool === "eraser") {
      if (tool === "brush" && p.alt) {
        this.drag = { mode: "pick", start: p };
        return;
      }
      const erase = tool === "eraser" || p.button === 2;
      if (!editor.editableLayer()) return;
      editor.begin();
      // The eraser tool clears single tiles; right-dragging the brush clears its footprint.
      const footprint = tool === "eraser" ? { w: 1, h: 1 } : { w: editor.brush.w, h: editor.brush.h };
      this.drag = { mode: erase ? "erase" : "paint", origin: p, last: p, painted: new Set(), ...footprint };
      this.paintAlong(p);
    } else if (tool === "rect") {
      if (!editor.editableLayer()) return;
      this.drag = { mode: "rect", start: p, erase: p.button === 2 };
    } else if (tool === "fill") {
      editor.begin();
      this.floodFill(p.c, p.r, p.button === 2);
      editor.commit();
    } else if (tool === "picker") {
      this.drag = { mode: "pick", start: p };
    } else if (tool === "select") {
      this.selectDown(p);
    } else if (tool === "object") {
      this.objectDown(p);
    } else if (tool === "objectEraser") {
      editor.begin();
      this.drag = { mode: "objectErase" };
      this.eraseObjectAt(p);
    } else if (tool === "shape") {
      this.shapeDown(p);
    }
  }

  move(p) {
    const drag = this.drag;
    if (!drag) return;
    const editor = this.editor;
    if (drag.mode === "paint" || drag.mode === "erase") {
      this.paintAlong(p);
    } else if (drag.mode === "floating") {
      editor.floating.c = drag.startC + (p.c - drag.start.c);
      editor.floating.r = drag.startR + (p.r - drag.start.r);
    } else if (drag.mode === "marquee") {
      editor.selection = rectFrom(drag.start, p);
      if (p.c !== drag.start.c || p.r !== drag.start.r) drag.moved = true;
    } else if (drag.mode === "object") {
      const object = drag.object;
      const x = editor.snap(p.x - drag.dx, p.shift);
      const y = editor.snap(p.y - drag.dy, p.shift);
      if (object && (object.x !== x || object.y !== y)) {
        object.x = x;
        object.y = y;
        editor.mark();
      }
    } else if (drag.mode === "objectErase") {
      this.eraseObjectAt(p);
    } else if (drag.mode === "vertex" || drag.mode === "shape") {
      this.shapeDrag(p);
    }
    drag.current = p;
  }

  up(p) {
    const drag = this.drag;
    this.drag = null;
    if (!drag) return;
    const editor = this.editor;
    drag.current = p;
    if (drag.mode === "paint" || drag.mode === "erase") editor.commit();
    else if (drag.mode === "objectErase") {
      editor.commit();
      editor.ui.refreshLayers();
    } else if (drag.mode === "rect") {
      editor.begin();
      this.fillRect(rectFrom(drag.start, p), drag.erase);
      editor.commit();
    } else if (drag.mode === "pick") {
      const rect = rectFrom(drag.start, p);
      const layer = editor.currentTileLayer();
      if (!layer) return;
      const stamp = this.extract(rect, false);
      editor.setBrush(stamp);
      if (editor.tool === "picker") editor.setTool("brush");
    } else if (drag.mode === "marquee") {
      // A click without dragging clears the selection; any drag selects.
      const clicked = drag.start.c === p.c && drag.start.r === p.r && !drag.moved;
      editor.selection = clicked ? null : rectFrom(drag.start, p);
      editor.ui.refreshInspector();
    } else if (drag.mode === "object" || drag.mode === "vertex" || drag.mode === "shape" || drag.mode === "rectShape") {
      if (drag.mode === "rectShape") this.finishRectShape(drag, p);
      editor.commit();
      editor.ui.refreshInspector();
    }
  }

  paintAlong(p) {
    const editor = this.editor;
    const drag = this.drag;
    const brush = editor.brush;
    const erase = drag.mode === "erase";
    const { w, h } = drag;
    const layer = editor.editableLayer();
    if (!layer) return;
    for (const [c, r] of cellsBetween(drag.last.c, drag.last.r, p.c, p.r)) {
      // Multi-tile brushes step by their own size from where the drag began,
      // so dragging lays the pattern out without overlaps.
      const sc = drag.origin.c + Math.floor((c - drag.origin.c) / w) * w;
      const sr = drag.origin.r + Math.floor((r - drag.origin.r) / h) * h;
      const key = `${sc},${sr}`;
      if (drag.painted.has(key)) continue;
      drag.painted.add(key);
      if (erase) {
        for (let j = 0; j < h; ++j) for (let i = 0; i < w; ++i) editor.setTile(layer, sc + i, sr + j, 0);
      } else this.paintStamp({ ...brush, objects: [] }, sc, sr);
    }
    drag.last = p;
  }

  // ------------------------------------------------------------- select

  selectDown(p) {
    const editor = this.editor;
    const floatingRect = editor.floating && { c: editor.floating.c, r: editor.floating.r, w: editor.floating.stamp.w, h: editor.floating.stamp.h };
    if (p.button === 2) {
      this.dropFloating();
      editor.selection = null;
      return;
    }
    if (floatingRect && inRect(floatingRect, p.c, p.r)) {
      this.drag = { mode: "floating", start: p, startC: editor.floating.c, startR: editor.floating.r };
      return;
    }
    if (editor.floating) this.dropFloating();
    if (editor.selection && inRect(editor.selection, p.c, p.r)) {
      this.liftSelection(p.alt);
      this.drag = { mode: "floating", start: p, startC: editor.floating.c, startR: editor.floating.r };
      return;
    }
    editor.selection = null;
    this.drag = { mode: "marquee", start: p };
  }

  // ------------------------------------------------------------- objects

  // The front-most object under (x, y) on the active object layer (or, with
  // no object layer active, any visible unlocked one): { object, layer } or null.
  objectAt(x, y) {
    const editor = this.editor;
    const active = editor.currentLayer()?.kind === "objects" ? editor.currentLayer() : null;
    const candidates = [];
    editor.level.layers.forEach((layer, li) => {
      if (layer.kind !== "objects" || !layer.visible || layer.locked || (active && layer !== active)) return;
      layer.objects.forEach((object, oi) => candidates.push({ object, layer, depth: object.depth ?? layer.depth, order: li * 100000 + oi }));
    });
    // Lowest depth draws last, so it's on top; then later in the list.
    candidates.sort((a, b) => a.depth - b.depth || b.order - a.order);
    for (const hit of candidates) {
      const box = editor.renderer.objectBounds(hit.object);
      if (x >= box.x && y >= box.y && x < box.x + box.w && y < box.y + box.h) return hit;
    }
    return null;
  }

  // Object eraser: deletes whatever object the pointer passes over.
  eraseObjectAt(p) {
    const editor = this.editor;
    const hit = this.objectAt(p.x, p.y);
    if (!hit) return;
    editor.level.removeObject(hit.object);
    if (editor.selectedObject === hit.object) editor.selectedObject = null;
    editor.mark();
  }

  objectDown(p) {
    const editor = this.editor;
    const hit = this.objectAt(p.x, p.y);
    if (p.button === 2) {
      if (hit) {
        editor.begin();
        editor.level.removeObject(hit.object);
        editor.selectedObject = null;
        editor.mark();
        editor.commit();
        editor.ui.refreshInspector();
        editor.ui.refreshLayers();
      }
      return;
    }
    if (hit) {
      let object = hit.object;
      editor.begin();
      if (p.alt) {
        // Alt-drag duplicates, into the same layer.
        object = structuredClone(object);
        hit.layer.objects.push(object);
        editor.mark();
      }
      editor.selectedObject = object;
      this.drag = { mode: "object", object, dx: p.x - object.x, dy: p.y - object.y };
      editor.ui.refreshInspector();
      return;
    }
    if (!editor.objectType) {
      editor.status("Pick an object type in the sidebar first");
      return;
    }
    editor.begin();
    const layer = editor.objectTargetLayer({ create: true });
    if (!layer) return editor.cancel();
    const object = { type: editor.objectType, x: editor.snap(p.x, p.shift, true), y: editor.snap(p.y, p.shift, true) };
    layer.objects.push(object);
    editor.selectedObject = object;
    editor.mark();
    this.drag = { mode: "object", object, dx: p.x - object.x, dy: p.y - object.y };
    editor.ui.refreshInspector();
    editor.ui.refreshLayers();
  }

  // -------------------------------------------------------------- shapes

  shapeAt(x, y, S) {
    const shapes = this.editor.level.shapes;
    const reach = 5 / S;
    for (let i = shapes.length - 1; i >= 0; --i) {
      const handles = shapeHandles(shapes[i]);
      for (let h = 0; h < handles.length; ++h)
        if (Math.hypot(handles[h][0] - x, handles[h][1] - y) <= reach) return { index: i, handle: h };
    }
    for (let i = shapes.length - 1; i >= 0; --i) {
      const shape = shapes[i];
      if (shape.kind === "rect") {
        const [sx, sy] = shape.position;
        const [w, h] = shape.size;
        if (x >= sx && y >= sy && x <= sx + w && y <= sy + h) return { index: i, handle: -1 };
      } else {
        const points = shape.points;
        if (shape.kind === "polygon" && pointInPolygon(x, y, points)) return { index: i, handle: -1 };
        const count = shape.kind === "polygon" ? points.length : points.length - 1;
        for (let k = 0; k < count; ++k)
          if (distanceToSegment(x, y, points[k], points[(k + 1) % points.length]) <= reach) return { index: i, handle: -1 };
      }
    }
    return null;
  }

  shapeDown(p) {
    const editor = this.editor;
    const S = editor.renderer.scale;
    const x = editor.snap(p.x, p.shift, false, true);
    const y = editor.snap(p.y, p.shift, false, true);

    if (this.draft) {
      if (p.button === 2) return this.finishDraft();
      const last = this.draft.points[this.draft.points.length - 1];
      if (last[0] === x && last[1] === y) return this.finishDraft(); // clicked the same point twice
      this.draft.points.push([x, y]);
      return;
    }

    const hit = this.shapeAt(p.x, p.y, S);
    if (p.button === 2) {
      if (hit) {
        editor.begin();
        editor.level.shapes.splice(hit.index, 1);
        editor.selectedShape = null;
        editor.mark();
        editor.commit();
        editor.ui.refreshInspector();
      }
      return;
    }
    if (hit) {
      editor.selectedShape = hit.index;
      editor.begin();
      const shape = editor.level.shapes[hit.index];
      this.drag = {
        mode: hit.handle >= 0 ? "vertex" : "shape",
        index: hit.index,
        handle: hit.handle,
        start: [x, y],
        original: structuredClone(shape),
      };
      editor.ui.refreshInspector();
      return;
    }
    editor.selectedShape = null;
    if (editor.shapeKind === "rect") this.drag = { mode: "rectShape", start: [x, y] };
    else this.draft = { kind: editor.shapeKind, points: [[x, y]] };
    editor.ui.refreshInspector();
  }

  shapeDrag(p) {
    const editor = this.editor;
    const drag = this.drag;
    const shape = editor.level.shapes[drag.index];
    if (!shape) return;
    const x = editor.snap(p.x, p.shift, false, true);
    const y = editor.snap(p.y, p.shift, false, true);
    const dx = x - drag.start[0];
    const dy = y - drag.start[1];
    const original = drag.original;
    if (drag.mode === "shape") {
      if (shape.kind === "rect") shape.position = [original.position[0] + dx, original.position[1] + dy];
      else shape.points = original.points.map(([px, py]) => [px + dx, py + dy]);
    } else if (shape.kind === "rect") {
      // Drag a corner; the opposite corner stays.
      const corners = shapeHandles(original);
      const opposite = corners[(drag.handle + 2) % 4];
      const moved = [corners[drag.handle][0] + dx, corners[drag.handle][1] + dy];
      shape.position = [Math.min(opposite[0], moved[0]), Math.min(opposite[1], moved[1])];
      shape.size = [Math.abs(opposite[0] - moved[0]), Math.abs(opposite[1] - moved[1])];
    } else {
      shape.points[drag.handle] = [original.points[drag.handle][0] + dx, original.points[drag.handle][1] + dy];
    }
    editor.mark();
  }

  finishRectShape(drag, p) {
    const editor = this.editor;
    const x = editor.snap(p.x, p.shift, false, true);
    const y = editor.snap(p.y, p.shift, false, true);
    const [sx, sy] = drag.start;
    const w = Math.abs(x - sx);
    const h = Math.abs(y - sy);
    if (w === 0 || h === 0) return;
    editor.begin();
    editor.level.shapes.push({ kind: "rect", position: [Math.min(x, sx), Math.min(y, sy)], size: [w, h] });
    editor.selectedShape = editor.level.shapes.length - 1;
    editor.mark();
  }

  finishDraft() {
    const editor = this.editor;
    const draft = this.draft;
    this.draft = null;
    if (!draft) return;
    const needed = draft.kind === "polygon" ? 3 : 2;
    if (draft.points.length < needed) {
      editor.status(`A ${draft.kind} needs at least ${needed} points`);
      return;
    }
    editor.begin();
    editor.level.shapes.push({ kind: draft.kind, points: draft.points });
    editor.selectedShape = editor.level.shapes.length - 1;
    editor.mark();
    editor.commit();
    editor.ui.refreshInspector();
  }

  // Tool keys that aren't global shortcuts. Returns true if handled.
  key(event) {
    const editor = this.editor;
    if (editor.tool === "shape") {
      if (event.key === "Enter" && this.draft) return this.finishDraft(), true;
      if (event.key === "Escape" && this.draft) return (this.draft = null), true;
      if (event.key === "Backspace" && this.draft) {
        this.draft.points.pop();
        if (!this.draft.points.length) this.draft = null;
        return true;
      }
    }
    return false;
  }

  cancel() {
    this.drag = null;
    this.draft = null;
  }

  // ------------------------------------------------------------- overlay

  drawOverlay(ctx, { world, S, ox, oy, size, renderer }) {
    const editor = this.editor;
    const hover = editor.hover;
    const tool = editor.activeTool;
    const drag = this.drag;
    const outline = (rect, color, dashed = false) => {
      world();
      ctx.lineWidth = 1 / S;
      ctx.setLineDash(dashed ? [4 / S, 3 / S] : []);
      ctx.strokeStyle = "rgba(0,0,0,0.8)";
      ctx.strokeRect(rect.c * size, rect.r * size, rect.w * size, rect.h * size);
      ctx.setLineDash(dashed ? [4 / S, 3 / S] : []);
      ctx.lineDashOffset = dashed ? 4 / S : 0;
      ctx.strokeStyle = color;
      ctx.strokeRect(rect.c * size, rect.r * size, rect.w * size, rect.h * size);
      ctx.setLineDash([]);
      ctx.lineDashOffset = 0;
    };

    if (editor.floating) {
      const f = editor.floating;
      renderer.drawStamp(f.stamp, f.c, f.r, 0.9, S, ox, oy);
      outline({ c: f.c, r: f.r, w: f.stamp.w, h: f.stamp.h }, "#ffd84a", true);
    }
    if (editor.selection) outline(editor.selection, "#ffffff", true);

    if (!hover) return;
    const brush = editor.brush;
    if (tool === "brush" && !(drag && drag.mode === "pick") && !(hover.alt && !drag)) {
      let c = hover.c;
      let r = hover.r;
      if (drag && drag.mode === "paint") {
        c = drag.origin.c + Math.floor((c - drag.origin.c) / brush.w) * brush.w;
        r = drag.origin.r + Math.floor((r - drag.origin.r) / brush.h) * brush.h;
      }
      if (!drag || drag.mode === "paint") renderer.drawStamp({ ...brush, objects: [] }, c, r, 0.6, S, ox, oy);
      outline({ c, r, w: brush.w, h: brush.h }, drag && drag.mode === "erase" ? "#ff5050" : "#ffffff");
    } else if (tool === "eraser") {
      outline({ c: hover.c, r: hover.r, w: 1, h: 1 }, "#ff5050");
    } else if (tool === "rect") {
      if (drag && drag.mode === "rect") {
        const rect = rectFrom(drag.start, hover);
        if (!drag.erase) {
          const preview = { w: rect.w, h: rect.h, layers: [{ name: null, tiles: new Uint32Array(rect.w * rect.h) }], objects: [] };
          for (let j = 0; j < rect.h; ++j)
            for (let i = 0; i < rect.w; ++i) preview.layers[0].tiles[j * rect.w + i] = brush.layers[0].tiles[(j % brush.h) * brush.w + (i % brush.w)];
          renderer.drawStamp(preview, rect.c, rect.r, 0.6, S, ox, oy);
        }
        outline(rect, drag.erase ? "#ff5050" : "#ffffff");
      } else outline({ c: hover.c, r: hover.r, w: 1, h: 1 }, "#ffffff");
    } else if (tool === "fill") {
      outline({ c: hover.c, r: hover.r, w: 1, h: 1 }, "#7fd7ff");
    } else if (tool === "picker" || (tool === "brush" && (drag?.mode === "pick" || hover.alt))) {
      outline(drag && drag.mode === "pick" ? rectFrom(drag.start, hover) : { c: hover.c, r: hover.r, w: 1, h: 1 }, "#7fd7ff");
    } else if (tool === "select" && drag && drag.mode === "marquee") {
      // marquee already drawn via editor.selection
    } else if (tool === "object" && !drag && editor.objectType && !this.objectAt(hover.x, hover.y)) {
      const ghost = { type: editor.objectType, x: editor.snap(hover.x, hover.shift, true), y: editor.snap(hover.y, hover.shift, true) };
      ctx.globalAlpha = 0.55;
      renderer.drawObject(ghost, world, false);
      ctx.globalAlpha = 1;
    } else if (tool === "objectEraser") {
      const hit = this.objectAt(hover.x, hover.y);
      if (hit) {
        const box = renderer.objectBounds(hit.object);
        world();
        ctx.lineWidth = 2 / S;
        ctx.strokeStyle = "#ff5050";
        ctx.strokeRect(box.x, box.y, box.w, box.h);
      }
    } else if (tool === "shape") {
      world();
      const x = editor.snap(hover.x, hover.shift, false, true);
      const y = editor.snap(hover.y, hover.shift, false, true);
      ctx.lineWidth = 1.5 / S;
      ctx.strokeStyle = "#ffffff";
      if (this.draft) {
        ctx.beginPath();
        this.draft.points.forEach(([px, py], i) => (i ? ctx.lineTo(px, py) : ctx.moveTo(px, py)));
        ctx.lineTo(x, y);
        if (this.draft.kind === "polygon") ctx.closePath();
        ctx.stroke();
      } else if (drag && drag.mode === "rectShape") {
        ctx.strokeRect(Math.min(x, drag.start[0]), Math.min(y, drag.start[1]), Math.abs(x - drag.start[0]), Math.abs(y - drag.start[1]));
      }
      const r = 2.5 / S;
      ctx.fillStyle = "#ffffff";
      ctx.fillRect(x - r, y - r, 2 * r, 2 * r);
    }
  }
}
