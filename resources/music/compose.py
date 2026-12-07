"""The game's original songs, played with the instrument samples from an SPC
dump (and a music box from another, in resources/original_songs_yi): decodes
the BRR samples, applies SNES ADSR envelopes from the sound driver's
instrument table, sequences each score, pans it in stereo, adds SNES-style
echo, and writes looping .ogg files (with a faster hurry version for level
themes), plus the jingles (level clear, death, final boss fanfare) as sounds.

    python3 resources/music/compose.py resources/doodle.spc assets/music [song ...]

Prints the loop points (seconds) for assets/project.json.

The map theme and the overworld theme share a motif: a climb through the
chord (E G C), then steps back down. The athletic theme plays it in quick
16ths on piano over a calypso groove; the underground, castle, ghost house,
boss and final boss themes turn it minor. The title theme states it broadly,
the intro (story) theme is a slow tune of its own, and the credits look back
over the story tune, the motif and the map theme."""
import os
import struct
from fractions import Fraction
import subprocess
import sys

import numpy as np

RATE = 32000  # the SNES DSP's output rate

# --------------------------------------------------------------- samples

def load_spc(path):
    data = open(path, "rb").read()
    ram = data[0x100:0x10100]
    dsp = data[0x10100:0x10180]
    return ram, dsp


