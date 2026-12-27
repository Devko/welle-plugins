# The list

A player gets plug-ins from the list in FILES. WELLE takes nothing that is not signed, and only WELLE's maker signs. A
plug-in that is not on the list still runs from the stick when its folder is copied there by hand; WELLE marks it “unchecked”.

## What has to be true

1. **Its source is open**, under a licence that lets us build it and pass it on, its sounds too. (Paid plug-ins may
   follow; there is no way for them yet.)
2. **We build it** from a fixed commit, with the script in your pull request. We publish no binary of anybody's.
3. `tools/check.py` says it is ready.
4. It does what it says. It holds no advertising, does not ask for an account, and does not look for the network.
5. Nothing in it belongs to somebody else: no ripped samples, no presets of a commercial synth, no maker's logo or name
   that suggests they had a part in it.

## How to propose one

A pull request that adds one folder to `plugins/`, text only:

```
plugins/my-synth/
  plugin.txt      as in the guide
  sounds.txt      with the knob values filled in
  source.txt      where it comes from (below)
  build.sh        builds it: gets the folder to fill as $1, runs without a question and without root
```

**source.txt**

```
VERSION = 1.2.0                                  goes up with every change
SOURCE = https://github.com/you/my-synth
COMMIT = 0123456789abcdef0123456789abcdef01234567
LICENCE = GPL-3.0-or-later                       as SPDX writes it
ABOUT = Two oscillators and a warm filter        one line, for the list
```

Say in the pull request what you tested and on what. We build it, run the checker in a container, listen, and play it on a
Maschine+. Then it is signed and goes on the list.

## Afterwards

- **A new version** is a pull request that raises VERSION and COMMIT. Keep the folder's name, the parameters' ids and the
  sounds' names: projects refer to them.
- **A fault:** open an issue here with the plug-in's name and version. One that harms is taken off the list at once; it stays
  on the sticks that have it.
