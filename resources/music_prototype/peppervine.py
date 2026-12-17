"""Render Peppervine Hop. Use --tight or --brisk for the alternate arrangements."""
from pathlib import Path
import sys
import tempfile
import zipfile

sys.dont_write_bytecode = True
from studio import DRUMS, HERE, PATCHES, Song, drum, midi


def instruments(folder):
    # Only the instrument banks are read. Both archives stay in place.
    for title in ("floralfrolic", "junglejam"):
        with zipfile.ZipFile(HERE.parent / (title+".zip")) as archive:
            (folder/(title+".spc")).write_bytes(archive.read(title+".spc"))
    f = folder / "floralfrolic.spc"
    j = folder / "junglejam.spc"
    PATCHES.update({
        "xylo": (f, 3, 500, 1.47, .001, .026, .015, .085, 0),
        "harp": (f, 27, 32000/48, 1.56, .009, .016, .87, .16, 19),
        "pipes": (j, 25, 1000, 1.01, .004, .015, .84, .16, 11),
        "organ": (j, 26, 32000/56, 2.67, .005, .018, .84, .18, 16),
        "chop": (f, 19, 400, 1.47, .002, .012, .06, .065, 0),
        "jump": (j, 4, 200, 1.69, .002, .011, .60, .112, 0),
        "whistle": (f, 16, 32000/48, 1.30, .005, .018, .82, .18, 13),
    })
    DRUMS.update({
        "seeds": (j, 24, .95, 1.65),
        "thump": (f, 25, .68, 1.71),
        "pop": (f, 17, .92, 2.09),
        "bong": (j, 2, .88, 1.62),
        "tap": (j, 2, 1.31, 1.40),
        "tok": (j, 2, 2.45, 1.35),
    })


class Hop(Song):
    def clock(self, step):
        # Swing eighths in the outer sections. Keep the downbeats fixed so
        # straight eighths in the percussion break land at the same tempo.
        if not 16 <= step//16 < 32:
            step += (2-abs(step%4-2))/3
        return round(step*self.unit)

    def shaker(self, bar, pattern):
        # Dead center, no stereo effects send. Tiny changes in speed per stroke.
        for k, strength in enumerate(pattern):
            if strength != ".":
                self.put(bar*16+2*k, drum("seeds", (k+bar)%5),
                         int(strength)*.034, 0, 0)

    def pips(self, bar, tune, gain, pan, shift=0):
        # A quiet rearticulation tucks in behind each short pan flute note.
        for i, phrase in enumerate(tune.split("|")):
            notes = phrase.split()
            assert len(notes)==8
            for k, name in enumerate(notes):
                if name==".":
                    continue
                pitch = midi(name.strip("!"))+shift
                amp = gain*(1.18 if "!" in name else 1)
                self.note(bar+i, k*2, "pipes", pitch, .89, amp, pan, .36)
                self.note(bar+i, k*2+1.45, "pipes", pitch, .39, amp*.27, pan, .16)


class TightHop(Hop):
    swing_depth = .16

    def clock(self, step):
        # The middle section stays straight in both revisions.
        if not 16 <= step//16 < 32:
            step += (2-abs(step%4-2))*self.swing_depth
        return round(step*self.unit)

    def pips(self, bar, tune, gain, pan, shift=0):
        # One clean attack per note in the pan flute duet.
        for i, phrase in enumerate(tune.split("|")):
            notes = phrase.split()
            assert len(notes)==8
            for k, name in enumerate(notes):
                if name!=".":
                    amp = gain*(1.18 if "!" in name else 1)
                    self.note(bar+i, k*2, "pipes", midi(name.strip("!"))+shift,
                              1.09, amp, pan, .25)


