# V32SYNTH in v32cc: `#tone` and `<v32synth.h>`

V32SYNTH is a tone synth shared by the v32 tools (v32lua, v32cc, v32c++, V32BASIC, v32as): one `.tone` text file holds
instruments, songs and sound effects; the compiler turns it into a table in ROM plus one short looped sound per waveform,
and a small player built on the Vircon32 SPU plays it note by note, a frame at a time. A song costs 2 words a note instead
of the seconds of 44.1 kHz audio a VSND needs. The format and the player behave the same in every tool, so a `.tone` file
moves between languages unchanged.

## Using it

```c
#tone tunes "music/chiptune.tone"      // NAME "file", relative to the source file (or the -I paths)
#title "Synth demo"
#include "input.h"
#include "time.h"

void main()
{
    synth_play( tunes_theme );               // a song from the file
    while( true )
    {
        if( gamepad_button_a() == 1 ) synth_sfx( tunes_coin );
        if( gamepad_button_b() == 1 ) synth_note( 12, tunes_lead, 72, 20, 15 );
        synth_update();                      // once a frame, before end_frame()
        end_frame();
    }
}
```

`#tone NAME "file"`:

* reads and checks the file (an error names the `.tone` file and its line);
* adds one `#sound` per waveform the file uses, `v32synth_<wave>`, from `v32synth_<wave>.wav`, a file the compiler writes
  next to the `.tone` (it is rewritten only when its bytes change, so `make` does not see it as new every time). The ROM
  XML lists the matching `.vsnd`, and the build scripts that `--rom-xml` writes convert the WAVs as they do any `#sound`;
* includes `<v32synth.h>`, the player;
* defines `const int v32synth_bank_NAME[]`, in ROM, and a macro for each name in the file: `NAME_theme` for a song or a
  sound effect, `NAME_lead` for an instrument. They are `const int *`, addresses in the bank, and work in any expression;
* adds the `.tone` to the dependencies (`-MD`, `-M`).

`NAME` is an identifier; one program may have several banks (`#tone music "..."` and `#tone fx "..."`), each with its own
names. With separate compilation, put the `#tone` line in a header that every unit includes, like the other cartridge hints:
the bank links once. The waveform sounds take sound numbers in `#sound` order, which with `-c` is counted per unit, so keep
the `#tone` before the unit's other `#sound` lines, or in the same header as them.

The player uses SPU channels 4 to 15 (8 voices for music, 4 for effects). Keep your own `play_sound` / `select_channel`
calls on channels 0 to 3.

## Functions (`<v32synth.h>`)

| Call | Does |
|---|---|
| `synth_update()` | advance every voice by one frame. Call it once a frame. |
| `synth_play(cue)` | start a song (or sfx) on the music voices; the song that was playing stops |
| `synth_sfx(cue)` | start a song or sfx on the effect voices, round robin (effects can overlap) |
| `synth_stop(cue)` | stop the voices that play that cue |
| `synth_stop_music()` | stop the music voices (effects play on) |
| `synth_playing(cue)` | 1 while a voice plays that cue, else 0 |
| `synth_music_playing()` | 1 while any music voice plays |
| `synth_note(voice, inst, note, frames, volume)` | one note: `voice` 1..12, `inst` an instrument (`NAME_lead`), `note` a MIDI number (60 = middle C; 0 releases the voice), `frames` how long before the release (0 = held), `volume` 0..15 |
| `synth_volume(v)` | master volume, 0..15 (default 15) |
| `synth_volume_music(v)` | volume of the music voices (1 to 8, SPU channels 4 to 11), 0..15 (default 15) |
| `synth_volume_sfx(v)` | volume of the effect voices (9 to 12, SPU channels 12 to 15), 0..15 (default 15) |
| `synth_volume_voice(voice, v)` | volume of one voice, 1..12, 0..15 (default 15); other voice numbers are ignored |

Cue and instrument arguments are the addresses that `#tone` defines; nothing is checked at run time.

## Costs (v32sim, 20261225)

| Program | Cycles a frame (of 250,000) |
|---|---|
| `synth_update()` with nothing playing | 332 |
| a 7-voice song and 4 effects (`chiptune.tone`) | 3,046 mean, 6,582 p95, 8,241 max |

