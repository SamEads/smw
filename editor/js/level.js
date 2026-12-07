// A level as the editor holds it. Mirrors docs/level-format.md; keys the
// editor doesn't know about are kept and written back unchanged.

export const FORMAT_VERSION = 1;

export class Layer {
  kind = "tiles";

  constructor({ name, tileset, theme = null, depth = 0, collides = false, columns, rows, tiles = null, extra = {} }) {
    this.name = name;
    this.tileset = tileset;
    this.theme = theme; // null: the level's theme
    this.depth = depth;
    this.collides = collides;
    this.columns = columns;
    this.rows = rows;
    this.tiles = tiles || new Uint32Array(columns * rows);
    this.extra = extra;
    // Editor-only, not saved.
    this.visible = true;
    this.locked = false;
  }

  inside(column, row) {
    return column >= 0 && row >= 0 && column < this.columns && row < this.rows;
  }

  at(column, row) {
    return this.inside(column, row) ? this.tiles[row * this.columns + column] : 0;
  }

  // Returns true if the tile changed.
  set(column, row, value) {
    if (!this.inside(column, row)) return false;
    const i = row * this.columns + column;
    if (this.tiles[i] === value) return false;
    this.tiles[i] = value;
    return true;
  }

  clone() {
    const copy = new Layer({ ...this, tiles: this.tiles.slice(), extra: structuredClone(this.extra) });
    copy.visible = this.visible;
    copy.locked = this.locked;
    return copy;
  }
}

// Objects (enemies, blocks, the player start) drawn at the layer's depth
// unless an object sets its own.
export class ObjectLayer {
  kind = "objects";

  constructor({ name, depth = 0, objects = [], extra = {} }) {
    this.name = name;
    this.depth = depth;
    this.objects = objects; // plain objects: { type, x, y, depth?, ...anything else }
    this.extra = extra;
    this.visible = true;
    this.locked = false;
  }

  clone() {
    const copy = new ObjectLayer({ ...this, objects: structuredClone(this.objects), extra: structuredClone(this.extra) });
    copy.visible = this.visible;
    copy.locked = this.locked;
    return copy;
  }
}

// A picture at a depth: backgrounds behind the level, scenery in front of it.
export class ImageLayer {
  kind = "image";

  constructor({ name, image, depth = 0, parallax = [0, 0], repeat = [true, false], offset = [0, 0], extra = {} }) {
    this.name = name;
    this.image = image;
    this.depth = depth;
    this.parallax = [...parallax]; // 0 = scrolls with the level, 1 = fixed on screen, < 0 = faster
    this.repeat = [...repeat];
    this.offset = [...offset]; // pixels from the bottom-left placement
    this.extra = extra;
    this.visible = true;
    this.locked = false;
  }

  clone() {
    const copy = new ImageLayer({ ...this, extra: structuredClone(this.extra) });
    copy.visible = this.visible;
    copy.locked = this.locked;
    return copy;
  }
}

const LEVEL_KEYS = ["version", "size", "theme", "music", "time", "background", "layers", "objects", "shapes"]; // "objects": older files
const LAYER_KEYS = ["name", "tileset", "theme", "depth", "collides", "tiles"];
const IMAGE_LAYER_KEYS = ["name", "image", "depth", "parallax", "repeat", "offset"];
const OBJECT_LAYER_KEYS = ["name", "depth", "objects"];

export class Level {
  constructor() {
    this.columns = 0;
    this.rows = 0;
    this.theme = "";
    this.music = ""; // song name from project.json; "" = silence
    this.time = 0; // seconds; 0 = no limit
    this.background = { color: "#000000" };
    this.layers = []; // Layer, ImageLayer and ObjectLayer, in file order
    this.shapes = []; // { kind: rect|polyline|polygon, points? , position?, size? }
    this.extra = {};
  }

  static create({ columns, rows, theme, tileset }) {
    const level = new Level();
    level.columns = columns;
    level.rows = rows;
    level.theme = theme;
    level.time = 300;
    level.background = { color: "#f8e0b0" };
    level.layers.push(new Layer({ name: "ground", tileset, depth: 10, collides: true, columns, rows }));
    level.layers.push(new ObjectLayer({ name: "objects", objects: [{ type: "player_start", x: 48, y: Math.max(16, (rows - 3) * 16) }] }));
    return level;
  }

