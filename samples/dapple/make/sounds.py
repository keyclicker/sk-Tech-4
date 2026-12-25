"""The sounds and the music, made of sines. ffmpeg packs them."""

import subprocess
import tempfile
import wave
from pathlib import Path

import numpy as np

RATE = 44100
NOTES = {"c": 0, "d": 2, "e": 4, "f": 5, "g": 7, "a": 9, "b": 10, "h": 11}


def pitch(name):
    """"a4" is 440 Hz. b is b flat, and h the note above it"""
    return 440 * 2 ** ((NOTES[name[0]] - 9) / 12 + int(name[1:]) - 4)


def times(seconds):
    return np.arange(round(seconds * RATE)) / RATE


def soft_start(sound, seconds=0.004):
    count = min(round(seconds * RATE), len(sound))
    sound[:count] *= np.linspace(0, 1, count)
    return sound


def kalimba(frequency, seconds=1.6, bright=1.0):
    """A plucked tongue of metal on wood: few overtones, that fade fast"""
    t = times(seconds)
    sound = np.sin(2 * np.pi * frequency * t) * np.exp(-3.2 * t)
    sound += 0.35 * bright * np.sin(2 * np.pi * frequency * 2 * t) \
        * np.exp(-6 * t)
    sound += 0.16 * bright * np.sin(2 * np.pi * frequency * 5.4 * t) \
        * np.exp(-22 * t)
    thumb = np.random.default_rng(1).normal(size=len(t)) * np.exp(-260 * t)
    return soft_start(sound + 0.05 * thumb) * np.linspace(1, 0, len(t)) ** 0.3


def pad(frequencies, seconds):
    """Something that breathes behind it"""
    t = times(seconds)
    sound = np.zeros(len(t))
    for i, frequency in enumerate(frequencies):
        for detune in (-0.35, 0.3):
            sound += np.sin(2 * np.pi * (frequency + detune) * t + i)
            sound += 0.22 * np.sin(4 * np.pi * (frequency + detune) * t)
    shape = np.sin(np.pi * np.clip(t / seconds, 0, 1)) ** 0.7
    return sound * shape / (2 * len(frequencies))


def bass(frequency, seconds):
    t = times(seconds)
    sound = np.sin(2 * np.pi * frequency * t) \
        + 0.3 * np.sin(4 * np.pi * frequency * t)
    return soft_start(sound * np.exp(-1.8 * t), 0.01) \
        * np.linspace(1, 0, len(t)) ** 0.4


def slide(start, end, seconds, fade):
    t = times(seconds)
    frequency = start * (end / start) ** (t / seconds)
    phase = 2 * np.pi * np.cumsum(frequency) / RATE
    return soft_start(np.sin(phase) * np.exp(-fade * t)) \
        * np.linspace(1, 0, len(t)) ** 0.5


def mix(parts, seconds=None):
    """Each part is a time, a volume and a sound"""
    length = max(round(at * RATE) + len(sound) for at, _, sound in parts)
    out = np.zeros(max(length, round((seconds or 0) * RATE)))
    for at, volume, sound in parts:
        first = round(at * RATE)
        out[first:first + len(sound)] += volume * sound
    return out


def bird(start, seed):
    """Three or four chirps"""
    random = np.random.default_rng(seed)
    parts = []
    at = 0.0
    for _ in range(random.integers(3, 5)):
        parts.append((at, random.uniform(0.6, 1), slide(
            start * random.uniform(0.95, 1.1),
            start * random.uniform(1.15, 1.45), 0.08, 18)))
        at += random.uniform(0.1, 0.17)
    return mix(parts)


# the music

BEAT = 60 / 88
CHORDS = {
    "F": ("f2", ("f3", "a3", "c4")), "D": ("d2", ("f3", "a3", "d4")),
    "B": ("b1", ("f3", "b3", "d4")), "C": ("c2", ("e3", "g3", "c4")),
    "A": ("a1", ("e3", "a3", "c4")), "G": ("g1", ("g3", "b3", "d4")),
}
HARMONY = "F D B C F A B C D A B F G B C C"

# a bar of eight halves of a beat, a dot is a rest
MELODY = """
    a4 .  c5 .  f5 .  c5 .    a4 .  .  g4 f4 .  .  .
    d5 .  f5 .  d5 .  b4 .    c5 .  .  .  g4 .  .  .
    a4 .  c5 .  f5 .  g5 .    a5 .  .  g5 e5 .  .  .
    f5 .  d5 .  b4 .  d5 .    c5 .  .  .  .  .  .  .
    a5 .  f5 .  d5 .  f5 .    e5 .  .  c5 a4 .  .  .
    b4 .  d5 .  f5 .  d5 .    c5 .  .  a4 f4 .  .  .
    g4 .  b4 .  d5 .  b4 .    f5 .  .  d5 b4 .  .  .
    c5 .  e5 .  g5 .  e5 .    c5 .  .  .  .  .  .  .
"""


