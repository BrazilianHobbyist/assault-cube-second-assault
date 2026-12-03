#!/usr/bin/env python3
"""
Generates crisp 48kHz 16-bit mono WAV UI/foley cues for modern audio:
  - packages/audio/modern/hitmarker.wav (tight tactile tick)
  - packages/audio/modern/headshot.wav  (helmet crack + metallic dink)
  - packages/audio/modern/slide.wav     (tactical gravel/cloth slide swoosh)
"""
import math
import os
import random
import struct
import wave

SR = 48000
OUT_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "packages", "audio", "modern")


def write_wav(path, samples):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    peak = max((abs(s) for s in samples), default=1.0)
    scale = min(1.0, 0.92 / max(peak, 1e-6))
    pcm = bytearray()
    for s in samples:
        v = max(-32767, min(32767, int(round(s * scale * 32767.0))))
        pcm.extend(struct.pack("<h", v))
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(bytes(pcm))
    print(f"Wrote {path} ({len(samples)/SR*1000:.0f} ms, {os.path.getsize(path)} bytes)")


def make_hitmarker():
    # ~42 ms crisp tactile tick: tiny sub thump + snappy high-mid click
    dur = 0.045
    n = int(SR * dur)
    rng = random.Random(1337)
    out = []
    bp_y1 = bp_y2 = 0.0
    for i in range(n):
        t = i / SR
        # Sharp percussive body sweeping 320Hz -> 95Hz
        f_body = 95.0 + 230.0 * math.exp(-t * 140.0)
        body = math.sin(2.0 * math.pi * f_body * t) * math.exp(-t * 95.0) * 0.65

        # Crisp transient click (~2.4 kHz + bandpass noise burst)
        click_osc = math.sin(2.0 * math.pi * 2350.0 * t) * math.exp(-t * 210.0) * 0.45
        noise = (rng.random() * 2.0 - 1.0) * math.exp(-t * 180.0)
        # Simple 2nd-order resonant shape on noise
        bp_y2 = bp_y2 + 0.35 * (noise - bp_y2)
        bp_y1 = bp_y1 + 0.18 * (bp_y2 - bp_y1)
        crisp = (bp_y2 - bp_y1) * 1.4

        env_end = min(1.0, (n - i) / (0.005 * SR))
        s = math.tanh((body + click_osc + crisp) * 1.45) * env_end
        out.append(s)
    write_wav(os.path.join(OUT_DIR, "hitmarker.wav"), out)


def make_headshot():
    # ~145 ms crisp crack + unmistakable metallic helmet ping
    dur = 0.150
    n = int(SR * dur)
    rng = random.Random(4242)
    out = []
    lp = 0.0
    for i in range(n):
        t = i / SR
        # Initial bone/helmet impact punch
        crack = (rng.random() * 2.0 - 1.0) * math.exp(-t * 150.0) * 0.85
        lp += 0.42 * (crack - lp)
        punch = math.sin(2.0 * math.pi * (140.0 + 300.0 * math.exp(-t * 180.0)) * t) * math.exp(-t * 75.0) * 0.55

        # Dual inharmonic metallic ring (helmet ping: ~1980Hz + ~3140Hz)
        dink1 = math.sin(2.0 * math.pi * 1980.0 * t) * math.exp(-t * 26.0) * 0.48
        dink2 = math.sin(2.0 * math.pi * 3140.0 * t) * math.exp(-t * 34.0) * 0.30
        dink3 = math.sin(2.0 * math.pi * 4620.0 * t) * math.exp(-t * 52.0) * 0.16

        env_end = min(1.0, (n - i) / (0.015 * SR))
        s = math.tanh((lp + punch + dink1 + dink2 + dink3) * 1.3) * env_end
        out.append(s)
    write_wav(os.path.join(OUT_DIR, "headshot.wav"), out)


def make_slide():
    # ~340 ms tactical gravel/fabric friction slide whoosh
    dur = 0.340
    n = int(SR * dur)
    rng = random.Random(9001)
    out = []
    lp1 = lp2 = hp = prev_x = 0.0
    for i in range(n):
        t = i / SR
        u = t / dur
        # Attack fast (~18ms), smooth decay
        env = min(1.0, t / 0.018) * ((1.0 - u) ** 1.35)
        raw = (rng.random() * 2.0 - 1.0)
        # Sweeping bandpass: gritty mid-low friction + subtle grit crackle
        lp1 += (0.28 - 0.16 * u) * (raw - lp1)
        lp2 += (0.06 + 0.04 * math.sin(u * math.pi)) * (lp1 - lp2)
        hp = lp1 - lp2
        grit = (1.0 if rng.random() > 0.988 else 0.0) * (rng.random() * 0.5) * math.exp(-t * 6.0)
        # Gear/fabric low thump on initiation
        thump = math.sin(2.0 * math.pi * (82.0 - 25.0 * u) * t) * math.exp(-t * 22.0) * 0.40
        out.append((hp * 1.15 + lp2 * 0.35 + grit + thump) * env)
    write_wav(os.path.join(OUT_DIR, "slide.wav"), out)


