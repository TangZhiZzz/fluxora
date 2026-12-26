import subprocess, http.server,threading
class Handler(http.server.BaseHTTPRequestHandler):
 def do_GET(self):
  self.send_response(200)
  self.send_header('Content-Length','1000000')
  self.end_headers()
  try:self.wfile.write(b'x'*1000000)
  except BrokenPipeError:pass
with http.server.ThreadingHTTPServer(('127.0.0.1',0),Handler) as server:
 threading.Thread(target=server.serve_forever,daemon=True).start()
 subprocess.run(['target/panels',f'http://127.0.0.1:{server.server_port}/test.bin','--check','-private','NO'],check=True)
