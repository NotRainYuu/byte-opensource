import os
import sys
import ctypes
from ctypes import wintypes

from PyQt6.QtWidgets import (
    QApplication, QWidget, QPushButton, QPlainTextEdit,
    QVBoxLayout, QHBoxLayout, QMessageBox
)
from PyQt6.QtGui import QFont

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROBLOX_EXE = "robloxplayerbeta.exe"

k32 = ctypes.WinDLL("kernel32", use_last_error=True)

TH32CS_SNAPPROCESS = 0x00000002
INVALID_HANDLE_VALUE = ctypes.c_void_p(-1).value
SYNCHRONIZE = 0x00100000
PROCESS_QUERY_LIMITED_INFORMATION = 0x1000
WAIT_TIMEOUT = 0x00000102
MOVEFILE_REPLACE_EXISTING = 0x00000001

k32.CreateToolhelp32Snapshot.restype = wintypes.HANDLE
k32.CreateToolhelp32Snapshot.argtypes = [wintypes.DWORD, wintypes.DWORD]
k32.CloseHandle.argtypes = [wintypes.HANDLE]
k32.OpenProcess.restype = wintypes.HANDLE
k32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
k32.WaitForSingleObject.restype = wintypes.DWORD
k32.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
k32.MoveFileExW.restype = wintypes.BOOL
k32.MoveFileExW.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR, wintypes.DWORD]


class PROCESSENTRY32W(ctypes.Structure):
    _fields_ = [
        ("dwSize", wintypes.DWORD),
        ("cntUsage", wintypes.DWORD),
        ("th32ProcessID", wintypes.DWORD),
        ("th32DefaultHeapID", ctypes.POINTER(ctypes.c_ulong)),
        ("th32ModuleID", wintypes.DWORD),
        ("cntThreads", wintypes.DWORD),
        ("th32ParentProcessID", wintypes.DWORD),
        ("pcPriClassBase", ctypes.c_long),
        ("dwFlags", wintypes.DWORD),
        ("szExeFile", ctypes.c_wchar * 260),
    ]


def is_process_alive(pid: int) -> bool:
    h = k32.OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, False, pid)
    if not h:
        return False
    wait = k32.WaitForSingleObject(h, 0)
    k32.CloseHandle(h)
    return wait == WAIT_TIMEOUT


def get_com_root() -> str:
    local_app_data = os.environ.get("LOCALAPPDATA", "")
    if not local_app_data:
        return ""
    return os.path.join(local_app_data, "ByteInternal", "Com")


def discover_attached_pids():
    com_root = get_com_root()
    pids = []
    if not com_root or not os.path.exists(com_root):
        return pids

    try:
        entries = os.listdir(com_root)
    except Exception:
        return pids

    for name in entries:
        if not name.isdigit():
            continue
        pid = int(name)
        pid_dir = os.path.join(com_root, name)
        if not os.path.isdir(pid_dir):
            continue

        if not is_process_alive(pid):
            try:
                import shutil
                shutil.rmtree(pid_dir, ignore_errors=True)
            except Exception:
                pass
            continue

        pids.append(pid)

    return pids


def execute_script(script: str) -> int:
    com_root = get_com_root()
    if not com_root:
        raise RuntimeError("LOCALAPPDATA bulunamadı.")

    pids = discover_attached_pids()
    if not pids:
        raise RuntimeError("Byte inject edilmiş aktif bir Roblox bulunamadı!")

    written = 0
    script_bytes = script.encode("utf-8")

    for pid in pids:
        pid_dir = os.path.join(com_root, str(pid))
        os.makedirs(pid_dir, exist_ok=True)

        target_file = os.path.join(pid_dir, "txt.txt")
        tmp_file = os.path.join(pid_dir, "txt.txt.tmp")

        try:
            with open(tmp_file, "wb") as f:
                f.write(script_bytes)

            if k32.MoveFileExW(tmp_file, target_file, MOVEFILE_REPLACE_EXISTING):
                written += 1
            else:
                if os.path.exists(tmp_file):
                    os.replace(tmp_file, target_file)
                written += 1
        except Exception:
            continue

    if written == 0:
        raise RuntimeError("Komut dosyası hiçbir Roblox process'ine iletilemedi.")

    return written


class ByteClientUI(QWidget):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("Byte")
        self.resize(640, 460)

        self.text_box = QPlainTextEdit()
        self.text_box.setPlaceholderText("-- your script here")
        self.text_box.setFont(QFont("Consolas", 11))

        self.btn_execute = QPushButton("Execute")
        self.btn_execute.clicked.connect(self.execute_payload)

        self.btn_clear = QPushButton("Clear")
        self.btn_clear.clicked.connect(self.text_box.clear)

        self.btn_roblox = QPushButton("Roblox")
        self.btn_roblox.clicked.connect(self.run_roblox)

        buttons = QHBoxLayout()
        buttons.addWidget(self.btn_execute)
        buttons.addWidget(self.btn_clear)
        buttons.addWidget(self.btn_roblox)

        layout = QVBoxLayout()
        layout.addWidget(self.text_box)
        layout.addLayout(buttons)
        self.setLayout(layout)

        self.setStyleSheet("""
            QWidget { background:#15151a; color:#e8e8ec; }
            QPlainTextEdit { background:#0f0f13; border:1px solid #2a2a33; border-radius:6px; padding:6px; }
            QPushButton { background:#2a2a33; border:none; border-radius:6px; padding:8px 18px; font-weight:bold; }
            QPushButton:hover { background:#3a3a46; }
            QPushButton:pressed { background:#4a4a58; }
        """)

    def execute_payload(self):
        script = self.text_box.toPlainText()
        if not script.strip():
            QMessageBox.warning(self, "Execute", "Script kutusu boş!")
            return
        try:
            targets = execute_script(script)
        except Exception as e:
            QMessageBox.critical(self, "Execute Hatası", str(e))

    def run_roblox(self):
        try:
            ctypes.windll.shell32.ShellExecuteW(
                None, "open",
                "roblox://",
                None, None, 0
            )
        except Exception as e:
            QMessageBox.critical(self, "Roblox", str(e))


if __name__ == "__main__":
    app = QApplication(sys.argv)
    client = ByteClientUI()
    client.show()
    sys.exit(app.exec())
