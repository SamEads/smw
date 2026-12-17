"""Wait Up! A melody sketch for one pan flute. Run python3 -B wait_up.py."""
from pathlib import Path
import sys
import tempfile

sys.dont_write_bytecode = True
from peppervine import instruments
from studio import Song


def wait_up():
    s = Song("Wait Up!", 8, 132, steps=8, beat=2, swing=.13, wet=0)
    # "Wait UP! ... Wait UP!" Each call jumps a little further from G.
    call = "G4 !C5- . G4 !D5- G4"
    tune = f"""
        {call} | E5-- D5 C5 A4- . |
        F4 A4- . F4 C5- F4 | D5-- C5 B4 G4- . |
        {call} | E5- ~G5-- F5 E5 C5 |
        D5-- A4 B4 G4- . | C5----- ..
    """
    s.line(0, "pipes", tune, .52, gate=.86, send=0)
    return s


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        instruments(Path(tmp))
        wait_up().export("wait_up")
