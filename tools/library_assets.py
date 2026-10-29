"""Generates the Library's music beds, backgrounds and title cards (assets/library) with no third-party content.

Music is synthesised here (drums, bass, chords, arpeggios, a small reverb) and written as WAV, then encoded to AAC
with loudness normalisation by FFmpeg. Images are computed pixel by pixel and converted to PNG by FFmpeg, which also
draws the title cards' text with Windows' Segoe UI fonts. Standard library only (no numpy), so it takes a few minutes.

Usage: py -3 tools/library_assets.py --ffmpeg deps/ffmpeg-9.0-lgpl-shared/bin/ffmpeg.exe --out assets/library
       [--only music|images] [--keep-temp]
"""

import argparse
import math
import os
import random
import subprocess
import sys
import tempfile
import wave
from array import array

SAMPLE_RATE = 48_000
WIDTH, HEIGHT = 1920, 1080
TAU = 2 * math.pi

# --------------------------------------------------------------------------------------------------------------------
# Music
# --------------------------------------------------------------------------------------------------------------------


def frequency(note):
    """MIDI note number to Hz."""
    return 440.0 * 2 ** ((note - 69) / 12)


def lowpass_coefficient(cutoff):
    return 1.0 - math.exp(-TAU * cutoff / SAMPLE_RATE)


class Mix:
    """A stereo bus the instruments are added to, with a reverb send."""

    def __init__(self, seconds):
        count = int(seconds * SAMPLE_RATE)
        self.left = array("d", bytes(8 * count))
        self.right = array("d", bytes(8 * count))
        self.send_left = array("d", bytes(8 * count))
        self.send_right = array("d", bytes(8 * count))

    def add(self, start, samples, gain=1.0, pan=0.0, reverb=0.0):
        first = int(start * SAMPLE_RATE)
        count = min(len(samples), len(self.left) - first)
        angle = (pan + 1) * math.pi / 4
        left, right = gain * math.cos(angle), gain * math.sin(angle)
        for i in range(max(0, count)):
            value = samples[i]
            self.left[first + i] += value * left
            self.right[first + i] += value * right
            if reverb:
                self.send_left[first + i] += value * left * reverb
                self.send_right[first + i] += value * right * reverb

    def render(self, lowpass=None):
        """Dry + reverb, optional master low-pass, soft clipping, peak normalised; returns (left, right)."""
        wet_left = reverb(self.send_left, 0)
        wet_right = reverb(self.send_right, 23)
        out = []
        for dry, wet in ((self.left, wet_left), (self.right, wet_right)):
            channel = array("d", (d + w for d, w in zip(dry, wet)))
            if lowpass:
                a, y = lowpass_coefficient(lowpass), 0.0
                for i, x in enumerate(channel):
                    y += a * (x - y)
                    channel[i] = y
            out.append(channel)
        peak = max(max(abs(v) for v in channel) for channel in out) or 1.0
        drive = 1.6 / peak
        for channel in out:
            for i, x in enumerate(channel):
                channel[i] = math.tanh(x * drive) * 0.9
        return out


def reverb(send, spread):
    """A small Schroeder reverb: four combs in parallel, two all-passes in series."""
    out = array("d", bytes(8 * len(send)))
    for length in (1687, 1601, 2053, 2251):
        delay = length + spread
        buffer = array("d", bytes(8 * delay))
        index, damped = 0, 0.0
        for i, x in enumerate(send):
            y = buffer[index]
            damped += 0.3 * (y - damped)
            buffer[index] = x + damped * 0.82
            out[i] += y * 0.25
            index = (index + 1) % delay
    for length in (556, 441):
        delay = length + spread
        buffer = array("d", bytes(8 * delay))
        index = 0
        for i, x in enumerate(out):
            y = buffer[index]
            buffer[index] = x + y * 0.5
            out[i] = y - x * 0.5
            index = (index + 1) % delay
    return out


def envelope(t, length, attack=0.005, release=0.03):
    """A simple attack/release gate for a note of a given length."""
    level = min(1.0, t / attack) if attack > 0 else 1.0
    if t > length - release:
        level *= max(0.0, (length - t) / release)
    return level


