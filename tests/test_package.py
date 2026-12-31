"""What scripts/package.ps1 accepts, on a copy of the files that it packs. Needs no desktop."""
import os
import shutil
import struct
import subprocess
import unittest
import zipfile

from support import BIN, HOME, ROOT


class Package(unittest.TestCase):
    def setUp(self):
        self.root = HOME / "package"
        self.addCleanup(shutil.rmtree, self.root)
        (self.root / "bin").mkdir(parents=True)
        (self.root / "scripts").mkdir()
        for name in ("VERSION", "LICENSE", "THIRD_PARTY_NOTICES.md", "scripts/package.ps1"):
            shutil.copy(ROOT / name, self.root / name)
        for name in ("ColorLens.exe", "ColorLensCli.exe"):
            shutil.copy(BIN / name, self.root / "bin")
        self.program = self.root / "bin" / "ColorLens.exe"

    def package(self):
        done = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", self.root / "scripts" / "package.ps1"],
                              capture_output=True, timeout=60)
        return done.returncode, "".join((done.stdout + done.stderr).decode("utf-8", "replace").split())

    def test_clean_programs_are_packed(self):
        self.assertEqual(self.package()[0], 0)
        packed, = (self.root / "dist").glob("*.zip")
        self.assertEqual(sorted(zipfile.ZipFile(packed).namelist()),
                         ["ColorLens.exe", "ColorLensCli.exe", "LICENSE", "THIRD_PARTY_NOTICES.md"])

    def test_local_paths_are_refused(self):
        clean = self.program.read_bytes()
        profile = os.environ["USERPROFILE"]
        for text in (f"{self.root}\\src\\a.cpp", str(self.root).replace("\\", "/").upper(), f"{profile}\\x"):
            for encoding in ("utf-8", "utf-16-le"):
                for padding in (b"", b"\1"):  # UTF-16 text at even and odd places
                    self.program.write_bytes(clean + padding + text.encode(encoding))
                    code, output = self.package()
                    self.assertNotEqual(code, 0, (text, encoding))
                    self.assertIn("containsalocalpath", output)
        self.assertFalse((self.root / "dist").exists())

    def test_other_processors_are_refused(self):
        data = bytearray(self.program.read_bytes())
        struct.pack_into("<H", data, struct.unpack_from("<I", data, 0x3C)[0] + 4, 0x14C)
        self.program.write_bytes(data)
        code, output = self.package()
        self.assertNotEqual(code, 0)
        self.assertIn("isnotanx64program", output)


if __name__ == "__main__":
    unittest.main()
