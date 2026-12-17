"""Three eight-bar overworld tests. Run python3 -B grooves.py in this folder."""
from pathlib import Path
import subprocess
import sys

import numpy as np

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from studio import RATE, Song, drum, midi


def pocket():
    s = Song("A - Pocket Change", 8, 112, swing=.16, delay=3, wet=.18)
    # G9. The backbeat lands in the hole between the octave pop and the slide.
    riff = "!G1- . G2 . D2 F2- ~G2-- . D2 . F2 F#2"
    answer = "G1- . !G2 . D2 F2- . G2 . Bb2- A2 G2 ."
    s.line(0, "snap", " | ".join([
        riff, answer, riff, "G1- . G2 . D2 F2- . C#2- D2- . E2 F2",
        "!C2- . C3 . G2 Bb2- ~C3-- . G2 . Bb2 B2",
        "C2- . !C3 . Bb2 G2- . E2 . G2- F#2 F2 .",
        riff, "G1- . G2 . D2 F2- !G2 . . D2 Eb2 E2 F2 F#2",
    ]), .82, gate=.81, send=.055)
    s.line(0, "bass", """
    .. G2', . .... ... D2', .... | .. G2', . .... ... . .... |
    .. G2', . .... ... D2', .... | .. G2', . .... .... .... |
    .. C3', . .... ... G2', .... | .. C3', . .... .... .... |
    .. G2', . .... ... D2', .... | .. G2', . .... .... ....""", .37, send=.05)
    for b in range(8):
        c = "Bb3 D4 E4 A4" if b in (4,5) else "B3 E4 F4 A4"
        if b in (3,7):
            c = "C4 E4 F#4 A4"
        for t in ([3,6,11] if b%2==0 else [3,8,14] if b!=7 else [3,8]):
            s.chord(b,t,"epiano",c,1.28 if t!=8 else 1.92,.16,-.29,.37,.041)
        for t in ([1.95,9.96,13.03] if b%2==0 else [1.96,6.04,9.95]):
            s.chord(b,t,"pluck",c,.62,.115,.39,.26,.028)
        s.kit(b,"kick",["X..o ..x. X... ..o.", "X... .x.. .X.. x...", "X..o ..x. X... .o..", "X... ..o. .X.x ...."][b%4],.96)
        s.kit(b,"snare",".... X..+ ...+ X..." if b%2==0 else "..+. X... ..+. X..+",.79,.03)
        # Offset the doubled backbeat by a few milliseconds.
        for t in (4,12):
            if b!=7 or t==4:
                s.put(b*16+t+.067,drum("clap",b%5),.44,.22,.27)
        s.kit(b,"hat","o.o+ .xX. o.x+ .oX+" if b%2==0 else "o+x. .oX+ o.x. .+x.",.35,-.28)
        if b%2:
            s.kit(b,"open",".... .... .... ..X.",.32,.27)
        if b in (3,7):
            s.kit(b,"tom",".... .... ..x. .o..",.51,.35)
            s.kit(b,"low",".... .... .... ..xx",.52,-.35)
    s.line(1,"horn",".... .... !B4- . D5- . G4-",.40,.2,.74)
    s.line(2,"solo","... ~B4-- . D5- . A4-- . G4- | .... . E4 G4 A4 ~B4-- . A4- ..",.41,-.12,.88)
    s.line(4,"solo","... ~E5-- . G5- . D5-- . C5- | .... . G4 Bb4 C5 ~D5-- . C5- ..",.41,-.12,.88)
    s.line(6,"horn",".... . B4' D5' . ~G5-- . .. F5- | E5- . D5 . B4 D5- !A4- . . ....",.45,.2,.78)
    s.line(6,"keys",".... . G4' B4' . D5-- . .. D5- | C5- . B4 . G4 B4- !F#4- . . ....",.30,-.22,.78)
    return s


