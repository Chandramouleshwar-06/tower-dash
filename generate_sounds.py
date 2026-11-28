"""
Tower Dash - chiptune sound effect + music generator (standard library only).

Run:  python generate_sounds.py
Writes 16-bit mono 22.05 kHz WAV files into assets/sounds/.
"""
import math
import os
import random
import struct
import wave

RATE = 22050
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "assets", "sounds")
os.makedirs(OUT, exist_ok=True)


def write(name, samples):
    path = os.path.join(OUT, name)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        frames = bytearray()
        for s in samples:
            frames += struct.pack("<h", int(max(-1.0, min(1.0, s)) * 30000))
        w.writeframes(bytes(frames))
    print(f"  wrote {name:22s} {len(samples) / RATE:5.2f}s")


def osc(kind, phase, duty=0.5):
    p = phase % 1.0
    if kind == "square":
        return 1.0 if p < duty else -1.0
    if kind == "tri":
        return 4 * p - 1 if p < 0.5 else 3 - 4 * p
    if kind == "saw":
        return 2 * p - 1
    return math.sin(2 * math.pi * p)


def tone(dur, f0, f1=None, kind="square", vol=0.5, duty=0.5, attack=0.005, decay_pow=1.0, vib=0.0):
    n = int(dur * RATE)
    f1 = f0 if f1 is None else f1
    out, ph = [], 0.0
    for i in range(n):
        t = i / n
        f = f0 + (f1 - f0) * t
        if vib:
            f *= 1 + vib * math.sin(i / RATE * 2 * math.pi * 8)
        ph += f / RATE
        env = min(1.0, i / max(1, attack * RATE)) * (1 - t) ** decay_pow
        out.append(osc(kind, ph, duty) * env * vol)
    return out


def noise(dur, vol=0.5, decay_pow=1.5, lowpass=0.5, seed=1):
    rng = random.Random(seed)
    n = int(dur * RATE)
    out, last = [], 0.0
    for i in range(n):
        t = i / n
        last = last + (rng.uniform(-1, 1) - last) * lowpass
        out.append(last * vol * (1 - t) ** decay_pow)
    return out


def mix(*tracks):
    n = max(len(t) for t in tracks)
    return [sum(t[i] for t in tracks if i < len(t)) for i in range(n)]


def concat(*parts):
    out = []
    for p in parts:
        out += p
    return out


def sfx():
    write("jump.wav", tone(0.16, 300, 720, "square", 0.35, duty=0.25))
    write("land.wav", mix(noise(0.08, 0.5, 2, 0.3, 2), tone(0.08, 140, 70, "tri", 0.5)))
    write("dash.wav", mix(noise(0.22, 0.55, 1.2, 0.8, 3), tone(0.22, 900, 200, "saw", 0.15)))
    write("death.wav", concat(tone(0.12, 600, 300, "square", 0.4), mix(noise(0.45, 0.6, 1.0, 0.4, 4),
                                                                      tone(0.45, 300, 60, "square", 0.3))))
    write("checkpoint.wav", concat(tone(0.08, 523, kind="square", vol=0.3, duty=0.25),
                                   tone(0.08, 659, kind="square", vol=0.3, duty=0.25),
                                   tone(0.18, 784, kind="square", vol=0.3, duty=0.25)))
    write("cog.wav", concat(tone(0.06, 1046, kind="square", vol=0.3, duty=0.125),
                            tone(0.16, 1568, kind="square", vol=0.3, duty=0.125)))
    write("key.wav", concat(tone(0.07, 880, kind="tri", vol=0.5), tone(0.07, 1108, kind="tri", vol=0.5),
                            tone(0.2, 1318, kind="tri", vol=0.5)))
    write("door.wav", mix(noise(0.5, 0.35, 0.6, 0.15, 5), tone(0.5, 90, 60, "saw", 0.3)))
    write("break.wav", mix(noise(0.35, 0.7, 1.4, 0.6, 6), tone(0.2, 200, 50, "square", 0.25)))
    write("boss_hit.wav", concat(mix(noise(0.15, 0.7, 1.0, 0.7, 7), tone(0.15, 220, 110, "square", 0.4)),
                                 tone(0.3, 110, 55, "saw", 0.4)))
    write("shoot.wav", tone(0.1, 1200, 300, "square", 0.22, duty=0.25))
    write("steam.wav", noise(0.6, 0.35, 0.5, 0.9, 8))
    write("crush.wav", mix(noise(0.25, 0.8, 2.0, 0.25, 9), tone(0.25, 80, 40, "square", 0.4)))
    write("zap.wav", mix(noise(0.25, 0.4, 1.0, 0.95, 10), tone(0.25, 1800, 1700, "square", 0.12, vib=0.2)))
    write("pickup.wav", concat(*[tone(0.06, f, kind="square", vol=0.28, duty=0.25)
                                 for f in (523, 659, 784, 1046, 784, 1046, 1318)]))
    write("select.wav", tone(0.06, 880, 990, "square", 0.25, duty=0.25))
    write("win.wav", concat(*[tone(d, f, kind="square", vol=0.3, duty=0.5, decay_pow=0.6)
                              for f, d in ((523, .12), (659, .12), (784, .12), (1046, .3), (784, .12), (1046, .5))]))


