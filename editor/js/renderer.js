// Draws the level view: background, tile layers and objects in depth order
// (like the game: higher depth is further back), then the editor overlays.

import { image, objectPreview, ready } from "./project.js";
import { ORIENTATION, isEmpty, orientationMatrix, tileIndex } from "./tiles.js";

const CHUNK = 16; // tiles per cached chunk side

// Draws one tile centered at (cx, cy) in a space where 1 unit = `scale`
// device pixels and the origin is at device (ox, oy).
export function drawTile(ctx, img, tilesetColumns, tilesetRows, value, cx, cy, size, scale, ox, oy) {
  const index = tileIndex(value);
  const [a, b, c, d] = orientationMatrix(value & ORIENTATION);
  ctx.setTransform(a * scale, c * scale, b * scale, d * scale, ox + cx * scale, oy + cy * scale);
  const h = size / 2;
  if (index >= tilesetColumns * tilesetRows || !ready(img)) {
    // Missing tile: a magenta box the size of a tile.
    ctx.fillStyle = ready(img) ? "#ff00ff" : "rgba(255,255,255,0.1)";
    ctx.fillRect(-h, -h, size, size);
    return;
  }
  const sx = (index % tilesetColumns) * size;
  const sy = Math.floor(index / tilesetColumns) * size;
  ctx.drawImage(img, sx, sy, size, size, -h, -h, size, size);
}

export class Renderer {
  constructor(editor, canvas) {
    this.editor = editor;
    this.canvas = canvas;
    this.ctx = canvas.getContext("2d");
    this.pending = false;
  }

  // ------------------------------------------------------- chunk cache

  invalidateLayer(layer) {
    layer._cache = null;
  }

  invalidateAll() {
    for (const layer of this.editor.level?.layers || []) layer._cache = null;
  }

  markTile(layer, column, row) {
    const chunk = layer._cache?.chunks.get(`${Math.floor(column / CHUNK)},${Math.floor(row / CHUNK)}`);
    if (chunk) chunk.dirty = true;
  }

  layerTexture(layer) {
    const { project, level } = this.editor;
    const theme = project.resolveTheme(layer, level);
    const tileset = project.tileset(layer.tileset);
    return {
      img: tileset && theme ? image(project.texturePath(layer.tileset, theme)) : null,
      columns: tileset?.size[0] || 0,
      rows: tileset?.size[1] || 0,
      key: `${layer.tileset}/${theme}/${tileset?.size}`,
    };
  }

  chunk(layer, cx, cy, texture) {
    if (!layer._cache || layer._cache.key !== texture.key) layer._cache = { key: texture.key, chunks: new Map() };
    const key = `${cx},${cy}`;
    let chunk = layer._cache.chunks.get(key);
    if (!chunk) {
      const size = this.editor.project.tileSize;
      const canvas = document.createElement("canvas");
      canvas.width = canvas.height = CHUNK * size;
      chunk = { canvas, dirty: true };
      layer._cache.chunks.set(key, chunk);
    }
    if (chunk.dirty && texture.img && ready(texture.img)) {
      const size = this.editor.project.tileSize;
      const ctx = chunk.canvas.getContext("2d");
      ctx.setTransform(1, 0, 0, 1, 0, 0);
      ctx.clearRect(0, 0, chunk.canvas.width, chunk.canvas.height);
      ctx.imageSmoothingEnabled = false;
      for (let r = 0; r < CHUNK; ++r)
        for (let c = 0; c < CHUNK; ++c) {
          const value = layer.at(cx * CHUNK + c, cy * CHUNK + r);
          if (isEmpty(value)) continue;
          drawTile(ctx, texture.img, texture.columns, texture.rows, value, c * size + size / 2, r * size + size / 2, size, 1, 0, 0);
        }
      chunk.dirty = false;
    }
    return chunk;
  }

  // ----------------------------------------------------------- frame

  requestRender() {
    if (this.pending) return;
    this.pending = true;
    requestAnimationFrame(() => {
      this.pending = false;
      this.render();
    });
  }

  resize() {
    const dpr = window.devicePixelRatio || 1;
    const w = Math.max(1, Math.round(this.canvas.clientWidth * dpr));
    const h = Math.max(1, Math.round(this.canvas.clientHeight * dpr));
    if (this.canvas.width !== w || this.canvas.height !== h) {
      this.canvas.width = w;
      this.canvas.height = h;
    }
  }