def brisk_bar(s, b, first, second, cells, reply):
    # The octave and the chord hit together on the "and" of one.
    # Keep the original turnaround notes at the end of each phrase.
    pickups = {
        "A":   "!A1- A2- . E2' F#2-",
        "D7":  "!D2- D3- . A2' C3-",
        "Bm":  "!B1- B2- . F#2' A2-",
        "C#m": "!C#2- C#3- . G#2' B2-",
        "D":   "!D2- D3- A2- . D2'",
        "G":   "!G1- G2- D2- . G1'",
        "E":   "!E2- E3- B2- . E2'",
    }
    if b%8 in (2, 4):
        # Drop out on beat two so the short snare has room.
        pickups["A"] = "!A1- A2- .. E2-"
        pickups["D"] = "!D2- D3- .. A2-"
    if b%8 == 7:
        reply = {15:"E2- B2- B1- C#2-", 23:"E2- B2- C#3- E2-",
                 31:"E2- E3- B2- G#2-"}.get(b,"E2- E3- F#2- G#2-")
    line = pickups[first]+" "+reply
    s.line(b,"jump",line,.47,gate=.69,send=.02)
    s.line(b,"snap",line,.39,gate=.70,send=.02)
    # Double a bass pickup with the kick, always on a shared eighth.
    kicks = ("X... .... X... ....", "X... .... X.x. ....",
             "X... ..x. X... ....", "X... .... X... ..o.")
    pattern = 0 if 16<=b<32 and b%4==1 else b%4
    s.kit(b,"thump",kicks[pattern],.89)
    s.kit(b,"pop",".... X... .... X...",.73)
    s.shaker(b,"46564656")
    for t,key in ((0,first),(8,second)):
        chord = cells[key][0]
        s.chord(b,t+2,"chop",chord,1.12,.205,-.11,.16)
        if b%4!=3 or t==0:
            s.chord(b,t+6,"chop",chord,1.02,.158,.10,.14)
    if 16<=b<32:
        s.kit(b,"tok","X... ..x. .... x..." if b%2==0 else ".... X... x... ....",.32,.07)
        s.kit(b,"bong",".... x... ..x. ...." if b%2==0 else "..x. .... ..x. ....",.40,-.08)
    if b%8==7:
        s.kit(b,"tap",".... .... ..x. ....",.40,.08)
        s.kit(b,"bong",".... .... .... ..X.",.46,-.08)
    if b in (0,8,16,24,32):
        s.kit(b,"crash","x... .... .... ....",.27,.11)


def tight_rhythm(s, brisk=False):
    # Two full beats of bass per cell. Every new cell starts on the kick.
    # Keep the octave jump and give the snare a little space to ring.
    cells = {
        "A":   ("A3 C#4 E4",  "A1--- A2' . E2-"),
        "D7":  ("A3 C4 F#4",  "D2--- D3' . A2-"),
        "Bm":  ("B3 D4 F#4",  "B1--- B2' . F#2-"),
        "E":   ("G#3 B3 E4",  "E2--- B2' . G#2-"),
        "C#m": ("G#3 C#4 E4", "C#2--- G#2- C#3-"),
        "F#":  ("A#3 C#4 F#4","F#1--- F#2' . A#2-"),
        "D":   ("A3 D4 F#4",  "D2-- . A2- D3-"),
        "G":   ("G3 B3 D4",   "G1-- . D2- G2-"),
    }
    # Each response keeps the third beat clear and walks to the next root.
    outside = [
        ("A",   "A",  "F#2- A2' . E2- C#2-"),
        ("D7",  "D7", "C3- A2' . F#2- G#1-"),
        ("A",   "A",  "F#2- A2' . G#2- A2-"),
        ("Bm",  "E",  "E2-- . B2- G#2-"),
        ("A",   "A",  "F#2- A2' . E2- C#2-"),
        ("D7",  "D7", "C3- A2' . F#2- C2-"),
        ("C#m", "F#", "F#1-- . F#2- A#2-"),
        ("Bm",  "E",  "E2--- E2- G#2-"),
    ]
    inside = [
        ("D",   "D",  "C#3- A2- F#2- D2-"),
        ("G",   "G",  "B2-- . D3- G#2-"),
        ("A",   "A",  "F#2- E2- C#2- B1-"),
        ("E",   "E",  "E2-- . B2- E2-"),
        ("D",   "D",  "C#3- A2- F#2- D2-"),
        ("G",   "G",  "B2-- . A2- C3-"),
        ("C#m", "F#", "F#1-- . F#2- A#2-"),
        ("Bm",  "E",  "E2--- B2- G#2-"),
    ]
    for b,(first,second,reply) in enumerate(outside*2+inside*2+outside):
        if b==15:
            reply = "E2--- B1- C#2-"
        if brisk:
            brisk_bar(s,b,first,second,cells,reply)
            continue
        line = cells[first][1]+" "+reply
        s.line(b,"jump",line,.46,gate=.79,send=.03)
        s.line(b,"snap",line,.35,gate=.80,send=.02)
        s.kit(b,"thump","X... .... X... ....",.86)
        s.kit(b,"pop",".... X... .... X...",.66)
        s.shaker(b,"53535353")
        for t,key in ((0,first),(8,second)):
            voicing = cells[key][0]
            s.chord(b,t+4,"chop",voicing,1.55,.211,-.10,.20)
            if 8<=b<16 or b>=32:
                s.chord(b,t,"chop",voicing,1.42,.122,.10,.17)
        if 16<=b<32:
            s.kit(b,"tok","..x. .... ..x. ....",.36,.08)
            s.kit(b,"bong",".... ..x. .... ..x." if b%2==0 else ".... ..x. .... ....",.41,-.11)
        elif b%8 in (3,5):
            s.kit(b,"bong",".... .... ..o. ..x.",.34,-.10)
        if b%8==7:
            s.kit(b,"tap",".... .... ..x. ....",.37,.09)
            s.kit(b,"bong",".... .... .... ..x.",.39,-.09)


