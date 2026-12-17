"""Small stereo loop renderer. Time is measured in each score's grid units."""
import functools
import math
from pathlib import Path
import re
import struct
import subprocess
import sys

import numpy as np

HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE.parent / "music"))
from compose import load_spc, decode_brr

RATE = 32000
TAU = 2 * np.pi
BANK = "original_songs/11a Overworld.spc"
ATHLETIC = "original_songs_yi/113 Athletic.spc"
GARDEN = "original_songs_yi/107 Flower Garden.spc"
CAVE = "original_songs_yi/109 Underground.spc"
BOX = "original_songs_yi/102 Story Music Box.spc"
CYMBAL = "original_songs_yi/123 Bowser.spc"

# Every patch points at a BRR sample in one of the supplied SPC dumps.
# Pitched instruments: file, sample slot, tuning in Hz, gain, then
# attack, release, sustain level, decay (seconds), vibrato (cents).
PATCHES = {
    "flute":   (BANK, 0, 32000/48, 1.85, .010, .025, .79, .09, 20),
    "horn":    (BANK, 8, 32000/48, 2.30, .018, .022, .65, .11, 17),
    "pluck":   (BANK, 7, 32000/112, 1.94, .003, .027, .08, .14, 7),
    "strings": (BANK, 1, 32000/48, 2.32, .065, .100, .80, .28, 9),
    "keys":    (ATHLETIC, 19, 400, 1.60, .002, .040, .06, .105, 0),
    "box":     (BOX, 9, 320000/608, 1.9, .002, .105, .06, .27, 0),
    "reed":    (CAVE, 26, 32000/56, 2.78, .008, .025, .72, .09, 17),
    "bass":    (BANK, 5, 32000/480, 2.45, .004, .023, .56, .18, 0),
    "snap":    (BANK, 5, 32000/480, 2.83, .002, .019, .48, .10, 0),
    "lowbrass":(ATHLETIC, 8, 100, 1.92, .016, .032, .52, .13, 6),
    "steel":   (BANK, 9, 32000/48, 1.85, .002, .080, .04, .25, 4),
    "epiano":  (BANK, 12, 32000/48, 1.96, .004, .067, .18, .27, 6),
    "marimba": (BANK, 3, 32000/24, 3.84, .003, .055, .02, .095, 0),
    "solo":    (ATHLETIC, 24, 32000/48, 2.18, .004, .023, .72, .10, 22),
    "guitar":  (BANK, 17, 200, 1.54, .005, .025, .67, .09, 9),
    "bow":     (BANK, 4, 32000/48, 1.52, .008, .030, .77, .15, 18),
}

# Drums: file, slot, playback speed relative to 32 kHz, gain.
DRUMS = {
    "kick":  (GARDEN, 24, .62, 1.55),
    "snare": (BANK, 11, .81, 2.05),
    "hat":   (GARDEN, 25, .71, 2.06),
    "open":  (GARDEN, 26, .59, 2.10),
    "crash": (CYMBAL, 25, .70, 1.92),
    "shake": (ATHLETIC, 12, .79, 1.95),
    "rim":   (BANK, 16, 1.56, 1.40),
    "tom":   (BANK, 16, .83, 1.78),
    "low":   (BANK, 16, .56, 1.80),
    "clap":  (ATHLETIC, 2, 1.27, 1.78),
}


@functools.cache
def sample(path, number):
    ram, dsp = load_spc(HERE.parent / path)
    entry = 256*dsp[0x5D] + 4*number
    return decode_brr(ram, *struct.unpack_from("<HH", ram, entry))


@functools.cache
def patch(name):
    path, number = PATCHES[name][:2]
    pcm, loop = sample(path, number)
    assert loop is not None
    pcm = np.convolve(pcm, [.18, .64, .18], mode="same")
    pcm -= np.mean(pcm[loop:])
    return np.r_[pcm, pcm[loop]], loop


def midi(name):
    if isinstance(name, int):
        return name
    letter, sign, octave = re.fullmatch(r"([A-G])([b#]?)([0-9])", name).groups()
    return 12*(int(octave)+1) + "C D EF G A B".index(letter) + {"":0, "b":-1, "#":1}[sign]


@functools.lru_cache(maxsize=1536)
def tone(voice, pitch, length, scoop):
    tuning, gain, attack, release, sustain, decay, vib = PATCHES[voice][2:]
    t = np.arange(length + int(6*release*RATE))/RATE
    env = np.minimum(t/attack, 1) * (sustain + (1-sustain)*np.exp(-t/decay))
    env *= np.exp(-np.maximum(t-length/RATE, 0)/release)
    cents = vib*np.sin(TAU*5.8*t)*np.clip((t-.11)/.17, 0, 1)
    cents += scoop*100*np.maximum(1-t/.078, 0)**2
    if voice in ("bass", "snap"):
        cents += (165 if voice=="snap" else 65)*np.exp(-t/.010)
    hz = 440 * 2**((pitch-69+cents/100)/12)
    wave, loop = patch(voice)
    pos = np.cumsum(hz)/tuning
    pos = np.where(pos < loop, pos, loop + (pos-loop) % (len(wave)-1-loop))
    return (gain*np.interp(pos, np.arange(len(wave)), wave)*env).astype("f")


