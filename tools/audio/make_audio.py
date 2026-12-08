"""Generates every sound in assets/ for Pioneer Strategy Game: short effects and a looping
background track. Everything is synthesised here from seeded random numbers
(no samples), so the output is the same on every run.

Run:  python -I tools/audio/make_audio.py [output_dir]
Output: 16-bit signed PCM, mono, 22050 Hz WAV files.
"""
import math
import os
import random
import struct
import sys
import wave

RATE = 22050
PEAK = 0.708  # about -3 dBFS
TAU = 2 * math.pi


def buf(seconds):
    return [0.0] * int(seconds * RATE)


def normalise(x, peak=PEAK):
    m = max(1e-9, max(abs(v) for v in x))
    return [v * peak / m for v in x]


def fade(x, fin=0.004, fout=0.01):
    n_in, n_out = int(fin * RATE), int(fout * RATE)
    for i in range(min(n_in, len(x))):
        x[i] *= i / n_in
    for i in range(min(n_out, len(x))):
        x[len(x) - 1 - i] *= i / n_out
    return x


def write(path, x):
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", max(-32767, min(32767, int(v * 32767)))) for v in x))


def mtof(m):
    return 440.0 * 2 ** ((m - 69) / 12)


def lowpass(x, cutoff):
    a = 1 - math.exp(-TAU * cutoff / RATE)
    y, out = 0.0, []
    for v in x:
        y += a * (v - y)
        out.append(y)
    return out


def highpass(x, cutoff):
    lp = lowpass(x, cutoff)
    return [a - b for a, b in zip(x, lp)]


def bandpass(x, lo, hi):
    return lowpass(highpass(x, lo), hi)


def mix_into(dst, src, at, gain=1.0, wrap=False):
    n = len(dst)
    for i, v in enumerate(src):
        j = at + i
        if j >= n:
            if not wrap:
                break
            j %= n
        dst[j] += v * gain


def tone(freq, dur, decay, harmonics=((1, 1.0),), attack=0.003):
    n = int(dur * RATE)
    out = []
    for i in range(n):
        t = i / RATE
        env = min(1.0, t / attack) * math.exp(-t / decay)
        s = 0.0
        for k, a in harmonics:
            s += a * math.sin(TAU * freq * k * t)
        out.append(s * env)
    return out


def noise_burst(rng, dur, decay):
    n = int(dur * RATE)
    return [rng.uniform(-1, 1) * math.exp(-(i / RATE) / decay) for i in range(n)]


# ------------------------------------------------------------- effects --

def sfx_click(rng):
    x = tone(1800, 0.04, 0.008, ((1, 1.0), (2.3, 0.3)))
    n = noise_burst(rng, 0.04, 0.004)
    x = [a + 0.3 * b for a, b in zip(x, highpass(n, 2000))]
    return fade(normalise(x, 0.5), 0.001, 0.005)


def clack(rng, pitch):
    n = bandpass(noise_burst(rng, 0.06, 0.012), pitch * 0.6, pitch * 1.6)
    t = tone(pitch, 0.06, 0.015, ((1, 1.0), (2.7, 0.4)))
    return [a * 3.0 + 0.5 * b for a, b in zip(n, t)]


def sfx_dice(rng):
    x = buf(0.6)
    t = 0.0
    gap = 0.03
    while t < 0.48:
        mix_into(x, clack(rng, rng.uniform(900, 1700)), int(t * RATE), rng.uniform(0.5, 1.0) * (1 - t / 0.6))
        t += gap + rng.uniform(0, 0.05)
        gap *= 1.15
    return fade(normalise(x))


def sfx_build(rng):
    x = buf(0.35)
    for at, p in ((0.0, 180), (0.17, 150)):
        k = tone(p, 0.15, 0.04, ((1, 1.0), (2.1, 0.5), (3.4, 0.2)))
        n = lowpass(noise_burst(rng, 0.15, 0.01), 1500)
        mix_into(x, [a + 2.0 * b for a, b in zip(k, n)], int(at * RATE))
    return fade(normalise(x))


