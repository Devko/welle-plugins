# Plug-ins for WELLE

[WELLE](https://welle.einblick.dev) is alternative firmware for the Maschine+. It plays
[CLAP](https://cleveraudio.org) plug-ins: synths, effects and MIDI effects. This repository has what you need to make one,
and the plug-ins that are on WELLE's list.

> **State, 28 December 2026: in development.** The DEV builds play plug-ins, and Surge XT, OB-Xf and Dexed have run on one
> Maschine+. The format may still change.

## Feedback on WELLE

[Issues](https://github.com/Devko/welle-plugins/issues) here are for everything about WELLE, not only plug-ins:
[report a problem or ask for a feature](https://github.com/Devko/welle-plugins/issues/new/choose). Everybody can read them.
For something that should not be public, mail [welle@einblick.dev](mailto:welle@einblick.dev).

## Make one

```sh
make                                      # the checker and three small plug-ins, into build/
cp -r template/synth ~/my-synth           # or template/effect, template/notes
make check                                # what your plug-in will have to pass
```

You need Linux on a PC (WSL will do), g++ and Python 3. [docs/GUIDE.md](docs/GUIDE.md) is the way from there to a
plug-in on the Maschine+. A plug-in made with another framework works as well: WELLE only sees the `.clap` file.

## Get one on the list

The list is what a player finds under Plug-ins in WELLE's FILES. [docs/LISTING.md](docs/LISTING.md) says what has to be true of
a plug-in and how to propose it: a pull request that adds a folder to [plugins/](plugins).

## What is where

| Folder | |
|---|---|
| `template/` | three small plug-ins to start from: a synth, an echo, a MIDI plug-in |
| `include/clap/` | the CLAP headers |
| `tools/` | `check.py` and the small host it plays plug-ins with |
| `plugins/` | what is on the list: a folder a plug-in, text only |
| `docs/` | the guide, and the rules of the list |

Code here is under the [MIT licence](LICENSE), so your plug-in made from a template can be under any licence. The plug-ins on
the list have their own.

WELLE is not affiliated with Native Instruments. Maschine is their trademark.