  // Device pixels per world pixel.
  get scale() {
    return this.editor.view.zoom * (window.devicePixelRatio || 1);
  }

  // World rectangle currently on screen.
  visibleWorld() {
    const S = this.scale;
    const { x, y } = this.editor.view;
    return { x0: x, y0: y, x1: x + this.canvas.width / S, y1: y + this.canvas.height / S };
  }

  render() {
    const editor = this.editor;
    const { ctx, canvas } = this;
    this.resize();
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.imageSmoothingEnabled = false;
    ctx.fillStyle = "#2a2433";
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    if (!editor.level) return;

    const { project, level, options } = editor;
    const size = project.tileSize;
    const S = this.scale;
    const ox = Math.round(-editor.view.x * S);
    const oy = Math.round(-editor.view.y * S);
    const world = () => ctx.setTransform(S, 0, 0, S, ox, oy);
    const W = level.widthPx(size);
    const H = level.heightPx(size);
    const visible = this.visibleWorld();

    // Level area.
    world();
    ctx.fillStyle = level.background.color || "#000";
    ctx.fillRect(0, 0, W, H);

    // Everything with a depth, back to front.
    const items = [];
    level.layers.forEach((layer, i) => {
      if (!layer.visible || layer.kind === "objects") return;
      const draw = layer.kind === "image" ? () => this.drawImageLayer(layer, i, W, H, world, visible) : () => this.drawLayer(layer, i, world, visible, S, ox, oy);
      items.push({ depth: layer.depth, order: i, draw });
    });
    level.layers.forEach((layer, li) => {
      if (layer.kind !== "objects" || !layer.visible) return;
      const dim = editor.options.dimOthers && li !== editor.activeLayer;
      layer.objects.forEach((object, i) =>
        items.push({
          depth: object.depth ?? layer.depth,
          order: li + i / 100000,
          draw: () => {
            if (dim) ctx.globalAlpha = 0.3;
            this.drawObject(object, world, editor.selectedObjects.includes(object));
          },
        }),
      );
    });
    items.sort((a, b) => b.depth - a.depth || a.order - b.order);
    for (const item of items) {
      ctx.globalAlpha = 1;
      item.draw();
    }
    ctx.globalAlpha = 1;

    if (options.grid) this.drawGrid(visible, S, ox, oy, W, H);
    world();
    ctx.lineWidth = 1 / S;
    ctx.strokeStyle = "rgba(255,255,255,0.6)";
    ctx.strokeRect(0, 0, W, H);

    if (options.collision) this.drawCollision(world, S);
    if (options.collision || editor.tool === "shape") this.drawShapes(world, S);

    editor.tools.drawOverlay(ctx, { world, S, ox, oy, size, renderer: this });
    ctx.setTransform(1, 0, 0, 1, 0, 0);
  }

  drawImageLayer(layer, index, W, H, world, visible) {
    const img = image(layer.image);
    if (!ready(img)) return;
    const { ctx, editor } = this;
    const [px, py] = layer.parallax;
    const [repeatX, repeatY] = layer.repeat;
    const iw = img.naturalWidth;
    const ih = img.naturalHeight;
    const x = layer.offset[0] + visible.x0 * px;
    const y = H - ih + layer.offset[1] - (H - visible.y1) * py;
    // Snap after applying parallax and zoom. Snapping in level pixels makes
    // a background jump backwards as the camera moves between those pixels.
    const scale = this.scale;
    const screenX = Math.round((x - visible.x0) * scale);
    const screenY = Math.round((y - visible.y0) * scale);
    const firstX = repeatX ? Math.floor(-screenX / (iw * scale)) * iw : 0;
    const firstY = repeatY ? Math.floor(-screenY / (ih * scale)) * ih : 0;
    if (editor.options.dimOthers && index !== editor.activeLayer) ctx.globalAlpha = 0.3;
    world();
    ctx.save();
    ctx.beginPath();
    ctx.rect(0, 0, W, H);
    ctx.clip();
    ctx.setTransform(scale, 0, 0, scale, screenX, screenY);
    for (let dy = firstY; screenY + dy * scale < this.canvas.height; dy += ih) {
      for (let dx = firstX; screenX + dx * scale < this.canvas.width; dx += iw) {
        ctx.drawImage(img, dx, dy);
        if (!repeatX) break;
      }
      if (!repeatY) break;
    }
    ctx.restore();
  }

