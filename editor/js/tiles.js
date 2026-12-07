// Tile values, as in src/world/tiles.h: 0 is empty, otherwise
// (tile index + 1) | orientation flags. Flags apply rotate, then mirror, then flip.

export const INDEX_MASK = 0x0fffffff;
export const MIRROR = 0x10000000; // flip horizontally
export const FLIP = 0x20000000; // flip vertically
export const ROTATE = 0x40000000; // 90 degrees clockwise
export const ORIENTATION = MIRROR | FLIP | ROTATE;

export const isEmpty = (value) => (value & INDEX_MASK) === 0;
export const tileIndex = (value) => (value & INDEX_MASK) - 1;
export const orientationOf = (value) => value & ORIENTATION;
export const makeTile = (index, orientation = 0) => ((index + 1) & INDEX_MASK) | (orientation & ORIENTATION);

// An orientation as a 2x2 matrix [a, b, c, d] acting on tile-centered
// coordinates: (x, y) -> (a x + b y, c x + d y).
const IDENTITY = [1, 0, 0, 1];
export const OPS = {
  mirror: [-1, 0, 0, 1],
  flip: [1, 0, 0, -1],
  rotateCW: [0, -1, 1, 0],
  rotateCCW: [0, 1, -1, 0],
};

// p after q
function multiply(p, q) {
  return [
    p[0] * q[0] + p[1] * q[2],
    p[0] * q[1] + p[1] * q[3],
    p[2] * q[0] + p[3] * q[2],
    p[2] * q[1] + p[3] * q[3],
  ];
}

const ALL_ORIENTATIONS = [
  0,
  MIRROR,
  FLIP,
  MIRROR | FLIP,
  ROTATE,
  ROTATE | MIRROR,
  ROTATE | FLIP,
  ROTATE | MIRROR | FLIP,
];

export function orientationMatrix(flags) {
  let m = IDENTITY;
  if (flags & ROTATE) m = multiply(OPS.rotateCW, m);
  if (flags & MIRROR) m = multiply(OPS.mirror, m);
  if (flags & FLIP) m = multiply(OPS.flip, m);
  return m;
}

const sameMatrix = (a, b) => a.every((v, i) => v === b[i]);

function flagsForMatrix(m) {
  const flags = ALL_ORIENTATIONS.find((f) => sameMatrix(orientationMatrix(f), m));
  if (flags === undefined) throw new Error("not a tile orientation");
  return flags;
}

// The tile turned by an extra operation (one of OPS) on top of its own orientation.
export function reorient(value, op) {
  if (isEmpty(value)) return value;
  const m = multiply(op, orientationMatrix(value & ORIENTATION));
  return (value & INDEX_MASK) | flagsForMatrix(m);
}

// Where a tile-local point (0..size) lands once the tile is oriented.
export function transformPoint([x, y], value, size) {
  if (value & ROTATE) [x, y] = [size - y, x];
  if (value & MIRROR) x = size - x;
  if (value & FLIP) y = size - y;
  return [x, y];
}

// Canvas transform that draws a source tile centered at (cx, cy), oriented.
export function setTileTransform(ctx, value, cx, cy) {
  const [a, b, c, d] = orientationMatrix(value & ORIENTATION);
  ctx.setTransform(a, c, b, d, cx, cy);
}

export function describeTile(value) {
  if (isEmpty(value)) return "empty";
  const parts = [`#${tileIndex(value)}`];
  if (value & ROTATE) parts.push("rotated");
  if (value & MIRROR) parts.push("mirrored");
  if (value & FLIP) parts.push("flipped");
  return parts.join(" ");
}
