#!/usr/bin/env python3
"""make_sounds.py OUT [CARTRIDGES.zip]: writes a state of Dexed for each sound in voices.txt, OUT/<name>.state, and a sounds.txt line
for each to stdout. With CARTRIDGES.zip also the cartridge that Dexed carries inside itself: the first 32 of these sounds."""
import os
import struct
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))


def numbers(text):
    return [int(x) for x in text.split()]


def read():
    lines = [l.strip() for l in open(os.path.join(HERE, "voices.txt"), encoding="ascii")]
    lines = [l for l in lines if l and l[0] != "#"]
    for at in range(0, len(lines), 7):
        head, ops = lines[at].split("|"), []
        if lines[at][0] != "=" or len(head) != 5:
            sys.exit(f"not the start of a sound: {lines[at]}")
        for line in lines[at + 1:at + 7]:
            part = line.split("|")
            ratio, detune, level = part[0].split()
            ratio, detune, level = float(ratio), int(detune), int(level)
            coarse = int(ratio)
            fine = round((ratio / (coarse or 0.5) - 1) * 100)
            rates, levels, (velocity, scaling, ams) = numbers(part[1]), numbers(part[2]), numbers(part[3])
            left, right = numbers(part[4]) if len(part) > 4 else (0, 0)
            values = rates + levels + [39, left, right, 0, 0, scaling, ams, velocity, level, 0, coarse, fine, detune]
            if len(values) != 21 or not 0 <= fine <= 99 or not -7 <= detune <= 7 or max(values) > 99 or max(velocity, scaling) > 7 or ams > 3:
                sys.exit(f"{lines[at]}: {line}")
            ops.append(values)
        algorithm, feedback = numbers(head[1])
        yield head[0][1:].strip(), algorithm, feedback, numbers(head[2]), int(head[3]), float(head[4]), ops


NAMES = ["egRate1", "egRate2", "egRate3", "egRate4", "egLevel1", "egLevel2", "egLevel3", "egLevel4", "breakpoint", "lScaleDepth",
         "rScaleDepth", "lKeyScale", "rKeyScale", "rateScaling", "ampModeSens", "keyVelocity", "outputLevel", "mode",
         "frequencyCoarse", "frequencyFine", "detune"]


def state(voice):
    name, algorithm, feedback, (rate, delay, pitch, amp, wave, sens), transpose, output, ops = voice
    p = {"output": output, "algorithm": algorithm, "feedback": feedback, "lfoRate": rate, "lfoDelay": delay, "lfoPmDepth": pitch,
         "lfoAmpDepth": amp, "lfoKeySync": 0, "oscKeySync": 1, "lfoWaveform": wave, "transpose": transpose, "pitchModSens": sens,
         "pitchRangeUp": 2, "pitchRangeDown": 2, "engineType": 0}
    for i in range(1, 5):
        p[f"pitchEgRate{i}"], p[f"pitchEgLevel{i}"] = 99, 50
    for i, values in enumerate(ops):
        p.update({f"op{i + 1}{n}": v for n, v in zip(NAMES, values)})
    text = '<?xml version="1.0" encoding="UTF-8"?> <root version="1.1.0"><parameters>'
    text += "".join(f'<PARAM id="{k}" value="{float(v)}"/>' for k, v in p.items())
    text += f'</parameters><profile><midiCCMappings/></profile><cartridge program="0" voiceName="{name[:10]}"/></root>'
    raw = text.encode()
    return struct.pack("<II", 0x21324356, len(raw)) + raw + b"\0"


def packed(voice):
    name, algorithm, feedback, (rate, delay, pitch, amp, wave, sens), transpose, _, ops = voice
    b = b""
    for v in reversed(ops):
        b += bytes(v[:11] + [v[11] | v[12] << 2, v[13] | (v[20] + 7) << 3, v[14] | v[15] << 2, v[16], v[17] | v[18] << 1, v[19]])
    return b + bytes([99] * 4 + [50] * 4 + [algorithm - 1, feedback | 8, rate, delay, pitch, amp, wave << 1 | sens << 4, transpose + 24]) + name[:10].ljust(10).encode()


def main(out, cartridges=None):
    os.makedirs(out, exist_ok=True)
    voices = list(read())
    for v in voices:
        file = v[0].lower().replace(" ", "-") + ".state"
        with open(os.path.join(out, file), "wb") as f:
            f.write(state(v))
        print(f"{v[0]} | {os.path.basename(out)}/{file} |")
    if cartridges:
        body = b"".join(packed(v) for v in voices[:32])
        body = b"\xf0\x43\x00\x09\x20\x00" + body + bytes([-sum(body) & 127]) + b"\xf7"
        assert len(body) == 4104
        with zipfile.ZipFile(cartridges, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr(zipfile.ZipInfo("Dexed_01.syx", (2026, 1, 1, 0, 0, 0)), body)


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    main(*sys.argv[1:])