def noise_source(seed):
    generator = random.Random(seed)
    return lambda: generator.uniform(-1.0, 1.0)


def kick(length=0.42):
    phase, out = 0.0, []
    for i in range(int(length * SAMPLE_RATE)):
        t = i / SAMPLE_RATE
        phase += (46 + 120 * math.exp(-t * 30)) / SAMPLE_RATE
        click = 0.15 * math.exp(-t * 400)
        out.append(math.sin(TAU * phase) * math.exp(-t * 7) + click)
    return out


def snare(length=0.28, seed=1):
    noise, out, previous = noise_source(seed), [], 0.0
    for i in range(int(length * SAMPLE_RATE)):
        t = i / SAMPLE_RATE
        n = noise()
        bright, previous = n - previous * 0.6, n
        tone = 0.5 * math.sin(TAU * 185 * t) * math.exp(-t * 30)
        out.append(0.8 * bright * math.exp(-t * 16) + tone)
    return out


def clap(seed=2):
    """Three quick noise bursts and a tail, as hands clapping together."""
    noise, out = noise_source(seed), []
    for i in range(int(0.3 * SAMPLE_RATE)):
        t = i / SAMPLE_RATE
        bursts = sum(math.exp(-(t - start) * 160) for start in (0.0, 0.011, 0.022) if t >= start)
        out.append(noise() * (0.5 * bursts + 0.6 * math.exp(-t * 14)))
    previous, filtered = 0.0, []
    for x in out:
        filtered.append(x - previous * 0.85)
        previous = x
    return filtered


def hat(open_hat=False, seed=3):
    noise, out, a, b = noise_source(seed), [], 0.0, 0.0
    decay = 9 if open_hat else 55
    for i in range(int((0.35 if open_hat else 0.08) * SAMPLE_RATE)):
        t = i / SAMPLE_RATE
        n = noise()
        # Differentiating twice leaves only the bright top of the noise.
        first, a = n - a, n
        second, b = first - b, first
        out.append(0.5 * second * math.exp(-t * decay))
    return out


def crash(seed=4):
    noise, out, previous = noise_source(seed), [], 0.0
    for i in range(int(2.5 * SAMPLE_RATE)):
        t = i / SAMPLE_RATE
        n = noise()
        out.append((n - previous) * 0.5 * math.exp(-t * 1.8))
        previous = n
    return out


def bass(note, length, cutoff=520):
    f, phase, out, y1, y2 = frequency(note), 0.0, [], 0.0, 0.0
    a = lowpass_coefficient(cutoff)
    for i in range(int(length * SAMPLE_RATE)):
        t = i / SAMPLE_RATE
        phase = (phase + f / SAMPLE_RATE) % 1.0
        saw = 2 * phase - 1
        y1 += a * (saw - y1)
        y2 += a * (y1 - y2)
        sub = 0.6 * math.sin(TAU * phase)
        out.append((y2 + sub) * envelope(t, length, 0.004, 0.02))
    return out


def pluck(notes, length, brightness=4200):
    """Detuned saws through a closing low-pass: a bright chord stab."""
    voices = [(frequency(n) * d, random.random()) for n in notes for d in (0.994, 1.0, 1.006)]
    out, y1, y2 = [], 0.0, 0.0
    phases = [p for _, p in voices]
    for i in range(int(length * SAMPLE_RATE)):
        t = i / SAMPLE_RATE
        value = 0.0
        for v, (f, _) in enumerate(voices):
            phases[v] = (phases[v] + f / SAMPLE_RATE) % 1.0
            value += 2 * phases[v] - 1
        a = min(1.0, TAU * (500 + brightness * math.exp(-t * 9)) / SAMPLE_RATE)
        y1 += a * (value - y1)
        y2 += a * (y1 - y2)
        out.append(y2 / len(voices) * math.exp(-t * 3.5) * envelope(t, length, 0.003, 0.05))
    return out