The player and `chiptune.tone`'s bank are about 13 KB of the program; the waveforms are about 28 KB
of the cartridge (16 KB of it the long `noise` wave, only if an instrument uses it). Audio from a v32cc cartridge and from
the same `.tone` in v32lua is the same, sample for sample.

## Previewing

`v32tone` (from v32lua) renders a song or effect to a WAV without a cartridge, checks a file for clipping, imports MIDI,
and bakes a song into a single VSND when you would rather play it with `play_sound`:

```
v32tone check  music/chiptune.tone
v32tone render music/chiptune.tone theme theme.wav
v32tone midi   song.mid -o song.tone
```

## The `.tone` format (format 1)

A line-based text file. Comments: `#` at the start of a line, or `;` or `//`
anywhere. Names are letters, digits and `_`, case sensitive.

```
tempo 132

instrument lead wave=pulse25 vol=0.6 adsr=1,8,0.6,10 vibrato=0.15,6,12
instrument bass wave=nestri  vol=0.8 adsr=0,4,0.8,3
instrument kick wave=sine    vol=0.8 adsr=0,6,0,0 slide=-1.6 pitch=c3

song theme loop
1: @lead o4 l8 [e g a >c< b a g e]2
2: @bass o2 l8 [c c >c< c a a >a< a]2
3: @kick l4 [c c c c]4
end

sfx coin
1: @lead o6 l32 b >e8
end
```

### `tempo N`

Default tempo in beats a minute (default 120) for the songs after it. A
quarter note lasts `3600 / N` frames.

### `instrument NAME key=value ...`

| Key | Value | Default |
|---|---|---|
| `wave=` | `sine` `triangle` `nestri` `saw` `square` `pulse25` `pulse12` `noise` `pnoise` `epiano` `organ` `strings` `reed` `flute` `brass` `marimba` `choir` (`pulse75` = `pulse25`, `pulse50` = `square`) | `square` |
| `vol=` | 0 to 1 | 0.5 |
| `adsr=` or `env=` | attack, decay (frames), sustain (0 to 1), release (frames) | `0,0,1,4` |
| `vibrato=` or `vib=` | depth (semitones), rate (Hz)[, delay (frames)] | none |
| `slide=` | semitones a frame (negative: down), from the note-on | 0 |
| `detune=` | semitones (fractions allowed) | 0 |
| `pitch=` | a note (`c3`, `f#5`): every note plays at this pitch (drums) | none |
| `arp=` | up to 4 semitone offsets, cycled (`0,4,7` = major chord) | none |
| `arpspeed=` | frames per arpeggio step | 2 |

Instruments are numbered in file order (from 0) across all banks of a
program, in hint order. At most 255.

### `song NAME [loop] [tempo=N]` ... `end`, `sfx NAME [tempo=N]` ... `end`

A song or a sound effect: one to eight channel lines, `1:` to `8:` (or `A:`
to `H:`). A line may continue on the next line with the same label. `loop`
makes the song start again at its end, or at each line's `$`. Songs and
sound effects share one numbering (cues, from 0, in file order).

The difference: `synth_play` starts a song on the music voices (it stops the
song that was playing), `synth_sfx` starts an effect on the effect voices
(several can overlap, round robin).

### Channel lines: MML

| Command | Meaning |
|---|---|
| `c d e f g a b` | a note; `+` or `#` sharp, `-` flat; then an optional length and dots (`c4.`, `e8`) |
| `r` or `p` | rest, with an optional length |
| `n<0..127>[,len]` | a MIDI note number (`n60` = middle C; `n0` is a rest) |
| `l<len>` | default length (`l8` = eighths; default 4) |
| `o<0..9>`, `>`, `<` | octave (default 4; `o4 a` is 440 Hz), up, down |
| `&` | tie to the next note (`c4&c16`) |
| `^<len>` | lengthen the last note |
| `v<0..15>` | note volume (default 15), times the instrument volume |
| `q<1..8>` | gate: how much of each note sounds, in eighths (default 8: held to the next note) |
| `MN` `ML` `MS` | normal (q7), legato (q8), staccato (q6); `MF`/`MB` ignored |
| `t<bpm>` | tempo from here (this channel) |
| `k<n>` | transpose by n semitones (`k-2`) |
| `@name` or `@<n>` | instrument by name or number |
| `[ ... ]N` | repeat N times (nested) |
| `$` | loop point for a looping song (the line starts again here, not at its start) |
| `\|` | ignored (bar lines for reading) |

