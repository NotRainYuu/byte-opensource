import http.server
import socketserver
import json
import os
import subprocess

PORT = 8765
DIRECTORY = os.path.join(os.path.dirname(os.path.abspath(__file__)), "ui")

class PureUIHandler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=DIRECTORY, **kwargs)

    def do_GET(self):
        # 模拟本地 C++ 原生桥接服务状态接口，直接给前端放行
        if self.path.startswith("/auth/state"):
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Access-Control-Allow-Origin", "*")
            self.end_headers()
            data = {
                "authed": True,
                "tier": "Pro",
                "license_status": "active",
                "key": "IRIS-COMMUNITY-KEY",
                "username": "IrisUser",
                "service": {"status": "up"}
            }
            self.wfile.write(json.dumps(data).encode("utf-8"))
            return
            
        elif self.path.startswith("/status"):
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Access-Control-Allow-Origin", "*")
            self.end_headers()
            data = {
                "attached": False,
                "pids": [],
                "target": "Ready",
                "version": "1.0.0"
            }
            self.wfile.write(json.dumps(data).encode("utf-8"))
            return

        elif self.path.startswith("/settings"):
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Access-Control-Allow-Origin", "*")
            self.end_headers()
            data = {
                "autoInject": False,
                "autoUpdate": False,
                "tabSize": 4,
                "windowW": 1200,
                "windowH": 750
            }
            self.wfile.write(json.dumps(data).encode("utf-8"))
            return

        super().do_GET()

    def do_POST(self):
        # 拦截所有按钮点击与操作，返回成功，不执行任何实际系统动作
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Access-Control-Allow-Origin", "*")
        self.end_headers()
        self.wfile.write(b'{"ok":true}')

    def end_headers(self):
        self.send_header('Cache-Control', 'no-store, no-cache, must-revalidate')
        super().end_headers()

def main():
    os.chdir(DIRECTORY)
    socketserver.TCPServer.allow_reuse_address = True
    with socketserver.TCPServer(("127.0.0.1", PORT), PureUIHandler) as httpd:
        edge_path = r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
        url = f"http://127.0.0.1:{PORT}/index.html"
        
        app_args = [
            edge_path,
            f"--app={url}",
            "--window-size=1280,800",
            "--disable-extensions"
        ]
        
        if os.path.exists(edge_path):
            subprocess.Popen(app_args)
        else:
            import webbrowser
            webbrowser.open(url)
            
        print(f"IRIS / Byte Pure UI is live: {url}")
        try:
            httpd.serve_forever()
        except KeyboardInterrupt:
            pass

if __name__ == "__main__":
    main()
