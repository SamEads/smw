"""Run with python3 -B songs.py [relay picnic aquarium comet parade canopy]."""
import sys
sys.dont_write_bytecode = True
from studio import Song, midi


def relay():
    s = Song("Lemonade Relay", 32, 128, swing=.07, delay=3, wet=.14)
    # D, F#7, G, A. The second pass sidesteps the A cadence into G minor.
    hook = """
    !D5-- A4 B4- . D5- . D5- ~F#5- E5- |
    C#5--- A#4- F#4- .... .. A#4- |
    !B4-- F#4 G4- . B4- . B4- ~D5- C#5- |
    A4----- . E4 F#4- A4- .. C#5- |
    !D5-- A4 B4- . D5- . D5- ~A5-- F#5 |
    E5-- D5 C#5- B4- A4--- .. F#4- |
    G4- B4- . D5-- Bb4-- A4 G4- E4- |
    F#4--- .... .... A4- C#5-
    """
    s.line(0, "flute", hook, .50, -.07)
    s.line(16, "horn", hook, .57, -.06)
    # The answering part is short enough to stay out of the singer's way.
    for start, voice, level in [(0, "horn", .46), (16, "flute", .36)]:
        s.line(start+1, voice, ".... .... C#5- E5- F#5' . ..", level, .32)
        s.line(start+3, voice, ".... E5- C#5- .... A4' . ..", level, .32)
        s.line(start+7, voice, ".... A4- D5- E5 E5 . G5- ...", level, .32)
    s.line(8, "horn", """
    F#5----- D5- . B4-- .. F#4- |
    G4- A4- B4- D5- ~E5----- .. |
    F#5- . E5- . D5- C#5- . B4- . A4- |
    ~C#5------ . .... E5- F#5- |
    G5-- F#5 E5- D5- . B4-- A4- G4- |
    F#4-- A4 D5- E5- . F#5-- D5- A4- |
    B4--- E5-- D5 C#5- B4- G#4- B4- |
    A4- . A4- . E5- !A5-- . ....""", .56, -.1, .95)
    s.line(24, "reed", """
    B4- D5- . E5-- D5- B4- G4- A4- |
    ~Bb4----- A4- G4--- F4- E4- |
    F#4- A4- . B4-- A4- F#4- E4- F#4- |
    ~D5---- . C#5- B4--- A4- F#4- |
    G4-- A4 B4- D5- . G5-- F#5- D5- |
    E5-- D5 C#5- B4- . A4-- G4- E4- |
    !F#4- . A4- . !D5- .... E5 F#5 A5 . |
    G5-- E5 C#5- A4- .... . E4 F#4 A4""", .57, .03)
    s.line(16, "box", """
    .... .... F#5- . A5- ... | .... .... F#5- G#5- A#5- .. |
    .... .... D5- . G5- ... | .... .... C#5- E5- .. G5- |
    .... F#5- . A5- ... .... | G5-- F#5 E5- D5- C#5--- .... |
    B4- D5- . G5-- D5-- C5 Bb4- G4- | A4--- .... .... ....""", .22, .43)
    s.line(12, "strings", """
    B4------- A4------- | A4------- F#4------- |
    G#4------- B4------- | C#5------ . .... ....""", .23, .35)
    # Each bass line is a one-bar lick with a pickup into the next root.
    part_a = [
        ("F#3 A3 E4", "D2-- . A2- . D3- . A2- B2- E2-"),
        ("E3 A#3 C#4", "F#2-- . C#3- . F#3- . E3- C#3- F#2-"),
        ("G3 B3 D4", "G2-- . D3- . G3- . D3- B2- G2-"),
        ("G3 C#4 E4", "A2- . E2- . A2- G2- E2- B1- C#2-"),
        ("F#3 B3 D4", "D2-- . A2- . D3- . F#2- A2- G#2-"),
        ("G3 C#4 E4", "A2-- . E2- . A2- . G2- F#2- E2-"),
        ("G3 B3 D4/G3 Bb3 D4", "G2- . D3- . B2- G2-- . D2- C2-"),
        ("F#3 A3 D4/G3 C#4 E4", "D2--- A2- . D3 A2-- . E2- A#2-"),
    ]
    part_b = [
        ("F#3 B3 D4", "B2--- F#2-- . A2- . B2- A2- ."),
        ("G3 B3 E4", "G2--- D3-- . B2- . G2- E2- ."),
        ("A3 D4 F#4", "F#2--- A2- D3- . F#3-- D3- F#2-"),
        ("G3 C#4 E4", "A2- E2- A2- . A3- . G3- E3- A2-"),
        ("G3 B3 D4", "G2--- D3- G2- . B2-- G2- E2-"),
        ("F#3 A3 D4", "F#2--- A2- D3- . A2-- F#2- D2-"),
        ("G#3 B3 D4", "E2--- B2- E3- . B2-- G#2- E2-"),
        ("G3 C#4 E4", "A2- . A2- . E2- A2-- . C#2 E2 G2 A2"),
    ]
    coda = [
        ("G3 B3 E4", "G2-- . D3- . G3- . B2- A2- G2-"),
        ("G3 Bb3 D4", "G2-- . D3- . F3- . D3- Bb2- G2-"),
        ("F#3 A3 D4", "F#2-- . A2- . D3- . A2- F#2- E2-"),
        ("F#3 B3 D4", "B1-- . F#2- . B2- . D3- F#2- D2-"),
        ("G3 B3 D4", "E2--- B2- E3- . D3-- B2- G2-"),
        ("G3 C#4 E4", "A2--- E2- A2- . G2-- E2- C#2-"),
        ("F#3 A3 D4", "D2- . A2- . D3- .... ...."),
        ("G3 C#4 E4", "A2-- . E2- C#2- A1-- . ...."),
    ]
    for bar, (voicing, bass) in enumerate(part_a+part_b+part_a+coda):
        s.line(bar, "bass", bass, .63, gate=.84, send=.06)
        hits = [2, 6, 10, 14] if bar%2==0 else [2, 5, 10, 14]
        if bar in (15, 30):
            hits = [0,3,6,8] if bar==15 else [0,3,6]
        if bar==31:
            hits = [0,4,8]
        for i in hits:
            keys = voicing.split("/")[0 if i<8 else -1]
            s.chord(bar, i, "keys", keys, 1.10, .21, -.34, spread=.064)
            if 8<=bar<16 or 24<=bar<30:
                s.chord(bar, i, "pluck", keys, 1.45, .15, .35, spread=.095)
        s.kit(bar, "kick", "X... ..x. ..X. ...." if bar%2 else "X... ...x X... ..o.", .82)
        s.kit(bar, "snare", ".... X... ...+ X..." if bar!=30 else "...x ..X. .... ....", .68, .07)
        if bar==30:
            continue
        s.kit(bar, "hat", "o.x. +.x. o.x+ +.x." if bar%4!=3 else "o.x. o.x. .... ....", .29, -.28)
        if bar%4==3:
            s.kit(bar, "tom", ".... .... X.x. ....", .47, .26)
            s.kit(bar, "low", ".... .... .... X..x", .56, -.23)
        if bar%8==0:
            s.kit(bar, "crash", "X... .... .... ....", .28, .31)
        if 16<=bar<30:
            s.kit(bar, "clap", ".... X... .... X...", .38, .23)
            s.kit(bar, "shake", ".+o. .+o. .+o. .+o+", .23, .49)
    return s