def pad(notes, length, cutoff=1400, attack=0.9, release=1.2):
    voices = [(frequency(n) * d, random.random()) for n in notes for d in (0.997, 1.003)]
    phases = [p for _, p in voices]
    a = lowpass_coefficient(cutoff)
    out, y1, y2 = [], 0.0, 0.0
    for i in range(int(length * SAMPLE_RATE)):
        t = i / SAMPLE_RATE
        value = 0.0
        for v, (f, _) in enumerate(voices):
            phases[v] = (phases[v] + f / SAMPLE_RATE) % 1.0
            value += 2 * phases[v] - 1
        y1 += a * (value - y1)
        y2 += a * (y1 - y2)
        out.append(y2 / len(voices) * envelope(t, length, attack, release))
    return out


def electric_piano(note, length):
    """A soft tine piano: a sine with a fading bell overtone and a slow tremolo."""
    f, out = frequency(note), []
    for i in range(int(length * SAMPLE_RATE)):
        t = i / SAMPLE_RATE
        body = math.sin(TAU * f * t) + 0.25 * math.sin(TAU * 2 * f * t) * math.exp(-t * 2.5)
        bell = 0.12 * math.sin(TAU * 7 * f * t) * math.exp(-t * 14)
        tremolo = 0.85 + 0.15 * math.sin(TAU * 4.5 * t)
        out.append((body + bell) * math.exp(-t * 1.3) * tremolo * envelope(t, length, 0.004, 0.15))
    return out


def bell(note, length=1.6):
    f, out = frequency(note), []
    for i in range(int(length * SAMPLE_RATE)):
        t = i / SAMPLE_RATE
        tone = math.sin(TAU * f * t) + 0.4 * math.sin(TAU * 2.76 * f * t) * math.exp(-t * 4)
        out.append(tone * math.exp(-t * 2.6) * envelope(t, length, 0.002, 0.1))
    return out


def arp_note(note, length):
    """A short square-ish synth note (odd harmonics) for arpeggios."""
    f, out = frequency(note), []
    for i in range(int(length * SAMPLE_RATE)):
        t = i / SAMPLE_RATE
        value = sum(math.sin(TAU * h * f * t) / h for h in (1, 3, 5, 7))
        out.append(value * math.exp(-t * 7) * envelope(t, length, 0.002, 0.02))
    return out


def crackle(seconds, seed=9):
    """Vinyl: quiet hiss and sparse clicks."""
    generator, out, y = random.Random(seed), [], 0.0
    for _ in range(int(seconds * SAMPLE_RATE)):
        y += 0.05 * (generator.uniform(-1, 1) - y)
        click = generator.uniform(-1, 1) if generator.random() < 0.0004 else 0.0
        out.append(0.06 * y + 0.5 * click)
    return out


def upbeat_pop():
    """120 BPM in C: C–G–Am–F; intro, then drums, bass and an arpeggio; ends on a held C."""
    beat = 0.5
    bar = 4 * beat
    chords = [(36, [60, 64, 67]), (31, [59, 62, 67]), (33, [60, 64, 69]), (29, [60, 65, 69])]
    mix = Mix(17 * bar + 2.5)
    rhythm = [0, 0.75, 1.5, 2.5, 3.25]  # beats of the chord stabs in a bar (a pop 3-3-2 feel)
    for b in range(16):
        root, notes = chords[b % 4]
        start = b * bar
        if b < 4:
            mix.add(start, pad(notes, bar + 0.4, cutoff=1800, attack=0.3, release=0.5), 0.35, reverb=0.5)
        for at in rhythm:
            mix.add(start + at * beat, pluck(notes, 0.45), 0.55, pan=-0.2, reverb=0.35)
        for eighth in range(8):
            open_hat = eighth % 2 == 1 and b >= 4
            mix.add(start + eighth * beat / 2, hat(open_hat, seed=b * 8 + eighth), 0.1 if open_hat else 0.14, pan=0.3)
        if b >= 4:
            for q in range(4):
                mix.add(start + q * beat, kick(), 0.95)
            for q in (1, 3):
                mix.add(start + q * beat, clap(seed=b * 4 + q), 0.55, reverb=0.25)
            for eighth in range(8):
                note = root + (12 if eighth == 7 else 0)
                mix.add(start + eighth * beat / 2, bass(note + 12, beat / 2 - 0.02), 0.6)
        if b >= 8:
            tones = [n + 12 for n in notes] + [notes[0] + 24]
            for sixteenth in range(16):
                note = tones[[0, 1, 2, 3, 2, 1][sixteenth % 6]]
                mix.add(start + sixteenth * beat / 4, arp_note(note, beat / 4), 0.16, pan=0.35, reverb=0.4)
        if b == 7:
            for s in range(4):
                mix.add(start + 3 * beat + s * beat / 4, snare(seed=40 + s), 0.25 + 0.1 * s)
    end = 16 * bar
    mix.add(end, kick(), 0.95)
    mix.add(end, crash(), 0.4, reverb=0.3)
    mix.add(end, pad([48, 60, 64, 67, 72], 2 * bar, cutoff=2200, attack=0.02, release=1.8), 0.4, reverb=0.6)
    mix.add(end, bass(48, bar, cutoff=400), 0.7)
    return mix.render(lowpass=9000)


