"""Screen-record the demo in the real 3-pane Windows Terminal layout.

Opens demo/open_layout.ps1 (Dashboard | Internal Logs | Experiment Runner),
then for each clip types and runs `demo.sh` in the runner pane and records the
terminal window's screen area to presentation/demo-videos/<clip>.webm.
Keep the window on top and do not use the PC while it records.

    python demo/screen_record.py [--ip 192.168.56.101] [clip ids ...]
Needs: the VM prepared with demo/prep_demo.ps1 -NoWindows, no other dashboard
on UDP 5005, Pillow + opencv-python.
"""
import argparse
import ctypes
import ctypes.wintypes as W
import pathlib
import subprocess
import tempfile
import threading
import time

import cv2
import numpy as np
from PIL import ImageGrab

REPO = pathlib.Path(__file__).resolve().parent.parent
OUT = REPO / "presentation" / "demo-videos"
FPS = 10
OUT_W = 1920

CLIPS = [
    ("normal_flash", "resolution flash 5"),
    ("baseline_cpa", "baseline cpa_controlled 10"),
    ("baseline_cpb", "baseline flood_rise 10"),
    ("pi_only_cpa", "pi_only cpa_controlled 10"),
    ("resolution_cpa", "resolution cpa_controlled 10"),
    ("resolution_cpb", "resolution flood_rise 20"),
    ("fault_bad_msg", "resolution bad_msg 8"),
    ("fault_stall", "resolution stall_sampler 8"),
    ("fault_kill_broker", "resolution kill_broker 30"),
]

ctypes.windll.shcore.SetProcessDpiAwareness(2)
U = ctypes.windll.user32
TITLES = ("Dashboard", "Internal Logs", "Experiment Runner")


def find_window():
    found = []

    @ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
    def cb(h, _):
        cls = ctypes.create_unicode_buffer(256)
        U.GetClassNameW(h, cls, 256)
        if cls.value == "CASCADIA_HOSTING_WINDOW_CLASS" and U.IsWindowVisible(h):
            t = ctypes.create_unicode_buffer(256)
            U.GetWindowTextW(h, t, 256)
            if any(x in t.value for x in TITLES):
                found.append(h)
        return True
    U.EnumWindows(cb, 0)
    return found[0] if found else None


def window_rect(h):
    r = W.RECT()
    ctypes.windll.dwmapi.DwmGetWindowAttribute(h, 9, ctypes.byref(r), ctypes.sizeof(r))
    return r.left, r.top, r.right, r.bottom


def bring_front(h):
    U.ShowWindow(h, 3)  # maximize
    U.keybd_event(0x12, 0, 0, 0)  # Alt tap lets SetForegroundWindow succeed
    U.SetForegroundWindow(h)
    U.keybd_event(0x12, 0, 2, 0)


class Recorder(threading.Thread):
    def __init__(self, h, path):
        super().__init__(daemon=True)
        self.h, self.path, self.stop_flag = h, path, threading.Event()

    def run(self):
        bbox = window_rect(self.h)
        w, hgt = bbox[2] - bbox[0], bbox[3] - bbox[1]
        ow = OUT_W
        oh = int(round(hgt * ow / w / 2)) * 2
        vw = cv2.VideoWriter(str(self.path), cv2.VideoWriter_fourcc(*"VP80"), FPS, (ow, oh))
        t0, n, last = time.monotonic(), 0, None
        while not self.stop_flag.is_set():
            img = ImageGrab.grab(bbox=bbox, all_screens=True)
            frame = cv2.resize(cv2.cvtColor(np.asarray(img), cv2.COLOR_RGB2BGR), (ow, oh),
                               interpolation=cv2.INTER_AREA)
            due = int((time.monotonic() - t0) * FPS) + 1
            while n < due:  # keep real timing even if a grab is slow
                vw.write(frame)
                n += 1
            last = time.monotonic()
            time.sleep(max(0, t0 + n / FPS - last))
        vw.release()


def close_old_layout():
    """Close a 3-pane window left by an earlier run (frees UDP 5005)."""
    subprocess.run(["powershell", "-NoProfile", "-Command",
                    "Get-CimInstance Win32_Process | Where-Object { $_.CommandLine -match "
                    "'host/dashboard.py --bind|follow_logs.sh|runner_pane.ps1' } | "
                    "ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }"],
                   check=False)
    h = find_window()
    if h:
        U.PostMessageW(h, 0x0010, 0, 0)  # WM_CLOSE
        time.sleep(2)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ip", default="192.168.56.101")
    ap.add_argument("ids", nargs="*")
    a = ap.parse_args()
    clips = [c for c in CLIPS if not a.ids or c[0] in a.ids]
    OUT.mkdir(parents=True, exist_ok=True)
    close_old_layout()
    q = pathlib.Path(tempfile.mkdtemp(prefix="flooddemo-q-"))
    subprocess.run(["ssh", "-n", "-o", "BatchMode=yes", "-o", "MACs=hmac-sha2-256", f"root@{a.ip}",
                    "rm -rf /tmp/flood-demo/logs/*"], check=False)
    subprocess.run(["powershell", "-ExecutionPolicy", "Bypass", "-File",
                    str(REPO / "demo" / "open_layout.ps1"), "-Ip", a.ip, "-Queue", str(q)], check=True)
    h = None
    for _ in range(40):
        h = find_window()
        if h:
            break
        time.sleep(0.5)
    if not h:
        raise SystemExit("Windows Terminal window not found")
    time.sleep(4)  # panes start, ssh connects, dashboard prints its banner
    for cid, args in clips:
        bring_front(h)
        time.sleep(1)
        rec = Recorder(h, OUT / f"{cid}.webm")
        rec.start()
        time.sleep(1.0)
        t0 = time.monotonic()
        (q / "next.txt").write_text(f"sh /tmp/flood-demo/demo.sh {args}", encoding="ascii")
        while not (q / "done.txt").exists():
            time.sleep(0.2)
        (q / "done.txt").unlink()
        time.sleep(5)  # dashboard shows the stale link after the run
        rec.stop_flag.set()
        rec.join()
        print(f"{cid}: {time.monotonic() - t0:.1f} s -> {OUT / (cid + '.webm')}", flush=True)
    (q / "next.txt").write_text("exit", encoding="ascii")  # runner pane drops to a live ssh shell
    print("done; the 3-pane window stays open for live use")


if __name__ == "__main__":
    main()
