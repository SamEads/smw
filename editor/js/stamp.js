// A stamp is a block of tiles (and optionally objects) that can be painted,
// pasted and turned: the brush, the clipboard and a floating selection.
//
// { w, h, layers: [{ name, tiles: Uint32Array(w*h) }], objects: [{...object, x, y}] }
// A layer name of null means "the active layer". Object x/y are relative to
// the stamp's top-left corner, in pixels.

import { OPS, reorient } from "./tiles.js";

export function makeStamp(w, h, tiles, name = null) {
  return { w, h, layers: [{ name, tiles }], objects: [] };
}

export function singleTileStamp(value) {
  return makeStamp(1, 1, Uint32Array.of(value));
}

export function cloneStamp(stamp) {
  return {
    w: stamp.w,
    h: stamp.h,
    layers: stamp.layers.map((l) => ({ name: l.name, tiles: l.tiles.slice() })),
    objects: structuredClone(stamp.objects),
  };
}

// The stamp turned by one of OPS (mirror / flip / rotateCW / rotateCCW):
// both where each tile goes and each tile's own orientation.
export function transformStamp(stamp, opName, tileSize) {
  const op = OPS[opName];
  const swap = opName === "rotateCW" || opName === "rotateCCW";
  const w = swap ? stamp.h : stamp.w;
  const h = swap ? stamp.w : stamp.h;
  const layers = stamp.layers.map((layer) => {
    const tiles = new Uint32Array(w * h);
    for (let j = 0; j < stamp.h; ++j)
      for (let i = 0; i < stamp.w; ++i) {
        const x = i + 0.5 - stamp.w / 2;
        const y = j + 0.5 - stamp.h / 2;
        const nx = op[0] * x + op[1] * y;
        const ny = op[2] * x + op[3] * y;
        const ni = Math.round(nx + w / 2 - 0.5);
        const nj = Math.round(ny + h / 2 - 0.5);
        tiles[nj * w + ni] = reorient(layer.tiles[j * stamp.w + i], op);
      }
    return { name: layer.name, tiles };
  });
  const W = stamp.w * tileSize;
  const H = stamp.h * tileSize;
  const objects = stamp.objects.map((o) => {
    const x = o.x - W / 2;
    const y = o.y - H / 2;
    return { ...o, x: op[0] * x + op[1] * y + (w * tileSize) / 2, y: op[2] * x + op[3] * y + (h * tileSize) / 2 };
  });
  return { w, h, layers, objects };
}

export function stampIsEmpty(stamp) {
  return stamp.objects.length === 0 && stamp.layers.every((l) => l.tiles.every((v) => v === 0));
}
