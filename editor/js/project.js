// assets/project.json, plus image loading for tilesets and object sprites.

import { api } from "./api.js";

const images = new Map();
let onImageLoad = () => {};

export function setImageLoadHandler(handler) {
  onImageLoad = handler;
}

// The image at an asset-relative path; check .complete before drawing.
// When it finishes loading the handler runs (to redraw).
export function image(path) {
  let img = images.get(path);
  if (!img) {
    img = new Image();
    img.onload = () => onImageLoad(path);
    img.onerror = () => {
      img.failed = true;
      onImageLoad(path);
    };
    img.src = "/assets/" + path;
    images.set(path, img);
  }
  return img;
}

// (A canvas, such as a recoloured sprite, is always ready.)
export const ready = (img) => img instanceof HTMLCanvasElement || (img.complete && !img.failed && img.naturalWidth > 0);

const pixelsOf = (img) => {
  const canvas = document.createElement("canvas");
  canvas.width = img.naturalWidth;
  canvas.height = img.naturalHeight;
  const ctx = canvas.getContext("2d", { willReadFrequently: true });
  ctx.drawImage(img, 0, 0);
  return { canvas, ctx, data: ctx.getImageData(0, 0, canvas.width, canvas.height) };
};

// `img` drawn with row `row` of a palette image, the way the game's palette
// shader does it (src/render/palette.cpp): every pixel whose colour is in the
// palette's row 0 becomes the colour in the same column of `row`. Returns a
// canvas, or `img` itself while either image is still loading. Cached until
// either image is reloaded.
const recolored = new WeakMap(); // sprite image -> Map(row -> { palette, canvas })
function recolor(img, palette, row) {
  if (!ready(img) || !ready(palette) || row >= palette.naturalHeight) return img;
  let rows = recolored.get(img);
  if (!rows) recolored.set(img, (rows = new Map()));
  const cached = rows.get(row);
  if (cached && cached.palette === palette) return cached.canvas;
  const colours = pixelsOf(palette).data.data;
  const swaps = new Map();
  for (let x = 0; x < palette.naturalWidth; ++x) {
    const from = x * 4;
    const to = (row * palette.naturalWidth + x) * 4;
    if (colours[from + 3] && colours[to + 3]) swaps.set((colours[from] << 16) | (colours[from + 1] << 8) | colours[from + 2], to);
  }
  const { canvas, ctx, data } = pixelsOf(img);
  const px = data.data;
  for (let i = 0; i < px.length; i += 4) {
    if (!px[i + 3]) continue;
    const to = swaps.get((px[i] << 16) | (px[i + 1] << 8) | px[i + 2]);
    if (to === undefined) continue;
    px[i] = colours[to];
    px[i + 1] = colours[to + 1];
    px[i + 2] = colours[to + 2];
  }
  ctx.putImageData(data, 0, 0);
  rows.set(row, { palette, canvas });
  return canvas;
}

// Pictures of objects as the game itself draws them, from the editor
// application (see objectPreview in editor/app/main.cpp). An object's picture
// depends on its type and fields, not on where it is.
//   key -> { img, ox, oy, body: { x, y, w, h } }, or "loading", or "none"
const previews = new Map();
// False once the backend turns out not to make them (editor/server.py).
let previewsAvailable = true;

function previewKey(object) {
  const { x, y, depth, ...rest } = object;
  return JSON.stringify(Object.fromEntries(Object.entries(rest).sort(([a], [b]) => (a < b ? -1 : 1))));
}

async function fetchPreview(key) {
  const data = await api.preview(JSON.parse(key)).catch(() => ({ empty: true }));
  if (data === null) {
    previewsAvailable = false;
    previews.clear();
    onImageLoad("previews");
    return;
  }
  if (!data.png) {
    // (A picture it had stays, if the game can't draw this any more.)
    if (typeof previews.get(key) !== "object") previews.set(key, "none");
    onImageLoad(key);
    return;
  }
  const img = new Image();
  img.onload = () => {
    const [bx, by, w, h] = data.body;
    previews.set(key, { img, ox: data.origin[0], oy: data.origin[1], body: { x: bx, y: by, w, h } });
    onImageLoad(key);
  };
  img.src = data.png;
}

// The game's picture of an object, or null while it's loading, if the game
// draws nothing for it, or if the backend doesn't make pictures.
export function objectPreview(object) {
  if (!previewsAvailable) return null;
  const key = previewKey(object);
  const found = previews.get(key);
  if (found === undefined) {
    previews.set(key, "loading");
    fetchPreview(key);
  }
  return typeof found === "object" ? found : null;
}

// Re-fetches every image (e.g. a tileset PNG edited in Aseprite), swapping
// each in once its new copy has loaded, so nothing blinks out meanwhile.
export function refreshImages() {
  if (previewsAvailable && previews.size) api.refresh().then(() => [...previews.keys()].forEach(fetchPreview));
  for (const [path, old] of images) {
    const fresh = new Image();
    fresh.onload = () => {
      if (images.get(path) !== old) return;
      images.set(path, fresh);
      onImageLoad(path);
    };
    fresh.src = `/assets/${path}?t=${Date.now()}`;
  }
}

export class Project {
  constructor(data) {
    this.data = data;
    data.tileSize ??= 16;
    data.tilesets ??= {};
    data.objects ??= {};
    data.music ??= {};
  }

  songNames() {
    return Object.keys(this.data.music);
  }

  // Asset path of a song's normal file.
  songFile(name) {
    const song = this.data.music[name];
    return typeof song === "string" ? song : song?.file || null;
  }

