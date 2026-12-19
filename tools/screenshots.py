"""Takes the README screenshots (docs/media/screenshot-*.png) of the real app.

Like mcp_demo.py it plays an agent: starts sillyclipforge-mcp.exe (which starts SillyClipforge), builds a small
project from the Library over MCP, sizes the window and captures it with PrintWindow; tabs are switched by posting
clicks to the window (nothing is clicked or typed on the desktop, no sound is played). The app is closed at the end.

Usage: py -3 -I tools/screenshots.py --build build/windows/Release
       --ffmpeg deps/ffmpeg-9.0-lgpl-shared/bin/ffmpeg.exe --out docs/media
"""

import argparse
import ctypes
import os
import subprocess
import sys
import tempfile
import time

sys.dont_write_bytecode = True  # importing mcp_demo must not leave __pycache__ in tools/
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mcp_demo import Agent, capture, clipforge_process_id, main_window, run, user32  # noqa: E402

# Physical pixels of the captured window (the owner's screen runs at 141 % scaling).
WINDOW_WIDTH, WINDOW_HEIGHT = 2400, 1400
SETTLE_SECONDS = 2.5
WM_LBUTTONDOWN, WM_LBUTTONUP, WM_MOUSEMOVE, WM_ACTIVATE, MK_LBUTTON = 0x0201, 0x0202, 0x0200, 0x0006, 0x0001


def click(handle, x, y):
    """Posts a left click at window coordinates (client area = window - frame)."""
    point = ctypes.wintypes.POINT(x, y)
    rect = ctypes.wintypes.RECT()
    user32.GetWindowRect(handle, ctypes.byref(rect))
    point.x += rect.left
    point.y += rect.top
    user32.ScreenToClient(handle, ctypes.byref(point))
    position = (point.y << 16) | (point.x & 0xFFFF)
    user32.PostMessageW(handle, WM_ACTIVATE, 1, 0)
    user32.PostMessageW(handle, WM_LBUTTONDOWN, 1, position)
    user32.PostMessageW(handle, WM_LBUTTONUP, 0, position)


def drag(handle, start, end):
    """Posts a left-button drag from start to end (window coordinates), e.g. to move a splitter."""
    def position(x, y):
        point = ctypes.wintypes.POINT(x, y)
        rect = ctypes.wintypes.RECT()
        user32.GetWindowRect(handle, ctypes.byref(rect))
        point.x += rect.left
        point.y += rect.top
        user32.ScreenToClient(handle, ctypes.byref(point))
        return (point.y << 16) | (point.x & 0xFFFF)

    user32.PostMessageW(handle, WM_ACTIVATE, 1, 0)
    user32.PostMessageW(handle, WM_LBUTTONDOWN, MK_LBUTTON, position(*start))
    steps = 10
    for step in range(1, steps + 1):
        x = start[0] + (end[0] - start[0]) * step // steps
        y = start[1] + (end[1] - start[1]) * step // steps
        user32.PostMessageW(handle, WM_MOUSEMOVE, MK_LBUTTON, position(x, y))
        time.sleep(0.05)
    user32.PostMessageW(handle, WM_LBUTTONUP, 0, position(*end))


def save_png(ffmpeg, raw, size, out):
    # PrintWindow includes the invisible resize borders (left, right, bottom): cut them off.
    border = 8
    run(ffmpeg, ["-f", "rawvideo", "-pix_fmt", "bgra", "-s", f"{size[0]}x{size[1]}", "-i", raw,
                 "-vf", f"crop={size[0] - 2 * border}:{size[1] - border}:{border}:0", "-frames:v", "1", out])