def peppervine(tight=False, brisk=False):
    tight = tight or brisk
    if brisk:
        s = TightHop("Peppervine Hop (Brisk Mix)", 40, 168, wet=.032, delay=4)
        s.swing_depth = .06
    elif tight:
        s = TightHop("Peppervine Hop (Tight Mix)", 40, 150, wet=.032, delay=4)
    else:
        s = Hop("Peppervine Hop", 40, 150, wet=.115, delay=2)
    # The xylophone skips down a fourth and bounces back in short pairs.
    # The two-beat answer changes on each pass.
    hook = """
    !E5- B4- . C#5- . E5- F#5- . E5- C#5 |
    D5-- A4 .. C5- ~C#5- D5- A4- B4- |
    !E5- B4- . C#5- . E5- F#5- . A5- F#5 |
    E5- D5- B4--- . G#4- . B4- D5- |
    !E5- B4- . C#5- . E5- F#5- . E5- C#5 |
    D5-- A4 .. F#4- A4- C5- D5- F#5- |
    G#5- E5- .. C#5- A#4-- C#5 E5- C#5- |
    !B4- . D5- . F#5- E5-- . ...."""
    if tight:
        # Keep the pitches of the refrain and put the attacks on swung eighths.
        hook = """
        !E5- B4- C#5--- E5- F#5- E5- C#5- |
        D5- A4- .. C5- C#5- D5- A4- B4- |
        !E5- B4- C#5--- E5- F#5- A5- F#5- |
        E5- D5- B4--- G#4--- B4- D5- |
        !E5- B4- C#5--- E5- F#5- E5- C#5- |
        D5- A4- .. F#4- A4- C5- D5- F#5- |
        G#5- E5- .. C#5- A#4- C#5- E5- C#5- |
        !B4- D5- F#5--- E5--- ...."""
    s.line(0, "xylo", hook, .59, -.11, .81, .88)
    s.line(0, "xylo", hook, .245, .18, .64, .25, shift=-12)
    s.line(1, "pipes", ".... A4- F#4- ... . D4- E4-", .34, .14)
    s.line(3, "pipes", "D4- F#4- ... . ~E4----- ..", .36, .14)
    s.line(5, "pipes", ".... D4- F#4- A4- .. F#4- A4-", .35, .14)
    s.line(7, "pipes", ".... .... .. B4- C#5 D5 D#5 E5", .41, .12)

    # Harmonica takes the long line while the mallets keep the dance going.
    s.line(8, "harp", """
    ~F#5--- E5- . C#5- . A4---- B4 |
    C5-- D5 C5- A4- F#4---- . A4- |
    ~C#5----- E5- . B4-- C#5- A4- |
    B4------- .. G#4- A4- B4- |
    C#5--- E5- . F#5- . ~A5--- G#5- |
    F#5---- . D5- C5--- A4- F#4- |
    E4- G#4- C#5--- ~E5---- . C#5- |
    D5-- C#5 B4- F#4- ~G#4--- . B4 E5 .""", .42, .06, .92)
    s.line(8, "xylo", """
    E5- B4- .. C#5- . E5- . F#5- E5- |
    .. F#5- .. D5- A4 C5 D5 . F#5- D5- |
    E5- B4- .. C#5- . E5- . F#5- E5- |
    D5- F#4- . B4- . E5 F#5 G#5 . .... |
    A4- E4- .. A4- C#5- .. E5- C#5- |
    .. A4- F#4- A4- D5- .. F#5- D5- |
    C#5- G#4- .. E5- C#5- .. A#4- C#5- |
    B4- D5- F#5- D5- E5-- . ....""", .36, -.19, .75, .72)
    s.line(15, "pipes", ".... .... .... . B4 E5 .", .34, -.19)

    # Straight eighths. The low player leaves holes for the high player.
    call = """
    !F#5 . C#5 E5 . C#5 A4 C#5 | . B4 D5 . !G5 F#5 E5 . |
    !F#5 . C#5 E5 . C#5 A4 C#5 | . B4 A4 G#4 . B4 E5 G#5 |
    !F#5 . C#5 E5 . C#5 A4 C#5 | . B4 D5 . !G5 F#5 E5 D5 |
    C#5 E5 . A5 G#5 . F#5 C#5 | D5 . B4 D5 E5 . . ."""
    answer = """
    D5 A4 . C#5 A4 . F#4 A4 | G4 . B4 G4 B4 A4 G4 B4 |
    C#5 A4 . C#5 A4 . F#4 A4 | E4 G#4 F#4 E4 D4 G#4 B4 E5 |
    D5 A4 . C#5 A4 . F#4 A4 | G4 . B4 G4 B4 A4 G4 B4 |
    A4 C#5 E5 . E5 C#5 A#4 . | B4 F#4 . B4 G#4 . B4 G#4"""
    s.pips(16,call,.49,-.095)
    s.pips(16,answer,.31,.13)
    s.line(23,"organ",".... .... .. E4- G4 G#4 B4 .",.40,.02)
    s.line(24,"organ","""
    ~A4---- . F#4- A4--- C#5- . E5 |
    D5------ . . B4- . G4 A4 B4 . |
    C#5-- A4 . E4- . ~F#4---- . A4- |
    G#4---- . B4- E5-- . D5- C#5- |
    A4-- D5 . E5- . ~F#5----- A5- |
    G5-- F#5 E5- D5- B4-- . A4 G4 B4 . |
    ~C#5---- . A4- A#4- C#5- E5- F#5- |
    D5- . B4- . F#4- ~G#4--- . B4 D5 .""",.46,-.04,.91)
    s.line(24,"whistle","""
    F#4---- . D4- F#4--- A4- . C#5 |
    B4------ . . G4- . E4 F#4 G4 . |
    A4-- F#4 . C#4- . ~D4---- . F#4- |
    E4---- . G#4- B4-- . B4- A4- |
    F#4-- A4 . C#5- . ~D5----- F#5- |
    E5-- D5 B4- G4- G4-- . F#4 E4 G4 . |
    A4---- . E4- F#4- A#4- C#5- D#5- |
    B4- . F#4- . D4- E4--- ....""",.245,.16,.88)
    s.pips(24,"""
    . A5 F#5 . . E5 C#5 . | . B4 D5 . G5 . . . |
    . E5 C#5 . . E5 F#5 . | . B4 E5 . . . . . |
    . . F#5 A5 . . . C#5 | . B4 D5 . G5 . . . |
    . E5 C#5 . . C#5 . . | . . . . . B4 E5 G#5""",.25,-.25)
    # The refrain comes back in harmony, then tumbles into the first downbeat.
    s.line(32,"xylo",hook,.51,-.12,.85,.78)
    if tight:
        s.line(32,"pipes","""
        !C#5- G#4- A4--- C#5- D5- C#5- A4- |
        F#4- D4- .. A4- A4- F#4- D4- G#4- |
        !C#5- G#4- A4--- C#5- D5- E5- D5- |
        D5- B4- F#4--- E4--- G#4- B4- |
        !C#5- G#4- A4--- C#5- D5- C#5- A4- |
        F#4- D4- .. D4- F#4- A4- F#4- A4- |
        E5- C#5- .. G#4- F#4- A#4- C#5- A#4- |
        !F#4- B4- D5--- B4--- ....""",.345,.13,.82)
    else:
        s.line(32,"pipes","""
    !C#5- G#4- . A4- . C#5- D5- . C#5- A4 |
    F#4-- D4 .. A4- A4- F#4- D4- G#4- |
    !C#5- G#4- . A4- . C#5- D5- . E5- D5 |
    D5- B4- F#4--- . E4- . G#4- B4- |
    !C#5- G#4- . A4- . C#5- D5- . C#5- A4 |
    F#4-- D4 .. D4- F#4- A4- F#4- A4- |
    E5- C#5- .. G#4- F#4-- A#4 C#5- A#4- |
    !F#4- . B4- . D5- B4-- . ....""",.345,.13,.82)
    s.line(35,"harp",".... .... E5- F#5- ~G#5---",.36,.025)
    s.line(39,"harp",".... .... !E5-- . B4 C#5 D5 D#5",.43,.025)

    if tight:
        tight_rhythm(s, brisk)
    else:
        rhythm_section(s)
    return s