  static fromJSON(data) {
    if (data.version !== FORMAT_VERSION)
      throw new Error(`level format version ${data.version} (the editor knows ${FORMAT_VERSION})`);
    const level = new Level();
    [level.columns, level.rows] = data.size;
    level.theme = data.theme || "";
    level.music = data.music || "";
    level.time = data.time ?? 0;
    level.background = structuredClone(data.background || { color: "#000000" });
    // Older files kept images under background; they're image layers now.
    for (const [i, bg] of (level.background.images || []).entries())
      level.layers.push(new ImageLayer({ name: `background ${i + 1}`, image: bg.image, depth: bg.depth ?? 1000, parallax: bg.parallax || [0, 0] }));
    delete level.background.images;
    level.shapes = structuredClone(data.shapes || []);
    for (const [key, value] of Object.entries(data)) if (!LEVEL_KEYS.includes(key)) level.extra[key] = value;

    for (const layerData of data.layers || []) {
      if ("objects" in layerData) {
        const extra = {};
        for (const [key, value] of Object.entries(layerData)) if (!OBJECT_LAYER_KEYS.includes(key)) extra[key] = value;
        level.layers.push(new ObjectLayer({ name: layerData.name || "", depth: layerData.depth ?? 0, objects: structuredClone(layerData.objects), extra }));
        continue;
      }
      if ("image" in layerData) {
        const extra = {};
        for (const [key, value] of Object.entries(layerData)) if (!IMAGE_LAYER_KEYS.includes(key)) extra[key] = value;
        level.layers.push(
          new ImageLayer({
            name: layerData.name || "",
            image: layerData.image,
            depth: layerData.depth ?? 0,
            parallax: layerData.parallax || [0, 0],
            repeat: layerData.repeat || [true, false],
            offset: layerData.offset || [0, 0],
            extra,
          }),
        );
        continue;
      }
      const tiles = new Uint32Array(level.columns * level.rows);
      (layerData.tiles || []).forEach((row, r) => {
        if (r >= level.rows) return;
        row.forEach((value, c) => {
          if (c < level.columns) tiles[r * level.columns + c] = value >>> 0;
        });
      });
      const extra = {};
      for (const [key, value] of Object.entries(layerData)) if (!LAYER_KEYS.includes(key)) extra[key] = value;
      level.layers.push(
        new Layer({
          name: layerData.name || "",
          tileset: layerData.tileset,
          theme: layerData.theme || null,
          depth: layerData.depth ?? 0,
          collides: !!layerData.collides,
          columns: level.columns,
          rows: level.rows,
          tiles,
          extra,
        }),
      );
    }
    // Older files kept objects in one list outside the layers.
    if (data.objects?.length) level.layers.push(new ObjectLayer({ name: "objects", objects: structuredClone(data.objects) }));
    return level;
  }

  objectLayers() {
    return this.layers.filter((l) => l.kind === "objects");
  }

  // The object layer holding `object`, or null.
  layerOf(object) {
    return this.objectLayers().find((l) => l.objects.includes(object)) || null;
  }

  removeObject(object) {
    const layer = this.layerOf(object);
    if (layer) layer.objects.splice(layer.objects.indexOf(object), 1);
  }

  toJSON() {
    const data = { version: FORMAT_VERSION, size: [this.columns, this.rows] };
    if (this.theme) data.theme = this.theme;
    if (this.music) data.music = this.music;
    if (this.time) data.time = this.time;
    data.background = this.background;
    data.layers = this.layers.map((layer) => {
      if (layer.kind === "objects") return Object.assign({ name: layer.name, depth: layer.depth }, layer.extra, { objects: layer.objects });
      if (layer.kind === "image") {
        const out = { name: layer.name, image: layer.image };
        if (layer.parallax[0] || layer.parallax[1]) out.parallax = layer.parallax;
        if (!layer.repeat[0] || layer.repeat[1]) out.repeat = layer.repeat;
        if (layer.offset[0] || layer.offset[1]) out.offset = layer.offset;
        out.depth = layer.depth;
        return Object.assign(out, layer.extra);
      }
      const out = { name: layer.name, tileset: layer.tileset };
      if (layer.theme) out.theme = layer.theme;
      out.depth = layer.depth;
      out.collides = layer.collides;
      Object.assign(out, layer.extra);
      out.tiles = [];
      for (let r = 0; r < layer.rows; ++r)
        out.tiles.push(Array.from(layer.tiles.subarray(r * layer.columns, (r + 1) * layer.columns)));
      return out;
    });
    if (this.shapes.length) data.shapes = this.shapes;
    Object.assign(data, this.extra);
    return data;
  }

  clone() {
    const copy = new Level();
    copy.columns = this.columns;
    copy.rows = this.rows;
    copy.theme = this.theme;
    copy.music = this.music;
    copy.time = this.time;
    copy.background = structuredClone(this.background);
    copy.layers = this.layers.map((layer) => layer.clone());
    copy.shapes = structuredClone(this.shapes);
    copy.extra = structuredClone(this.extra);
    return copy;
  }

  // New size in tiles. `anchor` is [ax, ay] in {0, 0.5, 1}: which edge stays
  // put (0 = left/top). Objects and shapes move with the tiles.
  resize(columns, rows, [ax, ay], tileSize) {
    const dx = Math.round((columns - this.columns) * ax);
    const dy = Math.round((rows - this.rows) * ay);
    for (const layer of this.layers) {
      if (layer.kind !== "tiles") continue;
      const tiles = new Uint32Array(columns * rows);
      for (let r = 0; r < layer.rows; ++r)
        for (let c = 0; c < layer.columns; ++c) {
          const nc = c + dx;
          const nr = r + dy;
          if (nc >= 0 && nr >= 0 && nc < columns && nr < rows) tiles[nr * columns + nc] = layer.tiles[r * layer.columns + c];
        }
      layer.tiles = tiles;
      layer.columns = columns;
      layer.rows = rows;
    }
    const px = dx * tileSize;
    const py = dy * tileSize;
    for (const layer of this.objectLayers())
      for (const object of layer.objects) {
        object.x += px;
        object.y += py;
      }
    for (const shape of this.shapes) {
      if (shape.points) shape.points = shape.points.map(([x, y]) => [x + px, y + py]);
      if (shape.position) shape.position = [shape.position[0] + px, shape.position[1] + py];
    }
    this.columns = columns;
    this.rows = rows;
  }

  widthPx(tileSize) {
    return this.columns * tileSize;
  }

  heightPx(tileSize) {
    return this.rows * tileSize;
  }
}