def lofi_chill():
    """82 BPM, swung: Dm9–G13–Cmaj9–Am9 on a soft electric piano, dusty drums, vinyl crackle."""
    beat = 60 / 82
    bar = 4 * beat
    swing = beat * 0.62  # where the off-beat eighth falls
    chords = [(38, [65, 69, 72, 76]), (43, [65, 69, 71, 76]), (36, [64, 67, 71, 74]), (33, [60, 64, 67, 71])]
    melody = [(0, 69, 1.0), (1.5, 72, 0.5), (2, 76, 1.5), (4, 74, 1.0), (5, 72, 0.8), (6, 69, 2.0)]
    mix = Mix(12 * bar + 3)
    mix.add(0, crackle(12 * bar + 3), 0.5)
    for b in range(12):
        root, notes = chords[b % 4]
        start = b * bar
        for at in (0, 1 + swing / beat):
            for k, note in enumerate(notes):
                mix.add(start + at * beat + 0.012 * k, electric_piano(note, 1.6 * beat), 0.22, pan=-0.15 + 0.1 * k,
                        reverb=0.3)
        mix.add(start, bass(root, 1.8 * beat, cutoff=380), 0.7)
        mix.add(start + 2.5 * beat, bass(root + 7, 1.2 * beat, cutoff=380), 0.55)
        if b >= 1:
            for at in (0, 1 + swing / beat, 2.5):  # one, the swung "and" of two, three-and
                mix.add(start + at * beat, kick(0.35), 0.8)
            for at in (1, 3):
                mix.add(start + at * beat, snare(seed=b * 2 + at), 0.45, reverb=0.25)
            for q in range(4):
                mix.add(start + q * beat, hat(seed=b * 9 + q), 0.25, pan=0.25)
                mix.add(start + q * beat + swing, hat(seed=b * 9 + q + 4), 0.15, pan=0.25)
        if b >= 4 and b % 2 == 0:
            for at, note, length in melody:
                mix.add(start + at * beat, electric_piano(note + 12, length * beat), 0.16, pan=0.2, reverb=0.45)
    end = 12 * bar
    for k, note in enumerate(chords[0][1]):
        mix.add(end + 0.02 * k, electric_piano(note, 2.5), 0.22, reverb=0.4)
    mix.add(end, bass(38, 2.0, cutoff=380), 0.6)
    return mix.render(lowpass=4500)


def dream_pad():
    """Slow, wide chords (Fmaj7–Am7–G6sus–Cadd9) with bell sparkles; for calm intros and tutorials."""
    chord = 7.5
    chords = [(41, [65, 69, 72, 76]), (45, [64, 67, 69, 72]), (43, [62, 67, 69, 74]), (36, [64, 67, 72, 74])]
    mix = Mix(4 * chord + 4)
    sparkle = random.Random(11)
    for c, (root, notes) in enumerate(chords):
        start = c * chord
        mix.add(start, pad(notes, chord + 1.5, cutoff=1100, attack=2.0, release=2.2), 0.5, reverb=0.7)
        mix.add(start, pad([root, root + 12], chord + 1.5, cutoff=500, attack=1.5, release=2.0), 0.45, reverb=0.3)
        for k in range(6):
            note = sparkle.choice(notes) + 12
            mix.add(start + 0.6 + k * 1.15 + sparkle.uniform(0, 0.3), bell(note), 0.12,
                    pan=sparkle.uniform(-0.6, 0.6), reverb=0.8)
    return mix.render()