  drawLayer(layer, index, world, visible, S, ox, oy) {
    const { ctx, editor } = this;
    const size = editor.project.tileSize;
    const texture = this.layerTexture(layer);
    if (editor.options.dimOthers && index !== editor.activeLayer) ctx.globalAlpha = 0.3;
    world();
    const span = CHUNK * size;
    const cx0 = Math.max(0, Math.floor(visible.x0 / span));
    const cy0 = Math.max(0, Math.floor(visible.y0 / span));
    const cx1 = Math.min(Math.ceil(layer.columns / CHUNK) - 1, Math.floor(visible.x1 / span));
    const cy1 = Math.min(Math.ceil(layer.rows / CHUNK) - 1, Math.floor(visible.y1 / span));
    for (let cy = cy0; cy <= cy1; ++cy)
      for (let cx = cx0; cx <= cx1; ++cx) ctx.drawImage(this.chunk(layer, cx, cy, texture).canvas, cx * span, cy * span);
  }

  drawObject(object, world, selected) {
    const ctx = this.ctx;
    const project = this.editor.project;
    // The game's own picture of it.
    const preview = objectPreview(object);
    world();
    const box = this.objectBounds(object);
    if (preview) {
      ctx.drawImage(preview.img, object.x - preview.ox, object.y - preview.oy);
    } else if (project.objectZone(object.type)) {
      this.drawZone(object, box);
    } else if (!project.objectTypes().includes(object.type)) {
      // A type the game doesn't have.
      ctx.fillStyle = "rgba(255,0,255,0.6)";
      ctx.fillRect(box.x, box.y, box.w, box.h);
    }
    // (Otherwise its picture is on its way.)
    if (selected) {
      ctx.lineWidth = 2 / this.scale;
      ctx.strokeStyle = "#ffd84a";
      ctx.strokeRect(box.x, box.y, box.w, box.h);
    }
  }

  // A zone (a pipe mouth, a door): its area, an arrow for the way in if it
  // has a direction, its name inside and where it leads underneath.
  drawZone(object, box) {
    const ctx = this.ctx;
    const project = this.editor.project;
    const S = this.scale;
    ctx.fillStyle = "rgba(60, 200, 230, 0.28)";
    ctx.fillRect(box.x, box.y, box.w, box.h);
    ctx.lineWidth = 1 / S;
    ctx.strokeStyle = "rgba(20, 110, 140, 0.95)";
    ctx.strokeRect(box.x + 0.5 / S, box.y + 0.5 / S, box.w - 1 / S, box.h - 1 / S);

    const cx = box.x + box.w / 2;
    const cy = box.y + box.h / 2;
    const direction = project.objectValue(object, "direction");
    const turn = { down: 0, left: Math.PI / 2, up: Math.PI, right: -Math.PI / 2 }[direction];
    if (turn !== undefined) {
      // Drawn pointing down, then turned.
      const r = Math.min(box.w, box.h) / 2 - 4;
      ctx.save();
      ctx.translate(cx, cy);
      ctx.rotate(turn);
      ctx.fillStyle = "rgba(20, 110, 140, 0.9)";
      ctx.beginPath();
      ctx.moveTo(-r * 0.3, -r);
      ctx.lineTo(r * 0.3, -r);
      ctx.lineTo(r * 0.3, 0);
      ctx.lineTo(r * 0.8, 0);
      ctx.lineTo(0, r);
      ctx.lineTo(-r * 0.8, 0);
      ctx.lineTo(-r * 0.3, 0);
      ctx.closePath();
      ctx.fill();
      ctx.restore();
    }

    // Text stays the same size on screen, whatever the zoom.
    const px = 11 / S;
    ctx.font = `600 ${px}px system-ui, sans-serif`;
    ctx.textAlign = "center";
    const label = (text, y, color) => {
      ctx.lineWidth = 3 / S;
      ctx.strokeStyle = "rgba(255, 255, 255, 0.9)";
      ctx.strokeText(text, cx, y);
      ctx.fillStyle = color;
      ctx.fillText(text, cx, y);
    };
    const name = project.objectValue(object, "name");
    const to = project.objectValue(object, "to");
    ctx.textBaseline = "middle";
    label(name || object.type, cy, name ? "#0b3c4c" : "rgba(11, 60, 76, 0.6)");
    if (to) {
      ctx.textBaseline = "top";
      label(`→ ${to}`, box.y + box.h + 2 / S, "#0b3c4c");
    }
    ctx.textAlign = "start";
    ctx.textBaseline = "alphabetic";
  }

