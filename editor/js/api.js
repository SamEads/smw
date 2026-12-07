// Talks to the editor's backend: the application in editor/app (smw_editor).

async function request(method, url, body) {
  const options = { method, headers: { "X-Editor": "1" } };
  if (body !== undefined) {
    options.headers["Content-Type"] = "application/json";
    options.body = typeof body === "string" ? body : JSON.stringify(body);
  }
  const response = await fetch(url, options);
  const data = await response.json().catch(() => ({}));
  if (!response.ok) throw new Error(data.error || `${method} ${url}: ${response.status}`);
  return data;
}

export const api = {
  levels: () => request("GET", "/api/levels"),
  tilesets: () => request("GET", "/api/tilesets"),
  files: (dir, ext = "png") => request("GET", `/api/files?dir=${encodeURIComponent(dir)}&ext=${ext}`),
  async loadLevel(name) {
    const response = await fetch(`/assets/levels/${encodeURIComponent(name)}.json`, { cache: "no-store" });
    if (!response.ok) throw new Error(`can't open level '${name}'`);
    return response.json();
  },
  async loadProject() {
    const response = await fetch("/assets/project.json", { cache: "no-store" });
    if (!response.ok) throw new Error("can't open assets/project.json");
    return response.json();
  },
  // The kinds of object a level can place, and their fields, from the game.
  objects: () => request("GET", "/api/objects"),
  // How the game draws an object: { png, origin, body }, or { empty: true }
  // if it draws nothing or can't make the object.
  async preview(object) {
    const response = await fetch(`/api/preview?object=${encodeURIComponent(JSON.stringify(object))}`, { headers: { "X-Editor": "1" } });
    return response.json().catch(() => ({ empty: true }));
  },
  // Art changed on disk: the backend should read it again.
  refresh: () => request("POST", "/api/refresh").catch(() => null),
  saveLevel: (name, text) => request("PUT", `/api/levels/${encodeURIComponent(name)}`, text),
  saveProject: (text) => request("PUT", "/api/project", text),
  play: (level, at) => request("POST", "/api/play", at ? { level, x: at.x, y: at.y } : { level }),
};
