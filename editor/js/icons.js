// 24x24 line icons, drawn with currentColor. An entry is a path, or a list
// of [path, transform?] parts.

const PATHS = {
  brush: "M14.5 4.5l5 5L10 19l-5-5zM5 14c-2 1-2.5 3-2 6 3 .5 5 0 6-2",
  eraser: "M4 15l9-9 6 6-7 7H8zM9 19h11M8.5 10.5l6 6",
  rect: "M4 4h16v16H4zM4 14l10-10M4 20L20 4M10 20L20 10",
  // A tipped bucket (drawn upright, then turned) pouring onto the ground.
  fill: [
    ["M5 7a7 2.2 0 1 0 14 0a7 2.2 0 1 0-14 0M5 7l2 10a5 1.6 0 0 0 10 0l2-10", "translate(-2.5 -3) rotate(110 12 12)"],
    ["M15.5 13.5c2 0 3.5 1.5 3.5 4v1.5M15 21h7"],
  ],
  picker: "M14 4l6 6-2 2-6-6zM12 8l-7 7v4h4l7-7M15 3l6 6",
  select: "M4 4h3M10 4h4M17 4h3v3M20 10v4M20 17v3h-3M14 20h-4M7 20H4v-3M4 14v-4M4 7V4",
  object: "M4 5h16v14H4zM9.5 10a2.5 2.5 0 115 0c0 1.5-2.5 1.5-2.5 3.5M12 16.5v.5",
  shape: "M3 18l6-9 5 5 7-9M3 18h0M9 9h0M14 14h0M21 5h0",
  hand: "M12 3v18M3 12h18M12 3l-3 3M12 3l3 3M12 21l-3-3M12 21l3-3M3 12l3-3M3 12l3 3M21 12l-3-3M21 12l-3 3",
  undo: "M9 7L4 12l5 5M4 12h11a5 5 0 010 10h-2",
  redo: "M15 7l5 5-5 5M20 12H9a5 5 0 000 10h2",
  play: "M7 4l13 8-13 8z",
  help: "M9 9a3 3 0 116 0c0 2-3 2.5-3 5M12 18v.5",
  eye: "M2 12s3.5-7 10-7 10 7 10 7-3.5 7-10 7S2 12 2 12zM12 9a3 3 0 100 6 3 3 0 000-6z",
  eyeOff: "M3 3l18 18M10.5 5.2A10 10 0 0112 5c6.5 0 10 7 10 7a17 17 0 01-3 3.8M6.5 6.6C3.7 8.4 2 12 2 12s3.5 7 10 7a9.6 9.6 0 004.5-1.1",
  lock: "M6 11h12v9H6zM8.5 11V8a3.5 3.5 0 017 0v3",
  unlock: "M6 11h12v9H6zM8.5 11V8a3.5 3.5 0 016.6-1.6",
  plus: "M12 5v14M5 12h14",
  duplicate: "M8 8h12v12H8zM4 16V4h12",
  trash: "M4 7h16M10 7V4h4v3M6 7l1 13h10l1-13M10 11v6M14 11v6",
  mirror: "M12 3v18M9 6L3 18h6zM15 6l6 12h-6z",
  flip: "M3 12h18M6 9L18 3v6zM6 15l12 6v-6z",
  rotateCW: "M20 12a8 8 0 11-2.3-5.7M20 4v5h-5",
  rotateCCW: "M4 12a8 8 0 102.3-5.7M4 4v5h5",
  collision: "M3 17l6-6 4 4 8-8M3 21h18",
  image: "M4 5h16v14H4zM4 16l5-5 4 4 2-2 5 5M15.5 8.5h.01",
  save: "M5 4h11l3 3v13H5zM8 4v5h7V4M8 20v-6h8v6",
};

export function icon(name, size = 20) {
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  svg.setAttribute("viewBox", "0 0 24 24");
  svg.setAttribute("width", size);
  svg.setAttribute("height", size);
  svg.setAttribute("class", "icon-svg");
  svg.setAttribute("aria-hidden", "true");
  const entry = PATHS[name] || "";
  for (const [d, transform] of typeof entry === "string" ? [[entry]] : entry) {
    const path = document.createElementNS("http://www.w3.org/2000/svg", "path");
    path.setAttribute("d", d);
    if (transform) path.setAttribute("transform", transform);
    path.setAttribute("fill", "none");
    path.setAttribute("stroke", "currentColor");
    path.setAttribute("stroke-width", "1.8");
    path.setAttribute("stroke-linecap", "round");
    path.setAttribute("stroke-linejoin", "round");
    svg.append(path);
  }
  return svg;
}

// Fills [data-icon] placeholders in the static HTML.
export function hydrateIcons(root = document) {
  for (const el of root.querySelectorAll("[data-icon]")) {
    if (!el.querySelector(".icon-svg")) el.prepend(icon(el.dataset.icon, Number(el.dataset.iconSize) || 18));
  }
}
