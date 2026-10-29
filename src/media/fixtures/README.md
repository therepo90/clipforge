# Media fixtures

Generated on 2026-10-29 with FFmpeg 9.0.2 (no external sources, no real recordings).

| File | What it is | How it was made |
|---|---|---|
| `testsrc-2s-320x240.mp4` | 2 s, 320×240, 25 fps MPEG-4 Part 2 video + 48 kHz stereo AAC (440 Hz sine) | see command below |
| `not-a-video.mp4` | Plain text with an `.mp4` extension: the "unexpected input" case | written by hand |

```bash
ffmpeg -f lavfi -i "testsrc=size=320x240:rate=25" -f lavfi -i "sine=frequency=440:sample_rate=48000" \
  -t 2 -c:v mpeg4 -q:v 12 -c:a aac -ac 2 -b:a 32k -movflags +faststart testsrc-2s-320x240.mp4
```

MPEG-4 Part 2 and AAC were chosen because FFmpeg's own LGPL encoders and decoders handle them, so the
fixtures need no GPL or patent-encumbered codec to rebuild or to read.
