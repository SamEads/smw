#!/usr/bin/env python3
"""Level editor server.

    python3 editor/server.py              # serves http://127.0.0.1:8765 and opens it
    python3 editor/server.py --port 9000 --no-browser

Serves the editor and assets/ (read-only), and the small API the editor uses
to list, save and play-test levels. Only listens on 127.0.0.1.
"""

import argparse
import json
import mimetypes
import os
import re
import subprocess
import sys
import tempfile
import threading
import webbrowser
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, unquote, urlparse

ROOT = Path(__file__).resolve().parent.parent
EDITOR = ROOT / "editor"
ASSETS = ROOT / "assets"
LEVELS = ASSETS / "levels"
PROJECT = ASSETS / "project.json"
GAME_DIR = ROOT / "build" / "bin"
GAME = GAME_DIR / ("smw.exe" if os.name == "nt" else "smw")

LEVEL_NAME = re.compile(r"^[A-Za-z0-9_\-]+$")

mimetypes.add_type("text/javascript", ".js")
mimetypes.add_type("application/json", ".json")
mimetypes.add_type("audio/ogg", ".ogg")


def inside(base: Path, relative: str) -> Path | None:
    """base/relative, or None if it escapes base."""
    path = (base / relative).resolve()
    try:
        path.relative_to(base.resolve())
    except ValueError:
        return None
    return path


def write_atomically(path: Path, text: str) -> None:
    # Write a temp file and rename it over the target, so the game's hot
    # reload never reads a half-written file.
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, temp = tempfile.mkstemp(dir=path.parent, prefix="." + path.name, suffix=".tmp")
    # mkstemp makes the file owner-only; keep the target's permissions (or
    # the usual ones for a new file).
    if path.exists():
        mode = path.stat().st_mode & 0o777
    else:
        umask = os.umask(0)
        os.umask(umask)
        mode = 0o666 & ~umask
    try:
        os.chmod(fd, mode)
        with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as out:
            out.write(text)
        os.replace(temp, path)
    except BaseException:
        if os.path.exists(temp):
            os.unlink(temp)
        raise


def check_level(path: Path) -> dict:
    """Asks the game to load the level (smw --check). Reports what it said."""
    if not GAME.exists():
        return {"ran": False, "ok": True, "message": "game not built; level not checked"}
    try:
        result = subprocess.run(
            [str(GAME), "--check", str(path)],
            cwd=GAME_DIR,
            capture_output=True,
            text=True,
            timeout=20,
        )
    except (OSError, subprocess.TimeoutExpired) as error:
        return {"ran": False, "ok": True, "message": f"couldn't run the game to check: {error}"}
    output = (result.stdout + result.stderr).strip()
    return {"ran": True, "ok": result.returncode == 0, "message": output}