def make_armor_break():
    # ~135 ms ceramic plate shatter + kevlar crack + metallic snap
    dur = 0.135
    n = int(SR * dur)
    rng = random.Random(7711)
    out = []
    hp = 0.0
    prev = 0.0
    for i in range(n):
        t = i / SR
        noise = rng.random() * 2.0 - 1.0
        hp = 0.72 * (hp + noise - prev)
        prev = noise
        shatter = hp * math.exp(-t * 42.0) * (1.0 + 0.55 * math.sin(2.0 * math.pi * 68.0 * t))
        crack = math.sin(2.0 * math.pi * (920.0 + 1800.0 * math.exp(-t * 140.0)) * t) * math.exp(-t * 68.0) * 0.50
        ring = (math.sin(2.0 * math.pi * 2480.0 * t) * 0.30 +
                math.sin(2.0 * math.pi * 3890.0 * t) * 0.20) * math.exp(-t * 36.0)
        thud = math.sin(2.0 * math.pi * (120.0 * math.exp(-t * 35.0) + 55.0) * t) * math.exp(-t * 40.0) * 0.45
        env_end = min(1.0, (n - i) / (0.012 * SR))
        s = math.tanh((shatter * 0.95 + crack + ring + thud) * 1.35) * env_end
        out.append(s)
    write_wav(os.path.join(OUT_DIR, "armor_break.wav"), out)


def make_dryfire():
    # ~42 ms crisp mechanical trigger/hammer click
    dur = 0.042
    n = int(SR * dur)
    rng = random.Random(2219)
    out = []
    lp = 0.0
    for i in range(n):
        t = i / SR
        c1 = math.sin(2.0 * math.pi * (1650.0 + 900.0 * math.exp(-t * 320.0)) * t) * math.exp(-t * 170.0) * 0.55
        c2 = math.sin(2.0 * math.pi * 3650.0 * max(0.0, t - 0.008)) * (1.0 if t >= 0.008 else 0.0) * math.exp(-max(0.0, t - 0.008) * 210.0) * 0.42
        noise = (rng.random() * 2.0 - 1.0) * math.exp(-t * 220.0)
        lp += 0.45 * (noise - lp)
        env_end = min(1.0, (n - i) / (0.004 * SR))
        out.append(math.tanh((c1 + c2 + lp * 0.65) * 1.4) * env_end)
    write_wav(os.path.join(OUT_DIR, "dryfire.wav"), out)


def make_reload_click():
    # ~72 ms double-stage tactile magazine lock / bolt release snap
    dur = 0.072
    n = int(SR * dur)
    rng = random.Random(5513)
    out = []
    bp = 0.0
    for i in range(n):
        t = i / SR
        # Stage 1: initial mag catch
        s1 = math.sin(2.0 * math.pi * 1120.0 * t) * math.exp(-t * 130.0) * 0.38
        # Stage 2: crisp lock snap at 18 ms
        dt2 = max(0.0, t - 0.018)
        s2 = (math.sin(2.0 * math.pi * 2240.0 * dt2) * 0.45 +
              math.sin(2.0 * math.pi * 3420.0 * dt2) * 0.25) * (1.0 if t >= 0.018 else 0.0) * math.exp(-dt2 * 115.0)
        noise = (rng.random() * 2.0 - 1.0) * (math.exp(-t * 160.0) * 0.4 + (1.0 if t >= 0.018 else 0.0) * math.exp(-dt2 * 150.0) * 0.55)
        bp += 0.38 * (noise - bp)
        env_end = min(1.0, (n - i) / (0.006 * SR))
        out.append(math.tanh((s1 + s2 + bp * 0.7) * 1.3) * env_end)
    write_wav(os.path.join(OUT_DIR, "reload_click.wav"), out)


if __name__ == "__main__":
    make_hitmarker()
    make_headshot()
    make_slide()
    make_armor_break()
    make_dryfire()
    make_reload_click()