def picnic():
    s = Song("Pinball Picnic", 48, 116, steps=12, beat=6, delay=4, wet=.13)
    # Two big beats. The middle eight regroups the same twelve ticks into three.
    skip = """
    F5' . F5' . D5- Bb4-- C5 D5- |
    G5--- F5- Eb5- D5- C5- |
    A4-- Bb4 C5- !F5- . C5- . |
    D5----- . F4 G4- A4- |
    Bb4' . Bb4' . D5- G5-- F5 D5- |
    ~C5--- Bb4- G4- Bb4- Eb5- |
    D5- C5- Bb4- A4- C5- A4- |
    Bb4---- . .. D5- Eb5-
    """
    s.line(0, "reed", skip, .56, -.08, .80)
    s.line(8, "keys", '|'.join(skip.split('|')[:4]), .71, .04)
    s.line(12, "keys", """
    !D5- . D5- . F5- . D5- . |
    !G5-- F5 Eb5- D5- C5- Bb4- |
    C5- . A4- . F4- G4- A4- |
    Bb4--- . A4 Bb4 C5 D5 Eb5 F5 F#5""", .71, .04)
    s.line(16, "horn", """
    ~G5---- . D5- Bb4- G4- |
    F#4-- G4 A4- D5-- C5 A4- |
    Bb4- D5- G5- F5- D5- Bb4- |
    ~A4---- . .. D5- F#5- |
    G5-- F5 Eb5- D5-- C5 Bb4- |
    A4- C5- F5- A5-- G5 F5- |
    Eb5-- D5 C5- G4-- A4 Bb4- |
    C5---- . A4' . F4' . ..""", .55, -.09)
    s.line(16, "reed", """
    .... .. G4- D4- Bb3- | D4-- Eb4 F#4- A4-- G4 F#4- |
    G4- Bb4- D5- D5- Bb4- G4- | F#4---- . .... .. |
    Eb5-- D5 C5- Bb4-- A4 G4- | F4- A4- C5- F5-- Eb5 D5- |
    C5-- Bb4 A4- Eb4-- F4 G4- | A4---- . .... ..""", .24, .32)
    s.line(24, "box", """
    D5--- . Bb4- . F5--- | Eb5--- . C5- . G5--- |
    F5--- D5- Bb4- A4- Bb4- | C5------ . .. F4- |
    G4-- Bb4 Eb5--- G5--- | F5-- D5 Bb4--- D5--- |
    C5-- Eb5 G5-- Eb5 C5-- G4 | A4--- C5--- F5- Eb5-""", .54, .02, .92, 1.15)
    s.line(32, "reed", skip, .56, -.07, .82)
    s.line(32, "box", """
    D5' . D5' . Bb4- F4-- G4 Bb4- | Eb5--- D5- C5- Bb4- G4- |
    F4-- G4 A4- C5- . A4- . | Bb4----- .... .. |
    G4' . G4' . Bb4- D5-- C5 Bb4- | G4--- G4- Eb4- G4- C5- |
    Bb4- A4- G4- F4- A4- F4- | F4---- . .. Bb4- C5-""", .26, .36)
    # Toss a three-note figure across the stereo field, then run back to the top.
    for j, (voice, run) in enumerate([
        ("horn", "D5- . F5- . Bb5---- ."),
        ("reed", "C5- . Eb5- . G5---- ."),
        ("horn", "Bb4- . D5- . F5---- ."),
        ("reed", "A4- . C5- . Eb5---- ."),
    ]):
        s.line(40+j, voice, run, .55, -.26 if j%2==0 else .26)
    s.line(44, "keys", """
    D5 Eb5 F5 G5 F5 D5 Bb4- . D5- . |
    Eb5 F5 G5 A5 G5 Eb5 C5- . Eb5- . |
    F5- D5- Bb4- A4- C5- Eb5- |
    !D5-- . .. F4 G4 A4 Bb4 C5 D5""", .69, .08)
    for j in [0, 8, 32]:
        s.line(j+3, "marimba", ".... Bb4- D5- F5- . Bb5", .39, .46, send=.96)
        s.line(j+1, "marimba", ".. Bb5- G5- .... ..", .31, -.49)
    chords = {
        "B": ("Bb2", "F2", "F3 Bb3 D4"),
        "E": ("Eb2", "Bb2", "G3 Bb3 Eb4"),
        "F": ("F2", "C3", "A3 C4 Eb4"),
        "G": ("G2", "D3", "G3 Bb3 D4"),
        "C": ("C3", "G2", "G3 C4 Eb4"),
        "D": ("D2", "A2", "F#3 A3 C4"),
        "A": ("A2", "F2", "F3 A3 C4"),
        "d": ("D3", "Bb2", "F3 Bb3 D4"),
    }
    main = "BEFBGEFB"
    chart = main*2+"GDGDEFCF"+"BEdFEBCF"+main+"BEdFGCFB"
    for bar, letter in enumerate(chart):
        root, fifth, keys = chords[letter]
        if 24<=bar<32:
            s.note(bar, 0, "lowbrass", root, 3.1, .42)
            s.chord(bar, 0, "strings", keys, 10.8, .13, -.15)
            for at in (4, 8):
                s.chord(bar, at, "keys", keys, 1.9, .17, .23, spread=.12)
            s.kit(bar, "rim", ".... o... x...", .39, -.26)
            if bar==31:
                s.kit(bar, "snare", ".... +ooo xxxx", .46)
            continue
        s.note(bar, 0, "lowbrass", root, 3.4, .51, send=.15, bend=-.48)
        if bar!=47:
            s.note(bar, 6, "lowbrass", fifth, 2.5, .44, send=.15)
            for i in (2, 4, 8, 10):
                if bar%4==3 and i>=8:
                    break
                s.chord(bar, i, "pluck", keys, 1.42, .24 if i%6==4 else .18, -.37, spread=.07)
        if bar in (0, 8, 16, 32, 40):
            s.kit(bar, "crash", "X..... ......", .24, .37)
        if bar==47:
            s.kit(bar, "kick", "X..... ......", .68)
            continue
        s.kit(bar, "kick", "X..... o....." if bar%2==0 else "X...o. ......", .67)
        s.kit(bar, "rim", "....+. X...o.", .62, .22)
        s.kit(bar, "shake", "o.x.x. o.x.x." if bar%2 else "..o.x. ..o.x.", .39, -.32)
        if 16<=bar<24 or bar>=32:
            s.kit(bar, "snare", "....+. X....+", .56, .16)
        if bar%4==3:
            s.kit(bar, "tom", "...... ..xx..", .45, .34)
            s.kit(bar, "low", "...... ....X.", .52, -.34)
    return s


