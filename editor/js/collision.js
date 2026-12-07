// The collision the game builds from a tile layer: a port of
// src/world/tilecollision.cpp, so the overlay shows exactly what the game
// will collide with. Keep the two in step.

import { isEmpty, tileIndex, transformPoint } from "./tiles.js";

const EPSILON = 0.001;

const cross = (a, b) => a[0] * b[1] - a[1] * b[0];
const sub = (a, b) => [a[0] - b[0], a[1] - b[1]];
const keyOf = ([x, y]) => `${Math.round(x * 4)},${Math.round(y * 4)}`;

// A one-way line oriented with the tile, or null if it no longer faces up.
function orientedFloor(from, to, value, size) {
  const mid = [(from[0] + to[0]) / 2, (from[1] + to[1]) / 2];
  const standSide = [mid[0], mid[1] - 1];
  let a = transformPoint(from, value, size);
  let b = transformPoint(to, value, size);
  const probe = transformPoint(standSide, value, size);
  if (Math.abs(b[0] - a[0]) < EPSILON) return null;
  if (a[0] > b[0]) [a, b] = [b, a];
  const lineY = a[1] + (b[1] - a[1]) * ((probe[0] - a[0]) / (b[0] - a[0]));
  if (probe[1] >= lineY) return null;
  return [a, b];
}

// The part of the tile below the line through a and b (Sutherland-Hodgman).
function belowLine(a, b, size) {
  if (a[0] > b[0]) [a, b] = [b, a];
  const side = (p) => cross(sub(b, a), sub(p, a));
  const inside = (p) => side(p) >= -EPSILON;
  const intersect = (p, q) => {
    const dp = side(p);
    const dq = side(q);
    const t = dp / (dp - dq);
    return [p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t];
  };
  const square = [
    [0, 0],
    [size, 0],
    [size, size],
    [0, size],
  ];
  const result = [];
  for (let i = 0; i < square.length; ++i) {
    const current = square[i];
    const next = square[(i + 1) % square.length];
    if (inside(current)) result.push(current);
    if (inside(current) !== inside(next)) result.push(intersect(current, next));
  }
  const cleaned = [];
  for (const p of result) {
    const last = cleaned[cleaned.length - 1];
    if (!last || Math.abs(p[0] - last[0]) > EPSILON || Math.abs(p[1] - last[1]) > EPSILON) cleaned.push(p);
  }
  if (
    cleaned.length > 1 &&
    Math.abs(cleaned[0][0] - cleaned[cleaned.length - 1][0]) <= EPSILON &&
    Math.abs(cleaned[0][1] - cleaned[cleaned.length - 1][1]) <= EPSILON
  )
    cleaned.pop();
  return cleaned;
}

function mergeRectangles(layer, solid, size, out) {
  let open = new Map(); // "column,width" -> rect growing down
  for (let row = 0; row <= layer.rows; ++row) {
    const next = new Map();
    let column = 0;
    while (row < layer.rows && column < layer.columns) {
      if (!solid[row * layer.columns + column]) {
        ++column;
        continue;
      }
      const start = column;
      while (column < layer.columns && solid[row * layer.columns + column]) ++column;
      const key = `${start},${column - start}`;
      const found = open.get(key);
      if (found) {
        found.height++;
        next.set(key, found);
        open.delete(key);
      } else next.set(key, { column: start, width: column - start, row, height: 1 });
    }
    for (const rect of open.values())
      out.push({ kind: "rect", x: rect.column * size, y: rect.row * size, w: rect.width * size, h: rect.height * size });
    open = next;
  }
}

function chainPolylines(segments, out) {
  const byStart = new Map();
  const byEnd = new Map();
  const add = (map, key, i) => {
    if (!map.has(key)) map.set(key, []);
    map.get(key).push(i);
  };
  segments.forEach((s, i) => {
    add(byStart, keyOf(s.from), i);
    add(byEnd, keyOf(s.to), i);
  });
  const take = (map, point) => {
    for (const i of map.get(keyOf(point)) || []) {
      if (!segments[i].used) {
        segments[i].used = true;
        return segments[i];
      }
    }
    return null;
  };

  for (const seed of segments) {
    if (seed.used) continue;
    seed.used = true;
    const points = [seed.from, seed.to];
    for (let s; (s = take(byStart, points[points.length - 1])); ) points.push(s.to);
    for (let s; (s = take(byEnd, points[0])); ) points.unshift(s.from);
    const merged = [];
    for (const p of points) {
      const n = merged.length;
      if (n >= 2 && Math.abs(cross(sub(merged[n - 1], merged[n - 2]), sub(p, merged[n - 1]))) < EPSILON) merged[n - 1] = p;
      else merged.push(p);
    }
    out.push({ kind: "polyline", points: merged });
  }
}

// [{ kind: "rect", x, y, w, h } | { kind: "polyline", points } | { kind: "polygon", points }]
export function buildTileCollision(layer, project) {
  const size = project.tileSize;
  const solid = new Uint8Array(layer.columns * layer.rows);
  const floors = [];
  const out = [];

  for (let row = 0; row < layer.rows; ++row) {
    for (let column = 0; column < layer.columns; ++column) {
      const value = layer.at(column, row);
      if (isEmpty(value)) continue;
      const behavior = project.behavior(layer.tileset, tileIndex(value));
      const ox = column * size;
      const oy = row * size;
      const place = (segment) =>
        floors.push({ from: [ox + segment[0][0], oy + segment[0][1]], to: [ox + segment[1][0], oy + segment[1][1]] });

      if (behavior.kind === "solid") solid[row * layer.columns + column] = 1;
      else if (behavior.kind === "semisolid") {
        const segment = orientedFloor([0, 0], [size, 0], value, size);
        if (segment) place(segment);
      } else if (behavior.kind === "surface") {
        const [x0, y0, x1, y1] = behavior.line;
        if (!behavior.solid && !behavior.ceiling) {
          const segment = orientedFloor([x0, y0], [x1, y1], value, size);
          if (segment) place(segment);
        } else {
          // Above the line is below it with the tile turned over.
          const turned = (p) => (behavior.ceiling ? [p[0], size - p[1]] : p);
          const polygon = belowLine(turned([x0, y0]), turned([x1, y1]), size).map(turned);
          if (polygon.length >= 3)
            out.push({
              kind: "polygon",
              points: polygon.map((p) => {
                const [x, y] = transformPoint(p, value, size);
                return [ox + x, oy + y];
              }),
            });
        }
      }
    }
  }
  mergeRectangles(layer, solid, size, out);
  chainPolylines(floors, out);
  return out;
}
