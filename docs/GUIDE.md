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
| `SYNTH` | the machine CLAP SYNTH on a track | 15 |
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
