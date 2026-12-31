"""The filters once more, written from the publications and independent of the C++ code.

machado2009.json holds the matrices as colour-science publishes them.
"""
import json
import pathlib

MACHADO = json.loads((pathlib.Path(__file__).parent / "data" / "machado2009.json").read_text())
BRETTEL_NORMAL = (0.03901, -0.02788, -0.01113)
BRETTEL_1 = ((1.01277, 0.13548, -0.14826), (-0.01243, 0.86812, 0.14431), (0.07589, 0.80500, 0.11911))
BRETTEL_2 = ((0.93678, 0.18979, -0.12657), (0.06154, 0.81526, 0.12320), (-0.37562, 1.12767, 0.24796))
LUMINANCE = (0.2126, 0.7152, 0.0722)


def decode(value):
    c = value / 255
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def encode(linear):
    c = min(max(linear, 0.0), 1.0)
    return 255 * (c * 12.92 if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055)


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def blend(a, b, t):
    return [x + (y - x) * t for x, y in zip(a, b)]


def simulate(rgb, kind, severity):
    if kind == "none":
        return rgb
    if kind == "achroma":
        return [dot(LUMINANCE, rgb)] * 3
    if kind == "tritan":
        plane = BRETTEL_1 if dot(BRETTEL_NORMAL, rgb) >= 0 else BRETTEL_2
        return blend(rgb, [dot(row, rgb) for row in plane], severity / 100)
    table = MACHADO[{"protan": "Protanomaly", "deutan": "Deuteranomaly"}[kind]]
    step, rest = divmod(severity, 10)
    lower, upper = table[step], table[min(step + 1, 10)]
    return [dot(blend(a, b, rest / 10), rgb) for a, b in zip(lower, upper)]


def correct(rgb, kind, severity):
    r, g, b = (x - y for x, y in zip(rgb, simulate(rgb, kind, severity)))
    shift = (r + 0.7 * b, g + 0.7 * b, 0) if kind == "tritan" else (0, 0.7 * r + g, 0.7 * r + b)
    return [x + y for x, y in zip(rgb, shift)]


def apply(color, kind, severity=100, mode="simulate"):
    """The unrounded 0-255 values that an 8-bit color turns into."""
    rgb = [decode(v) for v in color]
    return tuple(encode(v) for v in (correct if mode == "correct" else simulate)(rgb, kind, severity))