NOTE = {n: i for i, n in enumerate(["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"])}


def freq(name):
    """'A4' -> 440 Hz.  '-' -> rest."""
    if name == "-":
        return 0
    n, o = name[:-1], int(name[-1])
    return 440.0 * 2 ** ((NOTE[n] + (o - 4) * 12 - 9) / 12)


def track(bpm, bass, lead, arp_chords, bars_repeat=2, lead_kind="square", bass_kind="tri", drums=True):
    step = 60 / bpm / 2  # eighth notes
    total_steps = len(bass) * bars_repeat
    n = int(total_steps * step * RATE)
    out = [0.0] * n

    def add(start, samples):
        s = int(start * RATE)
        for i, v in enumerate(samples):
            if s + i < n:
                out[s + i] += v

    for r in range(bars_repeat):
        for i in range(len(bass)):
            t = (r * len(bass) + i) * step
            if bass[i] != "-":
                add(t, tone(step * 0.95, freq(bass[i]), kind=bass_kind, vol=0.32, decay_pow=0.4))
            if lead[i] != "-":
                add(t, tone(step * 0.9, freq(lead[i]), kind=lead_kind, vol=0.14, duty=0.25, decay_pow=0.7, vib=0.004))
            chord = arp_chords[(i // 8) % len(arp_chords)]
            for k in range(4):  # fast arpeggio sixteenth-of-eighths
                add(t + k * step / 4, tone(step / 4, freq(chord[k % len(chord)]), kind="square", vol=0.05, duty=0.125))
            if drums:
                if i % 4 == 0:
                    add(t, tone(0.09, 160, 50, "sine", 0.6))
                if i % 4 == 2:
                    add(t, noise(0.08, 0.28, 2, 0.9, i))
                add(t, noise(0.025, 0.08, 3, 0.95, i + 100))
    return out


def music():
    # Factory: driving minor groove
    bass = ["A2", "A2", "E3", "A2", "G2", "G2", "D3", "G2", "F2", "F2", "C3", "F2", "E2", "E2", "B2", "E2"] * 2
    lead = ["A4", "-", "C5", "E5", "D5", "-", "C5", "B4", "A4", "-", "-", "G4", "E4", "-", "G4", "B4",
            "C5", "-", "E5", "-", "D5", "C5", "B4", "-", "A4", "-", "C5", "B4", "G#4", "-", "E4", "-"]
    chords = [["A3", "C4", "E4"], ["G3", "B3", "D4"], ["F3", "A3", "C4"], ["E3", "G#3", "B3"]]
    write("music_factory.wav", track(132, bass, lead, chords))

    # Foundry: heavier, slower, saw bass
    bass = ["D2", "D2", "D2", "F2", "D2", "D2", "C2", "C2", "A#1", "A#1", "A#1", "C2", "A1", "A1", "C#2", "E2"] * 2
    lead = ["D4", "-", "F4", "A4", "G4", "F4", "E4", "-", "F4", "-", "D4", "-", "E4", "C#4", "A3", "-",
            "D5", "-", "C5", "A4", "A#4", "-", "A4", "G4", "F4", "E4", "F4", "G4", "A4", "-", "-", "-"]
    chords = [["D3", "F3", "A3"], ["C3", "E3", "G3"], ["A#2", "D3", "F3"], ["A2", "C#3", "E3"]]
    write("music_foundry.wav", track(116, bass, lead, chords, bass_kind="saw"))

    # Server farm: fast, bright, urgent
    bass = ["E2", "E3", "E2", "E3", "C2", "C3", "C2", "C3", "D2", "D3", "D2", "D3", "B1", "B2", "B1", "B2"] * 2
    lead = ["B4", "E5", "G5", "E5", "C5", "E5", "G5", "E5", "D5", "F#5", "A5", "F#5", "B4", "D#5", "F#5", "D#5",
            "E5", "-", "B4", "-", "G4", "-", "E5", "-", "F#5", "-", "D5", "-", "D#5", "-", "-", "-"]
    chords = [["E3", "G3", "B3"], ["C3", "E3", "G3"], ["D3", "F#3", "A3"], ["B2", "D#3", "F#3"]]
    write("music_server.wav", track(152, bass, lead, chords))

    # Boss: tense chromatic ostinato
    bass = ["C2", "C2", "C#2", "C2", "C2", "C2", "D#2", "D2"] * 4
    lead = ["C5", "-", "G4", "-", "D#5", "-", "D5", "C#5", "C5", "-", "G4", "-", "F#4", "-", "G4", "-",
            "C5", "D5", "D#5", "-", "F5", "-", "D#5", "D5", "C5", "-", "B4", "-", "G4", "-", "-", "-"]
    chords = [["C3", "D#3", "G3"], ["C#3", "F3", "G#3"], ["C3", "D#3", "G3"], ["B2", "D3", "G3"]]
    write("music_boss.wav", track(160, bass, lead, chords))


if __name__ == "__main__":
    print("Generating Tower Dash sounds ->", OUT)
    sfx()
    music()
    print("done.")