  // World-space box an object occupies (for picking and outlines).
  objectBounds(object) {
    const preview = objectPreview(object);
    if (preview) return { x: object.x + preview.body.x, y: object.y + preview.body.y, w: preview.body.w, h: preview.body.h };
    const zone = this.editor.project.objectZone(object.type);
    if (zone) return { x: object.x, y: object.y, w: zone.w, h: zone.h };
    return { x: object.x, y: object.y, w: 16, h: 16 };
  }

  // Three weights of line: screen edges (256 x 224 px, 16 x 14 tiles), the
  // grid size chosen in the top bar, and, when that's finer than a tile, the
  // tiles themselves a little brighter. Lines closer than 6 px on screen are skipped.
  drawGrid(visible, S, ox, oy, W, H) {
    const ctx = this.ctx;
    const size = this.editor.project.tileSize;
    const { snapX, snapY } = this.editor.options;
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    const x0 = Math.max(0, visible.x0);
    const x1 = Math.min(W, visible.x1);
    const y0 = Math.max(0, visible.y0);
    const y1 = Math.min(H, visible.y1);
    ctx.lineWidth = 1;
    // "difference" keeps lines visible on light and dark backgrounds alike.
    ctx.globalCompositeOperation = "difference";
    // `covered(v, screen)`: a heavier line is already drawn at v.
    const strokeSet = (stepX, stepY, alpha, covered) => {
      const showX = stepX * S >= 6;
      const showY = stepY * S >= 6;
      if (!showX && !showY) return;
      ctx.strokeStyle = `rgba(255,255,255,${alpha})`;
      ctx.beginPath();
      if (showX) {
        for (let v = Math.ceil(x0 / stepX) * stepX; v <= x1; v += stepX) {
          if (covered(v, 256)) continue;
          const sx = Math.round(ox + v * S) + 0.5;
          ctx.moveTo(sx, oy + y0 * S);
          ctx.lineTo(sx, oy + y1 * S);
        }
      }
      if (showY) {
        for (let v = Math.ceil(y0 / stepY) * stepY; v <= y1; v += stepY) {
          if (covered(v, 224)) continue;
          const sy = Math.round(oy + v * S) + 0.5;
          ctx.moveTo(ox + x0 * S, sy);
          ctx.lineTo(ox + x1 * S, sy);
        }
      }
      ctx.stroke();
    };
    const fineX = snapX < size && size % snapX === 0;
    const fineY = snapY < size && size % snapY === 0;
    strokeSet(fineX ? snapX : 0, fineY ? snapY : 0, 0.08, (v, screen) => v % size === 0 || v % screen === 0);
    strokeSet(fineX ? size : snapX, fineY ? size : snapY, 0.16, (v, screen) => v % screen === 0);
    // Screen edges always show, whatever the zoom.
    ctx.strokeStyle = "rgba(255,255,255,0.45)";
    ctx.beginPath();
    for (let v = Math.ceil(x0 / 256) * 256; v <= x1; v += 256) {
      const sx = Math.round(ox + v * S) + 0.5;
      ctx.moveTo(sx, oy + y0 * S);
      ctx.lineTo(sx, oy + y1 * S);
    }
    for (let v = Math.ceil(y0 / 224) * 224; v <= y1; v += 224) {
      const sy = Math.round(oy + v * S) + 0.5;
      ctx.moveTo(ox + x0 * S, sy);
      ctx.lineTo(ox + x1 * S, sy);
    }
    ctx.stroke();
    ctx.globalCompositeOperation = "source-over";
  }

  drawCollision(world, S) {
    const ctx = this.ctx;
    world();
    for (const shape of this.editor.collision()) {
      if (shape.kind === "rect") {
        ctx.fillStyle = "rgba(255,60,60,0.35)";
        ctx.fillRect(shape.x, shape.y, shape.w, shape.h);
        ctx.strokeStyle = "rgba(255,90,90,0.9)";
        ctx.lineWidth = 1 / S;
        ctx.strokeRect(shape.x, shape.y, shape.w, shape.h);
      } else if (shape.kind === "polygon") {
        ctx.beginPath();
        shape.points.forEach(([x, y], i) => (i ? ctx.lineTo(x, y) : ctx.moveTo(x, y)));
        ctx.closePath();
        ctx.fillStyle = "rgba(255,150,40,0.4)";
        ctx.fill();
        ctx.strokeStyle = "rgba(255,170,60,0.95)";
        ctx.lineWidth = 1 / S;
        ctx.stroke();
      } else {
        this.strokeOneWay(shape.points, "#ffe14a", S);
      }
    }
  }