def aquarium():
    s = Song("Aquarium After Hours", 32, 108, swing=.14, delay=3, wet=.32)
    # The bass gets the first word. Short plucked octaves answer the low F#.
    pool = [
        ("A3 C#4 E4 G#4", "F#1-- . . !F#2 E2 . C#2-- . E2 . C#2 E2"),
        ("G#3 B3 D4 E4", "F#1- . C#2- . E2 . !F#2- . A2- G#2 E2 ."),
        ("F#3 A3 C#4 E4", "D2-- . . !D3 C#3 . A2-- . F#2 . A1 C#2"),
        ("G#3 B3 D4 F4", "C#2- . G#2- . B2 . !C#3- B2 . G#2- G2 ."),
    ]
    # A major over C#, B9, Dmaj9, C#7. Lift into the bell register.
    reef = [
        ("G#3 B3 C#4 E4", "C#2-- . E2- . A2- . B2- C#3 . G#2 ."),
        ("A3 C#4 D#4 F#4", "B1-- . D#2- . F#2- . A2- B2 . A2 ."),
        ("F#3 A3 C#4 E4", "D2-- . . !D3 C#3 . A2-- . F#2 . A1 C#2"),
        ("G#3 B3 C#4 F4", "C#2-- . G#2- . B2- . C#3- B2 . G#2 ."),
    ]
    lead = """
    ... C#5- . A4- ~B4-- . ... A4 |
    G#4- E4- .. F#4--- .... .. |
    ... C#5- . A4- ~E5-- . .. C#5- |
    B4-- A4 G#4- . F4- . .... .. |
    ... C#5- . A4- ~B4-- . E5- . C#5 |
    B4- G#4- .. A4- . G#4- . E4- . F#4 |
    A4--- C#5- . E5- . ~F#5--- E5- |
    C#5- . G#4- . F4- ~G#4--- ...."""
    for b in (4, 24):
        s.line(b, "solo", lead, .45, -.10, .82, .89)
        s.line(b+1, "marimba", ".... .... .. A5 . G#5 . E5-", .39, .46, send=1.3)
        s.line(b+3, "marimba", ".... .... .. G#5 . C#6- G#5- ", .35, -.45, send=1.3)
        s.line(b+7, "steel", ".... .... .... B4 C#5 E5 F5", .32, .30)
    s.line(12, "steel", """
    ~E5---- . C#5- B4- . G#4- . B4- |
    D#5--- F#5-- . A5-- G#5 F#5- D#5- |
    C#5---- . A4- F#4- . A4- . C#5- |
    ~G#4----- . F4- G#4- . B4- C#5- |
    E5-- B4 C#5- . E5- . G#5--- E5- |
    F#5-- C#5 D#5- . F#5- . A5--- F#5- |
    A5-- G#5 F#5- E5- . C#5-- . A4-- |
    G#4- . C#5- . F5- G#5--- ....""", .55, .08, .94, .94)
    s.line(12, "strings", """
    C#4------- E4------- | F#4------- D#4------- |
    A4------- F#4------- | F4------- G#4------- |
    G#4------- E4------- | A4------- F#4------- |
    F#4------- E4------- | F4------- .... ....""", .23, -.39)
    # A conversation across the break, repeated an octave up on the way home.
    for b in (20, 28):
        s.line(b, "marimba", """
        F#4 . . C#5- . E5 . .... .... | .... .... A4 . . E5- . G#5 . |
        D4 . . A4- . C#5 . .... .... | .... .... G#4 . B4 . C#5- . F5""",
               .51 if b==20 else .26, .36, send=1.35, shift=0 if b==20 else 12)
    chart = pool*3 + reef*2 + pool*3
    for bar, (keys, bass) in enumerate(chart):
        middle = 12<=bar<20
        sparse = 20<=bar<24
        s.line(bar, "bass" if sparse else "snap", bass, .74, gate=.86, send=.09)
        if not sparse:
            hits = [(0, 3.5), (7, 1.4), (10, 2.3)] if middle else [(3, 1.5), (10, 1.6), (14, 1)]
            for at, dur in hits:
                if at==14 and bar%2==0:
                    continue
                s.chord(bar, at, "epiano", keys, dur, .15, -.34, .67, spread=.046)
        elif bar%2==0:
            s.chord(bar, 6, "epiano", keys, 8, .15, -.28, 1.15, spread=.58)
        if bar in (0, 2):
            s.line(bar, "marimba", ".... .... . C#6 . A5- . F#5 .", .45, .40, send=1.27)
        if bar in (4, 12, 24):
            s.kit(bar, "crash", "X... .... .... ....", .29, .26)
        if sparse:
            s.kit(bar, "kick", "X... .... .... ....", .71)
            s.kit(bar, "rim", ".... .... X... ..+.", .63, .27)
        else:
            kicks = ["X... .x.. X... ..o.", "X..x .... .X.. x...", "X... ..o. X... .x..", "X..o ...x ..X. ...."]
            s.kit(bar, "kick", kicks[bar%4], .91)
            if bar<4:
                s.kit(bar, "rim", ".... X... .... X..+", .67, .22)
            else:
                s.kit(bar, "snare", ".... X..+ ...+ X..." if bar%2 else ".... X... .... X..+", .67, -.02)
                s.kit(bar, "clap", ".... X... .... X...", .51, .14)
            s.kit(bar, "hat", "o.x+ .+X. o.xx .+x." if bar%2 else "o.x. .+X. o+x. .+X+", .33, -.31)
            if bar%2==1:
                s.kit(bar, "open", ".... ..o. .... ..x.", .27, .32)
            if middle or bar>=24:
                s.kit(bar, "shake", ".o.x .o.o .o.x .o.o", .23, .50)
        if bar in (3, 11, 19, 23, 31):
            s.kit(bar, "tom", ".... .... .ox. ..o.", .54, .4)
            s.kit(bar, "low", ".... .... .... X..x", .57, -.4)
    return s


