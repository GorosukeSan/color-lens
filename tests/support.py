"""Shared by the tests: the programs, a data directory of their own, and PNG files without other packages."""
import atexit
import json
import os
import pathlib
import shutil
import struct
import subprocess
import tempfile
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
BIN = pathlib.Path(os.environ.get("COLOR_LENS_BIN", ROOT / "bin"))
CLI = BIN / "ColorLensCli.exe"
GUI = BIN / "ColorLens.exe"

# Everything the programs write goes here, never into the settings of the person who runs the tests.
HOME = pathlib.Path(tempfile.mkdtemp(prefix="color-lens-test-")).resolve()
atexit.register(shutil.rmtree, HOME, ignore_errors=True)
ENVIRONMENT = dict(os.environ, COLOR_LENS_HOME=str(HOME), COLOR_LENS_EXE=str(CLI))
ENVIRONMENT.pop("__COMPAT_LAYER", None)


def cli(*arguments, home=HOME):
    """Runs the command line and returns its JSON answer, after checking that it fits the exit code."""
    done = subprocess.run([CLI, *map(str, arguments)], env=dict(ENVIRONMENT, COLOR_LENS_HOME=str(home)), capture_output=True, timeout=60,
                          creationflags=subprocess.CREATE_NO_WINDOW)
    lines = done.stdout.decode("utf-8").splitlines()
    assert len(lines) == 1, f"expected one line, got {lines}"
    answer = json.loads(lines[0])
    assert (done.returncode == 0) == answer["ok"], (done.returncode, answer)
    return answer


def write_png(path, width, height, pixels, channels=3):
    """pixels: rows from the top, one tuple per pixel."""
    rows = b"".join(b"\0" + b"".join(bytes(p) for p in pixels[y * width:(y + 1) * width]) for y in range(height))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", width, height, 8, {3: 2, 4: 6}[channels], 0, 0, 0)
    pathlib.Path(path).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(rows)) +
                                   chunk(b"IEND", b""))


def read_png(path):
    """Returns width, height and the pixels as (r, g, b) tuples, for 8-bit RGB and RGBA files."""
    data = pathlib.Path(path).read_bytes()
    position, compressed = 8, b""
    width = height = channels = 0
    while position < len(data):
        length, kind = struct.unpack(">I4s", data[position:position + 8])
        body = data[position + 8:position + 8 + length]
        if kind == b"IHDR":
            width, height, depth, color, _, _, interlaced = struct.unpack(">IIBBBBB", body)
            assert depth == 8 and color in (2, 6) and not interlaced
            channels = {2: 3, 6: 4}[color]
        elif kind == b"IDAT":
            compressed += body
        position += length + 12
    raw = zlib.decompress(compressed)
    stride = width * channels
    previous, pixels = bytearray(stride), []
    for y in range(height):
        start = y * (stride + 1)
        method, row = raw[start], bytearray(raw[start + 1:start + 1 + stride])
        for i in range(stride):
            left = row[i - channels] if i >= channels else 0
            up = previous[i]
            corner = previous[i - channels] if i >= channels else 0
            if method == 1:
                row[i] = (row[i] + left) & 255
            elif method == 2:
                row[i] = (row[i] + up) & 255
            elif method == 3:
                row[i] = (row[i] + (left + up) // 2) & 255
            elif method == 4:
                guess = left + up - corner
                nearest = min((abs(guess - left), 0, left), (abs(guess - up), 1, up), (abs(guess - corner), 2, corner))
                row[i] = (row[i] + nearest[2]) & 255
        pixels += [tuple(row[x:x + 3]) for x in range(0, stride, channels)]
        previous = row
    return width, height, pixels
