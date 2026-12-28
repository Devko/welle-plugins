# A plug-in for WELLE, from the start

## How WELLE runs it

- Each plug-in runs in a process of its own, locked in: it sees its own folder (read only), an empty `/tmp`, and nothing
  else. No network, no other process, no way to start one. If it crashes, WELLE plays on and starts it again.
- **44,100 Hz, at most 64 frames a block**, 32-bit float, stereo. A block lasts 1.45 ms. A plug-in that is late too often is
  heard as gaps; one that takes 150 ms for a block is ended and started again.
- The processor is an Intel Atom E3940: four slow cores **without AVX**. WELLE needs most of them. Aim at a tenth of a core;
  the checker says what it expects.
- At most 1.2 GB of address space.
- There is no window. A plug-in's own interface is never opened: what is not a parameter can't be reached.
- WELLE does not move other tracks to match a late one. A plug-in that reports latency belongs on the MASTER slots.

## Where it plays

| KIND | Where | Knobs |
|---|---|---|
| `SYNTH` | the machine CLAP SYNTH on a track | 15 quick knobs, and every parameter on ALL |
| `EFFECT` | PLUG-IN in any effect slot: track, group, return, master | 6 |
| `NOTES` | PLUG-IN in a track's MIDI FX, one a track | 2 |

A synth gets notes with velocity, and its answer is mixed in the same block. An effect's or a MIDI plug-in's comes one block
later. All get tempo, position and whether the song runs.

A MIDI plug-in must end every note it starts. WELLE ends what is left when the plug-in goes away, not before.

## The folder

```
my-synth/            the folder's name is the plug-in's id: a-z, 0-9 and -, at most 23 characters. It never changes.
  plugin.txt
  sounds.txt
  plugin.clap
  ...                presets, wavetables, anything it reads
```

**plugin.txt**

```
WELLE PLUGIN 1
NAME = MY SYNTH                  at most 11 characters
KIND = SYNTH                     SYNTH, EFFECT or NOTES
FILE = plugin.clap
CLAP = org.example.my-synth      which plug-in of the file
KNOB 1 = 0 CUTOFF                the parameter's CLAP id, and a name if its own is longer than 11 characters
KNOB 2 = 7
ENV MY_DATA = share              a variable that names a folder of yours, if it looks for one
```

`build/host list plugin.clap` prints the parameters as KNOB lines. Put what a player turns most on 1 to 8: those are on the
first page. Knobs named CUTOFF, RESONANCE, FILTER ENV and FILTER DEC, or ATTACK, DECAY, SUSTAIN and RELEASE, are drawn as a curve.

**sounds.txt**, a line a sound, at most 200 (WELLE shows at most 16 sounds of all EFFECT plug-ins together, and 16 of all NOTES):

```
START     |                         | 0.3333 0.4737 0.6000
WARM PAD  | presets/warm pad.state  | 0.2000 0.8000 0.7000
```

The name has at most 17 characters. The file is a preset your plug-in loads (the CLAP preset-load extension), or a state it
saved; none is how it starts. The numbers are where the knobs stand in that sound, 0 to 1. Leave them out and let
`build/host sounds my-synth` write them.

## Your parameters become pages

On WELLE a player reaches every parameter of a synth, not only the 15 on the knobs. **You draw no pages.** WELLE reads the
parameters' names and modules from the plug-in and makes the pages itself: a map of the groups, eight parameters at a time on
the eight knobs, a search by letters. It needs WELLE 0.2.0-dev39 and PLUG-IN SUPPORT 2, or newer.

- **The `KNOB` lines are the quick knobs it starts with**: 1 to 8 on SOUND, 9 to 15 on MORE. A player can put any other parameter
  there. Steps, scenes, macros and LFOs reach the quick knobs only, so give them what is worth moving.
- This is for `SYNTH`. An `EFFECT` keeps its 6 knobs, a `NOTES` plug-in its 2; their other parameters are not reached.

**What makes good pages**

| In the plug-in | On the page |
|---|---|
| `module` of the parameter, such as `Osc 1` or `Filter` | The group. Of a path such as `Voice/Osc 1` only the last part counts |
| No `module` | Group GENERAL |
| More than 12 parameters in one module | Split by the names' first words, where six or more begin alike: `LFO 1 Rate`, `LFO 1 Shape`, ... become a group LFO 1 |
| `name`: `Filter Cutoff` in the module `Filter` | Cutoff. The group's name is not repeated |
| The order of the parameters | The order on the page. Put what belongs together next to each other |
| Attack, Decay, Sustain and Release among the same eight | Drawn as an envelope |
| `CLAP_PARAM_IS_STEPPED` | A choice, turned place by place. Without it an effect's type is a knob with 1000 values |
| `value_to_text` | What the player reads. Short, with the unit: `192 Hz`, `Sine` |
| The text `-` | Not in use now: greyed out. Good for the values of an effect that is off |
| `CLAP_PARAM_IS_HIDDEN`, `IS_READONLY`, `IS_BYPASS` | Not shown |

- **Lengths:** a group's name has at most 15 characters, a parameter's 31. At most 1024 parameters in 128 groups.
- **Ids never change.** Projects and presets store a parameter by its CLAP id, not by its name or place.
- **A parameter that changes others**, such as an effect's type, may give them new values and names. Report the new names with
  `clap_host_params.rescan`. WELLE sends the type first and the player's own values after it.
- A player's changes are kept beside your sound: a track holds up to 64 of them.
- `value_to_text` is asked often, on the main thread. Keep it quick.

To see how your parameters are grouped, open the synth on WELLE: **PLUG-IN**, and **PLUG-IN** again.

## Build

```sh
g++ -std=c++17 -O2 -march=goldmont -fPIC -shared -fvisibility=hidden \
    -static-libstdc++ -static-libgcc -Iinclude -o plugin.clap plugin.cpp
```

`-march=goldmont` is the Maschine+'s processor. A plug-in built elsewhere has to work without AVX: many choose at the start,
some just crash. WELLE brings glibc 2.44 and the usual libraries a plug-in wants before it opens a window (X11, freetype,
fontconfig); the full list is `RUNTIME` in [tools/check.py](../tools/check.py). Link everything else into the plug-in.

On the sound thread allocate nothing, lock nothing and open no file. `template/plugin.hpp` keeps the CLAP part away from you:
a plug-in is then its knobs, `note()`, `set()` and `process()`.

## Check

```sh
python3 tools/check.py my-synth
```

It plays every sound, turns the knobs meanwhile, and writes what it heard to `build/heard/my-synth.wav`: listen to it. It
runs the plug-in with your rights; use a container for one you did not write.

## On the Maschine+

Copy the folder to `Plugins/` on WELLE's stick and start the Maschine+ again.