def decode_brr(ram, start, loop):
    """BRR -> float PCM, and the loop start index (None if it doesn't loop)."""
    out, p1, p2, addr, loop_index = [], 0, 0, start, None
    while addr + 9 <= len(ram):
        if addr == loop and loop_index is None:
            loop_index = len(out)
        header = ram[addr]
        shift, filt, end, looping = header >> 4, (header >> 2) & 3, header & 1, header & 2
        for i in range(16):
            byte = ram[addr + 1 + i // 2]
            nib = (byte >> 4) if i % 2 == 0 else (byte & 0xF)
            nib = nib - 16 if nib >= 8 else nib
            s = (nib << shift) >> 1 if shift <= 12 else (-2048 if nib < 0 else 0)
            if filt == 1:
                s += p1 + ((-p1) >> 4)
            elif filt == 2:
                s += (p1 << 1) + ((-((p1 << 1) + p1)) >> 5) - p2 + (p2 >> 4)
            elif filt == 3:
                s += (p1 << 1) + ((-(p1 + (p1 << 2) + (p1 << 3))) >> 6) - p2 + (((p2 << 1) + p2) >> 4)
            s = max(-32768, min(32767, s))
            s = (s << 1) & 0xFFFF
            s = (s - 0x10000 if s >= 0x8000 else s) >> 1
            p2, p1 = p1, s
            out.append(s)
        addr += 9
        if end:
            return np.array(out, dtype=np.float64) / 16384.0, (loop_index if looping else None)
    raise ValueError("BRR sample runs off the end of RAM")


# ------------------------------------------------------------- envelopes

# Samples between envelope steps for each SNES rate index.
RATES = [0, 2048, 1536, 1280, 1024, 768, 640, 512, 384, 320, 256, 192, 160, 128, 96, 80,
         64, 48, 40, 32, 24, 20, 16, 12, 10, 8, 6, 5, 4, 3, 2, 1]


def adsr_curve(adsr1, adsr2, gain, length):
    """The DSP's envelope (0..1) while the key is held, `length` samples long."""
    env_out = np.zeros(length)
    if not adsr1 & 0x80:  # GAIN mode; direct gain only
        env_out[:] = (gain & 0x7F) / 127.0
        return env_out
    ar, dr = adsr1 & 0x0F, (adsr1 >> 4) & 0x07
    sl, sr = adsr2 >> 5, adsr2 & 0x1F
    env, phase, counter = 0, "attack", 0
    for i in range(length):
        if phase == "attack":
            rate = RATES[ar * 2 + 1]
            if ar == 15 or counter % rate == 0:
                env += 1024 if ar == 15 else 32
            if env >= 0x7E0:
                env, phase = min(env, 0x7FF), "decay"
        else:
            rate = RATES[dr * 2 + 16] if phase == "decay" else RATES[sr]
            if rate and counter % rate == 0:
                env -= ((env - 1) >> 8) + 1
            if phase == "decay" and (env >> 8) <= sl:
                phase = "sustain"
        env = max(0, min(0x7FF, env))
        env_out[i] = env / 0x7FF
        counter += 1
    return env_out


# ----------------------------------------------------------- instruments

# The DSP interpolates between samples with a Gaussian kernel, which is also
# what softens its treble. These are its weights at a whole sample.
GAUSS = np.array([370, 1305, 374]) / 2049.0


class Instrument:
    def __init__(self, pcm, loop, f0, adsr, gain=1.0, pan=0.0, vibrato=0.0):
        self.pcm, self.loop, self.f0, self.gain = np.convolve(pcm, GAUSS, mode="same"), loop, f0, gain
        self.pan = pan          # -1 left .. 1 right
        self.vibrato = vibrato  # cents, on notes long enough to carry it
        self.env = adsr_curve(*adsr, RATE * 3)

    def render(self, freq, seconds, velocity, vibrato=0.0):
        """The note held for `seconds`, then the DSP's key-off release."""
        ratio = freq / self.f0
        held = int(seconds * RATE)
        if vibrato:
            t = np.arange(held + 256) / RATE
            depth = vibrato * np.clip((t - 0.16) / 0.25, 0, 1)  # fades in
            step = ratio * 2 ** (depth * np.sin(2 * np.pi * 5.6 * t) / 1200)
            pos = np.concatenate([[0.0], np.cumsum(step)[:-1]])
        else:
            pos = np.arange(held + 256) * ratio
        pcm, loop = self.pcm, self.loop
        if loop is None:
            pos = pos[pos < len(pcm) - 1]
            wave = np.interp(pos, np.arange(len(pcm)), pcm)
        else:
            span = len(pcm) - loop
            wrapped = np.where(pos < len(pcm), pos, loop + (pos - loop) % span)
            padded = np.concatenate([pcm, pcm[loop:loop + 2]])
            wave = np.interp(wrapped, np.arange(len(padded)), padded)
        env = self.env[:held] if held <= len(self.env) else np.concatenate(
            [self.env, np.full(held - len(self.env), self.env[-1])])
        last = env[-1] if held else 0.0
        # Key off: the DSP releases at 8/2047 per sample.
        release = np.clip(last - np.arange(1, 257) * (8 / 0x7FF), 0, None)
        env = np.concatenate([env, release])[: len(wave)]
        return wave * env * velocity * self.gain


# ------------------------------------------------------------------ score

NOTE_NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def midi(name):
    step, rest = NOTE_NAMES[name[0]], name[1:]
    if rest[0] in "#b":
        step += 1 if rest[0] == "#" else -1
        rest = rest[1:]
    return 12 * (int(rest) + 1) + step


def freq(m):
    return 440.0 * 2 ** ((m - 69) / 12)


CHORDS = {"": (0, 4, 7), "m": (0, 3, 7), "7": (0, 4, 7, 10), "m7": (0, 3, 7, 10), "dim": (0, 3, 6)}


def chord(name):
    root = name[0] + (name[1] if len(name) > 1 and name[1] in "#b" else "")
    quality = name[len(root):]
    base = midi(root + "3")
    return [base + i for i in CHORDS[quality]]


def line(text, start):
    """'E5:.5 R:1 A4:2/3 ...' -> [(beat, beats, midi)] from `start`."""
    events, t = [], start
    for token in text.split():
        name, beats = token.split(":")
        beats = float(Fraction(beats))
        if name != "R":
            events.append((t, beats, midi(name)))
        t += beats
    return events, t


INTRO_CHORDS = ["C", "G7"]
A_CHORDS = ["C", "C", "F", "C", "Dm", "G", "C", "G"]
A2_CHORDS = ["C", "Am", "F", "G", "C", "F", "G", "C"]
B_CHORDS = ["F", "F", "C", "Am", "Dm", "G", "Em|A7", "Dm|G7"]

# A pickup over the groove: a nod at the motif, then down the chord and a step up into the tune.
INTRO_LEAD = "R:2 E5:.5 G5:.5 E5:1 G5:1 F5:.5 D5:.5 B4:.5 C5:.5 D5:1"
A_LEAD = (
    "E5:.5 G5:.5 C6:1 B5:.5 A5:.5 G5:1 "
    "E5:.5 F5:.5 G5:1.5 R:.5 E5:.5 D5:.5 "
    "F5:.5 A5:.5 C6:1 D6:.5 C6:.5 A5:1 "
    "G5:2 E5:1 R:1 "
    "F5:.5 E5:.5 D5:1 F5:.5 A5:.5 D6:1 "
    "C6:.5 B5:.5 A5:.5 G5:.5 F5:1 D5:1 "
    "E5:1 G5:1 C6:.5 D6:.5 E6:1 "
    "D6:2 R:1 G5:.5 A5:.5"
)
A2_LEAD = (
    "E6:.5 D6:.5 C6:1 G5:.5 E5:.5 G5:1 "
    "A5:1.5 G5:.5 E5:1 C5:1 "
    "F5:.5 G5:.5 A5:.5 C6:.5 F6:1 E6:.5 D6:.5 "
    "D6:1.5 C6:.5 B5:1 G5:1 "
    "C6:.5 B5:.5 C6:.5 E6:.5 G6:1 E6:1 "
    "F6:.5 E6:.5 D6:.5 C6:.5 A5:1 C6:1 "
    "B5:.5 C6:.5 D6:.5 B5:.5 G5:1 B5:1 "
    "C6:2 R:2"
)
B_LEAD = (
    "A5:1 C6:.5 A5:.5 F5:1 A5:1 "
    "G5:.5 A5:.5 C6:1 A5:2 "
    "G5:1 E5:.5 G5:.5 C6:1 G5:1 "
    "A5:1.5 G5:.5 E5:2 "
    "F5:.5 A5:.5 D6:1 C6:.5 A5:.5 F5:1 "
    "G5:.5 B5:.5 D6:1 B5:.5 G5:.5 D5:1 "
    "E5:.5 G5:.5 B5:1 C#6:.5 E6:.5 A5:1 "
    "D6:1 F5:1 G5:1 B5:1"
)


def bar_chords(chords, start):
    """[(beat, beats, chord name)] with 'X|Y' splitting a bar in halves."""
    out = []
    for i, name in enumerate(chords):
        parts = name.split("|")
        for j, part in enumerate(parts):
            out.append((start + i * 4 + j * 4 / len(parts), 4 / len(parts), part))
    return out


SCALE = {0, 2, 4, 5, 7, 9, 11}  # C major


def voiced(name, low):
    """The chord's tones in the octave starting at `low`, bottom up: close
    voicings that move as little as possible from chord to chord."""
    return sorted(low + (m - low) % 12 for m in chord(name))


def chord_tone_below(m, name):
    """The nearest chord tone at least a third under `m`."""
    pcs = {t % 12 for t in chord(name)}
    return next(n for n in range(m - 3, m - 13, -1) if n % 12 in pcs)


def third_below(m, name):
    """The harmony note a third under `m`, in the key as the chord bends it."""
    pcs = set(SCALE)
    tones = chord(name)
    for tone in tones:
        if tone % 12 not in pcs:
            # A7's C sharp replaces C; C7's B flat replaces B.
            flat_seventh = (tone - tones[0]) % 12 == 10
            pcs.discard((tone + (1 if flat_seventh else -1)) % 12)
            pcs.add(tone % 12)
    if m % 12 not in pcs:
        return m - 3
    return [n for n in range(m - 1, m - 10, -1) if n % 12 in pcs][1]


def map_score():
    """[(beat, beats, instrument, midi, velocity, pan or None)]; returns
    (events, intro beats, body beats).

    A small band, so the tune is easy to hear: one instrument carries it,
    low, with a harmony part under it; the bass bounces, and the chords are
    short stabs on beats 2 and 4. A on marimba, A2 on flute with the marimba
    under it, B on steel drums over quiet strings."""
    ev = []

    def add(beat, beats, inst, m, vel, pan=None):
        ev.append((beat, beats, inst, m, vel, pan))

    intro_beats = len(INTRO_CHORDS) * 4
    sections = [(A_CHORDS, A_LEAD, "A"), (A2_CHORDS, A2_LEAD, "A2"), (B_CHORDS, B_LEAD, "B")]
    body_beats = sum(len(c) * 4 for c, _, _ in sections)

    # Two passes of the body, so the loop region (the second) starts with the
    # first pass's ringing tails and echo, exactly as it does when it loops.
    starts = []
    t = intro_beats
    for _ in range(2):
        for chords, lead, kind in sections:
            starts.append((t, chords, lead, kind))
            t += len(chords) * 4

    all_chords = [(b, d, c, "intro") for b, d, c in bar_chords(INTRO_CHORDS, 0)]
    for start, chords, _, kind in starts:
        all_chords += [(b, d, c, kind) for b, d, c in bar_chords(chords, start)]

    def chord_at(beat):
        return next(c for b, d, c, _ in reversed(all_chords) if b <= beat + 1e-6)

    def under(m, beats, name):
        """The harmony note: a third below, but a note of the chord under a
        tune note that rests on one, so the long notes sound settled."""
        if beats >= 1 and m % 12 in {t % 12 for t in chord(name)}:
            return chord_tone_below(m, name)
        return third_below(m, name)

    # The tune, an octave under where it is written.
    intro, _ = line(INTRO_LEAD, 0)
    for b, d, m in intro:
        add(b, d, "mallet", m - 12, 1.0)
    for start, chords, lead, kind in starts:
        notes, _ = line(lead, start)
        for b, d, m in notes:
            harmony = under(m, d, chord_at(b)) - 12
            if kind == "A":
                add(b, d, "mallet", m - 12, 1.15)
                if b - start >= 16:  # the second half thickens
                    add(b, d, "marimba", harmony, 0.9, 0.3)
            elif kind == "A2":
                add(b, d, "lead", m - 12, 0.8)
                add(b, d, "marimba", harmony, 0.9)
                add(b, d, "glock", m, 0.35)
            else:
                add(b, d, "steel", m - 12, 0.65)
                add(b, d, "steel2", harmony, 0.5)

    for i, (beat, beats, name, kind) in enumerate(all_chords):
        # Chords: short stabs on beats 2 and 4, just under the tune, with an
        # answer on the offbeat once the tune has been heard through.
        tones = chord(name)
        if len(tones) == 4:
            del tones[2]  # no fifth when there's a seventh
        stab = sorted(55 + (m - 55) % 12 for m in tones)
        for k in range(1, int(beats), 2):
            for m in stab:
                add(beat + k, 0.3, "epiano", m, 0.8)
                if kind in ("A2", "B"):
                    add(beat + k + 0.5, 0.3, "epiano", m, 0.5)
        # Strings: only in the B section, quietly, spread across the stereo field.
        if kind == "B":
            pad = voiced(name, 59)
            for k, m in enumerate(pad):
                add(beat, beats * 0.97, "strings", m, 0.4, -0.6 + 1.2 * k / (len(pad) - 1))
        # Bass: root, a push, fifth, octave, then a step into the next chord.
        root = chord(name)[0] - 12
        following = all_chords[i + 1] if i + 1 < len(all_chords) else all_chords[len(INTRO_CHORDS)]
        target = chord(following[2])[0] - 12
        approach = root + 7 if following[2] == name else next(n for n in (target - 1, target - 2) if n % 12 in SCALE)
        if beats == 4:
            pattern = [(0, 1.0, root), (1.5, 0.5, root), (2, 1.0, root + 7), (3, 0.5, root + 12), (3.5, 0.5, approach)]
        else:
            pattern = [(0, 1.0, root), (1, 0.5, root + 7), (1.5, 0.5, approach)]
        for k, d, m in pattern:
            add(beat + k, d, "bass", m, 1.0 if k == 0 else 0.85)

    # Drums: a light kit, with bongos in the B section only.
    total_bars = (intro_beats + 2 * body_beats) // 4
    b_bars = set()
    for start, chords, _, kind in starts:
        if kind == "B":
            b_bars.update(range(int(start) // 4, int(start) // 4 + len(chords)))
    fill_bars = {int(start) // 4 + len(chords) - 1 for start, chords, _, kind in starts if kind in ("A2", "B")}
    for bar in range(total_bars):
        t0 = bar * 4
        for k in range(8):
            add(t0 + k * 0.5, 0.5, "hat", 72, 0.6 if k % 2 == 0 else 0.4)
        add(t0, 1, "kick", 72, 0.9)
        add(t0 + 2, 1, "kick", 72, 0.9)
        if bar < 2:  # the intro: no backbeat yet, and a pickup into the tune
            if bar == 1:
                for k in (3, 3.5):
                    add(t0 + k, 0.5, "snare", 72, 0.3 + k / 10)
            continue
        if bar % 2 == 1:
            add(t0 + 1.5, 1, "kick", 72, 0.6)
        if bar in fill_bars:
            add(t0 + 1, 1, "snare", 72, 0.7)
            for k in (2.5, 3, 3.5):
                add(t0 + k, 0.5, "snare", 72, 0.4 + k / 10)
        else:
            add(t0 + 1, 1, "snare", 72, 0.7)
            add(t0 + 3, 1, "snare", 72, 0.7)
        if bar in b_bars:
            for k, m in ((0.5, 58), (1.5, 53), (2.5, 58), (3.5, 53)):
                add(t0 + k, 0.5, "bongo", m, 0.6, 0.5 if m == 58 else 0.2)
    return ev, intro_beats, body_beats


# ------------------------------------------------------- overworld theme

# Written in C like the map theme, sounding a fourth up (F major).
OW_KEY = 5

OW_INTRO_CHORDS = ["F|F#dim", "C|G7"]  # the bass climbs F, F sharp, G under them
OW_A_CHORDS = ["C", "C", "F", "C", "F", "F#dim", "C|A7", "Dm7|G7"]
OW_A2_CHORDS = ["C", "C", "F", "C", "F", "F#dim", "C|G7", "C"]
OW_B_CHORDS = ["Am", "E7", "Am", "C7", "F", "D7", "G7", "G7"]

# A lick of its own, so the motif is new when the trumpet brings it in: a call,
# the call again from higher up, a run down the chord, and two hits.
OW_INTRO_LEAD = "A4:1 C5:.5 A4:.5 Eb5:1 C5:.5 A4:.5 E5:.5 C5:.5 G4:.5 D5:.5 G5:1.5"
OW_INTRO_HARMONY = "F4:1 A4:.5 F4:.5 C5:1 A4:.5 F#4:.5 C5:.5 G4:.5 E4:.5 B4:.5 D5:1.5"
OW_INTRO_HITS = (4, 5.5, 6)  # the band's, in the second bar
# The map theme's motif, pushed off the beat.
OW_HEAD = (
    "E4:.5 G4:.5 C5:1.5 B4:.5 A4:.5 G4:.5 "
    "E4:.5 R:.5 G4:.5 A4:1 G4:.5 E4:.5 G4:.5 "
    "F4:.5 A4:.5 C5:1.5 D5:.5 C5:.5 A4:.5 "
    "G4:1.5 E4:1 R:.5 G4:.5 A4:.5 "
    "A4:.5 C5:.5 F5:1.5 E5:.5 D5:.5 C5:.5 "
    "C5:1 A4:.5 C5:.5 Eb5:1 C5:.5 A4:.5 "
)
OW_A_LEAD = OW_HEAD + (
    "G4:.5 C5:.5 E5:1 E5:.5 C#5:.5 A4:1 "
    "F4:.5 A4:.5 D5:1 B4:.5 D5:.5 G5:.5 R:.5"
)
OW_A2_LEAD = OW_HEAD + (
    "E5:.5 G5:.5 E5:.5 C5:.5 D5:.5 B4:.5 G4:.5 B4:.5 "
    "C5:1 R:.5 G4:.5 C5:1 R:1"
)
OW_B_LEAD = (
    "A4:.5 R:.5 C5:.5 A4:1 E4:.5 A4:1 "
    "G#4:.5 B4:.5 E5:1.5 D5:.5 B4:1 "
    "C5:.5 R:.5 E5:.5 C5:1 A4:.5 C5:1 "
    "Bb4:.5 C5:.5 E5:1.5 G5:.5 E5:1 "
    "F5:.5 R:.5 A5:.5 F5:1 C5:.5 F5:1 "
    "F#5:.5 A5:.5 D5:1 F#5:.5 E5:.5 D5:1 "
    "B4:.5 D5:.5 G5:1.5 F5:.5 D5:.5 B4:.5 "
    "G4:.5 A4:.5 B4:.5 D5:.5 G5:1 R:1"
)


def overworld_score():
    """A level theme on the map theme's motif, over a shuffle: trumpet lead,
    bouncing bass, and strummed guitar chords behind it. A, A again with the
    band filled in, a minor-key B on steel drums, and A once more with
    everything."""
    ev = []
    drums = {"kick", "snare", "hat", "bongo"}

    def add(beat, beats, inst, m, vel, pan=None):
        ev.append((beat, beats, inst, m if inst in drums else m + OW_KEY, vel, pan))

    intro_beats = len(OW_INTRO_CHORDS) * 4
    sections = [(OW_A_CHORDS, OW_A_LEAD, "A"), (OW_A2_CHORDS, OW_A2_LEAD, "A2"),
                (OW_B_CHORDS, OW_B_LEAD, "B"), (OW_A2_CHORDS, OW_A2_LEAD, "A3")]
    body_beats = sum(len(c) * 4 for c, _, _ in sections)

    starts = []
    t = intro_beats
    for _ in range(2):  # two passes; the second is the loop
        for chords, lead, kind in sections:
            starts.append((t, chords, lead, kind))
            t += len(chords) * 4

    # (beat, beats, chord, section, stop-time bar)
    all_chords = [(b, d, c, "intro", False) for b, d, c in bar_chords(OW_INTRO_CHORDS, 0)]
    for start, chords, _, kind in starts:
        last = start + (len(chords) - 1) * 4
        all_chords += [(b, d, c, kind, kind in ("A2", "A3") and b >= last) for b, d, c in bar_chords(chords, start)]

    def chord_at(beat):
        return next(c for b, d, c, _, _ in reversed(all_chords) if b <= beat + 1e-6)

    # The tune sits low, under the guitar chords; its harmony goes a sixth
    # above it (the third below, up an octave) so it doesn't turn muddy.
    for start, chords, lead, kind in starts:
        notes, _ = line(lead, start)
        for b, d, m in notes:
            harmony = third_below(m, chord_at(b))
            if kind == "A":
                add(b, d, "trumpet", m - 12, 1.0)
                add(b, d, "marimba", m, 0.7)
            elif kind == "A2":
                add(b, d, "trumpet", m - 12, 1.0)
                add(b, d, "trumpet2", harmony, 0.8)
                add(b, d, "lead2", m, 0.5, -0.3)
            elif kind == "B":
                add(b, d, "steel", m - 12, 0.65)
                add(b, d, "steel2", harmony, 0.5)
                add(b, d, "lead2", m, 0.6, -0.2)
            else:
                add(b, d, "trumpet", m - 12, 1.0)
                add(b, d, "trumpet2", harmony, 0.85)
                add(b, d, "lead2", m, 0.6, -0.3)
                add(b, d, "glock", m, 0.5)

    def bass_root(name):
        root = chord(name)[0] - 12
        return root - 12 if root + OW_KEY > 47 else root

    def strum(beat, beats, tones, vel):
        """Three guitar voices, each a hair after the last."""
        for k, m in enumerate(tones):
            add(beat + k / 48, beats, "guitar", m, vel, (0.0, 0.3, -0.3)[k])

    def chord_up(name):
        """Guitar chords up high, without the fifth when there's a seventh."""
        tones = chord(name)
        if len(tones) == 4:
            del tones[2]
        return sorted(67 + (m - 67) % 12 for m in tones)

    # Intro: the steel drums play a lick in thirds over the bass, the drums
    # and quiet strings. No guitar: its figure and the trumpet tune wait for
    # the first bar of the tune. The second bar is stop time, like the bar
    # that ends the tune: the band plays three hits, the brass hold the last
    # one over a snare fill, and the bass walks up into the tune.
    intro, _ = line(OW_INTRO_LEAD, 0)
    harmony, _ = line(OW_INTRO_HARMONY, 0)
    for (b, d, m), (_, _, under) in zip(intro, harmony):
        hit = b in OW_INTRO_HITS  # the steel drums make room for the brass
        add(b, d, "steel", m, 0.55 if hit else 0.7)
        add(b, d, "steel2", under, 0.45 if hit else 0.55)
        add(b, d, "marimba", m - 12, 0.4 if hit else 0.55)
        add(b, d, "glock", m, 0.5)
        add(b, d, "lead2", m, 0.55, -0.3)
        if hit:
            add(b, d, "trumpet", m - 12, 0.9)
            add(b, d, "trumpet2", under, 0.8)
    for beat, name, root in ((0, "F", 41), (2, "F#dim", 42)):
        pad = voiced(name, 59)
        for k, m in enumerate(pad):
            add(beat, 2 * 0.97, "strings", m, 0.6, -0.6 + 1.2 * k / (len(pad) - 1))
        for k in range(4):  # bouncing in 8ths, as it does under the tune
            add(beat + k * 0.5, 0.42, "bass", root + 12 if k % 2 else root, 0.6 if k % 2 else 0.8)
    for k in range(8):
        add(k * 0.5, 0.5, "hat", 72, 0.4 if k % 2 == 0 else 0.6)
    for k in (0, 2):
        add(k, 1, "kick", 72, 1.0 if k == 0 else 0.85)
        add(k + 1, 1, "snare", 72, 1.0)
    for beat, name, root in zip(OW_INTRO_HITS, ("C", "G7", "G7"), (43, 43, 31)):
        held = beat == OW_INTRO_HITS[-1]
        pad = voiced(name, 59)
        for k, m in enumerate(pad):
            add(beat, 1.9 if held else 0.4, "strings", m, 0.55, -0.6 + 1.2 * k / (len(pad) - 1))
            add(beat, 0.4, "piano", m, 0.5)
        add(beat, 0.45, "bass", root, 0.9)
        add(beat, 0.5, "kick", 72, 0.75)
        add(beat, 0.5, "snare", 72, 0.8)
    for k in (4.5, 5):  # keeping time between the hits
        add(k, 0.5, "hat", 72, 0.5)
    for k, m in ((7, 33), (7.5, 35)):
        add(k, 0.45, "bass", m, 0.9)
    for n, k in enumerate((6.5, 7, 7.25, 7.5, 7.75)):
        add(k, 0.25, "snare", 72, 0.5 + n * 0.11)

    for i, (beat, beats, name, kind, stop) in enumerate(all_chords):
        if kind == "intro":
            continue
        pad = voiced(name, 59)
        spread = [-0.6 + 1.2 * k / (len(pad) - 1) for k in range(len(pad))]
        guitar = chord_up(name)
        root = bass_root(name)
        if stop:  # the whole band hits together, then leaves room for the fill
            for k in (0, 1.5, 2):
                for m, pan in zip(pad, spread):
                    add(beat + k, 0.4, "strings", m, 0.9, pan)
                    add(beat + k, 0.4, "piano", m, 0.9)
                strum(beat + k, 0.4, guitar, 1.0)
                add(beat + k, 0.45, "bass", root + 12 if k == 1.5 else root, 1.0)
            continue
        # Strings stay under the band until the B section.
        level = {"A": 0.5, "A2": 0.65, "B": 0.85, "A3": 0.75}[kind]
        for m, pan in zip(pad, spread):
            add(beat, beats * 0.97, "strings", m, level, pan)
        # The backing figure, every beat: a held strum, a short one on the
        # "and", and a pickup into the next beat.
        for k in range(int(beats)):
            strum(beat + k, 0.5, guitar, 0.9)
            strum(beat + k + 0.5, 0.125, guitar, 0.7)
            strum(beat + k + 0.75, 0.25, guitar, 0.8)
        if kind in ("B", "A3"):
            arp = voiced(name, 62)
            cycle = arp + arp[-2:0:-1]
            for k in range(int(beats * 2)):
                add(beat + k * 0.5, 0.4, "marimba", cycle[k % len(cycle)], 0.55 if k % 2 == 0 else 0.4)
        # Bass bounces in 8ths between the root and its octave, then steps
        # into the next chord.
        following = all_chords[i + 1] if i + 1 < len(all_chords) else all_chords[len(OW_INTRO_CHORDS)]
        target = bass_root(following[2])
        approach = root + 12 if following[2] == name else next(n for n in (target - 1, target - 2) if n % 12 in SCALE)
        if beats == 4:
            pattern = [root, root + 12, root, root + 12, root + 7, root + 12, root + 7, approach]
        else:
            pattern = [root, root + 12, root + 7, approach]
        for k, m in enumerate(pattern):
            add(beat + k * 0.5, 0.42, "bass", m, 0.8 if k % 2 == 0 else 0.6)

    # Drums.
    total_bars = (intro_beats + 2 * body_beats) // 4
    kinds = {}
    for start, chords, _, kind in starts:
        for k in range(len(chords)):
            kinds[int(start) // 4 + k] = (kind, k == len(chords) - 1)
    for bar in range(total_bars):
        t0 = bar * 4
        kind, last = kinds.get(bar, ("intro", bar == 1))
        if kind == "intro":  # written out with the fanfare
            continue
        if last and kind in ("A2", "A3"):  # stop time
            for k in (0, 1.5, 2):
                add(t0 + k, 0.5, "kick", 72, 1.0)
                add(t0 + k, 0.5, "snare", 72, 0.9)
            for n, k in enumerate((3, 3.25, 3.5, 3.75)):
                add(t0 + k, 0.25, "snare", 72, 0.6 + n * 0.12)
            continue
        for k in range(8):  # the offbeats lead
            add(t0 + k * 0.5, 0.5, "hat", 72, 0.4 if k % 2 == 0 else 0.6)
        add(t0, 1, "kick", 72, 1.0)
        add(t0 + 2, 1, "kick", 72, 1.0)
        if bar % 2 == 1:
            add(t0 + 2.5, 1, "kick", 72, 0.75)
        add(t0 + 1, 1, "snare", 72, 1.0)
        if last:
            for n, k in enumerate((2, 2.5, 3, 3.25, 3.5, 3.75)):
                add(t0 + k, 0.25, "snare", 72, 0.55 + n * 0.09)
        else:
            add(t0 + 3, 1, "snare", 72, 1.0)
            if bar % 2 == 0:
                add(t0 + 3.75, 0.25, "snare", 72, 0.35)
        busy = kind in ("B", "A3")
        hits = ((0.5, 58), (0.75, 58), (1.5, 53), (2.5, 58), (2.75, 58), (3.5, 53)) if busy else ((0.75, 58), (1.5, 53), (2.75, 58), (3.5, 53))
        for k, m in hits:
            add(t0 + k, 0.25, "bongo", m, 0.75 if busy else 0.55, 0.5 if m == 58 else 0.2)
    return ev, intro_beats, body_beats


# --------------------------------------------------------- athletic theme

# Fast and playful, piano out front, over a calypso groove (the bass and the
# accents fall 3+3+2), with a brighter, shorter piano on the chords. Its tune
# is the shared motif in quick 16ths. Written in C, sounding in G.
ATH_KEY = 7
ATH_BPM = 156

ATH_A_CHORDS = ["C", "F", "G7", "C", "Am", "F", "D7", "G7"]
ATH_A2_CHORDS = ["C", "F", "G7", "C", "Am", "F", "Dm7|G7", "C"]
ATH_B_CHORDS = ["F", "F", "C", "C", "F", "F#dim", "G7", "G7"]

ATH_HEAD = (
    "E4:.25 G4:.25 C5:.5 R:.25 C5:.25 B4:.25 A4:.25 G4:.5 E4:.5 G4:.5 R:.5 "
    "F4:.25 A4:.25 C5:.5 R:.25 C5:.25 A4:.25 F4:.25 A4:.75 G4:.25 F4:.5 R:.5 "
    "G4:.25 B4:.25 D5:.5 R:.25 D5:.25 C5:.25 B4:.25 A4:.5 G4:.5 F4:.5 D4:.5 "
    "E4:.75 G4:.75 C5:.5 R:.5 G4:.25 A4:.25 B4:.25 C5:.25 R:.5 "
    "E5:.25 C5:.25 A4:.5 R:.25 A4:.25 C5:.25 E5:.25 D5:.5 C5:.5 A4:.5 R:.5 "
    "F4:.25 A4:.25 C5:.5 R:.25 C5:.25 D5:.25 C5:.25 A4:.5 F4:.5 A4:.5 R:.5 "
)
ATH_A_LEAD = ATH_HEAD + (
    "F#4:.75 A4:.75 D5:.5 C5:.5 A4:.5 F#4:.5 A4:.5 "
    "G4:.5 B4:.5 D5:.5 F5:.5 G5:1 R:1"
)
ATH_A2_TURN = "F4:.25 A4:.25 D5:.5 C5:.25 A4:.25 F4:.5 G4:.25 B4:.25 D5:.5 F5:.5 D5:.5 "
# The hook leads into the middle and returns at the turnaround.
ATH_NOD = "E5:.25 E5:.25 R:.25 E5:.25 R:.25 C5:.25 E5:.25 R:.25 G5:.5 R:.5 G4:.5 R:.5"
ATH_A2_NOD_LEAD = ATH_HEAD + ATH_A2_TURN + ATH_NOD
# The middle: the same climb, stretched out long.
ATH_B_LEAD = (
    "A4:1.5 C5:1.5 F5:1 "
    "E5:.5 D5:.5 C5:1 A4:1 R:1 "
    "G4:1.5 C5:1.5 E5:1 "
    "D5:.5 C5:.5 G4:1 E4:1 R:1 "
    "A4:1.5 C5:1.5 F5:1 "
    "Eb5:.5 C5:.5 A4:1 C5:1 Eb5:1 "
    "D5:1.5 F5:1.5 G5:1 "
    "G5:2 R:2"
)
ATH_INTRO_RUN = "D4:.25 F4:.25 G4:.25 B4:.25 D5:.25 F5:.25 G5:.25 B5:.25"
ATH_RUN = "G4:.25 A4:.25 B4:.25 C5:.25 D5:.25 E5:.25 F5:.25 F#5:.25"  # piano, back into the tune


def athletic_score():
    ev = []
    drums = {"kick", "snare", "hat", "bongo"}

    def add(beat, beats, inst, m, vel, pan=None):
        ev.append((beat, beats, inst, m if inst in drums else m + ATH_KEY, vel, pan))

    intro_beats = 8
    sections = [(ATH_A_CHORDS, ATH_A_LEAD, "A"), (ATH_A2_CHORDS, ATH_A2_NOD_LEAD, "A2"),
                (ATH_B_CHORDS, ATH_B_LEAD, "B"), (ATH_A2_CHORDS, ATH_A2_NOD_LEAD, "A3")]
    body_beats = sum(len(c) * 4 for c, _, _ in sections)

    starts = []
    t = intro_beats
    for _ in range(2):  # two passes; the second is the loop
        for chords, lead, kind in sections:
            starts.append((t, chords, lead, kind))
            t += len(chords) * 4

    # (beat, beats, chord, section, "hook" / "fill" / None for the bar)
    all_chords = [(0, 4, "G7", "intro", None), (4, 4, "G7", "intro", None)]
    for start, chords, _, kind in starts:
        last = start + (len(chords) - 1) * 4
        special = "hook" if kind in ("A2", "A3") else "fill"
        all_chords += [(b, d, c, kind, special if b >= last else None) for b, d, c in bar_chords(chords, start)]
    bars = {}
    for b, _, _, kind, special in all_chords:
        bars.setdefault(int(b) // 4, (kind, special))

    def chord_at(beat):
        return next(c for b, d, c, _, _ in reversed(all_chords) if b <= beat + 1e-6)

    def bass_root(name):
        root = chord(name)[0] - 12
        return root - 12 if root + ATH_KEY > 47 else root

    def placed(name, low, drop):
        """The chord's tones from `low` up; under a seventh, without `drop`
        (0 the root, 2 the fifth)."""
        tones = chord(name)
        if len(tones) == 4:
            del tones[drop]
        return sorted(low + (m - low) % 12 for m in tones)

    def strum(beat, beats, name, vel):
        for k, m in enumerate(placed(name, 65, 2)):
            add(beat + k / 48, beats, "guitar", m, vel, (0.0, 0.3, -0.3)[k])

    def hit(beat, beats, name, kick=True, snare=True):
        """The whole band on one chord."""
        add(beat, beats, "bass", bass_root(name), 1.0)
        strum(beat, beats, name, 1.0)
        for m in placed(name, 53, 2):
            add(beat, beats, "upright", m, 0.9, -0.45)
        if kick:
            add(beat, 0.5, "kick", 72, 1.0)
        if snare:
            add(beat, 0.5, "snare", 72, 0.9)

    # Intro: the groove alone for a bar with a piano run climbing out of it,
    # then three band hits up the chord.
    for k, m in ((0, 58), (0.75, 58), (1.5, 58), (2, 53), (2.5, 53), (3, 58), (3.5, 53)):
        add(k, 0.25, "bongo", m, 0.9, 0.5 if m == 58 else -0.3)
    for k in range(8):
        add(k * 0.5, 0.25, "hat", 72, 0.6 if k % 2 == 0 else 0.4)
    root = bass_root("G7")
    for k, d, m in ((0, 0.7, root), (1.5, 0.7, root + 7), (3, 0.45, root + 12), (3.5, 0.45, root + 7)):
        add(k, d, "bass", m, 1.0)
    for k in range(4):
        add(k, 0.5, "kick", 72, 1.0 if k % 2 == 0 else 0.8)
        strum(k + 0.5, 0.2, "G7", 0.9)
    run, _ = line(ATH_INTRO_RUN, 2)
    for b, d, m in run:
        add(b, d, "rag", m, 1.0)
        add(b, d, "rag", m - 12, 0.8, 0.3)
    for (k, d), m in zip(((4, 1.3), (5.5, 1.3), (7, 0.45)), (midi("G4"), midi("B4"), midi("D5"))):
        hit(k, d, "G7")
        add(k, d, "trumpet", m, 1.0)
        add(k, d, "rag", m, 0.9)
        add(k, d, "rag", m + 12, 0.6, 0.3)
    for n, k in enumerate((7.5, 7.75)):
        add(k, 0.25, "snare", 72, 0.7 + n * 0.2)

    # The tune.
    for start, chords, lead, kind in starts:
        notes, _ = line(lead, start)
        for b, d, m in notes:
            if kind == "B":
                add(b, d, "trumpet", m - 12, 0.85)
                add(b, d, "lead2", m, 0.6, -0.3)
                continue
            add(b, d, "rag", m, 1.0)
            add(b, d, "marimba", m, 0.8, -0.3)
            if kind != "A":  # a second piano voice a third under the tune
                add(b, d, "rag", third_below(m, chord_at(b)), 0.6, 0.4)
            if kind == "A3":
                add(b, d, "glock", m, 0.5)
        if kind == "B":
            run, _ = line(ATH_RUN, start + len(chords) * 4 - 2)
            for b, d, m in run:
                add(b, d, "rag", m, 1.0)
                add(b, d, "rag", m - 12, 0.6, 0.3)

    # The band.
    for i, (beat, beats, name, kind, special) in enumerate(all_chords):
        if kind == "intro":
            continue
        level = {"B": 0.8, "A3": 0.6}.get(kind)
        if level:
            pad = placed(name, 59, 0)
            for k, m in enumerate(pad):
                add(beat, beats * 0.97, "strings", m, level, -0.6 + 1.2 * k / (len(pad) - 1))
        # Guitar on the offbeats, with a quick second stroke every other beat.
        for k in range(int(beats)):
            strum(beat + k + 0.5, 0.2, name, 0.8)
            if k % 2 == 1:
                strum(beat + k + 0.75, 0.2, name, 0.55)
        # Bass: 3+3+2, then a step into the next chord.
        root = bass_root(name)
        following = all_chords[i + 1][2] if i + 1 < len(all_chords) else all_chords[2][2]
        target = bass_root(following)
        approach = root + 7 if following == name else next(n for n in (target - 1, target - 2) if n % 12 in SCALE)
        if beats == 4:
            pattern = [(0, 0.7, root, 1.0), (1.5, 0.7, root + 7, 0.9), (3, 0.45, root + 12, 0.9), (3.5, 0.45, approach, 0.8)]
        else:
            pattern = [(0, 0.7, root, 1.0), (1.5, 0.45, approach, 0.8)]
        for k, d, m, vel in pattern:
            add(beat + k, d, "bass", m, vel * 0.8)

    for bar, (kind, special) in bars.items():
        t0 = bar * 4
        if kind == "intro":
            continue
        # A second piano rocks through the chord, pushing across the middle of
        # the bar (in every section but the first).
        if kind != "A":
            for slot, length, which in ((0, 1, (0, 2)), (1, 1, (1,)), (2, 1, (2,)), (3, 2, (1,)),
                                        (5, 1, (2,)), (6, 1, (1,)), (7, 1, (0, 2))):
                tones = placed(chord_at(t0 + slot * 0.5), 53, 0)
                for w in which:
                    add(t0 + slot * 0.5, length * 0.5, "upright", tones[w], 0.85 if length == 2 else 0.65, -0.45)
        # Drums.
        for k in range(16):
            add(t0 + k * 0.25, 0.25, "hat", 72, (0.4, 0.18, 0.5, 0.18)[k % 4])
        for k, vel in ((0, 1.0), (1, 0.7), (2, 0.9), (3, 0.7)):
            add(t0 + k, 0.5, "kick", 72, vel)
        add(t0 + 1, 0.5, "snare", 72, 1.0)
        if special == "fill":
            for n in range(8):
                add(t0 + 2 + n * 0.25, 0.25, "snare", 72, 0.5 + n * 0.07)
        else:
            add(t0 + 2.75, 0.25, "snare", 72, 0.4)
            add(t0 + 3, 0.5, "snare", 72, 1.0)
        for k, m in ((0, 58), (0.75, 58), (1.5, 58), (2.5, 53), (3, 53), (3.5, 58)):
            add(t0 + k, 0.25, "bongo", m, 0.6, 0.5 if m == 58 else -0.3)
    return ev, intro_beats, body_beats


# ------------------------------------------------- minor-key level themes

# These three are written in A minor (the same notes as C major, so the
# harmony and bass helpers above still apply) and moved to their own keys.

class Sketch:
    """The plumbing a score needs: transposes notes to the song's key, lays
    the sections out twice (the second pass is the loop), and finds chords."""

    DRUMS = {"kick", "snare", "hat", "bongo"}

    def __init__(self, key, intro_bars, intro_chord, sections, bass_low=36):
        self.ev, self.key = [], key
        self.bass_low = bass_low  # the lowest bass note that sounds (midi); roots span the octave above
        self.intro_beats = intro_bars * 4
        self.body_beats = sum(len(c) * 4 for c, _, _ in sections)
        self.sections = []  # (start beat, chords, lead, kind)
        t = self.intro_beats
        for _ in range(2):
            for chords, lead, kind in sections:
                self.sections.append((t, chords, lead, kind))
                t += len(chords) * 4
        # (beat, beats, chord, section, bar within it, bars in it)
        self.chords = [(b * 4, 4, intro_chord, "intro", b, intro_bars) for b in range(intro_bars)]
        for start, chords, _, kind in self.sections:
            self.chords += [(b, d, c, kind, int(b - start) // 4, len(chords)) for b, d, c in bar_chords(chords, start)]

    def add(self, beat, beats, inst, m, vel, pan=None):
        self.ev.append((beat, beats, inst, m if inst in self.DRUMS else m + self.key, vel, pan))

    def chord_at(self, beat):
        return next(c[2] for c in reversed(self.chords) if c[0] <= beat + 1e-6)

    def root(self, name):
        """The chord's bass note, in the octave from `bass_low` up."""
        r = chord(name)[0] - 12
        while r + self.key > self.bass_low + 11:
            r -= 12
        while r + self.key < self.bass_low:
            r += 12
        return r

    def approach(self, i, otherwise):
        """A step into the chord after chords[i]; `otherwise` if it's the same."""
        following = self.chords[i + 1][2] if i + 1 < len(self.chords) else self.chords[self.intro_beats // 4][2]
        if following == self.chords[i][2]:
            return otherwise
        target = self.root(following)
        return next(n for n in (target - 1, target - 2) if n % 12 in SCALE)

    def tones(self, name, sounding_low, drop=None):
        """The chord from `sounding_low` up; under a seventh, without tone
        `drop` (0 the root, 2 the fifth)."""
        t = chord(name)
        if drop is not None and len(t) == 4:
            del t[drop]
        low = sounding_low - self.key
        return sorted(low + (m - low) % 12 for m in t)

    def note(self, name, sounding_low):
        """The note of that name ("F#") at or above `sounding_low`."""
        low = sounding_low - self.key
        return low + (midi(name + "1") - low) % 12

    def arpeggio(self, beat, beats, name, bass, vel, trail=False):
        """A piano figure in 8ths: the bass note, then up the chord and back,
        ringing on. `trail`: it stops partway, for a last bar."""
        tones = self.tones(name, 56, 2)
        top = tones[0] + 12
        if name in ("C", "F"):  # the ninth on top, for the ache
            top = tones[2] + 1 + (chord(name)[0] + 2 - tones[2] - 1) % 12
        notes = [self.note(bass, 44)] + tones + ([top] + tones[::-1] if beats == 4 else [])
        if trail:
            notes = notes[:5]
        for k, m in enumerate(notes[:int(beats * 2)]):
            self.add(beat + k * 0.5, 2.0 if k == 0 else 1.0, "piano", m, vel + (0.15 if k == 0 else 0.0))

    def pad(self, beat, beats, name, vel, sounding_low=55, inst="strings"):
        t = self.tones(name, sounding_low, 0)
        for k, m in enumerate(t):
            self.add(beat, beats, inst, m, vel, -0.6 + 1.2 * k / (len(t) - 1))

    def bars(self):
        """(first beat, section, bar within it, bars in it) for every bar."""
        seen = set()
        for b, _, _, kind, n, count in self.chords:
            if int(b) // 4 not in seen:
                seen.add(int(b) // 4)
                yield int(b) // 4 * 4, kind, n, count

    def tunes(self):
        for start, chords, lead, kind in self.sections:
            notes, end = line(lead, start)
            assert abs(end - start - len(chords) * 4) < 1e-6, (kind, end - start)
            yield kind, notes

    def result(self):
        return self.ev, self.intro_beats, self.body_beats


# --- Underground: sparse and echoing. Marimba over a bass riff, with drips.

UG_KEY = 5  # D minor
UG_A_CHORDS = ["Am", "Am", "Dm", "Am", "F", "E7", "Am", "E7"]
UG_A2_CHORDS = ["Am", "Am", "Dm", "Am", "F", "E7", "Am|E7", "Am"]
UG_B_CHORDS = ["Dm", "Dm", "Am", "Am", "F", "F", "E7", "E7"]
UG_HEAD = (
    "C4:.5 E4:.5 A4:1 R:1 G4:.5 F4:.5 "
    "E4:1 R:1.5 E4:.5 D4:.5 C4:.5 "
    "D4:.5 F4:.5 A4:1 R:1 G4:.5 F4:.5 "
    "E4:1.5 C4:.5 A3:1 R:1 "
    "F4:.5 A4:.5 C5:1 R:.5 C5:.5 B4:.5 A4:.5 "
    "G#4:1 R:.5 B4:.5 E4:1 R:1 "
)
UG_A_LEAD = UG_HEAD + "A4:.5 G4:.5 E4:.5 C4:.5 D4:.5 C4:.5 A3:1 B3:.5 D4:.5 E4:1 R:2"
UG_A2_LEAD = UG_HEAD + "A4:.5 G4:.5 E4:.5 C4:.5 B3:.5 D4:.5 G#4:.5 B4:.5 A4:1 R:3"
UG_B_LEAD = (
    "D4:1.5 F4:1.5 A4:1 G4:.5 F4:.5 E4:1 D4:1 R:1 "
    "C4:1.5 E4:1.5 A4:1 G4:.5 F4:.5 E4:1 C4:1 R:1 "
    "F4:1.5 A4:1.5 C5:1 B4:.5 A4:.5 F4:1 A4:2 "
    "G#4:1.5 B4:1.5 E5:1 E5:2 R:2"
)


def underground_score():
    sk = Sketch(UG_KEY, 2, "Am", [(UG_A_CHORDS, UG_A_LEAD, "A"), (UG_A2_CHORDS, UG_A2_LEAD, "A2"),
                                  (UG_B_CHORDS, UG_B_LEAD, "B"), (UG_A2_CHORDS, UG_A2_LEAD, "A3")])
    add = sk.add
    for kind, notes in sk.tunes():
        for b, d, m in notes:
            if kind == "B":  # a low flute over a cello an octave under it
                add(b, d, "lead", m, 0.8)
                add(b, d, "cello", m - 12, 0.4, -0.3)
                continue
            add(b, d, "mallet", m, 1.0)
            if kind != "A":
                add(b, d, "lead2", m + 12, 0.5, 0.3)
            if kind == "A3":
                add(b, d, "steel", m, 0.45, -0.3)

    for i, (beat, beats, name, kind, n, count) in enumerate(sk.chords):
        r = sk.root(name)
        step = sk.approach(i, r + 7)
        if kind == "B":
            add(beat, beats * 0.97, "cello", r + 12, 0.4, 0.3)
            sk.pad(beat, beats * 0.97, name, 0.45)
            riff = [(0, 1.4, r, 1.0), (2.5, 0.4, r, 0.8), (3.5, 0.4, step, 0.8)] if beats == 4 else [(0, 1.4, r, 1.0)]
        elif beats == 4:
            riff = [(0, 0.4, r, 1.0), (0.75, 0.2, r, 0.7), (1.5, 0.4, r + 12, 0.9),
                    (2.5, 0.4, r + 7, 0.8), (3, 0.4, r + 12, 0.9), (3.5, 0.4, step, 0.8)]
        else:
            riff = [(0, 0.4, r, 1.0), (0.75, 0.2, r, 0.7), (1.5, 0.4, step, 0.8)]
        for k, d, m, vel in riff:
            add(beat + k, d, "bass", m, vel)
        if kind in ("A2", "A3"):  # soft electric piano stabs
            for k, d in ((1.5, 0.5), (3, 0.4)) if beats == 4 else ((1.5, 0.4),):
                for m in sk.tones(name, 57, 2):
                    add(beat + k, d, "epiano", m, 0.7)

    for t0, kind, n, count in sk.bars():
        last = n == count - 1
        # Drips: the same figure every bar. Two quick notes slide down by
        # semitones as a pickup, left then right, and land on the chord's root
        # on beat 3, where the tune usually rests: the first is in the key,
        # the second is the colour, and only the root rings. Every fourth bar
        # the chord's fifth answers underneath, on the right.
        tones = chord(sk.chord_at(t0 + 2))
        root = 76 - sk.key + (tones[0] + sk.key - 76) % 12
        add(t0 + 1.5, 0.25, "glock", root + 2, 0.3, -0.6)
        add(t0 + 1.75, 0.25, "glock", root + 1, 0.4, 0.6)
        add(t0 + 2, 1.0, "glock", root, 0.6, -0.6)
        if n % 4 == 3 or (kind == "intro" and n == count - 1):
            add(t0 + 3, 0.5, "glock", root - 12 + tones[2] - tones[0], 0.5, 0.6)
        for k in range(4):
            add(t0 + k + 0.5, 0.25, "hat", 72, 0.5)
            if k % 2 == 1:
                add(t0 + k + 0.75, 0.25, "hat", 72, 0.3)
        if kind == "intro":
            add(t0, 0.5, "kick", 72, 1.0)
            add(t0 + 2.5, 0.5, "kick", 72, 0.8)
            for k, m in ((1.5, 58), (3, 53), (3.5, 58)):
                add(t0 + k, 0.25, "bongo", m, 0.6, 0.5 if m == 58 else -0.3)
            if n == 1:  # the tune's first three notes, ahead of time
                for k, d, m in ((2, 0.5, midi("C4")), (2.5, 0.5, midi("E4")), (3, 1, midi("A4"))):
                    add(t0 + k, d, "mallet", m, 0.8)
                    add(t0 + k, d, "lead2", m + 12, 0.4, 0.3)
            continue
        add(t0, 0.5, "kick", 72, 1.0)
        if kind == "B":
            for k, m in ((2.5, 53), (3, 53), (3.5, 58)):
                add(t0 + k, 0.25, "bongo", m, 0.6, 0.5 if m == 58 else -0.3)
        else:
            add(t0 + 2.5, 0.5, "kick", 72, 0.8)
            for k, m in ((1.5, 58), (3, 53), (3.5, 58)):
                add(t0 + k, 0.25, "bongo", m, 0.6, 0.5 if m == 58 else -0.3)
            if kind != "A":
                for k in (1, 3):
                    add(t0 + k, 0.5, "snare", 72, 0.9 if kind == "A3" else 0.45)
        if last:
            for j in range(4):
                add(t0 + 3 + j * 0.25, 0.25, "snare", 72, 0.4 + j * 0.13)
    return sk.result()


# --- Castle: urgent and driving, three to the beat. A string figure that
# never lets up over a pounding bass, with the tune in long notes on top.

CA_KEY = 2  # B minor
CA_A_CHORDS = ["Am", "Am", "Dm", "E7", "Am", "F", "G#dim", "E7"]
CA_A2_CHORDS = ["Am", "Am", "Dm", "E7", "Am", "F", "E7", "Am"]
CA_B_CHORDS = ["F", "F", "C", "C", "Dm", "Dm", "E7", "E7"]
CA_FIGURE = (0, 1, 2, 1, 2, 1, 0, 1, 2, 2, 1, 0)  # which chord tone, twelve to the bar
CA_HEAD = (
    "A4:2 C5:2/3 E5:1/3 A5:1 "
    "G5:2/3 F5:1/3 E5:2 R:1 "
    "D5:2 F5:2/3 A5:1/3 D6:1 "
    "C6:2/3 B5:1/3 G#5:2 R:1 "
    "A5:1 E5:2/3 C5:1/3 A4:1 C5:2/3 E5:1/3 "
    "F5:2 A5:1 C6:1 "
)
CA_A_LEAD = CA_HEAD + "B5:1 G#5:1 D5:1 F5:1 E5:3 R:1"
CA_A2_LEAD = CA_HEAD + "D6:2/3 B5:1/3 G#5:1 E5:1 G#5:2/3 B5:1/3 A5:1 R:2/3 A5:1/3 A5:1 R:1"
CA_B_LEAD = (
    "C5:2/3 F5:1/3 A5:2 C6:1 "
    "A5:2 F5:1 C5:1 "
    "C5:2/3 E5:1/3 G5:2 C6:1 "
    "G5:2 E5:1 C5:1 "
    "D5:2/3 F5:1/3 A5:2 D6:1 "
    "A5:2 F5:1 D5:1 "
    "E5:1 G#5:1 B5:1 D6:1 "
    "B5:3 R:1"
)
CA_CALL = "E5:2/3 E5:1/3 E5:1 A5:2"  # the intro's second bar


def castle_score():
    # The bass sits low enough that the home note (B) is its lowest, not its highest.
    sk = Sketch(CA_KEY, 2, "Am", [(CA_A_CHORDS, CA_A_LEAD, "A"), (CA_A2_CHORDS, CA_A2_LEAD, "A2"),
                                  (CA_B_CHORDS, CA_B_LEAD, "B"), (CA_A2_CHORDS, CA_A2_LEAD, "A3")], bass_low=31)
    add = sk.add
    for kind, notes in sk.tunes():
        for b, d, m in notes:
            # The tune sits low, in the middle of the strings; its harmony goes
            # a sixth above it (the third below, up an octave).
            under = third_below(m, sk.chord_at(b))
            add(b, d, "violins", m - 12, 1.0)
            if kind == "B":  # broader: a flute an octave up, cello with the tune
                add(b, d, "lead2", m, 0.7, 0.3)
                add(b, d, "cello", m - 12, 0.8, -0.2)
                continue
            add(b, d, "trumpet", m - 12, 0.7, -0.2)
            if kind != "A":
                add(b, d, "violins", under, 0.5, 0.4)
            if kind == "A3":
                add(b, d, "lead2", m, 0.6, 0.3)
    call, _ = line(CA_CALL, 4)
    for b, d, m in call:
        add(b, d, "trumpet", m - 12, 1.0)
        add(b, d, "violins", m - 12, 0.9)

    for i, (beat, beats, name, kind, n, count) in enumerate(sk.chords):
        r = sk.root(name)
        stop = kind in ("A2", "A3") and n == count - 1
        if stop:  # three hits with the tune
            for k in (0, 1 + 2 / 3, 2):
                sk.pad(beat + k, 0.5, name, 1.0, 57)
                for inst, vel, pan in (("strings", 1.0, -0.35), ("cello", 0.9, 0.35), ("bass", 0.9, 0.0)):
                    add(beat + k, 0.5, inst, r, vel, pan)
            continue
        # The figure: two string parts a chord tone apart, on either side.
        t = sk.tones(name, 57, 2)
        upper = [t[1], t[2], t[0] + 12]
        level = {"intro": 0.7 if n == 0 else 0.9, "A": 0.9, "A2": 1.0, "B": 0.8, "A3": 1.0}[kind]
        for k in range(int(beats * 3)):
            which = CA_FIGURE[(int(round(beat % 4 * 3)) + k) % 12]
            vel = level * (0.85 if k % 3 == 0 else 0.6)
            add(beat + k / 3, 0.22, "strings", t[which], vel, -0.5)
            add(beat + k / 3, 0.22, "strings", upper[which], vel * 0.85, 0.5)
        # The bass pounds: on the beat, then with a pickup, then all the time.
        if kind == "B":
            hits = [(k, 1.9) for k in range(0, int(beats), 2)]
        elif kind == "A3":
            hits = [(k / 3, 0.28) for k in range(int(beats * 3))]
        elif kind == "A2":
            hits = [(k + j, 0.3) for k in range(int(beats)) for j in (0, 2 / 3)]
        else:
            hits = [(k, 0.45) for k in range(int(beats))]
        step = sk.approach(i, r)
        for j, (k, d) in enumerate(hits):
            m = step if j == len(hits) - 1 and kind != "B" else r
            add(beat + k, d, "strings", m, 1.0, -0.35)
            add(beat + k, d, "cello", m, 1.0, 0.35)
            add(beat + k, d, "bass", m, 1.3)

    for t0, kind, n, count in sk.bars():
        last = n == count - 1
        if kind in ("A2", "A3") and last:
            for k in (0, 1 + 2 / 3, 2):
                add(t0 + k, 0.5, "kick", 72, 1.0)
                add(t0 + k, 0.5, "bongo", 46, 0.9, -0.2)
                add(t0 + k, 0.3, "snare", 72, 0.9)
            for j in range(3):
                add(t0 + 3 + j / 3, 0.3, "snare", 72, 0.6 + j * 0.15)
            continue
        for k, vel in ((0, 1.0), (2, 0.8), (3 + 2 / 3, 0.6)):  # timpani
            add(t0 + k, 0.5, "kick", 72, vel)
            add(t0 + k, 0.5, "bongo", 46, vel * 0.8, -0.2)
        if kind in ("A2", "A3"):  # a march on the snare
            for k, vel in ((1, 0.7), (1 + 2 / 3, 0.45), (3, 0.7), (3 + 1 / 3, 0.45), (3 + 2 / 3, 0.55)):
                add(t0 + k, 0.3, "snare", 72, vel)
        if last:
            for j in range(6):
                add(t0 + 2 + j / 3, 0.3, "snare", 72, 0.4 + j * 0.1)
    return sk.result()


# --- Ghost house: slow and solemn, three to the beat. Strings and cello over
# plucked arpeggios, with a bell and timpani-like hits.

GH_KEY = 3  # C minor
GH_A_CHORDS = ["Am", "E7", "Am", "Dm", "F", "Dm", "E7", "Am"]
GH_B_CHORDS = ["C", "G", "Am", "E7", "F", "Dm", "E7", "E7"]
GH_A_LEAD = (
    "C4:2/3 E4:1/3 A4:2 G4:2/3 F4:1/3 "
    "E4:2 R:1 E4:2/3 G#4:1/3 "
    "A4:2/3 C5:1/3 E5:2 D5:2/3 C5:1/3 "
    "A4:2 F4:1 D4:1 "
    "F4:2/3 A4:1/3 C5:2 B4:2/3 A4:1/3 "
    "A4:1 F4:1 D4:1 F4:1 "
    "E4:2/3 G#4:1/3 B4:1 D5:1 B4:2/3 G#4:1/3 "
    "A4:3 R:1"
)
GH_B_LEAD = (
    "E4:2/3 G4:1/3 C5:2 E5:1 "
    "D5:2 B4:1 G4:1 "
    "C5:2/3 B4:1/3 A4:2 C5:1 "
    "B4:2 G#4:1 E4:1 "
    "A4:2/3 C5:1/3 F5:2 E5:2/3 D5:1/3 "
    "D5:1 A4:1 F4:1 D4:1 "
    "E4:1 G#4:1 B4:1 D5:1 "
    "E5:3 R:1"
)


def ghost_house_score():
    sk = Sketch(GH_KEY, 2, "Am", [(GH_A_CHORDS, GH_A_LEAD, "A"), (GH_A_CHORDS, GH_A_LEAD, "A2"),
                                  (GH_B_CHORDS, GH_B_LEAD, "B"), (GH_A_CHORDS, GH_A_LEAD, "A3")])
    add = sk.add
    for kind, notes in sk.tunes():
        for b, d, m in notes:
            under = third_below(m, sk.chord_at(b))
            add(b, d, "violins", m, 1.0)
            if kind == "A":
                add(b, d, "cello", m - 12, 0.8, 0.2)
            elif kind == "A2":
                add(b, d, "cello", m - 12, 0.7, 0.2)
                add(b, d, "trumpet", m, 0.6, -0.2)
                add(b, d, "violins", under, 0.6, 0.4)
            elif kind == "B":  # the major-key lift: a flute on top
                add(b, d, "lead", m + 12, 0.8)
                add(b, d, "violins", under, 0.6, 0.4)
            else:
                add(b, d, "cello", m - 12, 0.8, 0.2)
                add(b, d, "trumpet", m, 0.8, -0.2)
                add(b, d, "violins", under, 0.6, 0.4)
                add(b, d, "lead2", m + 12, 0.6, 0.3)

    for i, (beat, beats, name, kind, n, count) in enumerate(sk.chords):
        r = sk.root(name)
        if kind == "intro":
            add(beat, 3.9, "cello", r, 0.9)
            add(beat, 3.9, "bass", r, 0.6)
            sk.pad(beat, 3.9, name, 0.5 if n == 0 else 0.7)
            if n == 0:
                continue
        else:
            fifth = r + 7 if r + 7 + sk.key <= 50 else r - 5
            for k, m in ((0, r), (2, fifth)) if beats == 4 else ((0, r),):
                add(beat + k, 1.9, "cello", m, 0.8)
                add(beat + k, 1.9, "bass", m, 0.55)
            sk.pad(beat, beats * 0.97, name, {"A": 0.5, "A2": 0.6, "B": 0.8, "A3": 0.7}[kind])
        # Plucked arpeggios, three notes to the beat: up, then down.
        t = sk.tones(name, 60, 2)
        for k in range(int(beats)):
            for j, m in enumerate(t if k % 2 == 0 else [t[0] + 12, t[2], t[1]]):
                add(beat + k + j / 3, 1 / 3, "guitar", m, 1.0 if j == 0 else 0.8, (-0.3, 0.0, 0.3)[j])

    for t0, kind, n, count in sk.bars():
        if n % 4 == 0:  # the bell: the chord's fifth, up high
            bell = 76 - sk.key + (chord(sk.chord_at(t0))[2] + sk.key - 76) % 12
            add(t0, 3, "glock", bell, 0.7, 0.4)
            add(t0, 3, "glock", bell - 12, 0.45, -0.4)
        for k, vel in ((0, 1.0), (2, 0.7), (3 + 2 / 3, 0.6)):
            add(t0 + k, 0.5, "kick", 72, vel)
            add(t0 + k, 0.5, "bongo", 46, vel * 0.7, -0.2)
        if kind in ("B", "A3"):  # a quiet march
            for k, vel in ((1, 0.5), (1 + 2 / 3, 0.35), (3, 0.5)):
                add(t0 + k, 0.3, "snare", 72, vel)
        if n == count - 1:
            for j in range(6):
                add(t0 + 2 + j / 3, 0.3, "snare", 72, 0.35 + j * 0.1)
    return sk.result()


# --- Boss: nervous and a little comic. Staccato string chords and a two-tone
# snare pattern, both falling 3+3+2, under a tune that darts about in 16ths
# while the harmony sways up a half step and back.

BO_KEY = -2  # G minor
BO_A_CHORDS = ["Am", "Am", "Bb", "Bb", "Am", "Am", "Bb", "E7"]
BO_A2_CHORDS = ["Am", "Am", "Bb", "Bb", "Am", "Am", "Bb|E7", "Am"]
BO_B_CHORDS = ["F", "F", "E7", "E7", "F", "F", "E7", "E7"]
BO_ACCENTS = (0, 3, 6, 8, 11, 14)  # the 16ths of a bar that get hit
BO_HEAD = (
    "C5:.25 E5:.25 A5:.5 R:.5 A5:.25 G5:.25 F5:.25 E5:.25 R:.5 E5:.5 R:.5 "
    "E5:.25 D#5:.25 E5:.25 F5:.25 E5:.5 C5:.5 A4:1 R:1 "
    "D5:.25 F5:.25 Bb5:.5 R:.5 Bb5:.25 A5:.25 G5:.25 F5:.25 R:.5 F5:.5 R:.5 "
    "F5:.25 E5:.25 F5:.25 G5:.25 F5:.5 D5:.5 Bb4:1 R:1 "
    "A4:.25 B4:.25 C5:.25 D5:.25 E5:.25 F5:.25 G5:.25 G#5:.25 A5:1 R:1 "
    "A5:.25 G#5:.25 G5:.25 F#5:.25 F5:.25 E5:.25 D#5:.25 D5:.25 C5:1 R:1 "
)
BO_A_LEAD = BO_HEAD + (
    "D5:.5 F5:.5 Bb5:1 A5:.5 F5:.5 D5:1 "
    "E5:.25 G#5:.25 B5:.5 D6:.5 B5:.5 G#5:.25 B5:.25 E5:.5 R:1"
)
BO_A2_LEAD = BO_HEAD + (
    "Bb5:.25 A5:.25 G5:.25 F5:.25 E5:.25 D5:.25 C5:.25 Bb4:.25 G#4:.5 R:.5 E5:.5 R:.5 "
    "A5:.5 R:.25 A5:.25 A5:.5 R:.5 A4:1 R:1"
)
# The middle goes quiet and sneaky: the climb stretched out, on a lone flute.
BO_B_LEAD = (
    "A4:1.5 C5:1.5 F5:1 "
    "E5:.5 F5:.5 E5:.5 C5:.5 A4:1 R:1 "
    "G#4:1.5 B4:1.5 E5:1 "
    "D5:.5 E5:.5 D5:.5 B4:.5 G#4:1 R:1 "
    "C5:1.5 F5:1.5 A5:1 "
    "G5:.5 A5:.5 G5:.5 F5:.5 C5:1 R:1 "
    "B4:.5 D5:.5 E5:.5 G#5:.5 B5:1 G#5:1 "
    "E5:.25 F5:.25 G#5:.25 A5:.25 B5:.25 C6:.25 D6:.25 D#6:.25 E6:1 R:1"
)


def boss_score():
    sk = Sketch(BO_KEY, 2, "Am", [(BO_A_CHORDS, BO_A_LEAD, "A"), (BO_A2_CHORDS, BO_A2_LEAD, "A2"),
                                  (BO_B_CHORDS, BO_B_LEAD, "B"), (BO_A2_CHORDS, BO_A2_LEAD, "A3")])
    add = sk.add
    for kind, notes in sk.tunes():
        for b, d, m in notes:
            if kind == "B":
                add(b, d, "lead", m, 0.9)
                continue
            # Cello up high with a flute on the same notes, and a second
            # cello an octave under them; a trumpet joins later.
            add(b, d, "cello", m, 1.0, -0.2)
            add(b, d, "lead2", m, 0.9, 0.2)
            add(b, d, "cello", m - 12, 0.6, 0.0)
            if kind != "A":
                add(b, d, "trumpet", m - 12, 0.6)
            if kind == "A3":
                add(b, d, "glock", m, 0.4, 0.4)
    # Intro: a chromatic run up into the tune.
    for j in range(16):
        add(4 + j * 0.25, 0.25, "cello", 64 + j, 0.6 + j * 0.025, -0.2)
        add(4 + j * 0.25, 0.25, "cello", 64 + j - 12, 0.4 + j * 0.02, 0.0)
        add(4 + j * 0.25, 0.25, "lead2", 64 + j, 0.6 + j * 0.025, 0.2)

    def stab(beat, name, vel, beats=0.2):
        t = sk.tones(name, 58, 2)
        for k, m in enumerate(t):
            add(beat, beats, "strings", m, vel, -0.6 + 1.2 * k / (len(t) - 1))
        return t

    for i, (beat, beats, name, kind, n, count) in enumerate(sk.chords):
        r = sk.root(name)
        if kind in ("A2", "A3") and n == count - 1:  # stop time
            for k in (0, 0.75, 1.5):
                for m in stab(beat + k, name, 1.0, 0.3):
                    add(beat + k, 0.3, "piano", m, 0.9, 0.0)
                add(beat + k, 0.3, "cello", r, 1.0)
                add(beat + k, 0.3, "bass", r, 0.8)
            continue
        step = sk.approach(i, r + 7)
        if kind == "B":
            low = {0: (r, 1.4), 8: (r + 7, 0.4), 14: (step, 0.4)}
        elif beats == 4:
            low = {0: (r, 0.6), 3: (r, 0.3), 6: (r + 7, 0.3), 8: (r + 12, 0.6), 11: (r + 7, 0.3), 14: (step, 0.3)}
        else:
            low = {0: (r, 0.6), 3: (r + 7, 0.3), 6: (step, 0.3)}
        for k in range(int(beats * 4)):
            at = beat + k / 4
            sixteenth = int(round(beat % 4 * 4)) + k  # within the bar
            accent = sixteenth in BO_ACCENTS
            if kind == "B":  # plucks instead of stabs, and fewer
                if sixteenth in (0, 6, 8, 14):
                    for j, m in enumerate(sk.tones(name, 62, 2)):
                        add(at + j / 48, 0.2, "guitar", m, 0.9, (0.0, 0.3, -0.3)[j])
            elif accent or sixteenth in (7, 15):
                for m in stab(at, name, 1.0 if accent else 0.6):
                    if accent and kind in ("A2", "A3"):
                        add(at, 0.2, "piano", m, 0.7, 0.0)
            if k in low:
                m, d = low[k]
                add(at, d, "cello", m, 0.9)
                add(at, d, "bass", m, 1.0)

    for t0, kind, n, count in sk.bars():
        last = n == count - 1
        if kind in ("A2", "A3") and last:
            for k in (0, 0.75, 1.5):
                add(t0 + k, 0.25, "snare", 77, 1.0)
                add(t0 + k, 0.5, "kick", 72, 1.0)
            for j in range(4):
                add(t0 + 3 + j * 0.25, 0.25, "snare", 72, 0.6 + j * 0.12)
            continue
        soft = 0.8 if kind == "B" else 1.35  # the snare is this song's drum kit
        for k in range(16):
            # The snare never stops: high and loud on the accents, low and
            # quiet between them. Each section ends on a roll.
            if last and k >= 12:
                add(t0 + k / 4, 0.25, "snare", 72, 0.55 + (k - 12) * 0.14)
            elif k in BO_ACCENTS:
                add(t0 + k / 4, 0.25, "snare", 77, soft)
            else:
                add(t0 + k / 4, 0.25, "snare", 67, 0.4 * soft)
        if kind == "B":
            continue
        add(t0, 0.5, "kick", 72, 1.0)
        add(t0 + 2, 0.5, "kick", 72, 0.8)
        for k in range(8):
            add(t0 + k * 0.5, 0.25, "hat", 72, 0.9 if k % 2 else 0.6)
    return sk.result()


# --- Final boss: fast and tense. A galloping guitar riff under a trumpet, with a
# half-time middle.

FB_KEY = -5  # E minor
FB_A_CHORDS = ["Am", "Am", "F", "G", "Am", "Am", "F", "E7"]
FB_A2_CHORDS = ["Am", "Am", "F", "G", "Am", "F", "E7", "Am"]
FB_B_CHORDS = ["Dm", "Dm", "E7", "E7", "Dm", "Dm", "E7", "E7"]
FB_HEAD = (
    "C5:.5 E5:.5 A5:1 R:.5 A5:.5 G5:.5 F5:.5 "
    "E5:1.5 C5:.5 A4:1 R:1 "
    "C5:.5 F5:.5 A5:1 R:.5 A5:.5 G5:.5 F5:.5 "
    "G5:1 D5:.5 B4:.5 D5:1 R:1 "
    "C5:.5 E5:.5 A5:1 R:.5 A5:.5 G5:.5 F5:.5 "
)
FB_A_LEAD = FB_HEAD + (
    "E5:.5 R:.5 E5:.5 D5:.5 C5:.5 D5:.5 E5:1 "
    "F5:1.5 A5:.5 C6:1 A5:1 "
    "B5:.5 G#5:.5 E5:.5 B4:.5 E5:1 R:1"
)
FB_A2_LEAD = FB_HEAD + (
    "F5:.5 A5:.5 C6:1 A5:.5 F5:.5 A5:1 "
    "G#5:.5 B5:.5 E5:.5 G#5:.5 B5:.5 D6:.5 B5:1 "
    "A5:1 R:.5 A4:.5 A4:1 R:1"
)
FB_B_LEAD = (
    "D5:.5 R:.5 D5:.5 F5:.5 R:1 A5:1 "
    "G5:.5 F5:.5 D5:1 R:2 "
    "E5:.5 R:.5 E5:.5 G#5:.5 R:1 B5:1 "
    "A5:.5 G#5:.5 E5:1 R:2 "
    "F5:.5 R:.5 F5:.5 A5:.5 R:1 D6:1 "
    "C6:.5 A5:.5 F5:1 R:2 "
    "G#5:.5 B5:.5 D6:1 B5:.5 G#5:.5 E5:1 "
    "E5:2 R:2"
)


def final_boss_score():
    sk = Sketch(FB_KEY, 2, "Am", [(FB_A_CHORDS, FB_A_LEAD, "A"), (FB_A2_CHORDS, FB_A2_LEAD, "A2"),
                                  (FB_B_CHORDS, FB_B_LEAD, "B"), (FB_A2_CHORDS, FB_A2_LEAD, "A3")])
    add = sk.add
    for kind, notes in sk.tunes():
        for b, d, m in notes:
            # The trumpet sits low, with strings an octave over it.
            add(b, d, "trumpet", m - 12, 1.0)
            add(b, d, "violins", m, 0.8, -0.3)
            if kind in ("A2", "A3"):
                add(b, d, "trumpet2", third_below(m, sk.chord_at(b)), 0.8)
                add(b, d, "lead2", m, 0.5, 0.3)
            if kind == "A3":
                add(b, d, "glock", m, 0.4)

    def power(beat, beats, name, vel):
        """Root, fifth and octave on the distorted guitar."""
        r = sk.root(name) + 12
        for m, pan in ((r, -0.4), (r + 7, 0.4), (r + 12, 0.0)):
            add(beat, beats, "dist", m, vel, pan)

    def gallop(beat, name):
        power(beat, 0.4, name, 1.0)
        power(beat + 0.5, 0.2, name, 0.7)
        power(beat + 0.75, 0.2, name, 0.8)

    for i, (beat, beats, name, kind, n, count) in enumerate(sk.chords):
        r = sk.root(name)
        if kind in ("A2", "A3") and n == count - 1:  # stop time
            for k in (0, 1.5, 2):
                power(beat + k, 0.45, name, 1.0)
                add(beat + k, 0.45, "bass", r, 1.0)
                sk.pad(beat + k, 0.45, name, 0.9)
            continue
        eighths = int(beats * 2)
        for k in range(eighths):
            m = r
            if kind != "intro" and k == eighths - 2:
                m = r + 12
            if kind != "intro" and k == eighths - 1:
                m = sk.approach(i, r + 7)
            add(beat + k * 0.5, 0.45, "bass", m, 0.7 if k % 2 == 0 else 0.55)
        if kind == "B":  # half time: held chords, a chug into the next bar
            power(beat, 2.9, name, 0.9)
            for j in range(4):
                power(beat + 3 + j * 0.25, 0.2, name, 0.6 + j * 0.1)
            sk.pad(beat, beats * 0.97, name, 0.7)
            continue
        for k in range(int(beats)):
            gallop(beat + k, name)
        if kind == "intro" and n == 1:
            sk.pad(beat, 3.9, name, 0.7)
        if kind in ("A2", "A3"):
            for k in ((0, 2.5) if beats == 4 else (0,)):
                sk.pad(beat + k, 1.4, name, 0.7)

    for t0, kind, n, count in sk.bars():
        last = n == count - 1
        if kind == "intro":
            for k in range(4):
                add(t0 + k, 0.5, "kick", 72, 1.0)
                add(t0 + k + 0.5, 0.25, "hat", 72, 0.5)
            if n == 1:
                for j, k in enumerate((0, 0.5, 1, 1.5, 2, 2.25, 2.5, 2.75, 3, 3.25, 3.5, 3.75)):
                    add(t0 + k, 0.25, "snare", 72, 0.4 + j * 0.05)
            continue
        if kind in ("A2", "A3") and last:
            for k in (0, 1.5, 2):
                add(t0 + k, 0.5, "kick", 72, 1.0)
                add(t0 + k, 0.5, "snare", 72, 0.9)
            for j in range(4):
                add(t0 + 3 + j * 0.25, 0.25, "snare", 72, 0.6 + j * 0.12)
            continue
        if kind == "B":
            add(t0, 0.5, "kick", 72, 1.0)
            add(t0 + 2.5, 0.5, "kick", 72, 0.7)
            add(t0 + 2, 0.5, "snare", 72, 1.0)
            for k in range(4):
                add(t0 + k, 0.25, "hat", 72, 0.6)
            if last:
                for j in range(8):
                    add(t0 + 2 + j * 0.25, 0.25, "snare", 72, 0.45 + j * 0.07)
            elif n % 2 == 1:
                for j, m in enumerate((58, 58, 53, 53)):
                    add(t0 + 3 + j * 0.25, 0.25, "bongo", m, 0.8, 0.5 if m == 58 else -0.3)
            continue
        for k, vel in ((0, 1.0), (1.5, 0.8), (2, 1.0), (3.5, 0.7)):
            add(t0 + k, 0.5, "kick", 72, vel)
        for k in range(8):
            add(t0 + k * 0.5, 0.25, "hat", 72, 0.6 if k % 2 == 0 else 0.4)
        add(t0 + 1, 0.5, "snare", 72, 1.0)
        if last:
            for j in range(8):
                add(t0 + 2 + j * 0.25, 0.25, "snare", 72, 0.5 + j * 0.07)
        else:
            add(t0 + 3, 0.5, "snare", 72, 1.0)
            if n % 4 == 3:
                add(t0 + 3.5, 0.25, "snare", 72, 0.6)
                add(t0 + 3.75, 0.25, "snare", 72, 0.75)
    return sk.result()


# ------------------------------------------------------------ level clear

# A fanfare that plays once: the motif in major, climbing twice, then two
# borrowed chords up into a held final chord. In F like the overworld theme.
LC_KEY = 5
LC_CHORDS = ["C", "F", "Ab|Bb", "C", "C", "C"]
LC_LEAD = (
    "E4:.5 G4:.5 C5:1 G4:.5 C5:.5 E5:1 "
    "F5:.5 E5:.5 D5:.5 C5:.5 A4:.5 C5:.5 F5:1 "
    "Eb5:.5 C5:.5 Eb5:1 F5:.5 D5:.5 F5:1 "
    "G5:1 E5:.5 G5:.5 C6:2 "
    "C6:6 R:2"
)


def level_clear_score():
    ev = []
    drums = {"kick", "snare", "hat", "bongo"}

    def add(beat, beats, inst, m, vel, pan=None):
        ev.append((beat, beats, inst, m if inst in drums else m + LC_KEY, vel, pan))

    chords = bar_chords(LC_CHORDS, 0)
    final = (len(LC_CHORDS) - 2) * 4  # the last two bars are one held chord
    HELD = 6  # its length in beats

    def chord_at(beat):
        return next(c for b, _, c in reversed(chords) if b <= beat + 1e-6)

    def placed(name, sounding_low):
        low = sounding_low - LC_KEY
        return sorted(low + (m - low) % 12 for m in chord(name))

    notes, end = line(LC_LEAD, 0)
    assert end == len(LC_CHORDS) * 4
    for b, d, m in notes:
        add(b, d, "trumpet", m - 12, 1.0)
        add(b, d, "trumpet2", chord_tone_below(m, chord_at(b)), 0.8)
        add(b, d, "violins", m, 0.8, -0.3)
        add(b, d, "lead2", m, 0.6, 0.3)
        add(b, d, "glock", m, 0.5, 0.4)

    for beat, beats, name in chords:
        root = chord(name)[0] - 12
        if root + LC_KEY > 47:
            root -= 12
        pad = placed(name, 57)
        if beat > final:
            continue
        held = HELD if beat == final else beats * 0.97
        for k, m in enumerate(pad):
            add(beat, held, "strings", m, 0.85, -0.6 + 1.2 * k / (len(pad) - 1))
        if beat == final:
            add(beat, held, "bass", root, 1.0)
            add(beat, held, "cello", root + 12, 0.8)
            for k, m in enumerate(placed(name, 65)):
                add(beat + k / 48, 3.0, "guitar", m, 1.0, (0.0, 0.3, -0.3)[k])
            for m in pad:
                add(beat, 2.0, "piano", m, 1.0, 0.0)
            # A glockenspiel run up the chord, side to side.
            up = placed(name, 72)
            for j, m in enumerate(up + [t + 12 for t in up] + [up[0] + 24]):
                add(beat + j * 0.25, 0.5, "glock", m, 0.6, 0.6 if j % 2 else -0.6)
            continue
        for k in range(int(beats * 2)):
            add(beat + k * 0.5, 0.45, "bass", root + (12 if k % 2 else 0), 0.9 if k % 2 == 0 else 0.7)
        for k in range(int(beats)):
            for m in pad:
                add(beat + k, 0.4, "piano", m, 0.8, 0.0)
            for j, m in enumerate(placed(name, 65)):
                add(beat + k + 0.5 + j / 48, 0.2, "guitar", m, 0.8, (0.0, 0.3, -0.3)[j])

    for bar in range(len(LC_CHORDS)):
        t0 = bar * 4
        if t0 > final:
            continue
        if t0 == final:
            add(t0, 1, "kick", 72, 1.0)
            add(t0, 1, "snare", 72, 1.0)
            add(t0, 1, "bongo", 46, 0.9, -0.2)
            continue
        add(t0, 0.5, "kick", 72, 1.0)
        add(t0 + 2, 0.5, "kick", 72, 0.9)
        for k in range(8):
            add(t0 + k * 0.5, 0.25, "hat", 72, 0.6 if k % 2 == 0 else 0.4)
        if t0 == final - 4:  # a roll into the last chord
            for j in range(16):
                add(t0 + j * 0.25, 0.25, "snare", 72, 0.4 + j * 0.04)
            continue
        add(t0 + 1, 0.5, "snare", 72, 1.0)
        add(t0 + 3, 0.5, "snare", 72, 1.0)
        add(t0 + 3.5, 0.25, "snare", 72, 0.6)
        add(t0 + 3.75, 0.25, "snare", 72, 0.75)
    return ev, final + HELD + 0.5, 0  # ends just after the chord is let go


# ---------------------------------------------------- final boss fanfare

# Plays once, when the final boss falls. No drums. A harp sweeps up over
# soft strings, into the boss's E minor turned major; then the game's main
# motif (the map and overworld tune), at half speed: a trumpet alone over a piano, strings joining, then everyone, while
# the bass walks down. The tune climbs to a long A that falls to A flat on a
# borrowed minor chord, and the held final chord has the motif once more
# underneath, at its old speed.
FF_KEY = 4  # E major
FF_CHORDS = ["G7", "C", "G", "F", "Dm7", "C", "F", "Fm|G", "C", "C"]  # only half of the first bar is played
FF_BASSES = ["G", "C", "B", "A", "G", "E", "F", "F", "G", "C", "C"]  # under each chord
FF_PICKUP = 2  # beats before the tune
FF_TUNE = (
    "E4:1 G4:1 C5:2 "
    "B4:1 A4:1 G4:2 "
    "F4:1 A4:1 C5:2 "
    "D5:1 C5:1 A4:2 "
    "G4:1 C5:1 E5:1 G5:1 "
    "A5:2.5 G5:.5 F5:1 "
    "Ab5:2 G5:1 B5:1 "
)
FF_LEAD = "R:4 " + FF_TUNE + "C6:7 R:1"
# A cello line through the middle, moving while the tune holds.
FF_CELLO = "R:12 C4:2 D4:1 E4:1 F4:2 E4:1 D4:1 C4:4 C4:1 D4:1 E4:1 F4:1 C4:2 D4:1 F4:1"
FF_MOTIF = "E4:.5 G4:.5 C5:1.5 B4:.5 A4:.5 G4:2.5"  # as the map theme plays it


def final_boss_fanfare_score():
    ev = []

    def add(beat, beats, inst, m, vel, pan=None):
        ev.append((beat, beats, inst, m + FF_KEY, vel, pan))

    chords = bar_chords(FF_CHORDS, 0)
    assert len(chords) == len(FF_BASSES)
    final = (len(FF_CHORDS) - 2) * 4  # the last two bars are one held chord
    HELD = 7  # its length in beats

    def chord_at(beat):
        return next(c for b, _, c in reversed(chords) if b <= beat + 1e-6)

    def placed(name, sounding_low, drop=None):
        """The chord from `sounding_low` up; under a seventh, without tone `drop`."""
        tones = chord(name)
        if drop is not None and len(tones) == 4:
            del tones[drop]
        low = sounding_low - FF_KEY
        return sorted(low + (m - low) % 12 for m in tones)

    def note(name, sounding_low):
        low = sounding_low - FF_KEY
        return low + (midi(name + "1") - low) % 12

    def stage(beat):
        """How much of the band is in: 0 the trumpet alone, 1 with strings, 2 everyone."""
        return 0 if beat < 12 else 1 if beat < 20 else 2

    notes, end = line(FF_LEAD, 0)
    assert end == len(FF_CHORDS) * 4
    for b, d, m in notes:
        d = HELD if b == final else d
        if stage(b) == 0:
            add(b, d, "trumpet", m, 0.7)
        elif stage(b) == 1:
            add(b, d, "trumpet", m, 0.85)
            add(b, d, "violins", m, 0.5, -0.3)
            add(b, d, "lead2", m + 12, 0.4, 0.3)
        else:  # the violins carry it, with the brass an octave under
            add(b, d, "violins", m, 0.9, -0.3)
            add(b, d, "lead2", m, 0.6, 0.3)
            add(b, d, "trumpet", m - 12, 0.85)
            add(b, d, "trumpet2", chord_tone_below(m, chord_at(b)) - 12, 0.85)
    for b, d, m in line(FF_CELLO, 0)[0]:
        add(b, d, "cello", m, 0.6 if stage(b) == 1 else 0.8, -0.3)

    for (beat, beats, name), under in zip(chords, FF_BASSES):
        if beat > final:
            continue
        deep = note(under, 31)
        held = HELD if beat == final else beats * 0.97
        if beat < 4:  # the pickup: a harp sweeping up over soft strings
            start = 4 - FF_PICKUP
            add(start, FF_PICKUP * 0.97, "bass", deep, 0.7)
            for k, m in enumerate(placed(name, 57, 0)):
                add(start, FF_PICKUP * 0.97, "strings", m, 0.45, -0.6 + 0.6 * k)
            sweep = placed(name, 55)
            for k, m in enumerate(sweep + [m + 12 for m in sweep]):
                add(start + k * 0.25, 0.5, "guitar", m, 0.4 + 0.07 * k, -0.5 + k / 7)
            continue

        level = stage(beat)
        add(beat, held, "bass", deep, (0.75, 0.9, 1.0)[level])
        pad = placed(name, 57, 0)
        for k, m in enumerate(pad):
            add(beat, held, "strings", m, (0.4, 0.55, 0.8)[level], -0.6 + 1.2 * k / (len(pad) - 1))
        if level >= 1:  # the bass doubled an octave up, and low strings
            add(beat, held, "bass", deep + 12, 0.6 if level == 1 else 0.85)
            add(beat, held, "strings", deep + 12, 0.5 if level == 1 else 0.7, 0.35)
        if beat == final:
            add(beat, held, "bass", deep - 12, 1.0)  # and an octave further down
            add(beat, held, "cello", deep + 24, 0.8, 0.3)
            for k, m in enumerate(placed(name, 65)):
                add(beat + k / 48, 3.0, "guitar", m, 1.0, (0.0, 0.3, -0.3)[k])
            for m in [deep + 12] + pad:
                add(beat, 2.0, "piano", m, 1.0, 0.0)
            # A glockenspiel run up the chord, side to side.
            up = placed(name, 72)
            for j, m in enumerate(up + [t + 12 for t in up]):
                add(beat + j * 0.25, 0.5, "glock", m, 0.25, 0.6 if j % 2 else -0.6)
            # The motif once more, in the middle, under the held note.
            for b, d, m in line(FF_MOTIF, beat + 1)[0]:
                add(b, d, "trumpet2", m, 0.9, -0.3)
                add(b, d, "piano", m, 0.8, 0.3)
            continue
        # The piano: the bass note, then up the chord and back, ringing on.
        tones = placed(name, 56, 2)
        figure = [note(under, 44)] + tones + ([tones[0] + 12] + tones[::-1] if beats == 4 else [])
        for k, m in enumerate(figure[:int(beats * 2)]):
            add(beat + k * 0.5, 2.0 if k == 0 else 1.0, "piano", m, (0.7, 0.75, 0.85)[level] + (0.15 if k == 0 else 0.0))
        if level == 2:  # a harp running up two octaves of the chord and back, in 16ths
            harp = placed(name, 60, 2)
            harp += [m + 12 for m in harp]
            for k in range(int(beats * 4)):
                step = (0, 1, 2, 3, 4, 5, 4, 3, 2, 1, 0, 1, 2, 3, 4, 5)[k]
                add(beat + k * 0.25, 0.5, "guitar", harp[step], 0.75 if k % 4 == 0 else 0.55, -0.4 + 0.16 * step)
    skipped = 4 - FF_PICKUP
    ev = [(beat - skipped, *rest) for beat, *rest in ev]
    return ev, final + HELD + 0.5 - skipped, 0  # ends just after the chord is let go


# ------------------------------------------------- title, story, credits

# --- Title: the motif stated broadly by the whole band, in the overworld's key.

TI_KEY = 5  # F major
TI_A_CHORDS = ["C", "G", "Am", "F", "C", "F", "Dm7", "G7"]
TI_A2_CHORDS = ["C", "G", "Am", "F", "C", "F", "G7", "C"]
TI_B_CHORDS = ["F", "G", "Em", "Am", "F", "G", "C", "G7"]
TI_HEAD = (
    "E4:1 G4:1 C5:2 "
    "B4:1.5 A4:.5 G4:2 "
    "A4:1 C5:1 E5:2 "
    "D5:1.5 C5:.5 A4:2 "
    "G4:1 C5:1 E5:1 G5:1 "
    "F5:1.5 E5:.5 D5:1 C5:1 "
)
TI_A_LEAD = TI_HEAD + "D5:1 F5:1 A5:1.5 G5:.5 G5:3 R:1"
TI_A2_LEAD = TI_HEAD + "B4:1 D5:1 G5:1.5 F5:.5 E5:3 R:1"
TI_B_LEAD = (
    "A4:.5 C5:.5 F5:1 E5:.5 D5:.5 C5:1 "
    "B4:.5 D5:.5 G5:1 F5:.5 E5:.5 D5:1 "
    "G4:.5 B4:.5 E5:1 D5:.5 C5:.5 B4:1 "
    "A4:.5 C5:.5 E5:1 A5:2 "
    "A5:.5 G5:.5 F5:1 C5:1 A4:1 "
    "B4:1 D5:1 G5:2 "
    "E5:1 G5:1 C6:2 "
    "B5:1 A5:1 G5:1 F5:1"
)
TI_CALL = "G4:1 B4:1 D5:1 F5:1 G5:3 R:1"  # the intro


def title_score():
    sk = Sketch(TI_KEY, 2, "G7", [(TI_A_CHORDS, TI_A_LEAD, "A"), (TI_A2_CHORDS, TI_A2_LEAD, "A2"),
                                  (TI_B_CHORDS, TI_B_LEAD, "B"), (TI_A2_CHORDS, TI_A2_LEAD, "A3")])
    add = sk.add
    for kind, notes in sk.tunes():
        for b, d, m in notes:
            over = third_below(m, sk.chord_at(b))  # a sixth above the low lead
            if kind == "B":  # lighter: steel drums and a flute
                add(b, d, "steel", m - 12, 0.75)
                add(b, d, "steel2", over, 0.5)
                add(b, d, "lead2", m, 0.6, -0.3)
                continue
            add(b, d, "trumpet", m - 12, 1.0)
            add(b, d, "violins", m, 0.7, -0.3)
            if kind != "A":
                add(b, d, "trumpet2", over, 0.7)
                add(b, d, "lead2", m, 0.5, 0.3)
            if kind == "A3":
                add(b, d, "glock", m, 0.5)
    call, _ = line(TI_CALL, 0)
    for b, d, m in call:
        add(b, d, "trumpet", m - 12, 1.0)
        add(b, d, "violins", m, 0.8, -0.3)
        add(b, d, "glock", m, 0.5)

    def strum(beat, beats, name, vel):
        for k, m in enumerate(sk.tones(name, 70, 2)):
            add(beat + k / 48, beats, "guitar", m, vel, (0.0, 0.3, -0.3)[k])

    for i, (beat, beats, name, kind, n, count) in enumerate(sk.chords):
        r = sk.root(name)
        sk.pad(beat, beats * 0.97, name, {"intro": 0.6 + n * 0.2, "B": 0.5}.get(kind, 0.65), 57)
        if kind == "intro":
            for k in range(8):
                add(beat + k * 0.5, 0.45, "bass", r + (12 if k % 2 else 0), 0.9)
            continue
        # Bass on 1 and 3, chords on 2 and 4.
        step = sk.approach(i, r + 7)
        for k, d, m in ((0, 0.9, r), (2, 0.9, r + 7), (3.5, 0.45, step)) if beats == 4 else ((0, 0.9, r), (1.5, 0.45, step)):
            add(beat + k, d, "bass", m, 1.0 if k == 0 else 0.85)
        for k in range(1, int(beats), 2):
            for m in sk.tones(name, 57, 2):
                add(beat + k, 0.4, "piano", m, 0.85, 0.0)
        for k in range(int(beats)):
            if kind in ("B", "A3"):
                strum(beat + k + 0.5, 0.2, name, 0.75)
            elif kind == "A2" and k % 2 == 1:
                strum(beat + k + 0.5, 0.2, name, 0.7)

    for t0, kind, n, count in sk.bars():
        last = n == count - 1
        if kind == "intro":
            for j in range(16):  # one long roll
                add(t0 + j * 0.25, 0.25, "snare", 72, 0.3 + (n * 16 + j) * 0.02)
            add(t0, 0.5, "kick", 72, 1.0)
            continue
        add(t0, 0.5, "kick", 72, 1.0)
        add(t0 + 2, 0.5, "kick", 72, 0.9)
        for k in range(8):
            add(t0 + k * 0.5, 0.25, "hat", 72, 0.6 if k % 2 == 0 else 0.4)
        if kind == "B":
            for k, m in ((1, 58), (1.5, 58), (3, 53), (3.5, 58)):
                add(t0 + k, 0.25, "bongo", m, 0.6, 0.5 if m == 58 else -0.3)
        else:
            add(t0 + 1, 0.5, "snare", 72, 1.0)
            if not last:
                add(t0 + 3, 0.5, "snare", 72, 1.0)
                if n % 2 == 1:
                    add(t0 + 3.5, 0.25, "snare", 72, 0.55)
                    add(t0 + 3.75, 0.25, "snare", 72, 0.7)
        if last:
            for j in range(8):
                add(t0 + 2 + j * 0.25, 0.25, "snare", 72, 0.45 + j * 0.07)
    return sk.result()


# --- Intro (the story after a new save): its own tune. A piano alone, then a
# flute over it; strings and a cello join, it swells to the violins, and
# falls back to a music box. The bass walks down under the tune ("G/B" is a
# G chord over a B).

ST_KEY = 3  # E flat major
ST_A_CHORDS = ["C", "G/B", "Am", "Em/G", "F", "C/E", "Dm7", "G"]
ST_A2_CHORDS = ["C", "G/B", "Am", "Em/G", "F", "Fm", "C/G|G7", "C|C7/E"]
ST_B_CHORDS = ["F", "G", "E7", "Am", "F", "D7/F#", "G", "G7"]
ST_C_CHORDS = ["C", "G/B", "Am", "Em/G", "F", "Fm", "C", "G7"]
# Each phrase waits a beat, then leaps a sixth to a long note and steps down.
ST_HEAD = (
    "R:1 G4:1 E5:1.5 D5:.5 "
    "C5:1 B4:2 G4:1 "
    "R:1 E4:1 C5:1.5 B4:.5 "
    "A4:1 G4:2 E4:1 "
)
ST_A_LEAD = ST_HEAD + (
    "R:1 A4:1 F5:1.5 E5:.5 "
    "D5:1 E5:2 G5:1 "
    "A5:1.5 G5:.5 F5:1 D5:1 "
    "E5:1 D5:2 R:1"
)
ST_A2_LEAD = ST_HEAD + (
    "R:1 C5:1 A5:1.5 G5:.5 "
    "F5:1 Ab5:1.5 G5:.5 F5:1 "  # the A it just reached, flattened
    "E5:2 D5:1.5 C5:.5 "
    "C5:2 R:1 G4:1"
)
ST_B_LEAD = (
    "A4:1 C5:1 F5:1.5 E5:.5 "
    "B4:1 D5:1 G5:1.5 F5:.5 "
    "E5:1 G#5:1 B5:2 "
    "C6:1.5 B5:.5 A5:1 E5:1 "
    "F5:1 A5:1.5 G5:.5 F5:1 "
    "D5:1 F#5:1 A5:1 C6:1 "
    "B5:2 A5:1 G5:1 "
    "F5:1.5 E5:.5 D5:2"
)
ST_C_LEAD = ST_HEAD + (
    "R:1 A4:1 F5:1.5 E5:.5 "
    "R:1 Ab4:1 F5:1.5 D5:.5 "
    "E5:3 R:1 "
    "D5:2 R:2"
)
# The cello under the second time through, and under the music box's last bars.
ST_A2_CELLO = "E4:4 D4:4 C4:3 D4:1 B3:4 A3:3 C4:1 Ab3:4 G3:2 F3:2 E3:2 Bb3:2"
ST_C_CELLO = "R:16 A3:4 Ab3:4 G3:4 R:4"


def st_split(chords):
    """Chords with their basses taken off, and the bass note under each."""
    plain, basses = [], []
    for bar in chords:
        parts = [part.split("/") for part in bar.split("|")]
        plain.append("|".join(part[0] for part in parts))
        for part in parts:
            name = part[0]
            basses.append(part[1] if len(part) > 1 else name[:2] if name[1:2] in ("#", "b") else name[0])
    return plain, basses


def intro_score():
    sections, basses = [], ["F", "F"]
    for chords, lead, kind in ((ST_A_CHORDS, ST_A_LEAD, "A"), (ST_A2_CHORDS, ST_A2_LEAD, "A2"),
                               (ST_B_CHORDS, ST_B_LEAD, "B"), (ST_C_CHORDS, ST_C_LEAD, "C")):
        plain, under = st_split(chords)
        sections.append((plain, lead, kind))
        basses += under
    basses += basses[2:]  # the second pass
    sk = Sketch(ST_KEY, 2, "F", sections)
    sk.chords[1] = (4, 4, "Fm", "intro", 1, 2)  # the intro: F, then F minor, into C
    add = sk.add

    for kind, notes in sk.tunes():
        for b, d, m in notes:
            if kind == "C":  # the music box, with itself faintly an octave up
                add(b, d, "musicbox", m, 0.8)
                add(b, d, "musicbox", m + 12, 0.25, 0.4)
            elif kind == "B":
                add(b, d, "lead", m, 1.0)
                add(b, d, "violins", m - 12, 0.85, -0.25)
            else:
                add(b, d, "lead", m, 0.7 if kind == "A" else 0.85)
    for start, _, _, kind in sk.sections:
        text = {"A2": ST_A2_CELLO, "C": ST_C_CELLO}.get(kind)
        if text:
            for b, d, m in line(text, start)[0]:
                add(b, d, "cello", m, 0.6, -0.3)

    for (beat, beats, name, kind, n, count), bass in zip(sk.chords, basses):
        loud = {"intro": 0.95, "B": 0.85}.get(kind, 0.7)  # alone at the start, so played out
        sk.arpeggio(beat, beats, name, bass, loud, trail=kind == "C" and n == count - 1)
        if kind == "intro":  # the cello's fall from A to A flat, which comes back at the end
            add(beat, 3.9, "cello", midi("A3") - n, 0.5, -0.3)
        if kind in ("intro", "A"):
            continue

        low = sk.note(bass, 32)
        add(beat, beats * 0.97, "bass", low, {"A2": 0.85, "B": 1.15, "C": 0.75}[kind])
        if kind == "A2" and n == count - 1 and name == "C7":  # a harp sweep up into the middle
            sweep = sk.tones(name, 55)
            for k, m in enumerate(sweep + [m + 12 for m in sweep]):
                add(beat + k * 0.25, 0.5, "guitar", m, 0.4 + 0.07 * k, -0.5 + k / 7)
        if kind == "A2":
            sk.pad(beat, beats * 0.97, name, 0.3 + 0.03 * n, 57)  # swelling towards the middle
        elif kind == "C":
            sk.pad(beat, beats * 0.97, name, 0.35, 57)
        else:
            sk.pad(beat, beats * 0.97, name, 0.6 + 0.02 * n, 57)
            add(beat, beats * 0.97, "cello", low + 12, 0.6, 0.3)
            add(beat, 2.0, "glock", sk.tones(name, 84, 2)[1], 0.3)
            # A harp running up two octaves of the chord and back, in 16ths.
            harp = sk.tones(name, 60, 2)
            harp += [m + 12 for m in harp]
            for k in range(16):
                step = (0, 1, 2, 3, 4, 5, 4, 3, 2, 1, 0, 1, 2, 3, 4, 5)[k]
                add(beat + k * 0.25, 0.5, "guitar", harp[step], 0.75 if k % 4 == 0 else 0.55, -0.4 + 0.16 * step)
    return sk.result()


# --- Credits: the game looked back on. It opens as the story intro did (the
# piano alone, then that tune on a flute), turns to the final boss fanfare's
# hymn on the main motif, building from a lone trumpet to everyone, breaks
# into the map theme with the whole band, and closes on the story tune as a
# music box, which leads back to the flute.

CR_KEY = 2  # D major
CR_HYMN_CHORDS = ["C", "G/B", "F/A", "Dm7/G", "C/E", "F", "Fm|G", "C"]
CR_HYMN_LEAD = FF_TUNE + "C6:3 R:1"
CR_STORY_CELLO = "E4:4 D4:4 C4:3 D4:1 B3:4 A3:4 G3:4 F3:2 A3:2 B3:2 D4:2"


def credits_score():
    sections, basses = [], ["F", "F"]
    for chords, lead, kind in ((ST_A_CHORDS, ST_A_LEAD, "story"), (CR_HYMN_CHORDS, CR_HYMN_LEAD, "hymn"),
                               (A_CHORDS, A_LEAD, "map"), (A2_CHORDS, A2_LEAD, "map2"),
                               (ST_C_CHORDS, ST_C_LEAD, "close")):
        plain, under = st_split(chords)
        sections.append((plain, lead, kind))
        basses += under
    basses += basses[2:]  # the second pass
    sk = Sketch(CR_KEY, 2, "F", sections)
    sk.chords[1] = (4, 4, "Fm", "intro", 1, 2)  # as the story intro opens
    add = sk.add

    def level(kind, n):
        """How much of the band is in for the hymn: 0 the trumpet alone, 1 with strings, 2 everyone."""
        return 0 if n < 2 else 1 if n < 4 else 2

    for start, _, lead, kind in sk.sections:
        for b, d, m in line(lead, start)[0]:
            if kind == "story":
                add(b, d, "lead", m, 0.8)
            elif kind == "close":  # the music box, as in the story intro
                add(b, d, "musicbox", m, 0.8)
                add(b, d, "musicbox", m + 12, 0.25, 0.4)
            elif kind == "hymn":
                stage = level(kind, int(b - start) // 4)
                if stage == 0:
                    add(b, d, "trumpet", m, 0.7)
                elif stage == 1:
                    add(b, d, "trumpet", m, 0.85)
                    add(b, d, "violins", m, 0.5, -0.3)
                    add(b, d, "lead2", m + 12, 0.4, 0.3)
                else:  # the violins carry it, with the brass an octave under
                    add(b, d, "violins", m, 0.9, -0.3)
                    add(b, d, "lead2", m, 0.6, 0.3)
                    add(b, d, "trumpet", m - 12, 0.85)
                    add(b, d, "trumpet2", chord_tone_below(m, sk.chord_at(b)) - 12, 0.85)
            else:
                m -= 12  # the map tune is written an octave up
                add(b, d, "trumpet", m, 1.0)
                add(b, d, "lead2", m + 12, 0.6, 0.3)
                add(b, d, "mallet", m, 0.5, -0.3)
                if kind == "map2":
                    add(b, d, "trumpet2", third_below(m, sk.chord_at(b)), 0.8)
                    add(b, d, "violins", m, 0.7, -0.3)
                    add(b, d, "glock", m + 12, 0.2, 0.4)
        cello = {"story": (CR_STORY_CELLO, 0, 0.5), "hymn": (FF_CELLO, -4, 0.7), "close": (ST_C_CELLO, 0, 0.7)}.get(kind)
        if cello:
            for b, d, m in line(cello[0], start + cello[1])[0]:
                add(b, d, "cello", m, cello[2], -0.3)

    for i, ((beat, beats, name, kind, n, count), bass) in enumerate(zip(sk.chords, basses)):
        held = beats * 0.97
        if kind in ("map", "map2"):  # the band
            last = kind == "map2" and n == count - 1  # which stops on its last chord
            r = sk.root(name)
            sk.pad(beat, held, name, 0.6, 57)
            if last:
                add(beat, 2.0, "bass", r, 1.0)
                for m in sk.tones(name, 57, 2):
                    add(beat, 2.0, "piano", m, 0.9, 0.0)
                continue
            step = sk.approach(i, r + 7)
            riff = [(0, 1.4, r), (1.5, 0.45, r), (2, 0.9, r + 7), (3, 0.45, r + 12), (3.5, 0.45, step)] if beats == 4 else [(0, 0.9, r), (1.5, 0.45, step)]
            for k, d, m in riff:
                add(beat + k, d, "bass", m, 1.0 if k == 0 else 0.85)
            # Comping as in the map theme: electric piano on the offbeats, piano on the accents.
            comp = sk.tones(name, 57, 2)
            for k in range(int(beats)):
                for m in comp:
                    add(beat + k + 0.5, 0.3, "epiano", m, 0.9 if k % 2 else 0.6)
                    if k % 2:
                        add(beat + k + 0.5, 0.35, "piano", m + 12 if m < comp[1] else m, 0.6)
            t = sk.tones(name, 64, 2)
            for k in range(int(beats * 2)):
                add(beat + k * 0.5, 0.5, "guitar", t[(0, 1, 2, 1)[k % 4]], 0.6 if k % 4 == 0 else 0.45, (-0.3, 0.0, 0.3, 0.0)[k % 4])
            if kind == "map2":
                cycle = sk.tones(name, 67, 2)
                cycle += cycle[-2:0:-1]
                for k in range(int(beats * 2)):
                    add(beat + k * 0.5, 0.4, "marimba", cycle[k % len(cycle)], 0.6 if k % 2 == 0 else 0.45)
            continue

        stage = level(kind, n) if kind == "hymn" else 0
        loud = {"intro": 0.95, "hymn": (0.7, 0.75, 0.85)[stage], "close": 0.8}.get(kind, 0.7)
        sk.arpeggio(beat, beats, name, bass, loud, trail=kind == "close" and n == count - 1)
        if kind == "intro":  # the cello's fall from A to A flat
            add(beat, 3.9, "cello", midi("A3") - n, 0.5, -0.3)
            continue
        deep = sk.note(bass, 32)
        if kind == "hymn":
            add(beat, held, "bass", deep, (0.75, 0.9, 1.0)[stage])
            sk.pad(beat, held, name, (0.4, 0.55, 0.8)[stage], 57)
            if stage >= 1:  # the bass doubled an octave up, and low strings
                add(beat, held, "bass", deep + 12, 0.6 if stage == 1 else 0.85)
                add(beat, held, "strings", deep + 12, 0.5 if stage == 1 else 0.7, 0.35)
            if stage == 2 and n < count - 1:  # a harp running up two octaves of the chord and back
                harp = sk.tones(name, 60, 2)
                harp += [m + 12 for m in harp]
                for k in range(int(beats * 4)):
                    step = (0, 1, 2, 3, 4, 5, 4, 3, 2, 1, 0, 1, 2, 3, 4, 5)[k]
                    add(beat + k * 0.25, 0.5, "guitar", harp[step], 0.75 if k % 4 == 0 else 0.55, -0.4 + 0.16 * step)
            continue
        add(beat, held, "bass", deep, 0.65 if kind == "story" else 0.9)
        if kind == "close" or n >= 4:
            sk.pad(beat, held, name, 0.45 if kind == "close" else 0.35, 57)

    for t0, kind, n, count in sk.bars():
        if kind == "hymn" and n == count - 1:  # a roll into the band
            for j in range(8):
                add(t0 + 2 + j * 0.25, 0.25, "snare", 72, 0.3 + j * 0.09)
            add(t0 + 2, 0.5, "kick", 72, 0.8)
            add(t0 + 3, 0.5, "kick", 72, 0.9)
        if kind not in ("map", "map2"):
            continue
        if kind == "map2" and n == count - 1:  # one last hit, and the band is gone
            add(t0, 1, "kick", 72, 1.0)
            add(t0, 1, "snare", 72, 0.9)
            continue
        for k in range(8):
            add(t0 + k * 0.5, 0.25, "hat", 72, 0.6 if k % 2 == 0 else 0.4)
        add(t0, 0.5, "kick", 72, 1.0)
        add(t0 + 2, 0.5, "kick", 72, 0.9)
        if n % 2 == 1:
            add(t0 + 1.5, 0.5, "kick", 72, 0.6)
        if n == count - 1:  # a fill into the second half
            for k in (1, 2, 2.5, 3, 3.5):
                add(t0 + k, 0.5, "snare", 72, 0.6 + k / 10)
        else:
            add(t0 + 1, 0.5, "snare", 72, 0.9)
            add(t0 + 3, 0.5, "snare", 72, 0.9)
        for k, m in ((1.5, 58), (3, 58), (3.5, 53)):
            add(t0 + k, 0.25, "bongo", m, 0.55, 0.5 if m == 58 else 0.2)
    return sk.result()


# ------------------------------------------------------------------ death

# Plays once: a hit, the motif's climb turned over and tumbling down, a
# chromatic droop, and a low thud.
DE_KEY = 5  # D minor
DE_FALL = "R:1 A5:.5 G5:.5 E5:.5 C5:.5 B4:.5 Bb4:.5 A4:3"


def death_score():
    ev = []
    drums = {"kick", "snare", "hat", "bongo"}

    def add(beat, beats, inst, m, vel, pan=None):
        ev.append((beat, beats, inst, m if inst in drums else m + DE_KEY, vel, pan))

    # The hit: a diminished chord, everything at once.
    for k, m in enumerate(sorted(55 - DE_KEY + (t - 55 + DE_KEY) % 12 for t in chord("G#dim"))):
        add(0, 0.6, "piano", m, 1.0, 0.0)
        add(0, 0.6, "strings", m + 12, 0.9, -0.5 + 0.5 * k)
    add(0, 0.6, "trumpet", midi("D5") - 12, 0.9)
    add(0, 0.5, "kick", 72, 1.0)
    add(0, 0.5, "snare", 72, 1.0)
    notes, end = line(DE_FALL, 0)
    for b, d, m in notes:
        add(b, d, "steel", m - 12, 0.9)
        add(b, d, "lead2", m, 0.7, 0.3)
        add(b, d, "mallet", m - 12, 0.5, -0.3)
    # The thud under the last note.
    low = chord("Am")[0] - 24
    add(4, 3, "bass", low + 12, 1.0)
    add(4, 3, "cello", low + 12, 0.8)
    add(4, 0.5, "kick", 72, 1.0)
    add(4, 0.5, "bongo", 46, 0.9, -0.2)
    for k, m in enumerate(sorted(55 - DE_KEY + (t - 55 + DE_KEY) % 12 for t in chord("Am"))):
        add(4, 3, "strings", m, 0.6, -0.5 + 0.5 * k)
    return ev, end, 0


# ----------------------------------------------------------------- render

def swung(beat, swing, grid=1.0):
    """`swing`: where the middle of each `grid` beats lands (0.5 is straight).
    A grid of 1 swings the 8ths; 0.5 swings the 16ths and leaves 8ths straight."""
    cell = beat / grid
    whole = np.floor(cell)
    frac = cell - whole
    return (whole + (frac / 0.5 * swing if frac <= 0.5 else swing + (frac - 0.5) / 0.5 * (1 - swing))) * grid


def echo(signal, delay_s=0.064, feedback=0.42, volume=0.32):
    """SNES-style echo: a delay line with feedback through a soft lowpass FIR."""
    d = int(delay_s * RATE)
    buf = np.zeros(len(signal) + d)
    out = np.zeros(len(signal))
    for start in range(0, len(signal), d):
        end = min(start + d, len(signal))
        delayed = buf[start:end]
        smoothed = np.convolve(delayed, [0.25, 0.5, 0.25], mode="same")
        out[start:end] = smoothed
        buf[start + d:end + d] = signal[start:end] + smoothed * feedback
    return out * volume


def limit(mix, threshold):
    """A look-ahead peak limiter (both channels together): pulls the drum
    peaks down so the rest of the band can sit louder."""
    block = 64
    peaks = np.abs(mix).max(axis=1)
    count = len(peaks) // block + 1
    peaks = np.pad(peaks, (0, count * block - len(peaks))).reshape(count, block).max(axis=1)
    want = np.minimum(1.0, threshold / np.maximum(peaks, 1e-9))
    padded = np.pad(want, 3, constant_values=1.0)
    want = np.min([padded[k:k + count] for k in range(7)], axis=0)  # look ahead and hold
    gain = np.empty(count)
    g = 1.0
    for i in range(count):
        g = min(want[i], g + (1.0 - g) * 0.04)  # ~50 ms release
        gain[i] = g
    smooth = np.interp(np.arange(len(mix)) / block, np.arange(count) + 0.5, gain)
    return mix * smooth[:, None]


WET = {"musicbox", "upright", "mallet", "violins", "cello", "rag", "guitar", "lead", "lead2", "trumpet", "trumpet2", "steel", "steel2", "strings", "marimba", "glock", "piano", "epiano"}


def render(instruments, score, bpm, swing, grid=1.0, ceiling=0.7, echo_args=(), tail=0.0, only=None):
    """Stereo audio and the loop points in seconds. `ceiling`: how far the
    limiter pulls peaks down (1 = not at all). `echo_args`: the echo's delay
    in seconds, feedback and volume, if not the usual. `tail`: seconds to let
    a song that plays once ring out, fading at the end. `only`: just these parts,
    unlimited and unnormalized, for checking the balance."""
    events, intro_beats, body_beats = score()
    spb = 60.0 / bpm
    total_beats = intro_beats + 2 * body_beats
    length = int((total_beats * spb + 2) * RATE)
    dry = np.zeros((length, 2))
    wet = np.zeros((length, 2))
    for beat, beats, name, m, vel, pan in events:
        if only and name not in only:
            continue
        inst = instruments[name]
        t0 = swung(beat, swing, grid) * spb
        t1 = swung(beat + beats, swing, grid) * spb
        gate = 0.95 if name in ("strings", "violins", "cello", "bass") else 0.85
        seconds = max(0.02, (t1 - t0) * gate)
        audio = inst.render(freq(m), seconds, vel, inst.vibrato if beats >= 1 else 0.0)
        s = int(t0 * RATE)
        seg = audio[: max(0, length - s)]
        angle = ((inst.pan if pan is None else pan) + 1) * np.pi / 4
        stereo = seg[:, None] * np.array([np.cos(angle), np.sin(angle)])
        dry[s:s + len(seg)] += stereo
        if name in WET:
            wet[s:s + len(seg)] += stereo
    mix = dry + np.stack([echo(wet[:, 0], *echo_args), echo(wet[:, 1], *echo_args)], axis=1)
    intro_s = intro_beats * spb
    body_s = body_beats * spb
    end = int(round((intro_s + 2 * body_s + tail) * RATE))
    mix = mix[:end]
    if tail:
        fade = int(0.3 * RATE)
        mix[-fade:] *= np.linspace(1.0, 0.0, fade)[:, None]
    if not only:
        mix = limit(mix, ceiling * np.max(np.abs(mix)))
        mix *= 0.9 / np.max(np.abs(mix))
    return mix, intro_s + body_s, intro_s + 2 * body_s


def write_audio(audio, path):
    """.ogg (Vorbis) or .wav, by the path's extension."""
    pcm = (np.clip(audio, -1, 1) * 32767).astype("<i2").tobytes()
    codec = ["-c:a", "pcm_s16le"] if path.endswith(".wav") else ["-c:a", "libvorbis", "-q:a", "6"]
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "s16le", "-ar", str(RATE), "-ac", "2", "-i", "-",
                    *codec, path], input=pcm, check=True)


# Level themes get a faster "hurry" version; `hurry` is its tempo multiplier.
# `once`: a jingle that plays once, written to that path (relative to the
# output folder) instead of a looping .ogg.
SONGS = {
    "map": {"score": map_score, "bpm": 132, "swing": 0.62, "grid": 1.0, "hurry": None,
            "ceiling": 0.6},  # a small band, so limited a little harder to sit as loud
    "overworld": {"score": overworld_score, "bpm": 135, "swing": 2 / 3, "grid": 0.5, "hurry": 1.3},
    "athletic": {"score": athletic_score, "bpm": ATH_BPM, "swing": 0.5, "grid": 1.0, "hurry": 1.25},
    "underground": {"score": underground_score, "bpm": 112, "swing": 0.6, "grid": 0.5, "hurry": 1.25,
                    "echo": (0.17, 0.5, 0.45), "ceiling": 0.5},  # sparse, so limited harder to sit as loud
    "castle": {"score": castle_score, "bpm": 126, "swing": 0.5, "grid": 1.0, "hurry": 1.2, "echo": (0.15, 0.45, 0.35)},
    "ghost_house": {"score": ghost_house_score, "bpm": 80, "swing": 0.5, "grid": 1.0, "hurry": 1.25,
                    "echo": (0.2, 0.5, 0.4)},
    "boss": {"score": boss_score, "bpm": 126, "swing": 0.5, "grid": 1.0, "hurry": 1.25},
    "final_boss": {"score": final_boss_score, "bpm": 168, "swing": 0.5, "grid": 1.0, "hurry": 1.2},
    "title": {"score": title_score, "bpm": 120, "swing": 0.58, "grid": 1.0, "hurry": None},
    "intro": {"score": intro_score, "bpm": 76, "swing": 0.5, "grid": 1.0, "hurry": None, "echo": (0.197, 0.5, 0.4), "ceiling": 0.6},  # the echo a 16th behind
    "credits": {"score": credits_score, "bpm": 104, "swing": 0.56, "grid": 1.0, "hurry": None, "echo": (0.144, 0.45, 0.35), "ceiling": 0.6},
    "level_clear": {"score": level_clear_score, "bpm": 150, "swing": 0.5, "grid": 1.0, "hurry": None,
                    "once": "../sounds/level-clear.wav"},
    "death": {"score": death_score, "bpm": 150, "swing": 0.5, "grid": 1.0, "hurry": None,
              "once": "../sounds/death.wav"},
    "final_boss_fanfare": {"score": final_boss_fanfare_score, "bpm": 126, "swing": 0.5, "grid": 1.0, "hurry": None,
                           "once": "../sounds/final-boss-fanfare.wav"},
}


# Instruments from other SPC dumps, in folders beside the main one: the file,
# the sample's number, its fundamental at 32 kHz (measured from its loop; the
# music box is stored a quarter-tone sharp), its envelope, and how loud.
BORROWED = {
    "musicbox": ("original_songs_yi/102 Story Music Box.spc", 9, 32000 * 10 / 608, (0xFF, 0xEF, 0), 0.32),
    "upright": ("original_songs_yi/113 Athletic.spc", 19, 400.0, (0xFE, 0xF3, 0), 0.12),  # a bright, short piano
}


def load_instruments(spc):
    ram, dsp = load_spc(spc)
    directory = dsp[0x5D] * 0x100

    def sample(srcn):
        start, loop = struct.unpack_from("<HH", ram, directory + srcn * 4)
        return decode_brr(ram, start, loop)

    # Envelopes from the driver's instrument table at $5F46 (5 bytes each:
    # sample, ADSR1, ADSR2, GAIN, tuning); f0 is each sample's measured
    # fundamental at the native 32 kHz rate.
    table = {}
    for k in range(20):
        srcn, a1, a2, gain, _ = ram[0x5F46 + 5 * k: 0x5F46 + 5 * k + 5]
        table.setdefault(srcn, (a1, a2, gain))

    def make(srcn, f0, gain=1.0, adsr=None, pan=0.0, vibrato=0.0):
        pcm, loop = sample(srcn)
        return Instrument(pcm, loop, f0, adsr or table[srcn], gain, pan, vibrato)

    # Drums ignore the table's envelope, and play at their recorded pitch:
    # midi 72 is "as sampled".
    drum = (0x00, 0x00, 0x7F)
    instruments = {
        "lead": make(0, 666.67, 0.45, vibrato=14),                    # flute
        "lead2": make(0, 666.67, 0.30, pan=0.35, vibrato=10),         # flute, harmony
        "trumpet": make(8, 666.67, 0.62, vibrato=12),                 # trumpet
        "trumpet2": make(8, 666.67, 0.30, pan=0.35, vibrato=8),       # trumpet, harmony
        "guitar": make(7, 285.6, 0.17),                               # steel guitar
        "glock": make(2, 666.67, 0.32, pan=0.5),                      # glockenspiel
        "marimba": make(3, 666.67, 0.44, pan=-0.4),                   # marimba
        "steel": make(9, 666.67, 0.46),                               # steel drum
        "steel2": make(9, 666.67, 0.32, pan=0.35),                    # steel drum, harmony
        "strings": make(1, 666.67, 0.36, (0xFA, 0x6A, 0)),            # strings
        "violins": make(1, 666.67, 0.50, (0xFA, 0x6A, 0), vibrato=8), # strings, carrying a tune
        "cello": make(4, 666.67, 0.27, vibrato=6),                    # cello
        "mallet": make(3, 666.67, 0.80),                              # marimba, carrying a tune
        "dist": make(17, 200.0, 0.21),                                # distorted guitar
        "piano": make(10, 753.9, 0.34, pan=-0.3),                     # piano
        "rag": make(10, 753.9, 0.43),                                 # piano, right hand
        "epiano": make(12, 666.67, 0.32, pan=0.3),                    # electric piano
        "bass": make(5, 66.667, 0.45),                                # bass
        "kick": make(15, freq(72), 0.60, drum),
        "snare": make(11, freq(72), 0.40, drum, pan=0.1),
        "hat": make(6, freq(72), 0.30, drum, pan=-0.25),
        "bongo": make(16, 193.1, 0.35, drum),
    }
    for name, (path, srcn, f0, adsr, gain) in BORROWED.items():
        other_ram, other_dsp = load_spc(os.path.join(os.path.dirname(os.path.abspath(spc)), path))
        start, loop = struct.unpack_from("<HH", other_ram, other_dsp[0x5D] * 0x100 + srcn * 4)
        instruments[name] = Instrument(*decode_brr(other_ram, start, loop), f0, adsr, gain)
    return instruments


def main():
    spc, out_dir = sys.argv[1], sys.argv[2]
    os.makedirs(out_dir, exist_ok=True)
    instruments = load_instruments(spc)
    wanted = sys.argv[3:]  # song names; all of them if none are given
    for name, song in SONGS.items():
        if wanted and name not in wanted:
            continue
        if song.get("once"):
            audio, _, _ = render(instruments, song["score"], song["bpm"], song["swing"], song["grid"],
                                 song.get("ceiling", 0.7), song.get("echo", ()), tail=0.5)
            path = os.path.normpath(os.path.join(out_dir, song["once"]))
            # Sounds play at full volume and music at 90%, so bring it down
            # to sit where the music it replaces did.
            write_audio(audio * 0.75, path)
            print(f"{name}: plays once, {len(audio) / RATE:.2f}s -> {path}")
            continue
        versions = [("", song["bpm"])]
        if song["hurry"]:
            versions.append(("_hurry", song["bpm"] * song["hurry"]))
        for suffix, bpm in versions:
            audio, loop_start, loop_end = render(instruments, song["score"], bpm, song["swing"], song["grid"], song.get("ceiling", 0.7), song.get("echo", ()))
            write_audio(audio, os.path.join(out_dir, f"{name}{suffix}.ogg"))
            print(f"{name}{suffix}: loop [{loop_start:.6f}, {loop_end:.6f}]  {len(audio) / RATE:.2f}s")


if __name__ == "__main__":
    main()
