"""Generate the bundled CRT's seamless analog noise GIF with no external assets."""
import math
from pathlib import Path
import random
import struct


def snow():
    w, h, frames = 192, 144, 24
    size = struct.pack("<HH", w, h)
    randomizer = random.Random(421)
    gif = bytearray(b"GIF89a" + size + b"\xf3\0\0")
    for level in range(16):
        tone = 13 + level * 15
        gif.extend((round(tone * .93), tone, min(255, round(tone * 1.07))))
    gif.extend(b"!\xff\x0bNETSCAPE2.0\x03\x01\0\0\0")
    for frame in range(frames):
        # A weak rolling interference bar moves through one full cycle per loop.
        gif.extend(b"!\xf9\x04\x04\x04\0\0\0,\0\0\0\0" + size + b"\0\x04")
        pixels = []
        for y in range(h):
            phase = math.tau * (y / h - frame / frames)
            bias = 7.5 + .55 * math.sin(phase) + .26 * math.sin(phase * 3)
            bias += .35 * math.cos(math.tau * frame / frames) + randomizer.uniform(-.38, .38)
            for x in range(w):
                pixels.append(max(0, min(15, round(bias + randomizer.gauss(0, 3.85)))))
        # 16 gray levels. Clear the dictionary every 14 pixels to keep
        # all GIF LZW symbols at five bits even for uncompressible noise.
        stream = bytearray()
        bits = count = 0
        for i in range(0, len(pixels), 14):
            codes = [16] + pixels[i:i + 14]
            if i + 14 >= len(pixels):
                codes.append(17)
            for code in codes:
                bits |= code << count
                count += 5
                if count >= 8:
                    stream.append(bits & 255)
                    bits >>= 8
                    count -= 8
        if count:
            stream.append(bits)
        for i in range(0, len(stream), 255):
            chunk = stream[i:i + 255]
            gif.append(len(chunk))
            gif.extend(chunk)
        gif.append(0)
    return gif + b";"


if __name__ == "__main__":
    (Path(__file__).resolve().parents[1] / "server/assets/tv/screen.gif").write_bytes(snow())
