import os
import sys
import json
import time
import urllib.request
import subprocess
import winreg
from pathlib import Path

VC_REDIST_URL = "https://aka.ms/vs/17/release/vc_redist.x64.exe"
WEBVIEW2_URL = "https://go.microsoft.com/fwlink/p/?LinkId=2124703"

def get_default_byte_dir():
    local_app_data = os.environ.get("LOCALAPPDATA", os.path.expanduser("~\\AppData\\Local"))
    return os.path.join(local_app_data, "Byte")

def check_vc_redist():
    sys32 = os.path.join(os.environ.get("SystemRoot", "C:\\Windows"), "System32")
    if os.path.exists(os.path.join(sys32, "vcruntime140.dll")) and os.path.exists(os.path.join(sys32, "msvcp140.dll")):
        return True
    try:
        key = winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\X64")
        installed, _ = winreg.QueryValueEx(key, "Installed")
        winreg.CloseKey(key)
        return bool(installed)
    except:
        return False

def check_webview2():
    paths = [
        r"SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}",
        r"SOFTWARE\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}"
    ]
    for p in paths:
        try:
            key = winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, p)
            pv, _ = winreg.QueryValueEx(key, "pv")
            winreg.CloseKey(key)
            if pv and pv != "0.0.0.0":
                return True
        except:
            pass
    program_files = os.environ.get("ProgramFiles(x86)", os.environ.get("ProgramFiles", "C:\\Program Files"))
    edge_wv2 = os.path.join(program_files, "Microsoft", "EdgeWebView", "Application")
    return os.path.exists(edge_wv2)

def check_roblox():
    local_app_data = os.environ.get("LOCALAPPDATA", os.path.expanduser("~\\AppData\\Local"))
    roblox_dir = os.path.join(local_app_data, "Roblox")
    bloxstrap_dir = os.path.join(local_app_data, "Bloxstrap")
    fishstrap_dir = os.path.join(local_app_data, "Fishstrap")
    return os.path.exists(roblox_dir) or os.path.exists(bloxstrap_dir) or os.path.exists(fishstrap_dir)

def check_and_create_dirs(target_dir):
    try:
        for folder in ["workspace", "script", "autoexc"]:
            os.makedirs(os.path.join(target_dir, folder), exist_ok=True)
        return True
    except:
        return False

def download_file(url, dest_path, desc):
    print(f"[*] Downloading {desc} via Python...")
    def reporthook(count, block_size, total_size):
        if total_size > 0:
            percent = min(100, int(count * block_size * 100 / total_size))
            hashes = '#' * (percent // 5)
            spaces = ' ' * (20 - (percent // 5))
            sys.stdout.write(f"\r    [{hashes}{spaces}] {percent}%")
            sys.stdout.flush()
    try:
        urllib.request.urlretrieve(url, dest_path, reporthook=reporthook)
        print(f"\n[+] {desc} downloaded successfully.")
        return True
    except Exception as e:
        print(f"\n[-] Download failed for {desc}: {e}")
        return False

def install_vc_redist():
    temp_dir = os.environ.get("TEMP", "C:\\Windows\\Temp")
    exe_path = os.path.join(temp_dir, "byte_vc_redist_x64.exe")
    if download_file(VC_REDIST_URL, exe_path, "Visual C++ 2015-2022 Redistributable"):
        print("[*] Installing Visual C++ Redistributable...")
        try:
            subprocess.run([exe_path, "/quiet", "/norestart"], check=True)
            print("[+] VC++ Redistributable installed.")
            return True
        except Exception as e:
            print(f"[-] Installation failed: {e}")
            return False
    return False

def install_webview2():
    temp_dir = os.environ.get("TEMP", "C:\\Windows\\Temp")
    exe_path = os.path.join(temp_dir, "byte_webview2_setup.exe")
    if download_file(WEBVIEW2_URL, exe_path, "Microsoft Edge WebView2 Runtime"):
        print("[*] Installing WebView2 Runtime...")
        try:
            subprocess.run([exe_path, "/silent", "/install"], check=True)
            print("[+] WebView2 installed.")
            return True
        except Exception as e:
            print(f"[-] Installation failed: {e}")
            return False
    return False

def main():
    target_dir = get_default_byte_dir()
    do_install = False
    as_json = False

    args = sys.argv[1:]
    i = 0
    while i < len(args):
        arg = args[i]
        if arg == "--install":
            do_install = True
        elif arg == "--json":
            as_json = True
        elif arg == "--target" and i + 1 < len(args):
            target_dir = args[i + 1]
            i += 1
        i += 1

    vc_ok = check_vc_redist()
    wv2_ok = check_webview2()
    rbx_ok = check_roblox()
    dirs_ok = check_and_create_dirs(target_dir)

    if do_install:
        if not vc_ok:
            vc_ok = install_vc_redist()
        if not wv2_ok:
            wv2_ok = install_webview2()

    all_ready = vc_ok and wv2_ok and dirs_ok

    if as_json:
        result = {
            "ok": all_ready,
            "target_dir": target_dir,
            "vc_redist": vc_ok,
            "webview2": wv2_ok,
            "roblox": rbx_ok,
            "directories": dirs_ok
        }
        print(json.dumps(result))
        return 0 if all_ready else 1

    print("=" * 62)
    print("   ____             __              ______               ")
    print("  / __ )  __  __   / /_  ___       / ____/  ____   _   __")
    print(" / __  | / / / /  / __/ / _ \\     / __/    / __ \\ | | / /")
    print("/ /_/ / / /_/ /  / /_  /  __/    / /___   / / / / | |/ / ")
    print("\\____/  \\__, /   \\__/  \\___/    /_____/  /_/ /_/  |___/  ")
    print("        /____/                                           ")
    print("       BYTE ENVIRONMENT MANAGER & DOWNLOADER (PYTHON)    ")
    print("=" * 62)
    print(f" [*] Target Directory:          {target_dir}")
    print(f" [*] Visual C++ Redistributable: {'[READY]' if vc_ok else '[MISSING]'}")
    print(f" [*] Microsoft WebView2 Runtime: {'[READY]' if wv2_ok else '[MISSING]'}")
    print(f" [*] Roblox Client Environment:  {'[READY]' if rbx_ok else '[NOT DETECTED]'}")
    print(f" [*] Byte Core Directories:      {'[READY]' if dirs_ok else '[ERROR]'}")
    print("-" * 62)

    if all_ready:
        print(" [+] All required environments are verified and ready.")
    else:
        print(" [-] Some required environments need installation.")
        if not do_install:
            print(" [*] Re-run with --install to download and install missing components.")
    print("=" * 62)
    return 0 if all_ready else 1

if __name__ == "__main__":
    sys.exit(main())