@functools.cache
def drum(voice, variation):
    path, number, speed, gain = DRUMS[voice]
    wave, loop = sample(path, number)
    assert loop is None
    pos = np.arange(0, len(wave)-1, speed*(1+.006*(variation-2)))
    fade = np.minimum(1, np.arange(len(pos))[::-1]/(RATE*.006))
    return gain*fade*np.interp(pos, np.arange(len(wave)), wave)


class Song:
    def __init__(self, title, bars, bpm, steps=16, beat=4, swing=0, delay=3, wet=.18):
        self.title, self.steps, self.bars = title, steps, bars
        self.unit = RATE*60/bpm/beat
        self.swing, self.delay, self.wet = swing, delay, wet
        self.size = round(self.unit*steps*bars)
        self.dry = np.zeros((self.size, 2))
        self.send = np.zeros_like(self.dry)

    def clock(self, step):
        return round(self.unit*(step+self.swing*(1-abs(step%2-1))))

    def put(self, when, wave, amp, pan, send):
        start = self.clock(when) % self.size
        a = math.pi/4*(pan+1)
        sound = wave[:,None]*np.array([amp*math.cos(a), amp*math.sin(a)])
        # Wrap releases into the downbeat, including the effects send.
        count = min(len(sound), self.size-start)
        for buf, level in ((self.dry, 1), (self.send, send)):
            if level:
                buf[start:start+count] += level*sound[:count]
                buf[:len(sound)-count] += level*sound[count:]

    def note(self, bar, at, voice, key, dur, vol, pan=0, send=.5, bend=0):
        pos = bar*self.steps + at
        samples = self.clock(pos+dur)-self.clock(pos)
        self.put(pos, tone(voice, midi(key), samples, bend), vol, pan, send)

    def line(self, bar, voice, music, vol, pan=0, gate=.87, send=.6, shift=0):
        for j, measure in enumerate(music.split("|")):
            pos = 0
            for token in measure.split():
                if token.startswith("."):
                    assert set(token)=={"."}
                    pos += len(token)
                    continue
                length = 1+token.count("-")
                name = token.strip("!~^,'-")
                accent = 1.16 if "!" in token else .68 if "," in token else 1
                hold = .48 if "'" in token else gate
                bend = -2 if "~" in token else 2 if "^" in token else 0
                self.note(bar+j, pos, voice, midi(name)+shift, length*hold, vol*accent, pan, send, bend)
                pos += length
            if pos != self.steps:
                raise ValueError(f"{self.title}, bar {bar+j+1} {voice}, got {pos}: {measure}")

    def chord(self, bar, at, voice, names, dur, vol, pan=0, send=.5, spread=.0):
        for i, key in enumerate(names.split()):
            self.note(bar, at+i*spread, voice, key, dur, vol, pan+.11*(i-1), send)

    def kit(self, bar, voice, rhythm, vol, pan=0):
        pattern = rhythm.replace(" ", "")
        if len(pattern) != self.steps:
            raise ValueError((bar, voice, pattern))
        for i, hit in enumerate(pattern):
            if hit != ".":
                level = {"X":1, "x":.77, "o":.54, "+":.34}[hit]
                self.put(bar*self.steps+i, drum(voice, (i+bar)%5), vol*level, pan,
                         .07 if voice=="kick" else .32)

    def mix(self):
        out = self.dry.copy()
        # Circular stereo taps. Darken each repeat, alternate left and right.
        echo = self.send.copy()
        for i in range(1, 6):
            echo = (np.roll(echo, 1, 0)+2*echo+np.roll(echo, -1, 0))*.25
            out += self.wet*.46**(i-1)*np.roll(echo[:, ::-1 if i%2 else 1], round(self.delay*self.unit*i), 0)
        for ms, gain in [(23,.10), (37,.084), (51,.064), (67,.045), (79,.037)]:
            for c in range(2):
                out[:,c] += gain*np.roll(echo[:,1-c], round(RATE*(ms+3*c)/1000))
        out -= out.mean(axis=0)
        return np.tanh(out*.64)

    def export(self, name):
        mix = self.mix()
        # Match integrated loudness, keeping headroom for the Vorbis encoder.
        raw = ["ffmpeg", "-hide_banner", "-f", "f32le", "-ar", str(RATE), "-ac", "2", "-i", "-"]
        measure = subprocess.run(raw+["-af", "ebur128", "-f", "null", "-"],
                                 input=mix.astype("<f4").tobytes(), stderr=subprocess.PIPE, check=True)
        lufs = float(re.findall(r"I:\s+(-?[\d.]+) LUFS", measure.stderr.decode())[-1])
        scale = min(.84/np.abs(mix).max(), 10**((-16-lufs)/20))
        subprocess.run(raw+["-loglevel", "error", "-c:a", "libvorbis", "-q:a", "6",
                            "-metadata", f"title={self.title}", "-y", str(HERE/(name+".ogg"))],
                       input=(mix*scale).astype("<f4").tobytes(), check=True)
        print(f"{self.title}   {self.size/RATE:.3f}s   {lufs+20*np.log10(scale):.1f} LUFS")