Lengths are rounded to whole frames when the song is compiled, with the
rounding error carried, so channels stay in step.

### Checks

The compiler (and `v32tone check`) refuses an unknown key, wave, instrument
or command, with the file and line. It warns when a looping song's
channels have different lengths (`channel 3 is 7.27 s of 14.55 s: it drifts
as the song loops`) and `v32tone check` warns when the mix would go past the
SPU's 16-bit range (the SPU wraps, it does not clip, so that is a loud
click): `TOO LOUD: wraps in N samples`.

## The player

### Waves

Each waveform the file uses is one SPU sound, looped from sample 0 to its
last sample. The SPU's loop period is `LoopEnd - LoopStart`, so a wave of
period P is stored as P + 1 samples, the last equal to the first, with
LoopEnd = P. Tonal waves: P = 256. `noise`: P = 4096 (a 15-bit LFSR, tap bit
1; the pitch of a noise note is scaled so that `c8` is a hiss and `c3` a
rumble). `pnoise`: P = 93 (tap bit 6). Peak amplitude 8000, so eight full
voices plus four effects at volume 1 fit in 16 bits in the usual case.

`epiano`, `organ`, `strings`, `reed`, `flute`, `brass`, `marimba` and `choir` are soft waves: a fixed mix of up to 14
harmonics, 257 samples like the other tonal waves. They have no hard edges, so they stay mellow where `saw` and the pulses buzz.

### Pitch

`speed = 2 ^ ((note + detune + slide + arp + vibrato - 69) / 12) * speedA4`,
with `speedA4 = 440 * P / 44100`. Notes are MIDI numbers (69 = A4 = 440 Hz).
Vibrato is a sine of the given depth and rate, starting after its delay;
slide adds its rate every frame; the arpeggio steps every `arpspeed` frames.

### Envelope and volume

Linear ADSR in frames: attack from 0 to 1, decay to the sustain level,
sustain until the note's gate ends, release to 0. Channel volume = level x
instrument volume x note volume (`v`/15) x master volume x the volume of the
voice's group (music or effects) x the voice's own volume, written every frame.

The voice decides the group: voices 1 to 8 are music, voices 9 to 12 effects, whatever started the note. Each level
(master, music, effects and the 12 per-voice levels) is 0..15, clamped, and divided by 15; they all start at 15. A change
applies at the next `synth_update()`, also to notes already sounding. Level 0 is silent, not stopped: the voices keep
stepping and `synth_playing` stays true. Starting or stopping a song, sfx or note changes no level.

### No clicks

A sound that jumps from one height to another clicks. A note that started at the beginning of its wave while the last one
still sounded, a note that stopped in the middle of a wave, or a short envelope that takes a big step in one frame would
do that, so the player hides those jumps for the waves that have none of their own: `sine`, `triangle`, `nestri` and the
soft waves.

- The bank has 65 heights of each of these waves (one every 4 samples), and the wave is stored so that it starts where it
  rises through zero.
- A note-on writes nothing to the SPU: what the voice was playing goes on until `synth_update()` steps the voice in the same
  frame. The new wave then starts (STOP, ASSIGN sound, PLAY; a sound can only be assigned to a stopped channel, and PLAY
  takes the loop flag from the sound) at the position where it is as high as what was heard last, going the same way if
  it can. Its attack starts from the volume that was still sounding instead of from 0.
- When a voice's volume changes by more than 0.03 in a frame, its position moves in the same way. If the wave is nowhere
  high enough at the new volume, the volume of that frame falls only so far that the crest of the wave is, and the rest
  follows in the next frames. If that frame would end near a crest again, it plays a little faster, to the next place
  where the wave is low. So `SPU_ChannelVolume` can be above the envelope's value for up to three frames.
- A note that is over, or stopped, plays on to the end of its wave's period (`SPU_ChannelLoopEnabled` = 0), a zero, and
  the channel stops there by itself: up to 256 samples of the wave, less than a frame for most notes.

`saw`, `square`, the pulses, `noise` and `pnoise` are made of jumps, so they start, step and stop at once.


### Timing

`synth_update()` does everything: per voice, the gate countdown, the song's events, the envelope, the pitch, then the SPU
speed and volume. Note lengths are whole frames (60 a second), rounded when the file is compiled with the error carried,
so channels stay in step.
