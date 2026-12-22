"""Try the phone page without the robot.

    python simulator.py        then open http://localhost:8123

Serves the real page from page.h and runs the real brain.h in a simulated
drain (sim.cpp). Needs g++ the first time, to build the simulation.
"""
import http.server, pathlib, re, subprocess, threading

here = pathlib.Path(__file__).resolve().parent
exe = here / "sim.exe"
sources = [here / "sim.cpp", here / "world.h", here.parent / "DrainBot/brain.h", here.parent / "DrainBot/config.h"]
if not exe.exists() or exe.stat().st_mtime < max(s.stat().st_mtime for s in sources):
    subprocess.run(["g++", "-std=gnu++17", "-O1", "-static", "-o", str(exe), str(sources[0])], check=True)
robot = subprocess.Popen([str(exe)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
lock = threading.Lock()


def ask(line):
    with lock:
        robot.stdin.write(line + "\n")
        robot.stdin.flush()
        return robot.stdout.readline()


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        path, _, query = self.path.partition("?")
        kind = "application/json"
        if path == "/":
            source = (here.parent / "DrainBot/page.h").read_text(encoding="utf-8")
            body, kind = re.search(r'R"HTML\((.*)\)HTML"', source, re.S).group(1), "text/html; charset=utf-8"
        elif path == "/api":
            body = ask("?" + query)
        elif path == "/world":                      # e.g. /world?box  /world?empty
            body = ask("!" + query)
        else:
            self.send_error(404)
            return
        data = body.encode()
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *args):
        pass


print("Open http://localhost:8123  (Ctrl+C to stop)", flush=True)
http.server.ThreadingHTTPServer(("127.0.0.1", 8123), Handler).serve_forever()