def roller():
    s = Song("B - Roller Rink", 8, 126, swing=.035, delay=3, wet=.14)
    # Octave jumps lead into the next chord early. Straight kick under the syncopation.
    changes = [
        ("B1", "A3 C#4 D4 F#4", "B1- B2 . . B1 !B2- F#2 . B2 . A2 F#2 D2 E2"),
        ("E2", "G#3 B3 D4 F#4", "E2- E3 . . E2 !E3- B2 . D3- C#3 . B2 A1"),
        ("A1", "G#3 B3 C#4 E4", "A1- A2 . . A1 !A2- E2 . A2 . C#3 B2 A2 F#1"),
        ("F#1", "A3 C#4 E4 G#4", "F#1- F#2 . . F#1 !F#2- C#2 . E2 F#2 A2 C#3 A2 B1"),
        ("B1", "A3 C#4 D4 F#4", "B1- B2 . . B1 !B2- F#2 . B2 . A2 F#2 D2 E2"),
        ("E2", "G#3 B3 D4 F#4", "E2- E3 . . E2 !E3- B2 . D3- C#3 . B2 D2"),
        ("D2", "A3 C#4 D4 F#4", "D2- D3 . . D2 !D3- A2 . C#3- A2 . G2 F#1"),
        ("F#1", "A#3 C#4 E4 G#4", "F#1- F#2 . . F#1 !F#2- . E2- . C#2 D2 E2 A#1"),
    ]
    for b,(root,keys,bass) in enumerate(changes):
        s.line(b,"snap",bass,.77,gate=.79,send=.065)
        for t in (2,6):
            s.note(b,t,"pluck",midi(root)+24,.78,.25,.18,.25)
        for t in ([2,7,10,14] if b%2==0 else [2,6,11]):
            s.chord(b,t,"keys",keys,1.24,.158,-.35,.40,.045)
        for t in ([3,5,9,13] if b%2==0 else [3,5,10,14]):
            s.chord(b,t,"pluck",keys,.65,.115,.42,.32,.033)
        s.kit(b,"kick","X... X... X... X..." if b!=7 else "X... X... .X.. ..x.",.93)
        s.kit(b,"clap",".... X... .... X...",.63,.17)
        s.kit(b,"snare",".... X... ...+ X..+" if b%2 else ".... X... .... X...",.67,-.09)
        s.kit(b,"hat","o+.. o+.. o+.. o+..",.31,-.32)
        s.kit(b,"open","..x. ..X. ..x. ..X.",.38,-.24)
        s.kit(b,"shake",".o.x .o.x .o.x .o.x",.29,.41)
        if b%4==3:
            s.kit(b,"snare",".... .... .o.x ..xX",.57,.15)
    s.line(0,"strings","""
    .... .... .. F#5- E5- D5- | ~B4---- . .... .. G#4- B4- |
    C#5-- . . E5-- .... .. B4- | ~A4---- . .... .. C#5- E5- |
    F#5- . D5- . B4- . F#5-- E5- D5- | ~B4---- . .... .. G#4- B4- |
    A4-- . . D5-- F#5- . E5- . D5- | C#5----- .. A#4--- ....""",.42,.04,.96)
    s.line(2,"steel","C#5- . E5- . C#5- . B4 . A4- ... | .... . C#5- A4- . F#4- ....",.33,.28)
    s.line(4,"steel","D5- . B4- . F#4- . D5-- C#5- B4- | G#4---- . .... .... ..",.32,.23)
    s.line(6,"horn",".... .... !D5- . A4- . F#4- | ~E4-- . . F#4- . !A#4--- ....",.37,-.22)
    return s


