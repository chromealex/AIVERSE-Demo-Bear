#!/usr/bin/env python3
"""Sounds of the original three.js version (4f903fe) for the AIVERSE port.

actions.js played slices of docs/actions.wav (CC0, see audio-credits.txt) through a low-pass filter; main.js made the
wind, the river and the bird calls with WebAudio. The engine's audio bank plays files, so this script bakes them:

  taiga/sounds/<clip>[_<cut>]_<n>.wav   every slice of actions.wav, low-passed at the cut-offs actions.js used
  taiga/sounds/wind.wav                 main.js wind: smoothed noise through a 670 +- 370 Hz low-pass (0.13 Hz LFO), looped
  taiga/sounds/river.wav                the same noise through main.js's 1780 Hz band-pass (Q 0.49)
  taiga/sounds/bird_<n>.wav             main.js call(): 2-4 chirps 0.19 s apart, rising then falling
  taiga/audio.json                      the bank (scripts/view/sound.lua plays it)

Levels stay as in the old mix (no normalisation): the volumes in actions.js / main.js are applied by sound.lua.
Usage: python3 tools/aiverse/audio/make_audio.py   (from the repository root; reads actions.wav from git 4f903fe)
"""
import json, math, os, random, struct, subprocess, sys, wave, io
import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
OUT = os.path.join(ROOT, 'taiga', 'sounds')
REF = '4f903fe'

# actions.js clips: name -> [[offset, length], ...] seconds in actions.wav
CLIPS = {"breaking": [[0.0, 0.12612], [0.14696, 0.11646]], "falling": [[0.28425, 0.56663], [0.87171, 0.26996]],
         "grass": [[1.1625, 0.0685], [1.25183, 0.104], [1.37667, 0.09112], [1.48863, 0.06829], [1.57775, 0.05729]],
         "growl": [[1.65587, 1.7], [3.37671, 1.7]], "hit": [[5.09754, 0.10483], [5.22321, 0.19367]],
         "mud": [[5.43771, 0.33158], [5.79012, 0.45542], [6.26638, 0.48], [6.76721, 0.48], [7.26804, 0.38992]],
         "snow": [[7.67879, 0.18379], [7.88342, 0.19171], [8.09596, 0.19021], [8.307, 0.18725], [8.51508, 0.19187]],
         "soft": [[8.72779, 0.23833], [8.98696, 0.27571], [9.2835, 0.26858]],
         "splash": [[9.57292, 0.7425], [10.33625, 0.50204], [10.85913, 0.22742], [11.10737, 0.74046], [11.86867, 0.62175]],
         "wood": [[12.51125, 0.05758], [12.58967, 0.05896], [12.66946, 0.06167], [12.75196, 0.05217], [12.82496, 0.06296]]}
# (clip, cut-off Hz) pairs that actions.js plays; 7400 = its default cut
USES = [("soft", 500), ("splash", 4500), ("wood", 2050), ("snow", 5050), ("grass", 4200), ("grass", 3400),
        ("soft", 940), ("hit", 1450), ("hit", 7400), ("wood", 7400), ("soft", 780), ("splash", 7400), ("soft", 7400),
        ("grass", 7400), ("mud", 3100), ("hit", 3100), ("falling", 7400), ("breaking", 7400), ("soft", 540),
        ("breaking", 3900), ("growl", 2550)]


def biquad(x, b, a):
    """Direct form I biquad (RBJ cookbook coefficients, a0 normalised)."""
    y = np.zeros_like(x)
    x1 = x2 = y1 = y2 = 0.0
    b0, b1, b2 = b; _, a1, a2 = a
    for i in range(len(x)):
        v = b0 * x[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1, y2, y1 = x1, x[i], y1, v
        y[i] = v
    return y


def coeffs(kind, f, q, rate):
    w = 2 * math.pi * f / rate; c, s = math.cos(w), math.sin(w); al = s / (2 * q)
    if kind == 'lowpass': b = [(1 - c) / 2, 1 - c, (1 - c) / 2]
    else: b = [al, 0, -al]   # band-pass, constant 0 dB peak (WebAudio 'bandpass')
    a0 = 1 + al
    return [v / a0 for v in b], [1, -2 * c / a0, (1 - al) / a0]


def lowpass(x, f, rate, q=0.15):
    # WebAudio lowpass Q is in dB: actions.js sets Q 0.15 dB -> linear 10^(0.15/20)
    return biquad(x, *coeffs('lowpass', min(f, rate * 0.45), 10 ** (q / 20), rate))


def write(path, x, rate):
    pcm = np.clip(np.round(x * 32767), -32768, 32767).astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate); w.writeframes(pcm.tobytes())


