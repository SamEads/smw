# Nine SNES music sketches

Open [Listen.m3u](Listen.m3u) in a music player, or open any Ogg and turn on repeat-one. Each file loops from the end back to the start. The game still uses its existing soundtrack.

| Track | Level idea | Listen for |
| --- | --- | --- |
| [Lemonade Relay](01_lemonade_relay.ogg) | Overworld | The flute asks a question and the horn answers. At 0:30 they trade places. |
| [Pinball Picnic](02_pinball_picnic.ogg) | Athletic | A skipping 6/8 tune. At 0:25 the music box turns the same six eighth notes into a waltz. |
| [Aquarium After Hours](03_aquarium_after_hours.ogg) | Underground or underwater | The bass carries the hook. At 0:44 the drums thin out and the marimba plays against its echo. |
| [Wrong Way, Comet!](04_wrong_way_comet.ogg) | Boss chase | The guitar punches out groups of three, three and two. At 0:23 the snare drops to half time under a piano run. |
| [Sunflower Parade](05_sunflower_parade.ogg) | Overworld | Horn and reed sing in harmony over a swinging bass line. At 0:40 the band punctuates the melody with three big hits and the piano answers. |
| [Mango Canopy](06_mango_canopy.ogg) | Jungle | Two marimbas share one riff. At 0:31 the bongos take over and flute calls bounce from side to side. Steel drum takes the high part when the riff returns. |
| [Peppervine Hop](07_peppervine_hop.ogg) | Tropical overworld | A swinging xylophone riff gives way to harmonica at 0:13. Two pan flutes take over at 0:26, then the original riff returns at 0:51. |
| [Peppervine Hop (Tight Mix)](07_peppervine_hop_tight.ogg) | Alternate take | The bass and kick land together on one and three. The opening riff has a lighter swing and fewer drum fills. |
| [Peppervine Hop (Brisk Mix)](07_peppervine_hop_brisk.ogg) | Alternate take | At 168 BPM, short bass octaves and chords on the offbeats give the riff more lift. |
| [Kite Hill](08_kite_hill.ogg) | Overworld | A five-note tune opens the song. The harmonica takes the next verse at 0:13, then the melody returns in two voices at 0:27. |
| [Wait Up!](09_wait_up.ogg) | Overworld | The opening pan flute call passes to harmonica at 0:15. Flute and xylophone trade it at 0:29, then the main tune returns in harmony at 0:44. |

## Sound sources

Tracks 1–6 use BRR instrument samples from the local SPC files in `resources/original_songs` and `resources/original_songs_yi`. [studio.py](studio.py) lists the files and sample slots. It imports only the SPC reader and BRR decoder from the existing composer. The scores in [songs.py](songs.py) are new. The renderer never reads `assets/music`.

Track 7 has its own score in [peppervine.py](peppervine.py). It reads the instrument banks from the SPC files inside `resources/floralfrolic.zip` and `resources/junglejam.zip` and layers in the SNES bass sample from track 3. Leave the archives zipped. The shaker plays equally in both channels with no echo.

Track 8 has a separate score in [kite_hill.py](kite_hill.py). It uses the same two zipped SPC banks for its leads, mallets and percussion, with SNES bass and guitar from the original song folder.

Track 9 builds on the [solo pan flute sketch](wait_up.ogg). The [full arrangement](wait_up_full.py) uses the same two zipped instrument banks as tracks 7 and 8, plus SNES samples listed in `studio.py`.

The renders are 32 kHz stereo Ogg Vorbis with custom envelopes, bends and stereo echo. The arrangements can use more than the eight simultaneous voices available on SNES hardware.

## Editing and rendering

Run from this folder with Python 3.9+, NumPy, FFmpeg with libvorbis, and the local SPC folders available. Most scores use one sixteenth note per step. Sunflower Parade uses triplet eighths while Kite Hill and Wait Up! use swung eighths. A dash extends a note by a step, a dot rests for a step, and a vertical bar starts the next measure. An exclamation mark accents a note, an apostrophe shortens it, and a tilde scoops into it.

```sh
python3 -B songs.py                 # Tracks 1–6
python3 -B songs.py parade canopy   # Just tracks 5 and 6
python3 -B peppervine.py            # Original track 7
python3 -B peppervine.py --tight    # Track 7 with a steadier backbeat
python3 -B peppervine.py --brisk    # Track 7 at 168 BPM
python3 -B kite_hill.py             # Track 8
python3 -B wait_up_full.py          # Track 9
```

The renderer writes only the selected Ogg files in this directory. The track names for `songs.py` are `relay`, `picnic`, `aquarium`, `comet`, `parade` and `canopy`.
