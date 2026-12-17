"""Wait Up! Full overworld arrangement. Render with python3 -B wait_up_full.py."""
from pathlib import Path
import sys
import tempfile

sys.dont_write_bytecode = True
from peppervine import instruments
from studio import Song, drum

CALL = "G4 !C5- . G4 !D5- G4"
REFRAIN = f"""
    {CALL} | E5-- D5 C5 A4- . |
    F4 A4- . F4 C5- F4 | D5-- C5 B4 G4- . |
    {CALL} | E5- ~G5-- F5 E5 C5 |
    D5-- A4 B4 G4- . | C5----- ..
"""


def wait_up_full():
    s = Song("Wait Up!", 32, 132, steps=8, beat=2, swing=.13, wet=.075, delay=2)
    # First eight bars match the solo sketch. A second player picks up
    # the call quietly at the ends of the phrases.
    s.line(0, "pipes", REFRAIN, .52, gate=.86, send=0)
    s.line(3, "xylo", ".... G4 B4- D5", .35, .22)
    s.line(4, "organ", "E4 G4- . D4 B4- D4 | C5- E5-- D5 C5 G4", .215, -.14)
    s.line(7, "xylo", ".... G4 C5- Bb4", .41, .22)

    # The harmonica picks out the same two calls, this time from A and G.
    # Its second leap opens into a long line over a rising bass.
    s.line(8, "harp", """
        A4 !C5- . A4 !F5- E5 | D5-- B4 G4--- |
        G4 !B4- . G4 !E5- D5 | C5-- A4 E4- . E4 |
        F#4 A4 D5-- E5 D5 C5 | B4-- G4 D5- E5 F5 |
        ~G5-- F5 E5 D5 C5 B4 | C5---- . ..
    """, .43, -.04, .94, .59)
    s.line(9, "pipes", ".... D4 G4- B4", .34, .14)
    s.line(11, "pipes", ".... E4 A4- C5", .32, .14)
    s.line(12, "strings", """
        D4--- F#4--- | G4--- B4--- |
        C5-- A4 G4- F4- | E4---- . ..
    """, .203, .12, .97, .54)
    s.line(15, "xylo", ".... E5 G5 E5 C5", .42, .22)

    # Two short voices swap places. Leave space between the calls and
    # bring the pair together for the run back into the refrain.
    for bar, first, second in [
        (16, "F4 Bb4- .", "F4 D5- ."),
        (17, "C4 F4- .", "C4 A4- ."),
        (18, "G4 C5- .", "G4 E5- ."),
        (19, "D4 G4- .", "D4 B4- ."),
    ]:
        mallet, pipe = first+" ....", ".... "+second
        if bar%2:
            mallet, pipe = ".... "+second, first+" ...."
        s.line(bar, "xylo", mallet, .56, -.22, .86)
        s.line(bar, "pipes", pipe, .45, .18, .83)
    s.line(20, "organ", """
        F4 A4- C5 F5-- E5 | D5- A4- F#4- A4- |
        G4 C5- . G4 D5- . | B4- . G4 A4 B4 C5 D5
    """, .48, -.05, .86)
    s.line(20, "pipes", """
        D4 F4- A4 D5-- C5 | A4- F#4- D4- F#4- |
        .... .... | G4- . D4 E4 F4 G4 A4
    """, .235, .12, .86)

    # The two friends finally sing the tune together.
    s.line(24, "pipes", REFRAIN, .455, -.045, .86, .44)
    s.line(24, "organ", """
        E4 G4- . D4 B4- D4 | C5-- B4 A4 E4- . |
        C4 F4- . C4 A4- C4 | A4-- A4 G4 D4- . |
        E4 G4- . D4 B4- D4 | C5- E5-- D5 C5 G4 |
        A4-- F4 G4 D4- . | E4----- ..
    """, .275, .105, .85, .34)
    s.line(27, "xylo", ".... G4 B4- D5", .33, .19)
    s.line(31, "xylo", ".... .. D4 G4", .43, .13)
    backing(s)
    return s


def backing(s):
    # Bass and chord on each half bar. Use inversions so the first bass
    # line walks down as the flute reaches higher.
    voicings = {
        "C":"G3 C4 E4", "C7":"Bb3 C4 E4", "G":"G3 B3 D4",
        "G7":"B3 D4 F4", "sus":"G3 C4 D4", "Am":"A3 C4 E4",
        "F":"A3 C4 F4", "Dm":"A3 D4 F4", "Em":"G3 B3 E4",
        "D7":"A3 C4 F#4", "Bb":"Bb3 D4 F4",
    }
    a = [
        ("C3","C", "B2","G"), ("A2","Am", "G2","Am"),
        ("F2","F", "A2","F"), ("D2","Dm", "G2","G7"),
        ("E2","C", "G2","G"), ("A2","Am", "G2","C7"),
        ("D2","Dm", "G2","G7"), ("C2","C", "E2","C7"),
    ]
    bridge = [
        ("F2","F", "C3","F"), ("G2","G", "B2","G"),
        ("E2","Em", "B2","Em"), ("A2","Am", "E2","Am"),
        ("D2","D7", "F#2","D7"), ("G2","G", "B2","G7"),
        ("A2","F", "G2","G7"), ("C3","C", "C2","C7"),
    ]
    chase = [
        ("Bb2","Bb", "F2","Bb"), ("A2","F", "C3","F"),
        ("G2","C", "E2","C"), ("B1","G", "G2","G"),
        ("F2","Dm", "A2","Dm"), ("F#2","D7", "A2","D7"),
        ("G2","sus", "G2","G"), ("G2","G7", "D2","G7"),
    ]
    last = a[:5]+[("A2","Am", "F2","F"), a[6], ("C2","C", "G2","G7")]
    for bar,(root, left, next_root, right) in enumerate(a+bridge+chase+last):
        trading = 16<=bar<20
        for pos, note, chord in ((0,root,left),(4,next_root,right)):
            keys = voicings[chord]
            if bar in (22,31) and pos==4:
                # Let the second call and the pickup stand on their own.
                continue
            s.note(bar,pos,"bass",note,1.65 if trading else 2.42,.46,send=.04)
            if trading:
                s.chord(bar,pos,"chop",keys,1.15,.182,.02,.18)
            elif 8<=bar<16:
                # Broken chords in the harmonica verse keep the middle light.
                low, mid, high = keys.split()
                for beat, key in enumerate((low,high,mid)):
                    s.note(bar,pos+beat,"pluck",key,1.47,.21,-.19,.3)
                s.chord(bar,pos+2,"chop",keys,.86,.18,.12,.18)
            else:
                s.chord(bar,pos,"pluck",keys,1.40,.171,-.14,.21,.033)
                s.chord(bar,pos+2,"chop",keys,1.12,.235,.12,.2)
        # One steady pulse. Hand drums take over the backbeat for the chase.
        s.kit(bar,"thump","X... ...." if bar in (22,31) else "X... x...",.65)
        if bar in (22,31):
            continue
        if trading:
            s.kit(bar,"tap","..x. ....",.39,.08)
            s.kit(bar,"bong",".... ..x.",.41,-.08)
        else:
            s.kit(bar,"pop","..x. ..X.",.51,.02)
            for k,amp in enumerate((.18,.12,.16,.11)*2):
                s.put(bar*8+k,drum("seeds",(bar+k)%5),amp,0,0)
        if bar in (7,15,23):
            s.kit(bar,"bong",".... .o.x",.36,-.07)
        if bar in (8,24):
            s.kit(bar,"crash","x... ....",.225,.14)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        instruments(Path(tmp))
        wait_up_full().export("09_wait_up")
