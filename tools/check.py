#!/usr/bin/env python3
"""check.py: is a plug-in's folder ready for WELLE?

  python3 tools/check.py <folder> [<folder> ...]

It reads plugin.txt and sounds.txt, looks at what the .clap file needs, then plays every sound with build/host and writes
what it heard to build/heard/<folder>.wav. The host runs the plug-in with your rights: check strangers' plug-ins in a
container. 0: READY, 1: something to repair.
"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
KINDS = {"SYNTH": 15, "EFFECT": 6, "NOTES": 2}   # how many knobs WELLE has for it
# What WELLE brings for plug-ins. Anything else has to be linked into the plug-in or lie in its folder, found by $ORIGIN.
RUNTIME = {"ld-linux-x86-64.so.2", "libc.so.6", "libm.so.6", "libdl.so.2", "libpthread.so.0", "librt.so.1",
           "libstdc++.so.6", "libgcc_s.so.1", "libX11.so.6", "libXcursor.so.1", "libXext.so.6", "libXinerama.so.1",
           "libXrandr.so.2", "libfontconfig.so.1", "libfreetype.so.6", "libasound.so.2", "libz.so.1"}


class Check:
    def __init__(self, folder):
        self.folder, self.bad = folder, 0

    def fault(self, text):
        print("FAIL", text)
        self.bad += 1

    def text(self, name):
        try:
            with open(os.path.join(self.folder, name), encoding="ascii") as f:
                return f.read().splitlines()
        except FileNotFoundError:
            self.fault(f"{name} is missing")
        except UnicodeDecodeError:
            self.fault(f"{name}: plain ASCII only")
        return []

    def below(self, path, what):
        if path.startswith("/") or ".." in path.split("/") or len(path) > 191:
            self.fault(f"{what}: {path} is not a path below the folder of at most 191 characters")
            return False
        if not os.path.exists(os.path.join(self.folder, path)):
            self.fault(f"{what}: {path} is not there")
            return False
        return True

    def info(self):
        lines, got, knobs = self.text("plugin.txt"), {}, {}
        if not lines or lines[0].strip() != "WELLE PLUGIN 1":
            self.fault("plugin.txt: the first line has to be WELLE PLUGIN 1")
        for line in lines[1:]:
            key, eq, value = (x.strip() for x in line.partition("="))
            if not eq:
                continue
            if m := re.fullmatch(r"KNOB (\d+)", key):
                knobs[int(m[1])] = value
            elif key.startswith("ENV "):
                self.below(value, key)
            else:
                got[key] = value
        for key in ("NAME", "KIND", "FILE", "CLAP"):
            if not got.get(key):
                self.fault(f"plugin.txt: {key} is missing")
        if not re.fullmatch(r"[A-Z0-9][A-Z0-9 +&.-]{0,10}", got.get("NAME", "")):
            self.fault("NAME: 1 to 11 capitals, digits, spaces and + & . -")
        most = KINDS.get(got.get("KIND"), 0)
        if not most:
            self.fault("KIND is SYNTH, EFFECT or NOTES")
        for n, value in knobs.items():
            if most and not 1 <= n <= most:
                self.fault(f"KNOB {n}: {got['KIND']} has knobs 1 to {most}")
            m = re.fullmatch(r"(\d+)(?:\s+(.{1,11}))?", value)
            if not m:
                self.fault(f"KNOB {n} = the parameter's number, then a name of at most 11 characters if you give one")
        return got

    def sounds(self):
        names = set()
        for line in self.text("sounds.txt"):
            if "|" not in line:
                continue
            part = [x.strip() for x in line.split("|")]
            if not 1 <= len(part[0]) <= 17:
                self.fault(f"sound {part[0]!r}: 1 to 17 characters")
            if part[0] in names:
                self.fault(f"sound {part[0]} is there twice")
            names.add(part[0])
            if part[1]:
                self.below(part[1], f"sound {part[0]}")
            if len(part) < 3 or not part[2]:
                self.fault(f"sound {part[0]} has no knob values: run build/host sounds {self.folder}")
        if len(names) > 200:
            self.fault("more than 200 sounds: WELLE reads the first 200")

    def file(self, path):
        out = subprocess.run(["readelf", "-dhW", path], capture_output=True, text=True).stdout
        if "X86-64" not in out:
            return self.fault(f"{path} is not a program for x86-64 Linux")
        near = os.listdir(os.path.dirname(path))
        for lib in re.findall(r"\(NEEDED\).*\[(.+)\]", out):
            if lib not in RUNTIME and lib not in near:
                self.fault(f"it needs {lib}, which WELLE does not bring: link it into the plug-in")
        versions = re.findall(r"GLIBC_2\.(\d+)", subprocess.run(["readelf", "-VW", path], capture_output=True, text=True).stdout)
        if versions and max(map(int, versions)) > 44:
            self.fault("it needs a glibc newer than 2.44")

    def run(self):
        folder = os.path.normpath(self.folder)
        ident = os.path.basename(folder)
        print(f"--- {ident}")
        if not re.fullmatch(r"[a-z0-9][a-z0-9-]{0,22}", ident):
            self.fault("the folder's name: a to z, 0 to 9 and -, at most 23 characters")
        got = self.info()
        self.sounds()
        if got.get("FILE") and self.below(got["FILE"], "FILE"):
            self.file(os.path.join(folder, got["FILE"]))
        if not self.bad:
            heard = os.path.join(HERE, "build", "heard")
            os.makedirs(heard, exist_ok=True)
            try:
                r = subprocess.run([os.path.join(HERE, "build", "host"), "run", os.path.abspath(folder), os.path.join(heard, ident + ".wav")], timeout=600)
            except subprocess.TimeoutExpired:
                self.fault("it hung")
            else:
                if r.returncode < 0:
                    self.fault(f"it crashed, signal {-r.returncode}")
                elif r.returncode:
                    self.bad += 1
        print("NOT READY" if self.bad else "ready for the list")
        return self.bad


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    sys.exit(1 if sum(Check(f).run() for f in sys.argv[1:]) else 0)