def write_wav(path, channels):
    left, right = channels
    with wave.open(path, "wb") as file:
        file.setnchannels(2)
        file.setsampwidth(2)
        file.setframerate(SAMPLE_RATE)
        frames = array("h")
        for l, r in zip(left, right):
            frames.append(int(max(-1.0, min(1.0, l)) * 32767))
            frames.append(int(max(-1.0, min(1.0, r)) * 32767))
        file.writeframes(frames.tobytes())



def encode_music(ffmpeg, wav, out):
    seconds = total_seconds_of_wav(wav)
    # Loudness of streaming music beds; short fades so the file starts and ends clean.
    # The limiter catches what one-pass loudnorm lets through (it targets, but does not guarantee, the true peak).
    filters = (f"loudnorm=I=-16:TP=-1.5:LRA=11,alimiter=limit=0.84:level=0,"
               f"afade=t=in:d=0.05,afade=t=out:st={seconds - 1.5:.2f}:d=1.5")
    run(ffmpeg, ["-i", wav, "-af", filters, "-ar", str(SAMPLE_RATE), "-c:a", "aac", "-b:a", "192k", out])


def total_seconds_of_wav(path):
    with wave.open(path, "rb") as file:
        return file.getnframes() / file.getframerate()


# --------------------------------------------------------------------------------------------------------------------
# Images
# --------------------------------------------------------------------------------------------------------------------


class Canvas:
    """A float RGB picture (0..255 per channel, may overshoot while drawing)."""

    def __init__(self):
        self.pixels = array("f", bytes(4 * WIDTH * HEIGHT * 3))

    def set(self, x, y, colour):
        i = (y * WIDTH + x) * 3
        self.pixels[i], self.pixels[i + 1], self.pixels[i + 2] = colour

    def add(self, x, y, colour, amount):
        if 0 <= x < WIDTH and 0 <= y < HEIGHT:
            i = (y * WIDTH + x) * 3
            self.pixels[i] += colour[0] * amount
            self.pixels[i + 1] += colour[1] * amount
            self.pixels[i + 2] += colour[2] * amount

    def write_ppm(self, path, grain=2.0, seed=5):
        """Clamps to 8 bits with a little film grain (which also hides gradient banding)."""
        generator = random.Random(seed)
        data = bytearray(WIDTH * HEIGHT * 3)
        for i, value in enumerate(self.pixels):
            data[i] = max(0, min(255, int(value + generator.uniform(-grain, grain))))
        with open(path, "wb") as file:
            file.write(b"P6 %d %d 255\n" % (WIDTH, HEIGHT))
            file.write(data)


def mix_colour(a, b, t):
    return tuple(a[k] + (b[k] - a[k]) * t for k in range(3))


def gradient(stops, t):
    """A colour from (position, colour) stops sorted by position."""
    t = max(stops[0][0], min(stops[-1][0], t))
    for (p0, c0), (p1, c1) in zip(stops, stops[1:]):
        if t <= p1:
            return mix_colour(c0, c1, (t - p0) / (p1 - p0) if p1 > p0 else 0)
    return stops[-1][1]


def stars(canvas, count, max_y, seed):
    generator = random.Random(seed)
    for _ in range(count):
        x, y = generator.randrange(WIDTH), generator.randrange(int(max_y))
        brightness = generator.uniform(0.3, 1.0)
        canvas.add(x, y, (255, 255, 255), brightness * 0.8)
        if brightness > 0.85:
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                canvas.add(x + dx, y + dy, (255, 255, 255), 0.3)