def main():
    os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(OUT):
        if f.endswith('.wav'): os.remove(os.path.join(OUT, f))
    raw = subprocess.run(['git', '-C', ROOT, 'show', REF + ':docs/actions.wav'], check=True, capture_output=True).stdout
    with wave.open(io.BytesIO(raw)) as w:
        rate = w.getframerate()
        data = np.frombuffer(w.readframes(w.getnframes()), '<i2').astype(np.float64) / 32768
    sounds = {}
    for clip, cut in USES:
        name = clip if cut == 7400 else f"{clip}_{cut}"
        files = []
        for n, (off, length) in enumerate(CLIPS[clip]):
            seg = data[int(round(off * rate)):int(round((off + length) * rate))]
            seg = lowpass(seg, cut, rate)
            fade = min(len(seg), int(0.004 * rate))   # no click at the cut
            seg[-fade:] *= np.linspace(1, 0, fade)
            rel = f"sounds/{name}_{n}.wav"
            write(os.path.join(ROOT, 'taiga', rel), seg, rate)
            files.append(rel)
        # actions.js: rate x (0.94 + 0.12 random); sound.lua passes the base rate as pitch
        sounds[name] = {"files": files, "pitch": [0.94, 1.06], "spatial": False, "maxInstances": 6}

    # main.js ambience at 24 kHz: 6 s of smoothed noise (seeded, so the bake is reproducible)
    amb = 24000
    rnd = np.random.default_rng(909)
    white = rnd.uniform(-1, 1, amb * 6)
    noise = np.zeros_like(white); last = 0.0
    for i, v in enumerate(white):
        last = .985 * last + .015 * v; noise[i] = last * .47
    # wind: low-pass swept by the LFO; 6 s loop, LFO 1/6 Hz (main.js 0.13 Hz) so the loop closes
    t = np.arange(len(noise)) / amb
    cutoff = 670 + 370 * np.sin(2 * math.pi * t / 6)
    y = np.zeros_like(noise); x1 = x2 = y1 = y2 = 0.0
    for i in range(len(noise)):
        (b0, b1, b2), (_, a1, a2) = coeffs('lowpass', cutoff[i], 1.0, amb)
        v = b0 * noise[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1, y2, y1 = x1, noise[i], y1, v; y[i] = v
    # crossfade the end into the start so the loop has no seam
    blend = int(0.25 * amb); y[:blend] = y[:blend] * np.linspace(0, 1, blend) + y[-blend:] * np.linspace(1, 0, blend)
    write(os.path.join(OUT, 'wind.wav'), y, amb)
    river = biquad(np.concatenate([noise, noise]), *coeffs('band', 1780, .49, amb))[len(noise):]
    write(os.path.join(OUT, 'river.wav'), river, amb)
    sounds["wind"] = {"file": "sounds/wind.wav", "bus": "ambient", "loop": True, "spatial": False, "maxInstances": 1}
    sounds["river"] = {"file": "sounds/river.wav", "bus": "ambient", "loop": True, "spatial": False, "maxInstances": 1}

    # bird calls (main.js call()): 6 baked variants
    birds = []
    rr = random.Random(909)
    for n in range(6):
        base = 1950 + rr.random() * 950
        count = 2 + int(rr.random() * 3)
        out = np.zeros(int((0.19 * count + 0.2) * amb))
        for k in range(count):
            peak = base * (1.17 + .28 * rr.random())
            seg = np.arange(int(.15 * amb)) / amb
            # exponential ramps base -> peak (0.079 s) -> 0.97 base (0.14 s)
            f = np.where(seg < .079, base * (peak / base) ** (seg / .079),
                         peak * (base * .97 / peak) ** (np.clip(seg - .079, 0, .061) / .061))
            phase = 2 * math.pi * np.cumsum(f) / amb
            g = np.where(seg < .032, .017 * seg / .032, .017 * (.00001 / .017) ** (np.clip(seg - .032, 0, .108) / .108))
            g[seg >= .14] = 0
            s0 = int(.19 * k * amb)
            out[s0:s0 + len(seg)] += np.sin(phase) * g
        rel = f"sounds/bird_{n}.wav"
        write(os.path.join(ROOT, 'taiga', rel), out, amb)
        birds.append(rel)
    sounds["bird"] = {"files": birds, "bus": "ambient", "spatial": False, "maxInstances": 2}

    bank = {"scripted": True,
            "volume": {"master": 1, "sfx": 1, "ambient": 1},
            "sounds": sounds}
    with open(os.path.join(ROOT, 'taiga', 'audio.json'), 'w') as f:
        json.dump(bank, f, indent=1, ensure_ascii=False); f.write('\n')
    credits = subprocess.run(['git', '-C', ROOT, 'show', REF + ':docs/audio-credits.txt'], check=True, capture_output=True).stdout
    with open(os.path.join(OUT, 'CREDITS.txt'), 'wb') as f: f.write(credits)
    print(len(sounds), 'sounds')


if __name__ == '__main__':
    main()