  // A one-way line, with small ticks on the side you stand on.
  strokeOneWay(points, color, S) {
    const ctx = this.ctx;
    ctx.strokeStyle = color;
    ctx.lineWidth = 2 / S;
    ctx.beginPath();
    points.forEach(([x, y], i) => (i ? ctx.lineTo(x, y) : ctx.moveTo(x, y)));
    ctx.stroke();
    ctx.lineWidth = 1 / S;
    ctx.beginPath();
    for (let i = 1; i < points.length; ++i) {
      const [ax, ay] = points[i - 1];
      const [bx, by] = points[i];
      const length = Math.hypot(bx - ax, by - ay);
      for (let t = 4; t < length; t += 8) {
        const x = ax + ((bx - ax) * t) / length;
        const y = ay + ((by - ay) * t) / length;
        ctx.moveTo(x, y);
        ctx.lineTo(x, y - 3);
      }
    }
    ctx.stroke();
  }

  drawShapes(world, S) {
    const ctx = this.ctx;
    const editor = this.editor;
    world();
    editor.level.shapes.forEach((shape, i) => {
      const selected = editor.selectedShape === i;
      const color = selected ? "#ffffff" : "rgba(80,200,255,0.95)";
      if (shape.kind === "rect") {
        ctx.fillStyle = "rgba(80,200,255,0.25)";
        ctx.fillRect(shape.position[0], shape.position[1], shape.size[0], shape.size[1]);
        ctx.strokeStyle = color;
        ctx.lineWidth = (selected ? 2 : 1) / S;
        ctx.strokeRect(shape.position[0], shape.position[1], shape.size[0], shape.size[1]);
      } else if (shape.kind === "polygon") {
        ctx.beginPath();
        shape.points.forEach(([x, y], j) => (j ? ctx.lineTo(x, y) : ctx.moveTo(x, y)));
        ctx.closePath();
        ctx.fillStyle = "rgba(80,200,255,0.25)";
        ctx.fill();
        ctx.strokeStyle = color;
        ctx.lineWidth = (selected ? 2 : 1) / S;
        ctx.stroke();
      } else {
        this.strokeOneWay(shape.points, color, S);
      }
      if (selected || editor.tool === "shape") {
        ctx.fillStyle = color;
        const r = 3 / S;
        for (const [x, y] of shapeHandles(shape)) ctx.fillRect(x - r, y - r, 2 * r, 2 * r);
      }
    });
  }

  // Draws a stamp's tiles at a tile position (column, row), straight to the view.
  drawStamp(stamp, column, row, alpha, S, ox, oy) {
    const { ctx, editor } = this;
    const size = editor.project.tileSize;
    ctx.globalAlpha = alpha;
    for (const part of stamp.layers) {
      const layer = editor.stampTarget(part);
      if (!layer) continue;
      const texture = this.layerTexture(layer);
      for (let j = 0; j < stamp.h; ++j)
        for (let i = 0; i < stamp.w; ++i) {
          const value = part.tiles[j * stamp.w + i];
          if (isEmpty(value)) continue;
          drawTile(ctx, texture.img, texture.columns, texture.rows, value, (column + i) * size + size / 2, (row + j) * size + size / 2, size, S, ox, oy);
        }
    }
    for (const object of stamp.objects) {
      const placed = { ...object, x: object.x + column * size, y: object.y + row * size };
      this.drawObject(placed, () => ctx.setTransform(S, 0, 0, S, ox, oy), false);
    }
    ctx.globalAlpha = 1;
  }
}

// Points you can grab on a shape.
export function shapeHandles(shape) {
  if (shape.kind === "rect") {
    const [x, y] = shape.position;
    const [w, h] = shape.size;
    return [
      [x, y],
      [x + w, y],
      [x + w, y + h],
      [x, y + h],
    ];
  }
  return shape.points;
}

