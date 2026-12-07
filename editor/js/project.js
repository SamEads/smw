// assets/project.json, plus image loading for tilesets and object sprites.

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

// Re-fetches every image (e.g. a tileset PNG edited in Aseprite), swapping
// each in once its new copy has loaded, so nothing blinks out meanwhile.
export function refreshImages() {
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

  // How to draw an object type: { img, sx, sy, w, h, ox, oy } (img may not be ready).
  objectSprite(type) {
    const info = this.data.objects[type];
    if (!info || !info.sprite) return null;
    const img = image(info.sprite);
    let w = info.size?.[0] || 0;
    let h = info.size?.[1] || 0;
    if (ready(img)) {
      const strip = /_strip(\d+)\.png$/.exec(info.sprite);
      if (!w) w = strip ? img.naturalWidth / Number(strip[1]) : img.naturalWidth;
      if (!h) h = img.naturalHeight;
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