def rhythm_section(s):
    # The octave pops sit in the rests of the upper part. The last note
    # often approaches the next root by a semitone.
    vamp = [
        ("A", "!A1--- A2' . E2- . F#2- A2' . G#2 G2 E2"),
        ("D7", "D2-- . D3' . A2- C3- F#2' . E2- G1 G#1"),
        ("A", "!A1--- A2' . E2- . F#2- A2' . G#2 A2 A#2"),
        ("Bm E", "B1- . B2- . F#2- E2-- B2' . D3 B2 G#2"),
        ("A", "!A1--- A2' . E2- . F#2- A2' . G#2 G2 E2"),
        ("D7", "D2-- . D3' . A2- C3- F#2' . A2- C3 C#3"),
        ("C#m F#", "C#2-- . G#2- C#3- F#1-- F#2' . A#2 C#3 A#2"),
        ("Bm E", "B1- . B2- . F#2- E2-- . G#2 E2 F#2 G#2"),
    ]
    grove = [
        ("D", "D2- . A2' . D3- . C#3 . A2- F#2- . G1"),
        ("G", ". G2' . D2 G2- . B2- . D3 G2- . G#2 E2"),
        ("A", "A1- . E2' . A2- . F#2 . E2- C#2- . E2"),
        ("E", ". B2' . E2 B2- . E3- . D3 B2- . F#2 E2"),
        ("D", "D2- . A2' . D3- . C#3 . A2- F#2- . G1"),
        ("G", ". G2' . D2 G2- . B2- . A2 G2- . B2 C3"),
        ("C#m F#", "C#2- . G#2' . C#3- . F#1- . F#2' . G#2 A#2 F#2"),
        ("Bm E", "B1- . F#2 B2- . D3 E2--- E3' . D3 B2"),
    ]
    voicings = {
        "A":"A3 C#4 E4", "D7":"A3 C4 F#4", "Bm":"B3 D4 F#4",
        "E":"G#3 B3 E4", "C#m":"G#3 C#4 E4", "F#":"A#3 C#4 F#4",
        "D":"A3 D4 F#4", "G":"G3 B3 D4",
    }
    for b,(changes,bass) in enumerate(vamp*2+grove*2+vamp):
        straight = 16<=b<32
        turn = b%8==7
        if b==15:
            bass = "B1- . B2- . F#2- E2-- . B1 C#2 D2 C#2"
        if b==39:
            bass = "B1- . B2- . F#2- E2-- . E2 F#2 G2 G#2"
        s.line(b,"jump",bass,.505,gate=.84,send=.05)
        s.line(b,"snap",bass,.33,gate=.85,send=.025)
        if straight:
            # Five short strums across the two-bar bongo pattern.
            hits = (0,6,12) if b%2==0 else (4,8)
        else:
            hits = (0,4,8,12) if b%2==0 else (0,4,6,12)
        for t in hits:
            keys = voicings[changes.split()[0 if t<8 else -1]]
            s.chord(b,t,"chop",keys,1.55 if straight else 1.23,
                    .22 if straight else .205,-.18,.31,.036)
            if not straight and (t%8==0 or b<8):
                s.chord(b,t+2,"chop"," ".join(keys.split()[:2]),.72,.126,.13,.20,.026)
        if straight:
            s.kit(b,"tok","X... ..X. .... X..." if b%2==0 else ".... X... X... ....",.47,.08)
            s.kit(b,"tap","..o. .... x... ..o." if b%2==0 else "o... ..o. .... x...",.45,-.17)
            s.kit(b,"bong",".... X... ..x. ...." if b%2==0 else "..x. .... ..x. ..o.",.48,.12)
            s.kit(b,"thump","X... .... X... ...." if b%2==0 else "...x .... X... ....",.59 if b<24 else .76)
            if b>=24:
                s.kit(b,"pop",".... X... .... X..+",.50,.04)
            s.shaker(b,"85357543" if b%2==0 else "74358635")
        else:
            s.kit(b,"thump","X... .... X.x. ...." if b%2==0 else "X... ..x. ..x. ....",.79)
            s.kit(b,"pop",".... X... .... X..." if b%4!=3 else ".... X..o .... X.o.",.62,.025)
            s.kit(b,"bong",".... ..o. .... ..x." if b%2==0 else "..o. .... x... ....",.38,-.135)
            s.shaker(b, "7.568.54" if b%2==0 else "625875.4")
        if turn:
            s.kit(b,"tap",".... .... ..xx ....",.49,.12)
            s.kit(b,"bong",".... .... .... x.x.",.47,-.11)
            s.kit(b,"pop",".... .... .... .o.X",.46,.025)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        instruments(Path(tmp))
        tight = "--tight" in sys.argv[1:]
        brisk = "--brisk" in sys.argv[1:]
        suffix = "_brisk" if brisk else "_tight" if tight else ""
        peppervine(tight, brisk).export("07_peppervine_hop"+suffix)
