import http.server
import subprocess
import threading
import time


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path.endswith("/redirect"):
            self.send_response(302)
            self.send_header("Location", "/test.bin")
            self.end_headers()
            return
        if self.path.endswith("/slow"):
            time.sleep(0.3)
        if self.path.endswith("/timeout"):
            time.sleep(12)
        self.send_response(200)
        self.send_header("Content-Length", "1000000")
        self.end_headers()
        try:
            self.wfile.write(b"x" * 1000000)
        except (BrokenPipeError, ConnectionResetError):
            pass


with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
    threading.Thread(target=server.serve_forever, daemon=True).start()
    subprocess.run(
        ["target/panels", f"http://127.0.0.1:{server.server_port}/test.bin",
         "--check", "-private", "NO", "-autoCheck", "NO"],
        check=True, timeout=75,
    )