def sfx_trade(rng):
    x = buf(0.4)
    for at, f in ((0.0, 2637), (0.07, 3136), (0.15, 2794)):
        c = tone(f, 0.25, 0.06, ((1, 1.0), (2.76, 0.4), (5.4, 0.15)), 0.001)
        mix_into(x, c, int(at * RATE))
    return fade(normalise(x))


def sfx_card(rng):
    n = int(0.25 * RATE)
    raw = [rng.uniform(-1, 1) for _ in range(n)]
    out, y1, y2 = [], 0.0, 0.0
    for i, v in enumerate(raw):
        f = 800 + 4000 * (i / n)
        a = 1 - math.exp(-TAU * f / RATE)
        y1 += a * (v - y1)
        y2 += 0.08 * (y1 - y2)
        env = math.sin(math.pi * i / n) ** 1.5
        out.append((y1 - y2) * env)
    return fade(normalise(out, 0.55))


def sfx_robber(rng):
    x = buf(0.7)
    for at, m in ((0.0, 45), (0.22, 44)):
        f = mtof(m)
        t = tone(f, 0.48, 0.25, ((1, 1.0), (2, 0.5), (3, 0.3), (4, 0.15)), 0.01)
        mix_into(x, lowpass(t, 900), int(at * RATE))
    return fade(normalise(x))


def sfx_turn(rng):
    x = buf(0.5)
    for at, m in ((0.0, 76), (0.14, 83)):
        mix_into(x, tone(mtof(m), 0.36, 0.12, ((1, 1.0), (3, 0.08)), 0.004), int(at * RATE))
    return fade(normalise(x, 0.55))


def sfx_win(rng):
    x = buf(2.0)
    notes = [67, 71, 74, 79, 76, 79, 83]
    for i, m in enumerate(notes):
        dur = 1.2 if i == len(notes) - 1 else 0.5
        mix_into(x, tone(mtof(m), dur, 0.35 if i < len(notes) - 1 else 0.6,
                         ((1, 1.0), (2, 0.35), (3, 0.15)), 0.006), int(i * 0.11 * RATE))
    for m in (55, 59, 62, 67):
        mix_into(x, tone(mtof(m), 1.3, 0.5, ((1, 1.0), (2, 0.2)), 0.05), int(0.66 * RATE), 0.5)
    return fade(normalise(x), 0.004, 0.08)


def sfx_bad(rng):
    n = int(0.25 * RATE)
    out = []
    for i in range(n):
        t = i / RATE
        s = 1.0 if math.sin(TAU * 110 * t) > 0 else -1.0
        out.append(s * math.exp(-t / 0.12))
    return fade(normalise(lowpass(out, 700), 0.45))


# --------------------------------------------------------------- music --

def pluck(freq, dur, rng):
    """Soft plucked string: decaying harmonics with a gentle high-cut."""
    harms = [(1, 1.0), (2, 0.45), (3, 0.22), (4, 0.1), (5, 0.05)]
    n = int(dur * RATE)
    out = [0.0] * n
    for k, a in harms:
        w = TAU * freq * k / RATE
        dec = 0.9 / k ** 0.6
        for i in range(n):
            t = i / RATE
            out[i] += a * math.sin(w * i) * math.exp(-t / dec)
    att = int(0.004 * RATE)
    for i in range(min(att, n)):
        out[i] *= i / att
    return out


def pad(freq, dur):
    n = int(dur * RATE)
    out = []
    a, r = 0.6, 0.8
    for i in range(n):
        t = i / RATE
        env = min(1.0, t / a) * min(1.0, (dur - t) / r) if dur - t < r else min(1.0, t / a)
        s = math.sin(TAU * freq * t) + 0.3 * math.sin(TAU * freq * 2.003 * t) + 0.15 * math.sin(TAU * freq * 0.998 * t)
        out.append(s * max(0.0, env))
    return out


