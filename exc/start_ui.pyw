# -*- coding: utf-8 -*-
import os
import sys
import time
import socket
import threading
import subprocess
import webbrowser
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer

PORT = 8735

# Locate ui folder
base_dir = os.path.dirname(os.path.abspath(__file__))
if os.path.isdir(os.path.join(base_dir, "ui")):
    ui_dir = os.path.join(base_dir, "ui")
elif os.path.isfile(os.path.join(base_dir, "index.html")):
    ui_dir = base_dir
elif os.path.isdir(r"C:\Users\DG\Desktop\ByteCodes\exc\ui"):
    ui_dir = r"C:\Users\DG\Desktop\ByteCodes\exc\ui"
else:
    ui_dir = base_dir

class QuietHandler(SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=ui_dir, **kwargs)
    def log_message(self, format, *args):
        pass  # Suppress console logging

def is_port_in_use(port):
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        return s.connect_ex(('127.0.0.1', port)) == 0

def start_server():
    server = ThreadingHTTPServer(('127.0.0.1', PORT), QuietHandler)
    server.serve_forever()

if not is_port_in_use(PORT):
    t = threading.Thread(target=start_server, daemon=True)
    t.start()
    time.sleep(0.3)

url = f"http://127.0.0.1:{PORT}/index.html"

# Detect Edge or Chrome for native app window mode
browser_paths = [
    r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
    r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
    os.path.expandvars(r"%LOCALAPPDATA%\Microsoft\Edge\Application\msedge.exe"),
    r"C:\Program Files\Google\Chrome\Application\chrome.exe",
    r"C:\Program Files (x86)\Google\Chrome\Application\chrome.exe"
]

browser_bin = None
for p in browser_paths:
    if os.path.isfile(p):
        browser_bin = p
        break

if browser_bin:
    proc = subprocess.Popen([browser_bin, f"--app={url}", "--window-size=1200,780"])
    proc.wait()
else:
    webbrowser.open(url)
    time.sleep(3600)