def neon_grid():
    """Synthwave: a dusk sky with stars, a striped sun, a glowing magenta grid running to the horizon."""
    canvas = Canvas()
    horizon = 640
    sun_x, sun_y, sun_r = WIDTH / 2, 520, 260
    sky = [(0.0, (10, 4, 32)), (0.55, (52, 12, 88)), (1.0, (255, 70, 150))]
    grid_colour = (255, 60, 210)
    rows = []
    n = 0
    while True:
        y = horizon + 6 * 1.28 ** n
        if y > HEIGHT + 40:
            break
        rows.append(y)
        n += 1
    for y in range(HEIGHT):
        if y < horizon:
            base = gradient(sky, y / horizon)
            for x in range(WIDTH):
                d = math.hypot(x - sun_x, y - sun_y)
                colour = base
                if d < sun_r:
                    t = (y - (sun_y - sun_r)) / (2 * sun_r)
                    stripe_top = sun_y - 30
                    gap = 2 + (y - stripe_top) / 14 if y > stripe_top else 0
                    if gap and (y - stripe_top) % 34 < gap:
                        colour = base
                    else:
                        edge = min(1.0, sun_r - d)
                        colour = mix_colour(base, gradient([(0, (255, 226, 100)), (1, (255, 60, 140))], t), edge)
                else:
                    glow = math.exp(-(d - sun_r) / 70) * 0.45
                    colour = mix_colour(base, (255, 120, 170), glow)
                canvas.set(x, y, colour)
        else:
            s = (y - horizon) / (HEIGHT - horizon)
            base = gradient([(0, (40, 8, 70)), (0.15, (20, 5, 45)), (1, (8, 2, 22))], s)
            row = max(math.exp(-((y - r) ** 2) / (2 * (0.7 + s * 2.2) ** 2)) for r in rows)
            haze = min(1.0, s * 6)
            width = 0.8 + s * 2.4
            spacing = 140 * s
            for x in range(WIDTH):
                u = (x - WIDTH / 2) / spacing if spacing > 0 else 0
                column = math.exp(-(((u - round(u)) * spacing) ** 2) / (2 * width ** 2))
                line = max(row, column) * haze
                canvas.set(x, y, mix_colour(base, grid_colour, min(1.0, line)))
    # The horizon glows where the grid meets the sky.
    for y in range(horizon - 30, horizon + 30):
        for x in range(WIDTH):
            canvas.add(x, y, (255, 90, 190), 0.35 * math.exp(-abs(y - horizon) / 8))
    stars(canvas, 260, horizon * 0.55, seed=1)
    return canvas


def aurora():
    """Northern lights over dark mountains under a starry sky."""
    canvas = Canvas()
    sky = [(0.0, (2, 8, 22)), (0.6, (6, 30, 52)), (1.0, (10, 44, 66))]
    for y in range(HEIGHT):
        base = gradient(sky, y / HEIGHT)
        for x in range(WIDTH):
            canvas.set(x, y, base)
    stars(canvas, 420, HEIGHT * 0.7, seed=2)
    # Two curtains: each has a bright lower edge and rays fading upwards, wavering along its length.
    for level, amplitude, gain, phase in ((420, 90, 1.0, 0.0), (250, 60, 0.45, 2.1)):
        for x in range(WIDTH):
            edge = level + amplitude * math.sin(x / 310 + phase) + 0.5 * amplitude * math.sin(x / 113 + 1.3 + phase)
            rays = 0.72 + 0.18 * math.sin(x / 9 + 3 * math.sin(x / 83 + phase)) + 0.1 * math.sin(x / 3.7)
            reach = 260 + 90 * math.sin(x / 170 + 2 + phase)
            for y in range(max(0, int(edge - reach)), min(HEIGHT, int(edge + 40))):
                if y <= edge:
                    up = (edge - y) / reach
                    strength = math.exp(-up * 2.6) * (1 - up) + 0.35 * math.exp(-((edge - y) / 12) ** 2)
                else:
                    strength = 1.35 * math.exp(-((y - edge) / 14) ** 2)
                colour = gradient([(0.0, (70, 255, 150)), (0.5, (40, 220, 200)), (1.0, (150, 80, 230))],
                                  min(1.0, max(0.0, (edge - y) / reach)))
                canvas.add(x, y, colour, strength * rays * gain * 0.9)
    for ridge, (level, colour, scale) in enumerate(((820, (8, 22, 36), 1.0), (900, (3, 9, 16), 1.4))):
        for x in range(WIDTH):
            top = level - scale * (70 * math.sin(x / 230 + ridge) + 40 * math.sin(x / 91 + 2 * ridge)
                                   + 14 * math.sin(x / 27 + ridge))
            for y in range(max(0, int(top)), HEIGHT):
                canvas.set(x, y, colour)
    return canvas