def music():
    """16 bars, whose ends ring on into the beginning"""
    bar = 4 * BEAT
    length = 16 * bar
    left, right = [], []

    for i, name in enumerate(HARMONY.split()):
        low, chord = CHORDS[name]
        tones = [pitch(note) for note in chord]
        at = i * bar
        for side in (left, right):
            side.append((at, 0.16, pad(tones, bar * 1.35)))
            side.append((at, 0.30, bass(pitch(low) * 2, 2.2)))
            side.append((at + 2.5 * BEAT, 0.14, bass(pitch(low) * 2, 1.4)))

        # broken chords, a little to the left
        for k, tone in enumerate((0, 2, 1, 2)):
            pluck = kalimba(tones[tone], 1.2, 0.5)
            when = at + (k + 0.5) * BEAT
            left.append((when, 0.13, pluck))
            right.append((when, 0.07, pluck))

    random = np.random.default_rng(4)
    for i, note in enumerate(MELODY.split()):
        if note == ".":
            continue
        # nobody plays like a clock
        when = i * BEAT / 2 + 0.012 + random.uniform(-0.01, 0.01)
        volume = random.uniform(0.24, 0.30)
        tone = kalimba(pitch(note), 1.9)
        left.append((when, volume * 0.8, tone))
        right.append((when, volume, tone))

    for at, start, seed in ((5.3, 2900, 1), (16.4, 3300, 2), (29.1, 2700, 3),
            (38.0, 3100, 4)):
        left.append((at, 0.016, bird(start, seed)))
        right.append((at, 0.03, bird(start, seed)))

    count = round(length * RATE)
    sides = []
    for parts in (left, right):
        whole = mix(parts, length + 4)
        whole[:len(whole) - count] += whole[count:]
        sides.append(whole[:count])
    return np.stack(sides, axis=1)


# the sounds

def sounds():
    happy = ("c5", "f5", "a5", "c6", "d6", "f6")
    win = ("f4", "a4", "c5", "f5", "a5", "c6", "f6")
    return {
        "click": mix([(0, 0.5, slide(700, 900, 0.07, 45))]),
        "grab": mix([(0, 0.5, slide(420, 640, 0.12, 22))]),
        "hop": mix([(0, 0.5, slide(300, 190, 0.09, 30)),
            (0, 0.1, kalimba(pitch("c5"), 0.2))]),
        "drop": mix([(0, 0.6, slide(260, 150, 0.14, 22))]),
        "nudge": mix([(0, 0.4, slide(520, 380, 0.16, 16)),
            (0.09, 0.3, slide(380, 560, 0.14, 18))]),
        "sad": mix([(0, 0.3, kalimba(pitch("d4"), 0.7, 0.3)),
            (0.09, 0.3, kalimba(pitch("a3"), 0.9, 0.3))]),
        "win": mix([
            *((i * 0.085, 0.4, kalimba(pitch(note), 2.0))
                for i, note in enumerate(win)),
            *((0.75, 0.22, kalimba(pitch(note), 2.4))
                for note in ("f4", "a4", "c5", "f5")),
            (0.95, 0.06, bird(3000, 7)),
        ]),
        **{f"happy{i + 1}": mix([(0, 0.42, kalimba(pitch(note), 1.1)),
            (0.07, 0.25, kalimba(pitch(note) * 1.5, 1.1))])
            for i, note in enumerate(happy)},
        "music": music(),
    }


def save(sound, path):
    channels = 1 if sound.ndim == 1 else sound.shape[1]
    with tempfile.TemporaryDirectory() as folder:
        raw = Path(folder) / "sound.wav"
        with wave.open(str(raw), "wb") as out:
            out.setnchannels(channels)
            out.setsampwidth(2)
            out.setframerate(RATE)
            out.writeframes((np.tanh(sound) * 32000).astype("<i2").tobytes())
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", raw,
            "-fflags", "+bitexact", "-flags", "+bitexact", "-c:a", "libvorbis",
            "-q:a", "2", path], check=True)


def write(folder):
    folder.mkdir(parents=True, exist_ok=True)
    for name, sound in sounds().items():
        save(sound, folder / f"{name}.ogg")