def build_project(agent, library):
    def media(name):
        return os.path.join(library, name)

    agent.call("new_project", {})
    agent.call("import_media", {"paths": [media(name) for name in (
        "Title Neon.jpg", "Intro Swirl.mp4", "Cells Loop.mp4", "Background Aurora.jpg", "End Card.jpg",
        "Upbeat Pop.m4a", "Whoosh.wav")]})
    agent.call("create_group", {"name": "Intro", "paths": [media("Title Neon.jpg"), media("Intro Swirl.mp4")]})
    agent.call("create_group", {"name": "Sound", "paths": [media("Upbeat Pop.m4a"), media("Whoosh.wav")]})
    # The video clips one after another on Track 1.
    start = 0.0
    for name in ("Title Neon.jpg", "Intro Swirl.mp4", "Cells Loop.mp4", "End Card.jpg"):
        agent.call("add_to_timeline", {"path": media(name), "start_seconds": start, "track": 0})
        start = max(clip["end_seconds"] for clip in agent.call("get_state", {})["tracks"][0]["clips"])
    agent.call("add_to_timeline", {"path": media("Upbeat Pop.m4a"), "start_seconds": 0, "track": 1})
    agent.call("add_callout", {"shape": "Speech bubble", "text": "Welcome!", "start_seconds": 0.5,
                               "duration_seconds": 4, "x": 0.06, "y": 0.6, "width": 0.3, "height": 0.2,
                               "tail_x": 0.8, "tail_y": -0.6})
    agent.call("add_callout", {"shape": "Arrow", "start_seconds": 6, "duration_seconds": 4,
                               "x": 0.6, "y": 0.42, "width": 0.22, "height": 0.2})
    music = [clip["id"] for track in agent.call("get_state", {})["tracks"] for clip in track["clips"]
             if clip.get("path", "").endswith("Upbeat Pop.m4a")]
    agent.call("trim_clip", {"clip_id": music[0], "end_seconds": start})
    agent.call("edit_audio", {"action": "fade_out", "clip_ids": music})
    agent.call("set_playhead", {"seconds": 2.5})


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--build", required=True, help="folder with SillyClipforge.exe, sillyclipforge-mcp.exe and library/")
    parser.add_argument("--ffmpeg", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--setup", default="", help="x,y,n;... clicks (window pixels, n times each) or "
                        "drag=x1,y1,x2,y2 before the first capture, e.g. the splitter above the timeline, the "
                        "timeline's zoom-in button and its scroll bar")
    parser.add_argument("--clicks", default="", help="name=x,y;... tabs to click (window pixels) for extra captures")
    options = parser.parse_args()
    sys.stdout.reconfigure(encoding="utf-8")
    user32.SetProcessDPIAware()
    os.makedirs(options.out, exist_ok=True)
    folder = tempfile.mkdtemp(prefix="sillyclipforge-screenshots-")
    library = os.path.abspath(os.path.join(options.build, "library"))
    if clipforge_process_id():
        sys.exit("Close SillyClipforge first: the script starts its own.")

    agent = Agent(os.path.join(options.build, "sillyclipforge-mcp.exe"))
    try:
        build_project(agent, library)
        handle = main_window(clipforge_process_id())
        user32.ShowWindow(handle, 1)  # SW_SHOWNORMAL: not maximized, so the size below holds
        user32.MoveWindow(handle, 40, 20, WINDOW_WIDTH, WINDOW_HEIGHT, True)
        time.sleep(SETTLE_SECONDS)
        for item in filter(None, options.setup.split(";")):
            if item.startswith("drag="):
                x1, y1, x2, y2 = (int(v) for v in item[len("drag="):].split(","))
                drag(handle, (x1, y1), (x2, y2))
                time.sleep(0.5)
                continue
            x, y, times = (int(v) for v in item.split(","))
            for _ in range(times):
                click(handle, x, y)
                time.sleep(0.3)
        time.sleep(SETTLE_SECONDS)
        shots = [("main", None)]
        for item in filter(None, options.clicks.split(";")):
            name, at = item.split("=")
            shots.append((name, tuple(int(v) for v in at.split(","))))
        for name, at in shots:
            if at:
                click(handle, *at)
                time.sleep(SETTLE_SECONDS)
            raw = os.path.join(folder, f"{name}.bgra")
            size = capture(handle, raw)
            out = os.path.join(options.out, f"screenshot-{name}.png")
            save_png(options.ffmpeg, raw, size, out)
            print(f"✔ {out}", flush=True)
    finally:
        agent.close()
        process_id = clipforge_process_id()
        if process_id:
            subprocess.run(["taskkill", "/PID", str(process_id), "/F"], capture_output=True)


if __name__ == "__main__":
    main()
