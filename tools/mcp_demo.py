"""Records the "driving SillyClipforge from Claude Code" how-to video (docs/media/mcp-demo.mp4 and .gif).

It plays the part of the agent: starts sillyclipforge-mcp.exe (which starts SillyClipforge), sends the tool calls Claude Code
would send for each request, and captures the SillyClipforge window after every step (PrintWindow, so nothing is clicked
or typed on the desktop). FFmpeg then puts each capture under a caption with what you would type in Claude Code and
which tool Claude calls, and joins the steps into an MP4 and a GIF. Windows only; no sound is played or recorded.

Usage: py -3 tools/mcp_demo.py --build build/windows/Release --ffmpeg deps/ffmpeg-9.0-lgpl-shared/bin/ffmpeg.exe
       --out docs/media
"""

import argparse
import ctypes
import ctypes.wintypes as wintypes
import json
import os
import subprocess
import sys
import tempfile
import time

WIDTH, HEIGHT = 1920, 1080
CAPTION_HEIGHT = 190
SECONDS_PER_STEP = 4.5
# Waiting this long after a call lets the window repaint (thumbnails and filmstrips load in the background).
SETTLE_SECONDS = 1.5

user32 = ctypes.windll.user32
gdi32 = ctypes.windll.gdi32


class BitmapInfoHeader(ctypes.Structure):
    _fields_ = [("biSize", wintypes.DWORD), ("biWidth", wintypes.LONG), ("biHeight", wintypes.LONG),
                ("biPlanes", wintypes.WORD), ("biBitCount", wintypes.WORD), ("biCompression", wintypes.DWORD),
                ("biSizeImage", wintypes.DWORD), ("biXPelsPerMeter", wintypes.LONG),
                ("biYPelsPerMeter", wintypes.LONG), ("biClrUsed", wintypes.DWORD), ("biClrImportant", wintypes.DWORD)]


def main_window(process_id):
    """The SillyClipforge main window: Qt names its top-level window class ...QWindowIcon."""
    found = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def visit(handle, _):
        owner = wintypes.DWORD()
        user32.GetWindowThreadProcessId(handle, ctypes.byref(owner))
        name = ctypes.create_unicode_buffer(256)
        user32.GetClassNameW(handle, name, 256)
        if owner.value == process_id and user32.IsWindowVisible(handle) and name.value.endswith("QWindowIcon"):
            found.append(handle)
        return True

    user32.EnumWindows(visit, 0)
    return found[0] if found else None


def capture(handle, path):
    """Writes the window as raw BGRA (top-down) and returns its size."""
    rect = wintypes.RECT()
    user32.GetWindowRect(handle, ctypes.byref(rect))
    width, height = rect.right - rect.left, rect.bottom - rect.top
    screen = user32.GetDC(None)
    memory = gdi32.CreateCompatibleDC(screen)
    bitmap = gdi32.CreateCompatibleBitmap(screen, width, height)
    gdi32.SelectObject(memory, bitmap)
    user32.PrintWindow(handle, memory, 2)  # PW_RENDERFULLCONTENT: also what DirectX/OpenGL parts drew
    header = BitmapInfoHeader(ctypes.sizeof(BitmapInfoHeader), width, -height, 1, 32, 0, 0, 0, 0, 0, 0)
    pixels = ctypes.create_string_buffer(width * height * 4)
    gdi32.GetDIBits(memory, bitmap, 0, height, pixels, ctypes.byref(header), 0)
    gdi32.DeleteObject(bitmap)
    gdi32.DeleteDC(memory)
    user32.ReleaseDC(None, screen)
    with open(path, "wb") as file:
        file.write(pixels.raw)
    return width, height


