# Library samples

Sample media for the Library tab. No third-party content: everything is generated, so there are no asset licences
to track.

| File | What | Made by |
|---|---|---|
| `Background Neon Grid.jpg` | 1920×1080 synthwave: dusk sky, striped sun, magenta grid | `tools/library_assets.py` |
| `Background Aurora.jpg` | 1920×1080 northern lights over mountains | `tools/library_assets.py` |
| `Background Bokeh.jpg` | 1920×1080 soft out-of-focus lights | `tools/library_assets.py` |
| `Background Comic.jpg` | 1920×1080 comic sun-burst with halftone dots | `tools/library_assets.py` |
| `Background Gradient.jpg` | 1920×1080 smooth blue–violet–pink gradient | `tools/library_assets.py` |
| `Title Neon.jpg`, `Title Comic.jpg`, `Title Clean.jpg` | Title cards with placeholder text (Segoe UI / Impact) | `tools/library_assets.py` |
| `End Card.jpg` | "Thanks for watching!" card | `tools/library_assets.py` |
| `Upbeat Pop.m4a` | 36 s, 120 BPM pop bed in C (C–G–Am–F): intro, drums, bass, arpeggio, ending | `tools/library_assets.py` |
| `Lofi Chill.m4a` | 38 s, 82 BPM swung lo-fi (Dm9–G13–Cmaj9–Am9), electric piano, vinyl crackle | `tools/library_assets.py` |
| `Dream Pad.m4a` | 34 s slow pad chords with bell sparkles, for calm intros and tutorials | `tools/library_assets.py` |
| `Intro Swirl.mp4` | 5 s animated gradient, 1280×720, silent audio track | FFmpeg, below |
| `Countdown 5.mp4` | 5 s countdown 5…1 with a progress bar | FFmpeg, below |
| `Cells Loop.mp4` | 6 s cellular-automaton loop, no audio | FFmpeg, below |
| `Click.wav` | 0.15 s click | FFmpeg, below |
| `Whoosh.wav` | 1.2 s whoosh (filtered pink noise) | FFmpeg, below |

Images are full frames (the compositor shows one video clip at a time; transparent overlays are not layered yet).
Music is loudness-normalised to about −16 LUFS with peaks under −1.5 dBFS.

## Regenerating the images and music

Python 3 standard library and the FFmpeg from `deps/` (about two minutes):

```bash
py -3 tools/library_assets.py --ffmpeg deps/ffmpeg-9.0-lgpl-shared/bin/ffmpeg.exe --out assets/library
```

`--only music` or `--only images` makes just one half. The synthesiser, the instruments and the songs are plain
functions in that script (`upbeat_pop`, `lofi_chill`, `dream_pad`); backgrounds are `neon_grid`, `aurora`, `bokeh`,
`comic_rays`, `gradient_mesh`, and the title cards' text is in `TITLE_CARDS`.

## The video and sound effects

Generated on 2026-10-29 with FFmpeg 9.0.2 from built-in sources (gradients, `life`, synthesised tones and noise).
The `.mp4` files were encoded with libx264 (see `TODO.md` about re-encoding before release). Run from this folder:

```bash
font="fontfile='C\:/Windows/Fonts/segoeuib.ttf'"
ffmpeg -f lavfi -i "gradients=s=1280x720:c0=0x3b8eea:c1=0x6a3fd1:c2=0xff5c8a:nb_colors=3:speed=0.03:type=spiral:rate=30" \
  -f lavfi -i "anullsrc=r=48000:cl=stereo" -t 5 -c:v libx264 -preset slow -crf 26 -pix_fmt yuv420p -c:a aac -b:a 64k -shortest "Intro Swirl.mp4"
ffmpeg -f lavfi -i "color=c=0x15161a:s=1280x720:r=30" -f lavfi -i "anullsrc=r=48000:cl=stereo" -t 5 \
  -vf "drawtext=$font:text='%{eif\:5-t\:d}':fontcolor=white:fontsize=320:x=(w-text_w)/2:y=(h-text_h)/2,drawbox=x=0:y=ih-12:w=iw*(1-mod(t\,1)):h=12:color=0x3b8eea:t=fill" \
  -c:v libx264 -preset slow -crf 26 -pix_fmt yuv420p -c:a aac -b:a 64k -shortest "Countdown 5.mp4"
ffmpeg -f lavfi -i "life=s=320x180:mold=10:r=30:ratio=0.1:death_color=#1b1d22:life_color=#3b8eea:mold_color=#6a3fd1" -t 6 \
  -vf "scale=1280:720:flags=neighbor" -c:v libx264 -preset slow -crf 28 -pix_fmt yuv420p -an "Cells Loop.mp4"
ffmpeg -f lavfi -i "aevalsrc=0.8*sin(2*PI*1800*t)*exp(-60*t):s=48000:d=0.15" -ac 2 "Click.wav"
ffmpeg -f lavfi -i "anoisesrc=d=1.2:c=pink:r=48000:a=0.6" \
  -af "bandpass=f=1200:w=900,afade=t=in:d=0.5,afade=t=out:st=0.5:d=0.7,volume=45dB,alimiter=limit=0.7" -ac 2 "Whoosh.wav"
```