  get tileSize() {
    return this.data.tileSize;
  }

  tilesetNames() {
    return Object.keys(this.data.tilesets);
  }

  tileset(name) {
    return this.data.tilesets[name] || null;
  }

  themes(name) {
    return this.tileset(name)?.themes || [];
  }

  texturePath(tilesetName, theme) {
    return `tilesets/${tilesetName}/${theme}.png`;
  }

  // The theme a layer actually uses (layer's own, else the level's, else the first).
  resolveTheme(layer, level) {
    const themes = this.themes(layer.tileset);
    if (layer.theme && themes.includes(layer.theme)) return layer.theme;
    if (level.theme && themes.includes(level.theme)) return level.theme;
    return themes[0];
  }

  // Normalized behavior of a tile: { kind: none|solid|semisolid|surface, line?, solid?, ceiling? }
  behavior(tilesetName, index) {
    const raw = this.tileset(tilesetName)?.behaviors?.[String(index)];
    if (!raw || raw === "none") return { kind: "none" };
    if (raw === "solid" || raw === "semisolid") return { kind: raw };
    if (raw.surface) return { kind: "surface", line: raw.surface.slice(), solid: !!raw.solid && !raw.ceiling, ceiling: !!raw.ceiling };
    return { kind: "none" };
  }

  setBehavior(tilesetName, index, behavior) {
    const tileset = this.tileset(tilesetName);
    if (!tileset) return;
    tileset.behaviors ??= {};
    const key = String(index);
    if (behavior.kind === "none") delete tileset.behaviors[key];
    else if (behavior.kind === "surface") {
      const value = { surface: behavior.line.slice() };
      if (behavior.ceiling) value.ceiling = true;
      else if (behavior.solid) value.solid = true;
      tileset.behaviors[key] = value;
    } else tileset.behaviors[key] = behavior.kind;
    // Keep keys in numeric order so the file stays tidy.
    const sorted = {};
    for (const k of Object.keys(tileset.behaviors).sort((a, b) => a - b)) sorted[k] = tileset.behaviors[k];
    tileset.behaviors = sorted;
  }

  objectTypes() {
    return Object.keys(this.data.objects);
  }

  // The settings project.json gives objects of a type ("fields"), as
  // [{ name, options, default, palette }]. `options` is null unless it's a
  // pick-one field; `palette` is the image whose rows are the options' colours.
  objectFields(type) {
    const fields = this.data.objects[type]?.fields || {};
    return Object.entries(fields).map(([name, field]) => {
      const options = Array.isArray(field.options) && field.options.length ? field.options : null;
      return { name, options, default: field.default ?? (options ? options[0] : null), palette: (options && field.palette) || null };
    });
  }

  // An object type with no sprite but a size is a zone: an area, like a pipe
  // mouth or a door, that the game doesn't draw. Its { w, h }, or null.
  objectZone(type) {
    const info = this.data.objects[type];
    if (!info || info.sprite || !Array.isArray(info.size)) return null;
    return { w: info.size[0] || 16, h: info.size[1] || 16 };
  }

  // An object's value for one of its type's fields: its own, or the default.
  objectValue(object, name) {
    if (object[name] !== undefined) return object[name];
    return this.objectFields(object.type).find((field) => field.name === name)?.default ?? null;
  }

  // How to draw an object type: { img, sx, sy, w, h, ox, oy } (img may not be
  // ready). With `object`, in the colours its fields pick.
  objectSprite(type, object = null) {
    const info = this.data.objects[type];
    if (!info || !info.sprite) return null;
    let img = image(info.sprite);
    for (const field of this.objectFields(type)) {
      if (!field.palette) continue;
      const row = field.options.indexOf(object?.[field.name] ?? field.default);
      if (row > 0) img = recolor(img, image(field.palette), row);
    }
    let w = info.size?.[0] || 0;
    let h = info.size?.[1] || 0;
    if (ready(img)) {
      const strip = /_strip(\d+)\.png$/.exec(info.sprite);
      const width = img.naturalWidth ?? img.width;
      if (!w) w = strip ? width / Number(strip[1]) : width;
      if (!h) h = img.naturalHeight ?? img.height;
    }
    return { img, sx: 0, sy: 0, w: w || 16, h: h || 16, ox: info.origin?.[0] || 0, oy: info.origin?.[1] || 0 };
  }

  // Adds tilesets found on disk that project.json doesn't list, and themes
  // missing from listed ones. `found` = { name: [themes] } from the server;
  // sizes come from the images. Returns a description of what changed.
  async syncTilesets(found) {
    const changes = [];
    for (const [name, themes] of Object.entries(found)) {
      if (!themes.length) continue;
      let tileset = this.data.tilesets[name];
      if (!tileset) {
        const img = image(this.texturePath(name, themes[0]));
        await img.decode().catch(() => {});
        if (!ready(img)) continue;
        tileset = this.data.tilesets[name] = {
          size: [Math.floor(img.naturalWidth / this.tileSize), Math.floor(img.naturalHeight / this.tileSize)],
          themes: themes.slice(),
          behaviors: {},
        };
        changes.push(`added tileset '${name}' (${tileset.size[0]}x${tileset.size[1]})`);
        continue;
      }
      for (const theme of themes) {
        if (!tileset.themes.includes(theme)) {
          tileset.themes.push(theme);
          changes.push(`added theme '${name}/${theme}'`);
        }
      }
    }
    return changes;
  }
}