class Agent:
    """A minimal MCP client over the bridge's stdio."""

    def __init__(self, bridge):
        self.process = subprocess.Popen([bridge], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True,
                                        encoding="utf-8")
        self.next_id = 0
        self.request("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                                    "clientInfo": {"name": "mcp-demo", "version": "1"}})

    def request(self, method, params):
        self.next_id += 1
        self.process.stdin.write(json.dumps({"jsonrpc": "2.0", "id": self.next_id, "method": method, "params": params}) + "\n")
        self.process.stdin.flush()
        return json.loads(self.process.stdout.readline())

    def call(self, tool, arguments):
        response = self.request("tools/call", {"name": tool, "arguments": arguments})
        result = response.get("result", {})
        if result.get("isError") or "error" in response:
            raise RuntimeError(f"{tool} failed: {response}")
        return json.loads(result["content"][0]["text"])

    def close(self):
        self.process.stdin.close()
        self.process.wait(timeout=10)


def clipforge_process_id():
    output = subprocess.run(["tasklist", "/FI", "IMAGENAME eq SillyClipforge.exe", "/FO", "CSV", "/NH"],
                            capture_output=True, text=True).stdout
    for line in output.splitlines():
        fields = line.strip('"').split('","')
        if len(fields) > 1 and fields[0].lower() == "sillyclipforge.exe":
            return int(fields[1])
    return None


def font(name):
    return "C\\:/Windows/Fonts/" + name


def escape_path(path):
    # drawtext's textfile= wants forward slashes and the drive colon escaped.
    return path.replace("\\", "/").replace(":", "\\:")


def caption_frame(ffmpeg, raw, size, prompt, tool, folder, index):
    """Puts a window capture under a two-line caption; returns the PNG path."""
    prompt_file = os.path.join(folder, f"prompt{index}.txt")
    tool_file = os.path.join(folder, f"tool{index}.txt")
    with open(prompt_file, "w", encoding="utf-8") as file:
        file.write(prompt)
    with open(tool_file, "w", encoding="utf-8") as file:
        file.write(tool)
    out = os.path.join(folder, f"step{index:02d}.png")
    area = HEIGHT - CAPTION_HEIGHT - 20
    filters = (f"scale={WIDTH - 40}:{area}:force_original_aspect_ratio=decrease,"
               f"pad={WIDTH}:{HEIGHT}:(ow-iw)/2:{CAPTION_HEIGHT}+({area}-ih)/2:color=0x15161a,"
               f"drawbox=x=0:y=0:w=iw:h={CAPTION_HEIGHT - 10}:color=0x202228:t=fill,"
               f"drawtext=fontfile='{font('seguisb.ttf')}':textfile='{escape_path(prompt_file)}':fontsize=46:"
               f"fontcolor=white:x=40:y=34,"
               f"drawtext=fontfile='{font('consola.ttf')}':textfile='{escape_path(tool_file)}':fontsize=32:"
               f"fontcolor=0x8de09f:x=40:y=112")
    run(ffmpeg, ["-f", "rawvideo", "-pix_fmt", "bgra", "-s", f"{size[0]}x{size[1]}", "-i", raw, "-vf", filters,
                 "-frames:v", "1", out])
    return out


def card(ffmpeg, background, lines, folder, index):
    """A title or closing card: lines of (text, font, size, colour, y) on a Library background."""
    out = os.path.join(folder, f"step{index:02d}.png")
    filters = []
    for k, (content, font_name, size, colour, y) in enumerate(lines):
        text_file = os.path.join(folder, f"card{index}-{k}.txt")
        with open(text_file, "w", encoding="utf-8") as file:
            file.write(content)
        filters.append(f"drawtext=fontfile='{font(font_name)}':textfile='{escape_path(text_file)}':fontsize={size}:"
                       f"fontcolor={colour}:x=(w-text_w)/2:y={y}:shadowx=0:shadowy=4:shadowcolor=black@0.4")
    run(ffmpeg, ["-i", background, "-vf", f"scale={WIDTH}:{HEIGHT}," + ",".join(filters), "-frames:v", "1", out])
    return out


def run(ffmpeg, arguments):
    subprocess.run([ffmpeg, "-v", "error", "-y", *arguments], check=True)


def encode(ffmpeg, frames, folder, out_mp4, out_gif):
    playlist = os.path.join(folder, "steps.txt")
    with open(playlist, "w", encoding="utf-8") as file:
        for frame in frames:
            file.write(f"file '{frame.replace(os.sep, '/')}'\nduration {SECONDS_PER_STEP}\n")
        file.write(f"file '{frames[-1].replace(os.sep, '/')}'\n")
    # LGPL-safe H.264 encoders first (ADR 0002); MPEG-4 Part 2 as the last resort.
    for encoder in ("h264_nvenc", "h264_qsv", "h264_amf", "h264_mf", "libopenh264", "mpeg4"):
        try:
            run(ffmpeg, ["-f", "concat", "-safe", "0", "-i", playlist, "-vf", "fps=30,format=yuv420p",
                         "-c:v", encoder, "-b:v", "3M", "-movflags", "+faststart", out_mp4])
            break
        except subprocess.CalledProcessError:
            continue
    else:
        raise RuntimeError("no video encoder worked")
    run(ffmpeg, ["-f", "concat", "-safe", "0", "-i", playlist, "-vf",
                 "fps=2,scale=960:-1:flags=lanczos,split[a][b];[a]palettegen=max_colors=128[p];[b][p]paletteuse=dither=bayer",
                 out_gif])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--build", required=True, help="folder with SillyClipforge.exe, sillyclipforge-mcp.exe and library/")
    parser.add_argument("--ffmpeg", required=True)
    parser.add_argument("--out", required=True)
    options = parser.parse_args()
    sys.stdout.reconfigure(encoding="utf-8")
    user32.SetProcessDPIAware()  # else window sizes come back scaled and captures are cropped
    os.makedirs(options.out, exist_ok=True)
    folder = tempfile.mkdtemp(prefix="sillyclipforge-mcp-demo-")
    library = os.path.abspath(os.path.join(options.build, "library"))
    workspace = os.path.join(folder, "work")
    os.makedirs(workspace)

    if clipforge_process_id():
        sys.exit("Close SillyClipforge first: the demo starts its own.")

    frames = [card(options.ffmpeg, os.path.join(library, "Background Gradient.jpg"), [
        ("SillyClipforge + Claude Code", "seguibl.ttf", 120, "white", 330),
        ("Edit your video by asking, over MCP", "seguisb.ttf", 58, "white", 500),
        ("Every edit shows live in the editor and can be undone", "segoeui.ttf", 44, "white@0.85", 600),
    ], folder, 0)]

    title = os.path.join(library, "Title Neon.jpg")
    intro = os.path.join(library, "Intro Swirl.mp4")
    music = os.path.join(library, "Upbeat Pop.m4a")
    short = os.path.join(workspace, "demo-short.mp4")
    steps = [
        ('"Start a new SillyClipforge project."', "new_project()  - Claude starts SillyClipforge if it is not running",
         lambda a: a.call("new_project", {})),
        ('"Put the neon title card and the intro swirl on the timeline."',
         'add_to_timeline(path="Title Neon.jpg", start=0) · add_to_timeline(path="Intro Swirl.mp4", start=5)',
         lambda a: (a.call("add_to_timeline", {"path": title, "start_seconds": 0}),
                    a.call("add_to_timeline", {"path": intro, "start_seconds": 5, "track": 0}))),
        ('"Add the Upbeat Pop music under it."', 'add_to_timeline(path="Upbeat Pop.m4a", track=1, start=0)',
         lambda a: a.call("add_to_timeline", {"path": music, "start_seconds": 0, "track": 1})),
        ('"Add a speech bubble saying Welcome! for the first 4 seconds."',
         'add_callout(shape="Speech bubble", text="Welcome!", start=0.5, duration=3.5)',
         lambda a: a.call("add_callout", {"shape": "Speech bubble", "text": "Welcome!", "start_seconds": 0.5,
                                          "duration_seconds": 3.5, "x": 0.06, "y": 0.62, "width": 0.3, "height": 0.18,
                                          "tail_x": 0.8, "tail_y": -0.6})),
        ('"And a red arrow pointing at the title."',
         'add_callout(shape="Arrow", start=0.5, duration=3.5, x=0.62, y=0.55, ...)',
         lambda a: (a.call("add_callout", {"shape": "Arrow", "start_seconds": 0.5, "duration_seconds": 3.5,
                                           "x": 0.6, "y": 0.42, "width": 0.22, "height": 0.2}),
                    a.call("set_playhead", {"seconds": 2.0}))),
        ('"Cut the intro to 3 seconds."', "split(seconds=8, clip_ids=[intro]) · delete_clips(clip_ids=[the part after 8 s])",
         lambda a: cut_intro(a)),
        ('"Save the project as Demo."', 'save_project(path="Demo.cfproj")',
         lambda a: a.call("save_project", {"path": os.path.join(workspace, "Demo.cfproj")})),
        ('"Make a YouTube Short of it."', 'produce(preset="youtube_short")  ->  1080x1920 MP4, H.264 + AAC',
         lambda a: a.call("produce", {"path": short, "preset": "youtube_short"})),
    ]

    agent = Agent(os.path.join(options.build, "sillyclipforge-mcp.exe"))
    try:
        for index, (prompt, tool, act) in enumerate(steps, start=1):
            print(f"→ {prompt}", flush=True)
            act(agent)
            time.sleep(SETTLE_SECONDS)
            handle = main_window(clipforge_process_id())
            raw = os.path.join(folder, f"step{index}.bgra")
            size = capture(handle, raw)
            frames.append(caption_frame(options.ffmpeg, raw, size, "You: " + prompt, "Claude: " + tool, folder, index))
            print(f"✔ step {index}", flush=True)
    finally:
        agent.close()
        process_id = clipforge_process_id()
        if process_id:
            subprocess.run(["taskkill", "/PID", str(process_id), "/F"], capture_output=True)

    # The produced Short, as YouTube would show it.
    result = os.path.join(folder, "short-frame.png")
    run(options.ffmpeg, ["-ss", "2", "-i", short, "-frames:v", "1", result])
    index = len(steps) + 1
    out = os.path.join(folder, f"step{index:02d}.png")
    run(options.ffmpeg, ["-i", os.path.join(library, "Background Gradient.jpg"), "-i", result, "-filter_complex",
                         f"[0]scale={WIDTH}:{HEIGHT}[bg];[1]scale=-1:{HEIGHT - 120}[s];[bg][s]overlay=(W-w)/2:60",
                         "-frames:v", "1", out])
    frames.append(out)
    frames.append(card(options.ffmpeg, os.path.join(library, "Background Gradient.jpg"), [
        ("Set it up once", "seguibl.ttf", 100, "white", 250),
        ("Build Release; Claude Code in the project folder reads .mcp.json.", "seguisb.ttf", 44, "white", 420),
        ("Anywhere else:", "seguisb.ttf", 44, "white", 520),
        ("claude mcp add sillyclipforge -- <path>/sillyclipforge-mcp.exe", "consola.ttf", 44, "0xd6ffe0", 600),
    ], folder, index + 1))

    encode(options.ffmpeg, frames, folder, os.path.join(options.out, "mcp-demo.mp4"),
           os.path.join(options.out, "mcp-demo.gif"))
    print(f"✔ {os.path.join(options.out, 'mcp-demo.mp4')} and .gif (frames in {folder})", flush=True)


def cut_intro(agent):
    """Splits only the intro clip at 8 s and removes its second part, as Claude would after reading get_state."""
    intro = [clip["id"] for clip in agent.call("get_state", {})["tracks"][0]["clips"]
             if clip.get("path", "").endswith("Intro Swirl.mp4")]
    agent.call("split", {"seconds": 8, "clip_ids": intro})
    after = [clip["id"] for clip in agent.call("get_state", {})["tracks"][0]["clips"]
             if abs(clip["start_seconds"] - 8) < 0.05]
    agent.call("delete_clips", {"clip_ids": after})
    agent.call("set_playhead", {"seconds": 6})


if __name__ == "__main__":
    main()
