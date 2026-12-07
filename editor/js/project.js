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

export const ready = (img) => img.complete && !img.failed && img.naturalWidth > 0;

// Pictures of objects as the game itself draws them, from the editor
// application (see objectPreview in editor/app/main.cpp). An object's picture
// depends on its type and fields, not on where it is.
//   key -> { img, ox, oy, body: { x, y, w, h } }, or "loading", or "none"
const previews = new Map();

function previewKey(object) {
  const { x, y, depth, ...rest } = object;
  return JSON.stringify(Object.fromEntries(Object.entries(rest).sort(([a], [b]) => (a < b ? -1 : 1))));
}

async function fetchPreview(key) {
  const data = await api.preview(JSON.parse(key)).catch(() => ({ empty: true }));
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

// The game's picture of an object, or null while it's loading or if the game
// draws nothing for it. An object the game refuses to make (a field value
// its type doesn't offer) is shown as a plain one of its type.
export function objectPreview(object) {
  const key = previewKey(object);
  const found = previews.get(key);
  if (found === undefined) {
    previews.set(key, "loading");
    fetchPreview(key);
  }
  if (found === "none" && Object.keys(JSON.parse(key)).length > 1) return objectPreview({ type: object.type });
  return typeof found === "object" ? found : null;
}

// Re-fetches every image (e.g. a tileset PNG edited in Aseprite), swapping
// each in once its new copy has loaded, so nothing blinks out meanwhile.
export function refreshImages() {
  if (previews.size) api.refresh().then(() => [...previews.keys()].forEach(fetchPreview));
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
    data.music ??= {};
    // The kinds of object a level can place, as the game declares them
    // (src/world/objects.cpp): [{ type, zone: [w, h]?, fields: [{ name, default, options? }] }].
    this.objects = [];
  }

  setObjects(list) {
    this.objects = list;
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
    return this.objects.map((entry) => entry.type);
  }

  // The settings the game gives objects of a type, as
  // [{ name, options, default }]. `options` is null unless it's a pick-one field.
  objectFields(type) {
    const entry = this.objects.find((candidate) => candidate.type === type);
    return (entry?.fields || []).map((field) => ({ name: field.name, options: field.options?.length ? field.options : null, default: field.default ?? null }));
  }

  // A type the game doesn't draw (a pipe mouth, a door) has a zone instead:
  // the area it covers, { w, h }. null for everything else.
  objectZone(type) {
    const zone = this.objects.find((candidate) => candidate.type === type)?.zone;
    return zone ? { w: zone[0], h: zone[1] } : null;
  }

  // An object's value for one of its type's fields: its own, or the default.
  objectValue(object, name) {
    if (object[name] !== undefined) return object[name];
    return this.objectFields(object.type).find((field) => field.name === name)?.default ?? null;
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