def comet():
    s = Song("Wrong Way, Comet!", 40, 164, delay=3, wet=.16)
    # Three, three, two. Unison hits split into a low pedal and a high answer.
    chase = """
    !E3- . !E3- . F3- E3- . B3- A3 G3 F3 |
    !E3- . !E3- . F3- E3- . G3- . B3- |
    C4- . C4- . B3- A3- . G3- F#3 E3 D3 |
    !D#3- . F#3- . A3- B3-- . .... |
    !E3- . !E3- . F3- E3- . B3- A3 G3 F3 |
    !E3- . !E3- . G3- B3- . D4- . E4- |
    F4-- E4 D4- C4- B3-- A3 G3- F3- |
    E3- . B2- . E3- . F#3- . G3- A3-
    """
    for b in (0, 32):
        s.line(b, "guitar", chase, .50, -.26, .77, .35)
        s.line(b, "bow", chase, .28, .23, .79, shift=12)
        s.line(b+3, "horn", ".... .... .... B4 C5 B4 F#4", .57, .15)
    s.line(1, "horn", ".... .... G4- . B4- . ~E5-", .56, .14)
    s.line(5, "horn", ".... .... E5- . G5- . ~B5-", .50, .14)
    chorus = """
    ~G5----- E5- . D5-- E5- G5- |
    F#5-- E5 D5- A4- ~D5---- . E5- |
    F#5- . D5- . B4- ~A4-- B4 D5- F#5- |
    E5------- .... B4- D5- |
    C5-- B4 A4- E4- ~A4-- B4 C5- E5- |
    D#5----- B4- F#5-- E5 D#5- B4- |
    C5- . E5- . G5- . B5-- A5- G5- |
    ~A5--- F#5-- D5 A4--- B4 C5 D5 D#5
    """
    s.line(8, "horn", chorus, .62, -.07, .94)
    s.line(24, "bow", chorus, .50, -.07, .94)
    s.line(24, "horn", """
    E5----- C5- . B4-- C5- E5- |
    D5-- C5 B4- F#4- A4---- . B4- |
    D5- . B4- . G4- F#4-- G4 B4- D5- |
    B4------- .... G4- B4- |
    A4-- G4 E4- C4- E4-- G4 A4- C5- |
    B4----- F#4- D#5-- C5 B4- F#4- |
    E4- . G4- . C5- . E5-- D5- C5- |
    D5--- A4-- F#4 D4--- ....""", .32, .36)
    # Pull the snare back to beat three. Piano ostinato follows the harmony.
    s.line(16, "strings", """
    ~B4------- C5--- B4--- | G4------ . F#4--- E4--- |
    A4------- B4--- A4--- | F#4---- . E4- D#4--- B3--- |
    E4---- . F#4- G4--- B4--- | C5---- . B4- A4--- E4--- |
    F#4-- G4 A4-- B4 C5-- D5 E5-- F#5 | ~F#5------ . .... B4- D#5-""", .59, .04, .99, .9)
    s.line(32, "horn", """
    ~E5------- .... .... | .... G5- F5- E5----- .. |
    ~G5----- E5- D5--- C5--- | B4------- .... .... |
    E5-- . E5-- . F5-- . F5-- . | G5--- B5--- ~E5------ . |
    A5-- G5 F5- E5- D5-- C5 B4- A4- | G4- . F#4- . E4- .... ....""", .55, .12)
    bass = [
        "E1- . E2- . F2- E2- . B1- A1 G1 F1",
        "E1- . E2- . F2- E2- . G2- . B2-",
        "C2- . C2- . G2- A1- . A2- G2 F#2 E2",
        "B1- . B1- . F#2- B2-- . B1- D#2-",
        "E1- . E2- . F2- E2- . B1- A1 G1 F1",
        "E1- . E2- . G2- B2- . D3- . E3-",
        "F2-- E2 D2- C2- B1-- A1 G1- F1-",
        "E1- . B1- . E2- . F#2- . G2- A2-",
    ]
    changes = "C2 D2 B1 E2 A1 B1 C2 D2".split()
    arps = ["E4 B4 G4 B4", "C4 G4 E4 G4", "A3 E4 C4 E4", "B3 F#4 D#4 F#4",
            "C4 G4 E4 G4", "A3 E4 C4 E4", "F#3 C4 A3 C4", "B3 F#4 D#4 F#4"]
    for bar in range(40):
        j = bar%8
        if bar<8 or bar>=32:
            s.line(bar, "snap", bass[j], .67, gate=.85, send=.06)
            s.kit(bar, "kick", "X..x ..X. X..x ...." if j!=3 else "X..x ..X. X... ....", .77)
        elif 16<=bar<24:
            root = "E2 C2 A1 B1 C2 A1 F#1 B1".split()[j]
            for k in range(16 if j!=7 else 8):
                key = midi(arps[j].split()[k%4])
                s.note(bar, k, "keys", key, .76, .31 if k%4==0 else .23, .39 if k%2 else -.39)
            for i in (0, 6, 10):
                s.note(bar, i, "bass", root, 4 if i==0 else 2, .65, send=.1)
            s.kit(bar, "kick", "X... ..X. ..x. ....", .82)
            s.kit(bar, "snare", ".... .... X... ...+", .74, .09)
            s.kit(bar, "hat", "..o. ..x. ..o. ..x.", .33, -.28)
            if j==7:
                s.kit(bar, "snare", ".... .... ..oo xxXX", .62, .08)
            continue
        else:
            root = midi(changes[j])
            for i in range(0,16,2):
                s.note(bar, i, "bass", root+(12 if i in (6, 12) else 0), 1.64, .60, send=.07)
            for i in [0, 3, 6, 10, 12]:
                s.note(bar, i, "guitar", root+12, 1.64, .30, -.34, .25)
                s.note(bar, i, "guitar", root+19, 1.64, .23, .29, .25)
            s.kit(bar, "kick", "X... ..x. X.x. ..o." if j%2==0 else "X..x ...x X... ..x.", .79)
        s.kit(bar, "snare", ".... X... ...+ X..." if j%2 else ".... X... .... X..+", .72, .09)
        s.kit(bar, "hat", "o.X. o.X. o.X. o.X.", .32, -.28)
        if j in (0,4):
            s.kit(bar, "crash", "X... .... .... ....", .39, .35)
        if j in (3,7):
            s.kit(bar, "tom", ".... .... o.xx ....", .46, .33)
            s.kit(bar, "low", ".... .... .... X.xx", .48, -.33)
        elif 8<=bar<32:
            s.kit(bar, "open", ".... ..x. .... ..x.", .27, .35)
    return s