def music(rng):
    bpm = 88
    beat = 60 / bpm
    bar = 4 * beat
    # G major. Chords as MIDI roots + quality.
    G, Em, C, D, Am, Bm = (55, "maj"), (52, "min"), (48, "maj"), (50, "maj"), (57, "min"), (59, "min")
    sections = [
        [G, Em, C, D, G, Em, C, D],
        [C, G, Am, D, C, G, Em, D],
        [Em, C, G, D, Em, C, D, D],
        [G, Bm, C, G, C, D, G, G],
    ]
    prog = [c for s in sections for c in s]
    total = len(prog) * bar
    out = buf(total)
    n_total = len(out)
    scale = [0, 2, 4, 7, 9]  # major pentatonic degrees over G
    lead_notes = [67 + o + 12 * k for k in (0, 1) for o in scale] + [91]

    def chord_tones(root, q):
        third = 4 if q == "maj" else 3
        return [root, root + third, root + 7]

    prev = 74
    for b, (root, q) in enumerate(prog):
        t0 = b * bar
        tones = chord_tones(root, q)
        # Pads: chord held for the bar (tails wrap round for a seamless loop).
        for m in tones:
            mix_into(out, pad(mtof(m), bar + 0.6), int(t0 * RATE), 0.05, wrap=True)
        # Bass on beats 1 and 3.
        for k, m in ((0, root - 12), (2, root - 12 + (7 if b % 2 else 0))):
            mix_into(out, pluck(mtof(m), beat * 2.2, rng), int((t0 + k * beat) * RATE), 0.18, wrap=True)
        # Lead: a gentle walk on the pentatonic, chord tones on strong beats.
        last_bar = b == len(prog) - 1
        steps = [0, 1, 1.5, 2, 3] if rng.random() < 0.5 else [0, 0.5, 1, 2, 2.5, 3]
        if b % 8 == 7:
            steps = [0, 1, 2]
        for s in steps:
            if last_bar and s > 0:
                break
            strong = s in (0, 2)
            cands = [n for n in lead_notes if abs(n - prev) <= 5] or lead_notes
            if strong:
                ct = [n for n in cands if (n - root) % 12 in [(x - root) % 12 for x in tones]]
                cands = ct or cands
            note = 79 if last_bar else rng.choice(cands)  # end on G (tonic)
            prev = note
            dur = beat * (2.5 if (b % 8 == 7 or last_bar) else 1.2)
            mix_into(out, pluck(mtof(note), dur, rng), int((t0 + s * beat) * RATE),
                     0.16 if strong else 0.12, wrap=True)
        # Soft shaker on off-beats in later sections for movement.
        if b >= 8:
            for k in range(4):
                nb = highpass(noise_burst(rng, 0.05, 0.015), 4000)
                mix_into(out, nb, int((t0 + (k + 0.5) * beat) * RATE), 0.035, wrap=True)
    # Filter two copies end to end and keep the second, so the filter state
    # at the start equals the state at the end: the loop seam stays clean.
    out = lowpass(out + out, 6000)[n_total:]
    return normalise(out, 0.6)


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    out_dir = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "..", "assets")
    out_dir = os.path.abspath(out_dir)
    os.makedirs(out_dir, exist_ok=True)
    gens = [
        ("sfx_click", sfx_click), ("sfx_dice", sfx_dice), ("sfx_build", sfx_build),
        ("sfx_trade", sfx_trade), ("sfx_card", sfx_card), ("sfx_robber", sfx_robber),
        ("sfx_turn", sfx_turn), ("sfx_win", sfx_win), ("sfx_bad", sfx_bad), ("music", music),
    ]
    for i, (name, fn) in enumerate(gens):
        rng = random.Random(1000 + i)
        write(os.path.join(out_dir, name + ".wav"), fn(rng))
    print(f"{'file':16} {'rate':>6} {'ch':>3} {'bits':>4} {'secs':>7} {'bytes':>9}")
    for name, _ in gens:
        p = os.path.join(out_dir, name + ".wav")
        with wave.open(p, "rb") as w:
            secs = w.getnframes() / w.getframerate()
            print(f"{name + '.wav':16} {w.getframerate():6} {w.getnchannels():3} {8 * w.getsampwidth():4} "
                  f"{secs:7.2f} {os.path.getsize(p):9}")


if __name__ == "__main__":
    main()