def brakes():
    s = Song("C - No Brakes", 8, 101, swing=.23, delay=3, wet=.11)
    # Bass and low piano hit the same short accents. Leave a beat of air before the restart.
    hook = "!A1-- . . E2 . G2 ~A2- . C3- B2 G2 ."
    bars = [
        (hook, "G3 C4 E4 B4", (0,7,11)),
        ("A1- . A2 . . C3 . D3- . A1- . G1 G#1", "F#3 C4 E4 A4", (3,6,8)),
        (hook, "G3 C4 E4 B4", (0,7,11)),
        ("A1- . A2 . C3 . D3 !E3-- . ....", "G3 C4 D4 A4", (3,5,7,8)),
        ("!D2-- . . A2 . C3 ~D3- . F3- E3 C3 .", "A3 C4 E4 F4", (0,7,11)),
        ("D2- . D3 . . F3 . G3- . D2- . C2 B1", "G3 B3 D4 F4", (3,6,8)),
        ("A1-- . . E2 . G2 !A2- . G2 F#2 F2 E2 C2", "G3 C4 E4 B4", (0,7,11)),
        ("!E2- . B2 . D3 . E3- . .. E2 . G2 G#2", "G#3 D4 F4 B4", (0,3,5,7)),
    ]
    for b,(bass,chord,hits) in enumerate(bars):
        s.line(b,"snap",bass,.82,gate=.89,send=.05)
        s.line(b,"keys",bass,.245,-.10,.47,.14,shift=12)
        for t in hits:
            s.chord(b,t,"epiano",chord,1.08 if t else 2.6,.155,.31,.36)
        s.kit(b,"kick",["X... .o.x X..x ....","X..o ..x. X..X ..o.","X... .x.. X..x .o..","X..x .x.x X... ...."][b%4],1.01)
        s.kit(b,"snare",".... X..+ ..o. X..+" if b%2==0 else ".... X... .+.+ X..." if b!=3 else ".... X... X... ....",.79,-.04)
        s.kit(b,"clap",".... X... .... X..." if b!=3 else ".... X... X... ....",.52,.27)
        s.kit(b,"hat","X.ox .oX. o.+x .xox" if b!=3 else "X.o. .oX. .... ....",.39,-.36)
        if b in (1,5,7):
            s.kit(b,"open","..x. .... ..X. ....",.39,.3)
            s.kit(b,"rim",".... ...o .... .x..",.49,.36)
        if b==7:
            s.kit(b,"low",".... .... .... .oxX",.47,-.3)
    s.line(1,"horn","... A4 . . C5 . ~D5-- . ....",.43,.16,.73)
    s.line(3,"horn","... A4 . C5 . D5 !E5-- . ....",.47,.16,.73)
    s.line(4,"solo","""
    ~F5--- . D5 . C5 A4- . C5- D5 C5 . |
    ... B4 . . D5 . ~G5-- . . F5 D5 B4 |
    ~E5-- . . C5 . A4 C5- . A4 G4 F#4 E4 C4 |
    !B3- . E4 . G#4 . ~B4- . .... ..""",.43,-.13,.84)
    return s


TESTS = [(pocket, "A_pocket_change"), (roller, "B_roller_rink"), (brakes, "C_no_brakes")]

if __name__ == "__main__":
    for score, filename in TESTS:
        score().export("grooves/"+filename)
    # A few milliseconds of fade at each cut in the preview only.
    reel = []
    for _, name in TESTS:
        raw = subprocess.check_output(["ffmpeg", "-v", "error", "-i", str(HERE/(name+".ogg")),
                                       "-f", "f32le", "-"])
        clip = np.frombuffer(raw, "<f4").reshape(-1, 2).copy()
        ramp = np.linspace(0, 1, 160)[:, None]
        clip[:160] *= ramp
        clip[-160:] *= ramp[::-1]
        reel.append(clip.tobytes())
    subprocess.run(["ffmpeg", "-y", "-v", "error", "-f", "f32le", "-ar", str(RATE),
                    "-ac", "2", "-i", "-", "-c:a", "libvorbis", "-q:a", "6",
                    "-metadata", "title=Overworld grooves - A B C", str(HERE/"ABC.ogg")],
                   input=b"".join(reel), check=True)