def parade():
    # Each quarter has three steps. The offbeats land on the third triplet.
    s = Song("Sunflower Parade", 36, 144, steps=12, beat=3, delay=2, wet=.12)
    refrain = """
    !A4- A4 . G4 A4 !C5-- . F5- |
    ~D5--- C5- Bb4- F4 G4- Bb4 |
    A4- G4 G4-- E5- D5 C5- G4 |
    ~A4---- . .... G4- |
    !A4- A4 . G4 A4 !C5-- . F5- |
    ~F#5-- E5- D5 A4-- . C5- |
    Bb4- G4 D5- Bb4 G4- E4 C5- G4 |
    !F4-- A4- C5 ~F5-- . Eb5-
    """
    harmony = """
    !F4- F4 . E4 F4 !A4-- . C5- |
    Bb4--- A4- G4- D4 Eb4- G4 |
    F4- D4 D4-- C5- Bb4 G4- E4 |
    F4---- . .... E4- |
    !F4- F4 . E4 F4 !A4-- . C5- |
    D5-- C5- A4 F#4-- . A4- |
    G4- D4 Bb4- G4 E4- C4 G4- E4 |
    !C4-- F4- A4 C5-- . A4-
    """
    for b in (0, 16):
        s.line(b, "horn" if b==0 else "reed", refrain, .50, -.11, .89)
        s.line(b, "reed" if b==0 else "horn", harmony, .30, .28, .83)
        s.line(b+3, "keys", "... C5 D5 E5 F5- C5 A4- .", .51, -.33, .79)
        s.line(b+3, "steel", "...... F4- A4 C5- .", .25, .37)
        s.line(b+5, "marimba", "... ... . D5- F#5- A5", .28, .46)
    # A piano strain over a rising and falling string line.
    s.line(8, "keys", """
    D5- F5 G5-- F5- D5 Bb4- A4 |
    C5- F5 A5-- F5- C5 A4- F4 |
    B4- D5 G5- F5 D5- B4 G4- F4 |
    E4- G4 C5-- . C5- E5- F5 |
    ~G5-- F5- D5 Bb4- D5 G5- F5 |
    E5-- C5- A4 F#4- A4 D5- C5 |
    Bb4- D5 G5-- F5- D5 Bb4- G4 |
    !C5- . !C5- . C5 D5 C5 Bb4 A4 G4""", .61, -.04, .92)
    s.line(8, "strings", """
    Bb3----- D4----- | A3----- C4----- |
    B3----- D4----- | C4----- E4----- |
    D4----- F4----- | E4----- D4----- |
    G4----- D4----- | E4-- E4-- G4-----""", .34, .31, .99)
    for b, tune in [(9, ".... .. A4- F4 C4--"), (11, ".... .. G4- . Bb4--"),
                    (13, ".... .. D4- . F#4--"), (15, "E4- . G4- . C5-- ...")]:
        s.line(b, "horn", tune, .39, -.29)
    s.line(16, "box", """
    C5-- ... F5- A5 ... | F5-- ... D5-- . F5- |
    Bb4-- . D5- C5-- . E5- | F5---- . A5- F5 C5-- |
    C5-- ... A5- G5 F5-- | A5--- F#5- D5-- . A4- |
    D5-- . G5- E5-- . C5- | A4- C5 F5-- A5-- . C6-""", .24, -.43)
    # Four bars of stop-time: different sections finish each other's phrases.
    s.line(24, "horn", """
    !D5- . F5- . ~Bb5--- A5- | G5- F5 Eb5-- ... ... |
    !C5- . E5- . ~A5--- G5- | F#5- E5 D5-- ... ...""", .50, -.12)
    s.line(24, "reed", """
    !Bb4- . D5- . F5--- Eb5- | Eb5- D5 C5-- ... ... |
    !A4- . C5- . E5--- D5- | D5- C5 A4-- ... ...""", .31, .23)
    s.line(25, "keys", "...... C5- Bb4 G4 Eb4 E4", .60, .17)
    s.line(27, "keys", "...... A4- F#4 D4 E4 F#4", .60, .17)
    s.line(28, "reed", """
    G4- Bb4 D5- G5 F5- D5 G4- Bb4 |
    B4- D5 G5- B5 A5- G5 F5- D5 |
    C5- E5 G5-- . E5- C5- Bb4 |
    A4- G4 E4-- G4 A4 Bb4 C5 D5 E5""", .49, -.09)
    s.line(28, "keys", """
    Bb3-- D4-- G4-- Bb4-- | B3-- D4-- G4-- B4-- |
    G4- C5 E5-- . C5- G4- E4 | F4- E4 C4-- C4 D4 E4 F4 G4 A4""", .35, .32)
    # A four-bar tag turns the opening rhythm upside down.
    s.line(32, "horn", """
    !F5- F5 . E5 F5 !C5-- . A4- |
    ~Bb4-- D5- F5 G5- F5 D5- Bb4 |
    C5- . A4- . F4- A4 C5- F5 |
    E5-- G5- E5 C5- G4 E4 F4 G4""", .52, -.11)
    s.line(32, "reed", """
    !A4- A4 . G4 A4 !A4-- . F4- |
    G4-- Bb4- D5 Eb5- D5 Bb4- G4 |
    A4- . F4- . C4- F4 A4- C5 |
    C5-- E5- C5 G4- E4 C4 D4 E4""", .32, .27)

    # Two chord symbols per measure where the harmony turns on beat three.
    chords = {
        "F":"A3 C4 F4", "F7":"A3 C4 Eb4", "Bb":"Bb3 D4 F4",
        "Gm":"G3 Bb3 D4", "C":"G3 C4 E4", "C7":"Bb3 C4 E4",
        "D7":"A3 C4 F#4", "G7":"B3 D4 F4", "Am":"A3 C4 E4",
        "Eb":"G3 Bb3 Eb4",
    }
    theme = [
        ("F", "F2-- C3- A2 F2-- A2- C3"),
        ("Bb", "Bb2-- F2-- Bb2- D3 C3- Bb2"),
        ("Gm C7", "G2-- D3- G2 C2-- G2- E2"),
        ("F C", "F2-- A2-- C3-- C2- E2"),
        ("F", "F2-- C3- A2 F2-- G2- A2"),
        ("D7", "D2-- A2-- C3- A2 F#2- D2"),
        ("Gm C7", "G2-- D3- G2 C2-- C3- E2"),
        ("F F7", "F2-- A2-- C3-- F2- A2"),
    ]
    stroll = [
        ("Bb", "Bb2-- D3-- F3-- Bb2--"),
        ("F", "A2-- C3-- F3-- A2--"),
        ("G7", "G2-- B2-- D3-- G2--"),
        ("C7", "C2-- G2- Bb2 C3-- C2- E2"),
        ("Bb", "Bb2-- F2-- Bb2-- B2--"),
        ("Am D7", "C3-- A2-- D2-- F#2--"),
        ("Gm", "G2-- Bb2-- D3-- G2--"),
        ("C7", "C2- . C3- . G2-- C2- E2"),
    ]
    ending = [
        ("Bb", "Bb2- . F2- . Bb2---- ."),
        ("Eb", "Eb2-- Bb2-- G2-- Bb2- B2"),
        ("Am", "A2- . E2- . A2---- ."),
        ("D7", "D2-- A2-- D3-- C3- A2"),
        ("Gm", "G2-- Bb2-- D3-- Bb2--"),
        ("G7", "G2-- B2-- D3-- B2--"),
        ("C", "C2-- G2- B2 C3-- G2- E2"),
        ("C7", "C2-- C3-- Bb2- A2 G2- E2"),
        ("F", "F2-- C3- A2 F2-- A2- C3"),
        ("Bb Eb", "Bb2-- F2-- Eb2-- G2- Bb2"),
        ("F", "A2- . C3- . F2-- A2- C3"),
        ("C7", "C2-- G2-- C3- Bb2 G2- E2"),
    ]
    for b, (changes, bass) in enumerate(theme+stroll+theme+ending):
        s.line(b, "bass", bass, .63, gate=.82, send=.07)
        hits = [0, 3, 6] if b in (15,24,26,34) else [2, 5, 8, 11]
        for t in hits:
            keys = chords[changes.split()[0 if t<6 else -1]]
            s.chord(b, t, "pluck", keys, 1.04, .20, -.41, .38, .06)
        for t in ([0, 3, 6] if b in (15,24,26,34) else [0, 6]):
            keys = chords[changes.split()[0 if t<6 else -1]]
            s.chord(b, t, "keys" if b<8 or b>=16 else "epiano", keys, 2.35, .16, .24)
        if b in (24,26):
            s.kit(b, "kick", "X.. X.. X.. ...", .76)
            s.kit(b, "snare", "x.. x.. X.. ..+", .60)
            continue
        s.kit(b, "kick", "X.. ..o X.. ..." if b%2==0 else "X.. ... X.x ...", .72)
        s.kit(b, "snare", "... X.. ..+ X.." if b%2 else "... X.. ... X.o", .64, .08)
        s.kit(b, "hat", "x.o +.X x.o +.X", .31, -.34)
        if 16<=b<24 or b>=28:
            s.kit(b, "clap", "... X.. ... X..", .41, .34)
            s.kit(b, "shake", ".+o .+x .+o .+x", .24, .46)
        if b%8==0:
            s.kit(b, "crash", "X.. ... ... ...", .32, .41)
        if b%4==3:
            s.kit(b, "tom", "... ... .ox ...", .44, .32)
            s.kit(b, "low", "... ... ... X.x", .47, -.25)
    return s


