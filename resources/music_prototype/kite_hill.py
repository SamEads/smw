"""Kite Hill, a 32-bar overworld loop. Run python3 -B kite_hill.py."""
from pathlib import Path
import sys
import tempfile

sys.dont_write_bytecode = True
from peppervine import instruments
from studio import Song, drum


def kite_hill():
    # One step is an eighth note. All players use the same light swing.
    s = Song("Kite Hill", 32, 144, steps=8, beat=2, swing=.19, delay=2, wet=.075)

    # A five-note call. The second phrase starts lower, the third reaches
    # up to the high G, and the last one walks all the way home.
    call = """
    !Bb4- G4 Bb4 C5- Eb5- | D5--- . Bb4 Ab4 F4 |
    !G4- Eb4 G4 Ab4- C5- | Bb4--- .... |
    !Bb4- G4 Bb4 C5- G5- | F5-- D5 Bb4- . C5 |
    Eb5 D5 C5 Bb4 Ab4- F4- | Eb4--- ...."""
    s.line(0, "organ", call, .51, -.025, .86, .55)
    # Give the phrase endings to the mallets. Keep the first bar all tune.
    s.line(3, "xylo", ".... G4 Bb4 Eb5 F5", .48, .15, .89)
    s.line(7, "xylo", ".... Eb5 Bb4 G4 Eb4", .48, .15, .89)
    s.line(4, "pipes", """
    G4- Eb4 G4 Ab4- Eb5- | D5-- Bb4 F4- . Ab4 |
    C5 Bb4 Ab4 G4 F4- D4- | Bb3--- ....""", .235, .12, .85)

    # A longer harmonica phrase climbs twice, then holds while the pipes answer.
    s.line(8, "harp", """
    C5-- Bb4 Ab4- Eb4- | F4 Ab4 C5 Eb5 D5--- |
    Bb4-- A4 G4- D4- | Eb4 G4 Bb4 D5 C5--- |
    Ab4- C5- F5-- Eb5 | D5- C5- Bb4--- |
    A4- C5- F5- G5 F5 | D5---- . ..""", .425, -.04, .93, .6)
    s.line(9, "pipes", ".... F5- D5 Bb4", .31, .16, .82)
    s.line(11, "pipes", ".... Eb5- C5 G4", .31, .16, .82)
    s.line(13, "pipes", ".... D4 F4 Ab4 Bb4", .28, .16)
    s.line(15, "xylo", ".... F4 G4 Ab4 A4", .47, .14)

    # The duet keeps the hook's exact rhythm. The melody changes direction
    # in bar 22 to lead into the short question and answer section.
    s.line(16, "pipes", "|".join(call.split("|")[:5]) + """|
    F5-- D5 Bb4- . Bb4 | C5 Eb5 D5 C5 Bb4- G4- | Ab4---- . ..""",
           .46, -.055, .83, .57)
    s.line(16, "organ", """
    G4- Eb4 G4 Ab4- C5- | Bb4--- . F4 Eb4 D4 |
    Eb4- Bb3 Eb4 F4- Ab4- | G4--- .... |
    G4- Eb4 G4 Ab4- Eb5- | D5-- Bb4 F4- . G4 |
    Ab4 C5 Bb4 Ab4 G4- Eb4- | F4---- . ..""", .275, .12, .85)
    s.line(19, "xylo", ".... G5 F5 Eb5 Bb4", .46, .14)
    s.line(23, "xylo", "...... C5 Bb4", .45, .14)

    # Toss the same two-beat figure between players. The second answer
    # stretches into the last line and sets up the loop's first B flat.
    s.line(24, "xylo", """
    Ab4 C5 Eb5- .... | G4 Bb4 D5- .... |
    F4 Ab4 C5- .... | D4 F4 Bb4- ....""", .57, -.11, .91)
    s.line(24, "pipes", """
    .... C5 Ab4 Eb4- | .... Bb4 G4 D4- |
    .... Ab4 F4 C4- | .... D5- F5-""", .43, .11, .87)
    s.line(28, "organ", """
    !G5- Eb5 G5 F5- D5- | Eb5-- Bb4 G4- . Ab4 |
    C5 Bb4 Ab4 G4 F4- D4- | !Eb4--- . F4 G4 Ab4""", .49, -.025, .87)
    s.line(28, "pipes", """
    Eb5- Bb4 Eb5 D5- Bb4- | C5-- G4 Eb4- . F4 |
    Ab4 G4 F4 Eb4 D4- Bb3- | Bb3--- ....""", .245, .12, .87)

    accompany(s)
    return s


