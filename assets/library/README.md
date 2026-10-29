# Library samples

Sample media for the Library tab, generated on 2026-10-29 with FFmpeg 9.0.2 from built-in sources (gradients,
`life`, synthesised tones and noise). No third-party content. Run from this folder to regenerate.

| File | What |
|---|---|
| `Background Blue.png`, `Background Sunset.png` | 1920×1080 gradient backgrounds |
| `Title Card.png` | 1920×1080 title card with placeholder text |
| `Intro Swirl.mp4` | 5 s animated gradient, 1280×720, silent audio track |
| `Countdown 5.mp4` | 5 s countdown 5…1 with a progress bar |
| `Cells Loop.mp4` | 6 s cellular-automaton loop, no audio |
| `Calm Pad.m4a` | 20 s soft chord pad (A major), fades in and out |
| `Click.wav` | 0.15 s click |
| `Whoosh.wav` | 1.2 s whoosh (filtered pink noise) |

The `.mp4` files were encoded with libx264 (see `TODO.md` about re-encoding before release).

```bash
font="fontfile='C\:/Windows/Fonts/segoeuib.ttf'"
ffmpeg -f lavfi -i "gradients=s=1920x1080:c0=0x1e3c72:c1=0x2a5298:c2=0x6a3fd1:nb_colors=3:type=linear:seed=7" -frames:v 1 "Background Blue.png"
ffmpeg -f lavfi -i "gradients=s=1920x1080:c0=0xff7e5f:c1=0xfeb47b:c2=0x6a3fd1:nb_colors=3:type=radial:seed=3" -frames:v 1 "Background Sunset.png"
ffmpeg -f lavfi -i "gradients=s=1920x1080:c0=0x15161a:c1=0x2b2d31:nb_colors=2:type=linear:seed=1" \
  -vf "drawtext=$font:text='Your Title':fontcolor=white:fontsize=150:x=(w-text_w)/2:y=(h-text_h)/2-40,drawtext=fontfile='C\:/Windows/Fonts/segoeui.ttf':text='subtitle goes here':fontcolor=0xa3a8b0:fontsize=56:x=(w-text_w)/2:y=(h/2)+90" \
  -frames:v 1 "Title Card.png"
ffmpeg -f lavfi -i "gradients=s=1280x720:c0=0x3b8eea:c1=0x6a3fd1:c2=0xff5c8a:nb_colors=3:speed=0.03:type=spiral:rate=30" \
  -f lavfi -i "anullsrc=r=48000:cl=stereo" -t 5 -c:v libx264 -preset slow -crf 26 -pix_fmt yuv420p -c:a aac -b:a 64k -shortest "Intro Swirl.mp4"
ffmpeg -f lavfi -i "color=c=0x15161a:s=1280x720:r=30" -f lavfi -i "anullsrc=r=48000:cl=stereo" -t 5 \
  -vf "drawtext=$font:text='%{eif\:5-t\:d}':fontcolor=white:fontsize=320:x=(w-text_w)/2:y=(h-text_h)/2,drawbox=x=0:y=ih-12:w=iw*(1-mod(t\,1)):h=12:color=0x3b8eea:t=fill" \
  -c:v libx264 -preset slow -crf 26 -pix_fmt yuv420p -c:a aac -b:a 64k -shortest "Countdown 5.mp4"
ffmpeg -f lavfi -i "life=s=320x180:mold=10:r=30:ratio=0.1:death_color=#1b1d22:life_color=#3b8eea:mold_color=#6a3fd1" -t 6 \
  -vf "scale=1280:720:flags=neighbor" -c:v libx264 -preset slow -crf 28 -pix_fmt yuv420p -an "Cells Loop.mp4"
ffmpeg -f lavfi -i "aevalsrc=0.12*sin(2*PI*220*t)*(0.6+0.4*sin(2*PI*0.25*t))+0.09*sin(2*PI*277.18*t)+0.08*sin(2*PI*329.63*t)+0.05*sin(2*PI*440*t)*(0.5+0.5*sin(2*PI*0.5*t))|0.12*sin(2*PI*220*t)*(0.6+0.4*sin(2*PI*0.25*t+1))+0.09*sin(2*PI*277.18*t)+0.08*sin(2*PI*329.63*t)+0.05*sin(2*PI*440*t):s=48000:d=20" \
  -af "afade=t=in:d=2,afade=t=out:st=17:d=3,lowpass=f=3000" -c:a aac -b:a 128k "Calm Pad.m4a"
ffmpeg -f lavfi -i "aevalsrc=0.8*sin(2*PI*1800*t)*exp(-60*t):s=48000:d=0.15" -ac 2 "Click.wav"
ffmpeg -f lavfi -i "anoisesrc=d=1.2:c=pink:r=48000:a=0.6" \
  -af "bandpass=f=1200:w=900,afade=t=in:d=0.5,afade=t=out:st=0.5:d=0.7,volume=45dB,alimiter=limit=0.7" -ac 2 "Whoosh.wav"
```