def canopy():
    s = Song("Mango Canopy", 32, 122, swing=.045, delay=3, wet=.24)
    # Two players share a single syncopated melody. Let the high notes ring.
    upper = """
    !A4- . D5- . F5- . E5 . D5- ... |
    .... G5- . E5- . D5 C5- ... |
    !A4- . D5- . F5- . E5 . D5- ... |
    B4-- A4 . G4- . D5-- . B4- .. |
    !A4- . D5- . F5- . E5 . D5- ... |
    .... ~A5-- G5 . E5- D5- ... |
    G5- . E5- . C5- . A4 . G4- ... |
    Bb4-- A4 . E5- . C#5-- . ...."""
    lower = """
    .. D4 . . A3 .. F4 . A3 . . D4 F4 G4 |
    A4- . E4 . . G4 . C4 . . G3 . C4 E4 G4 |
    .. D4 . . A3 .. F4 . A3 . . D4 F4 A4 |
    ... . D4 . . B3 ... G4 .. E4 C4 |
    .. D4 . . A3 .. F4 . A3 . . D4 F4 G4 |
    A4- . E4 ... . C4 . . G3 . C4 E4 A4 |
    .. C4 .. G3 .. E4 . G3 . . C4 E4 G4 |
    .... A3 .. E4 ... A3 E4 G4 A4 C#5"""
    for b in (0,20):
        s.line(b, "marimba" if b==0 else "steel", upper, .45, -.19, .90, .77)
        s.line(b, "marimba", lower, .29, .37, .85, .57)
        s.line(b+1, "flute", "~E6- D6- .... .... ....", .22, .56, .85, 1.17)
        s.line(b+5, "flute", "A5 ~C6- . .... .... ....", .24, -.55, .82, 1.06)
    # Long notes float above the second pass through the mallet figure.
    s.line(20, "flute", """
    ~F5----- .... .. A4--- | G4------ . E4--- G4--- |
    F4------ . A4--- C5--- | ~B4---- . A4- G4------- |
    A4--- C5-- . ~D5---- . F5- | E5---- . G4- C5---- . .. |
    E5---- . D5- C5---- . A4- | G4--- E4--- ~A4------ .""", .27, .16, .98, .80)
    # The canopy opens up. Start each phrase just before the bass answers.
    s.line(8, "flute", """
    . ~D5-- . G5-- A5-- G5 F5- D5- |
    E5----- . C5- . G4-- . C5- |
    . ~D5-- . F5-- A5-- G5 F5- D5- |
    B4----- . G4- . D5-- E5 F5- |
    . ~G5-- . D5-- Bb4-- A4 G4- Bb4- |
    C5--- E5- . G5- . ~A5--- G5- |
    F5-- D5 . A4- . E5-- C5 . G4- . |
    ~E5---- . C#5- A4--- ....""", .44, -.05, .94, .79)
    s.line(8, "steel", """
    .... .... F5-- E5 D5- Bb4- |
    C5--- .. G4- E4- . G4- . E4- |
    .... .... F5-- E5 D5- A4- |
    G4--- .. D4- G4- . B4- . D5- |
    D5--- .. Bb4- G4--- .... |
    .... C5- . E5- . F5--- E5- |
    D5-- A4 . F4- . C5-- G4 . E4- . |
    C#5---- . A4- E4--- A4 C#5 E5 G5""", .29, .28, .83, .74)

    # Four-bar hand drum break. The birds are short pitch bends on the SPC flute.
    for b, side, call in [
        (16, -.56, ".. ~D6- A5 . .. .... ~F6- E6-"),
        (17,  .53, ".... . ~B5- G5 .... ~D6- .."),
        (18, -.46, ".. ~D6- A5 . .. ~F6- E6- ...."),
        (19,  .50, ". A5 ~C#6- . A5- . .... ...."),
    ]:
        s.line(b, "flute", call, .26, side, .72, 1.25)
        s.line(b, "marimba", "D4-- . A3- . C4- . F4- . A3- ." if b%2==0 else
               "B3-- . G3- . D4- . G4- . D4- ." if b==17 else
               "C#4-- . A3- . E4- . G4- . A3- .", .40, -.3*side)
    # Bring the low and high players together for the turnaround.
    tag = """
    !D5- . G5- . Bb5- A5-- G5 D5- . Bb4 |
    !C5- . E5- . G5- E5-- D5 C5- . G4 |
    !A4- . D5- . F5- A5-- G5 F5- E5- |
    C#5-- A4 . E5- . A5- . G5- E5 C#5 A4"""
    s.line(28, "steel", tag, .43, -.18, .86)
    s.line(28, "marimba", tag, .35, .24, .83, shift=-12)

    voicings = {
        "D": ("F3 A3 C4", "D2-- . . A2- . C3- . D3- . A2-"),
        "C": ("G3 C4 E4", "C2-- . . G2- . C3- . E3- G2- ."),
        "G": ("G3 B3 D4", "G2-- . . D3- . F3- . G2- . B1-"),
        "A": ("G3 C#4 E4", "A1-- . . E2- . A2-- . G2 E2 C#2 ."),
        "m": ("G3 Bb3 D4", "G2-- . . D3- . F3- . G2- . Bb1-"),
        "B": ("F3 Bb3 D4", "Bb1-- . . F2- . Bb2- . D3- . F2-"),
    }
    verse = "DCDGDCCA"
    chart = verse + "mCDGBCDA" + "DGDA" + verse + "mCDA"
    for b, letter in enumerate(chart):
        keys, bass = voicings[letter]
        bridge = 8<=b<16
        drums = 16<=b<20
        fill = b in (7,15,19,27,31)
        if drums:
            s.note(b, 0, "bass", bass.split()[0].strip("-"), 5, .61, send=.09)
            s.note(b, 11, "bass", bass.split()[0].strip("-"), 1.7, .46, send=.09)
        else:
            s.line(b, "snap", bass, .64, gate=.83, send=.10)
            for t in ([0, 7, 10] if bridge else [2, 6, 12]):
                s.chord(b, t, "pluck", keys, 1.43, .18, -.40, .42, .086)
            s.chord(b, 0, "strings", keys, 12.4 if bridge else 7.3, .105, .21, .68)
            if bridge:
                notes = keys.split()
                for k, i in enumerate((0, 2, 1, 2, 0, 1, 2, 1)):
                    s.note(b, k*2, "marimba", midi(notes[i])+12, 1.08,
                           .20 if k%3==0 else .14, -.42, .53)
        # A two-bar clave sits between the low bongo and the right-hand answers.
        s.kit(b, "rim", "X... ..x. .... X..." if b%2==0 else ".... X... x... ....", .48, .39)
        s.kit(b, "shake", "o.x+ o.x. o.x+ o.x." if b%2 else "x.o. o.x+ x.o. o.x+", .34, -.41)
        s.kit(b, "kick", "X... ...x .... ..o." if drums else "X... .o.. X... ..x.", .69)
        if fill:
            s.kit(b, "tom", "..o. x..o ..Xx ..o.", .54, .29)
            s.kit(b, "low", "X... ..x. X... X..x", .54, -.27)
        elif drums:
            s.kit(b, "tom", "..xX .o.. .x.o ..X.", .61, .29)
            s.kit(b, "low", "X... ..X. X... x..o", .59, -.27)
        else:
            s.kit(b, "tom", "...x ...o ..X. .o.x" if b%2 else ".+.. x..o .+X. ...o", .46, .29)
            s.kit(b, "low", "X... ..o. ...x ..x." if b%2 else "..o. .x.. X... .o..", .47, -.27)
        if bridge or b>=20:
            s.kit(b, "clap", ".... x... .... X...", .42, .13)
            s.kit(b, "open", "..o. .... ..x. ....", .28, -.41)
        if b in (8,20,28):
            s.kit(b, "crash", "X... .... .... ....", .31, .38)
    return s


TRACKS = {
    "relay": (relay, "01_lemonade_relay"),
    "picnic": (picnic, "02_pinball_picnic"),
    "aquarium": (aquarium, "03_aquarium_after_hours"),
    "comet": (comet, "04_wrong_way_comet"),
    "parade": (parade, "05_sunflower_parade"),
    "canopy": (canopy, "06_mango_canopy"),
}

if __name__ == "__main__":
    for key in sys.argv[1:] or TRACKS:
        score, filename = TRACKS[key]
        score().export(filename)