class Handler(BaseHTTPRequestHandler):
    server_version = "SMWEditor/1"

    # ------------------------------------------------------------ helpers

    def log_message(self, format, *args):  # quieter: only errors
        if args and isinstance(args[1], str) and args[1].startswith(("4", "5")):
            super().log_message(format, *args)

    def send_json(self, value, status=HTTPStatus.OK):
        body = json.dumps(value).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def send_error_json(self, status, message):
        self.send_json({"error": message}, status)

    def send_file(self, path: Path):
        if not path or not path.is_file():
            self.send_error_json(HTTPStatus.NOT_FOUND, "not found")
            return
        data = path.read_bytes()
        self.send_response(HTTPStatus.OK)
        self.send_header("Content-Type", mimetypes.guess_type(path.name)[0] or "application/octet-stream")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def read_body(self) -> bytes:
        length = int(self.headers.get("Content-Length") or 0)
        return self.rfile.read(length)

    def trusted(self) -> bool:
        # Only this page may talk to the API: the Host must be us (no DNS
        # rebinding), and writes must carry a header a cross-site form can't send.
        host = (self.headers.get("Host") or "").split(":")[0]
        if host not in ("127.0.0.1", "localhost"):
            self.send_error_json(HTTPStatus.FORBIDDEN, "bad host")
            return False
        if self.command != "GET" and self.headers.get("X-Editor") != "1":
            self.send_error_json(HTTPStatus.FORBIDDEN, "missing X-Editor header")
            return False
        return True

    # ------------------------------------------------------------- routes

    def do_GET(self):
        if not self.trusted():
            return
        url = urlparse(self.path)
        path = unquote(url.path)

        if path == "/api/levels":
            names = sorted(p.stem for p in LEVELS.glob("*.json"))
            self.send_json({"levels": names, "gameBuilt": GAME.exists()})
        elif path == "/api/tilesets":
            tilesets = {}
            for folder in sorted((ASSETS / "tilesets").iterdir()):
                if folder.is_dir():
                    tilesets[folder.name] = sorted(p.stem for p in folder.glob("*.png"))
            self.send_json({"tilesets": tilesets})
        elif path == "/api/files":
            query = parse_qs(url.query)
            folder = inside(ASSETS, query.get("dir", [""])[0])
            ext = query.get("ext", ["png"])[0]
            if not folder or not folder.is_dir():
                self.send_json({"files": []})
                return
            files = sorted(p.relative_to(ASSETS).as_posix() for p in folder.rglob(f"*.{ext}"))
            self.send_json({"files": files})
        elif path.startswith("/assets/"):
            self.send_file(inside(ASSETS, path[len("/assets/"):]))
        else:
            relative = "index.html" if path in ("/", "") else path.lstrip("/")
            if relative.endswith(".py"):
                self.send_error_json(HTTPStatus.NOT_FOUND, "not found")
                return
            self.send_file(inside(EDITOR, relative))

    def do_PUT(self):
        if not self.trusted():
            return
        path = unquote(urlparse(self.path).path)
        body = self.read_body().decode("utf-8")
        try:
            json.loads(body)
        except json.JSONDecodeError as error:
            self.send_error_json(HTTPStatus.BAD_REQUEST, f"not JSON: {error}")
            return

        if path == "/api/project":
            write_atomically(PROJECT, body)
            self.send_json({"saved": "project.json"})
        elif path.startswith("/api/levels/"):
            name = path[len("/api/levels/"):]
            if not LEVEL_NAME.match(name):
                self.send_error_json(HTTPStatus.BAD_REQUEST, "level names are letters, digits, - and _")
                return
            target = LEVELS / f"{name}.json"
            write_atomically(target, body)
            self.send_json({"saved": f"levels/{name}.json", "check": check_level(target)})
        else:
            self.send_error_json(HTTPStatus.NOT_FOUND, "not found")

    def do_POST(self):
        if not self.trusted():
            return
        path = unquote(urlparse(self.path).path)
        if path != "/api/play":
            self.send_error_json(HTTPStatus.NOT_FOUND, "not found")
            return
        try:
            request = json.loads(self.read_body() or b"{}")
        except json.JSONDecodeError:
            self.send_error_json(HTTPStatus.BAD_REQUEST, "not JSON")
            return
        name = str(request.get("level", ""))
        if not LEVEL_NAME.match(name) or not (LEVELS / f"{name}.json").exists():
            self.send_error_json(HTTPStatus.BAD_REQUEST, f"no level '{name}'")
            return
        if not GAME.exists():
            self.send_error_json(HTTPStatus.CONFLICT, f"the game isn't built ({GAME.relative_to(ROOT)})")
            return
        command = [str(GAME), str(LEVELS / f"{name}.json")]
        if "x" in request and "y" in request:
            command += ["--at", str(float(request["x"])), str(float(request["y"]))]
        subprocess.Popen(command, cwd=GAME_DIR, start_new_session=True)
        self.send_json({"launched": True})


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--no-browser", action="store_true")
    args = parser.parse_args()

    server = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    url = f"http://127.0.0.1:{args.port}/"
    print(f"Level editor at {url}  (Ctrl+C to stop)")
    if not args.no_browser:
        threading.Timer(0.3, lambda: webbrowser.open(url)).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print()
    finally:
        server.server_close()


if __name__ == "__main__":
    sys.exit(main())