def bokeh():
    """Soft out-of-focus lights over a deep blue-violet gradient."""
    canvas = Canvas()
    for y in range(HEIGHT):
        for x in range(WIDTH):
            t = (x / WIDTH * 0.6 + y / HEIGHT * 0.4)
            canvas.set(x, y, gradient([(0, (10, 22, 60)), (0.6, (40, 14, 70)), (1, (70, 16, 60))], t))
    palette = [(255, 190, 90), (255, 110, 160), (90, 210, 255), (170, 120, 255), (255, 240, 200)]
    generator = random.Random(7)
    for _ in range(90):
        radius = generator.choice([generator.uniform(20, 60), generator.uniform(60, 170)])
        cx, cy = generator.uniform(-50, WIDTH + 50), generator.uniform(-50, HEIGHT + 50)
        colour = generator.choice(palette)
        alpha = generator.uniform(0.08, 0.3) * (60 / radius) ** 0.3
        edge = max(2.0, radius * 0.08)
        for y in range(max(0, int(cy - radius)), min(HEIGHT, int(cy + radius) + 1)):
            for x in range(max(0, int(cx - radius)), min(WIDTH, int(cx + radius) + 1)):
                d = math.hypot(x - cx, y - cy)
                if d < radius:
                    a = alpha * min(1.0, (radius - d) / edge) * (0.75 + 0.35 * (d / radius) ** 6)
                    canvas.add(x, y, colour, a)
    return canvas


def comic_rays():
    """A comic panel: yellow sun-burst rays and red halftone dots growing towards the edges."""
    canvas = Canvas()
    cx, cy = WIDTH / 2, HEIGHT / 2
    spacing = 22
    for y in range(HEIGHT):
        for x in range(WIDTH):
            angle = math.atan2(y - cy, x - cx)
            ray = int((angle + math.pi) / TAU * 28) % 2
            colour = (255, 214, 64) if ray == 0 else (255, 178, 20)
            distance = math.hypot(x - cx, y - cy) / math.hypot(cx, cy)
            # Dots on a 45° grid, as printed comics; larger further from the centre.
            u, v = (x + y) / math.sqrt(2), (x - y) / math.sqrt(2)
            du, dv = u % spacing - spacing / 2, v % spacing - spacing / 2
            radius = spacing * 0.48 * max(0.0, distance - 0.25) / 0.75
            coverage = max(0.0, min(1.0, radius - math.hypot(du, dv) + 0.5))
            colour = mix_colour(colour, (225, 50, 40), coverage * 0.85)
            colour = mix_colour(colour, (60, 10, 20), max(0.0, distance - 0.7) * 0.6)
            canvas.set(x, y, colour)
    return canvas


def gradient_mesh():
    """A smooth modern gradient: four corner colours with soft colour blobs."""
    canvas = Canvas()
    corners = [(32, 90, 230), (120, 60, 220), (20, 190, 200), (255, 120, 150)]
    blobs = [(0.3, 0.7, 380, (90, 230, 210)), (0.75, 0.3, 420, (255, 150, 120)), (0.55, 0.55, 300, (150, 110, 255))]
    for y in range(HEIGHT):
        v = y / (HEIGHT - 1)
        for x in range(WIDTH):
            u = x / (WIDTH - 1)
            top = mix_colour(corners[0], corners[1], u)
            bottom = mix_colour(corners[2], corners[3], u)
            colour = mix_colour(top, bottom, v)
            for bx, by, radius, blob in blobs:
                d2 = (x - bx * WIDTH) ** 2 + (y - by * HEIGHT) ** 2
                colour = mix_colour(colour, blob, 0.55 * math.exp(-d2 / (2 * radius ** 2)))
            canvas.set(x, y, colour)
    return canvas


def font(name):
    # drawtext wants the drive colon escaped.
    return "fontfile='C\\:/Windows/Fonts/%s'" % name


def text(content, font_name, size, colour, y, extra=""):
    return (f"drawtext={font(font_name)}:text='{content}':fontsize={size}:fontcolor={colour}:"
            f"x=(w-text_w)/2:y={y}{extra}")