def accompany(s):
    # Each tuple supplies the two bass notes and two short chord voicings.
    # The chords stay just below the tune, even when the melody drops low.
    harmony = {
        "Eb": "G3 Bb3 Eb4", "Bb": "F3 Bb3 D4", "Bb7": "Ab3 Bb3 D4",
        "Ab": "Ab3 C4 Eb4", "Cm": "G3 C4 Eb4", "Fm": "Ab3 C4 F4",
        "Gm": "G3 Bb3 D4", "F7": "A3 C4 Eb4",
    }
    a = [
        ("Eb2","Ab2","Eb","Ab"), ("D2","Bb2","Bb","Bb7"),
        ("Eb2","Ab2","Eb","Ab"), ("G2","Bb2","Eb","Eb"),
        ("Eb2","Ab2","Eb","Ab"), ("Bb2","F2","Bb","Bb7"),
        ("Ab2","Bb2","Ab","Bb7"), ("Eb2","Bb2","Eb","Eb"),
    ]
    b = [
        ("Ab2","Eb2","Ab","Ab"), ("Bb2","F2","Fm","Bb"),
        ("G2","D2","Gm","Gm"), ("C2","G2","Cm","Cm"),
        ("F2","C3","Fm","Fm"), ("Bb2","F2","Bb","Bb7"),
        ("F2","C3","F7","F7"), ("Bb2","F2","Bb","Bb7"),
    ]
    reprise = a[:6]+[("Ab2","G2","Ab","Eb"), ("F2","C3","Fm","Fm")]
    c = [
        ("Ab2","Eb2","Ab","Ab"), ("G2","D2","Gm","Gm"),
        ("F2","C3","Fm","Fm"), ("Bb2","F2","Bb","Bb7"),
        ("Eb2","D2","Eb","Bb"), ("C2","G2","Cm","Cm"),
        ("Ab2","Bb2","Ab","Bb7"), ("Eb2","Bb2","Eb","Bb7"),
    ]
    for bar,(root,fifth,left,right) in enumerate(a+b+reprise+c):
        trade = 24<=bar<28
        for pos,note,chord in ((0,root,left),(4,fifth,right)):
            # The bass and kick step together on one and three.
            s.note(bar,pos,"bass",note,2.53 if 8<=bar<16 else 1.89,.47,0,.055)
            s.chord(bar,pos+2,"chop",harmony[chord],1.07,.246,-.09,.24)
            if not trade:
                s.chord(bar,pos,"pluck",harmony[chord],1.55,.15,.14,.22)
        s.kit(bar,"thump","X... x...",.62 if not trade else .45)
        if trade:
            s.kit(bar,"bong","..x. ..x.",.42,.04)
        else:
            s.kit(bar,"pop","..x. ..X.",.49,.015)
        if bar in (7,15,23,27):
            s.kit(bar,"tap",".....o..",.32,.08)
            s.kit(bar,"bong",".......x",.38,-.08)
        if not trade:
            for k,gain in enumerate((.20,.12,.16,.11,.20,.12,.16,.11)):
                s.put(8*bar+k,drum("seeds",(k+bar)%5),gain,0,0)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        instruments(Path(tmp))
        kite_hill().export("08_kite_hill")