TITLE_CARDS = {
    "Title Neon.jpg": ("neon", [
        text("YOUR TITLE", "seguibl.ttf", 190, "white", 150, ":borderw=8:bordercolor=0xff3cc8@0.55:shadowx=0:shadowy=6:shadowcolor=0x3a0050"),
        text("subtitle goes here", "seguibl.ttf", 60, "white", 380, ":borderw=4:bordercolor=0x3a0050"),
    ]),
    "Title Comic.jpg": ("comic", [
        text("EPISODE 1", "impact.ttf", 260, "0xffe14a", "(h-text_h)/2-70", ":borderw=14:bordercolor=0x14121c:shadowx=14:shadowy=14:shadowcolor=0x14121c"),
        text("THE ADVENTURE BEGINS", "impact.ttf", 90, "white", "(h/2)+150", ":borderw=8:bordercolor=0x14121c"),
    ]),
    "End Card.jpg": ("bokeh", [
        text("Thanks for watching!", "seguibl.ttf", 150, "white", "(h-text_h)/2-80", ":shadowx=0:shadowy=6:shadowcolor=black@0.5"),
        text("Subscribe for more", "seguisb.ttf", 64, "0xffd59a", "(h/2)+90", ":shadowx=0:shadowy=3:shadowcolor=black@0.5"),
    ]),
    "Title Clean.jpg": ("mesh", [
        text("Your Title", "seguibl.ttf", 170, "white", "(h-text_h)/2-60", ":shadowx=0:shadowy=8:shadowcolor=0x1c2a6a@0.45"),
        text("a short line about the video", "segoeui.ttf", 60, "white@0.9", "(h/2)+90", ""),
    ]),
}

BACKGROUNDS = {
    "neon": ("Background Neon Grid.jpg", neon_grid),
    "aurora": ("Background Aurora.jpg", aurora),
    "bokeh": ("Background Bokeh.jpg", bokeh),
    "comic": ("Background Comic.jpg", comic_rays),
    "mesh": ("Background Gradient.jpg", gradient_mesh),
}

# Full-colour JPEG at high quality: a PNG of a grainy 1080p picture is about 3 MB, this is about half a megabyte.
JPEG = ["-pix_fmt", "yuvj444p", "-q:v", "2"]

MUSIC = {
    "Upbeat Pop.m4a": upbeat_pop,
    "Lofi Chill.m4a": lofi_chill,
    "Dream Pad.m4a": dream_pad,
}


def run(ffmpeg, arguments):
    subprocess.run([ffmpeg, "-v", "error", "-y", *arguments], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--ffmpeg", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--only", choices=["music", "images"])
    parser.add_argument("--keep-temp", action="store_true")
    options = parser.parse_args()
    # The Windows console code page cannot print the ✔/→ progress marks.
    sys.stdout.reconfigure(encoding="utf-8")
    os.makedirs(options.out, exist_ok=True)
    temp = tempfile.mkdtemp(prefix="clipforge-library-")
    random.seed(2026)

    if options.only != "images":
        for name, make in MUSIC.items():
            print(f"→ {name}", flush=True)
            wav = os.path.join(temp, name.replace(".m4a", ".wav"))
            write_wav(wav, make())
            encode_music(options.ffmpeg, wav, os.path.join(options.out, name))
            print(f"✔ {name}", flush=True)

    if options.only != "music":
        sources = {}
        for key, (name, make) in BACKGROUNDS.items():
            print(f"→ {name}", flush=True)
            ppm = os.path.join(temp, key + ".ppm")
            make().write_ppm(ppm)
            sources[key] = ppm
            run(options.ffmpeg, ["-i", ppm, "-frames:v", "1", *JPEG, os.path.join(options.out, name)])
            print(f"✔ {name}", flush=True)
        for name, (key, lines) in TITLE_CARDS.items():
            print(f"→ {name}", flush=True)
            run(options.ffmpeg, ["-i", sources[key], "-vf", ",".join(lines), "-frames:v", "1", *JPEG,
                                 os.path.join(options.out, name)])
            print(f"✔ {name}", flush=True)

    if not options.keep_temp:
        for file in os.listdir(temp):
            os.remove(os.path.join(temp, file))
        os.rmdir(temp)


if __name__ == "__main__":
    main()
